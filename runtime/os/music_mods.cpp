// MSR-nx: music mods (music_mods.h).
//
// The track converter (decoding, DSP-ADPCM predictor fitting and encoding, the BCWAV layout) and the
// way a converted track takes a game track's place in the RomFS are ported from msr2ds v2.5.0
// (native/runtime/msr/music.cpp, layered_fs.cpp; GPL-2.0-or-later). Changes for the Switch: every
// track is resampled to the 3DS mixer's 32728 Hz with a windowed-sinc filter (the DSP code here only
// resamples linearly, and smaller tracks encode faster), only the file table is rebuilt (the game's
// tracks are replaced, never added, so names and hash tables stay as they are), the cache is never
// cleaned up by the port (delete sdmc:/switch/msr/music-cache/ by hand whenever you like), and the
// work runs on three cores with the CPU boosted, a progress screen shown by main_nx.c.
#include "../switch/music_mods.h"   // kept out of os/*.h so adding it does not retranslate the game code (local_build.sh stamp)

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <map>
#include <new>
#include <string>
#include <vector>

#include <dirent.h>
#include <pthread.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "audio_decoders/dr_flac.h"
#include "audio_decoders/dr_mp3.h"
#include "audio_decoders/dr_wav.h"
#define STB_VORBIS_HEADER_ONLY
#include "audio_decoders/stb_vorbis.c"

extern "C" void msr_receipt(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

namespace {

using u8 = std::uint8_t;
using s16 = std::int16_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;

constexpr unsigned kRate = 32728;            // the 3DS mixer's rate: tracks play there without resampling
constexpr unsigned kConverterVersion = 1;    // bump when what Convert makes changes, so the cache is made again
constexpr int kThreads = 3;                  // cores 0 to 2 (core 3 is the system's)

// ---- small helpers -------------------------------------------------------------------------------

std::string Lower(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

std::string Extension(const std::string& name) {
    const auto dot = name.rfind('.');
    return dot == std::string::npos ? std::string() : Lower(name.substr(dot));
}

std::string Stem(const std::string& name) {
    const auto dot = name.rfind('.');
    return dot == std::string::npos ? name : name.substr(0, dot);
}

bool IsTrack(const std::string& name) {
    const std::string ext = Extension(name);
    return ext == ".ogg" || ext == ".wav" || ext == ".mp3" || ext == ".flac";
}

u32 Get32(const u8* p) {
    return static_cast<u32>(p[0]) | static_cast<u32>(p[1]) << 8 | static_cast<u32>(p[2]) << 16 |
           static_cast<u32>(p[3]) << 24;
}

u64 Get64(const u8* p) {
    return static_cast<u64>(Get32(p)) | static_cast<u64>(Get32(p + 4)) << 32;
}

void Set64(u8* p, u64 v) {
    for (int i = 0; i < 8; ++i) {
        p[i] = static_cast<u8>(v >> (8 * i));
    }
}

int Seek(FILE* f, u64 off) {
    return fseeko(f, static_cast<off_t>(off), SEEK_SET);
}

bool ReadAt(FILE* f, u64 off, void* out, std::size_t n) {
    return Seek(f, off) == 0 && std::fread(out, 1, n, f) == n;
}

bool ReadWhole(const std::string& path, std::vector<u8>& out) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) {
        return false;
    }
    fseeko(f, 0, SEEK_END);
    const off_t size = ftello(f);
    bool ok = size > 0 && size <= (1ll << 30);
    if (ok) {
        out.resize(static_cast<std::size_t>(size));
        ok = ReadAt(f, 0, out.data(), out.size());
    }
    std::fclose(f);
    return ok;
}

u64 FileSize(const std::string& path) {
    struct stat st;
    return stat(path.c_str(), &st) == 0 ? static_cast<u64>(st.st_size) : 0;
}

double Now() {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return static_cast<double>(t.tv_sec) + static_cast<double>(t.tv_nsec) / 1e9;
}

// ---- decoding (msr2ds music.cpp) ---------------------------------------------------------------

struct Pcm {
    std::vector<s16> l, r;
    unsigned rate = 0;
    long long loop_start = -1, loop_end = -1, loop_length = -1;
    std::string loop_from;
};

void Append(Pcm& p, const s16* s, std::size_t frames, unsigned channels) {
    for (std::size_t i = 0; i < frames; ++i) {
        p.l.push_back(s[i * channels]);
        p.r.push_back(channels > 1 ? s[i * channels + 1] : s[i * channels]);   // mono: both sides
    }
}

void Reserve(Pcm& p, u64 frames) {
    if (frames > 0 && frames < (1ull << 31)) {
        p.l.reserve(static_cast<std::size_t>(frames));
        p.r.reserve(static_cast<std::size_t>(frames));
    }
}

// A Vorbis comment ("LOOPSTART=123"): the loop tags music mods use, in samples
void Tag(const char* comment, std::size_t length, Pcm& p) {
    const std::string c(comment, length);
    const auto eq = c.find('=');
    if (eq == std::string::npos) {
        return;
    }
    const std::string key = Lower(c.substr(0, eq));
    const long long value = std::atoll(c.c_str() + eq + 1);
    if (key == "loopstart") {
        p.loop_start = value;
    } else if (key == "looplength") {
        p.loop_length = value;
    } else if (key == "loopend") {
        p.loop_end = value;
    } else {
        return;
    }
    p.loop_from = "its loop tags";
}

bool DecodeWav(const std::vector<u8>& d, Pcm& p) {
    drwav w;
    if (!drwav_init_memory_with_metadata(&w, d.data(), d.size(), 0, nullptr)) {
        return false;
    }
    const unsigned ch = w.channels;
    std::vector<s16> buf(static_cast<std::size_t>(w.totalPCMFrameCount) * ch);
    const std::size_t got = static_cast<std::size_t>(drwav_read_pcm_frames_s16(&w, w.totalPCMFrameCount, buf.data()));
    for (drwav_uint32 i = 0; i < w.metadataCount; ++i) {
        if (w.pMetadata[i].type != drwav_metadata_type_smpl || !w.pMetadata[i].data.smpl.sampleLoopCount) {
            continue;
        }
        p.loop_start = w.pMetadata[i].data.smpl.pLoops[0].firstSampleOffset;
        p.loop_end = static_cast<long long>(w.pMetadata[i].data.smpl.pLoops[0].lastSampleOffset) + 1;   // inclusive there
        p.loop_from = "its smpl loop";
        break;
    }
    p.rate = w.sampleRate;
    drwav_uninit(&w);
    if (!ch) {
        return false;
    }
    Reserve(p, got);
    Append(p, buf.data(), got, ch);
    return true;
}

bool DecodeOgg(const std::vector<u8>& d, Pcm& p) {
    int error = 0;
    stb_vorbis* v = stb_vorbis_open_memory(d.data(), static_cast<int>(d.size()), &error, nullptr);
    if (!v) {
        return false;
    }
    const stb_vorbis_info info = stb_vorbis_get_info(v);
    const stb_vorbis_comment comments = stb_vorbis_get_comment(v);
    for (int i = 0; i < comments.comment_list_length; ++i) {
        Tag(comments.comment_list[i], std::strlen(comments.comment_list[i]), p);
    }
    const unsigned ch = static_cast<unsigned>(info.channels);
    Reserve(p, stb_vorbis_stream_length_in_samples(v));
    std::vector<s16> buf(4096 * std::max(1u, ch));
    for (int n; ch && (n = stb_vorbis_get_samples_short_interleaved(v, static_cast<int>(ch), buf.data(),
                                                                    static_cast<int>(buf.size()))) > 0;) {
        Append(p, buf.data(), static_cast<std::size_t>(n), ch);
    }
    p.rate = info.sample_rate;
    stb_vorbis_close(v);
    return ch != 0;
}

bool DecodeMp3(const std::vector<u8>& d, Pcm& p) {
    drmp3 m;
    if (!drmp3_init_memory(&m, d.data(), d.size(), nullptr)) {
        return false;
    }
    const unsigned ch = m.channels;
    std::vector<s16> buf(4096 * std::max(1u, ch));
    for (drmp3_uint64 n; ch && (n = drmp3_read_pcm_frames_s16(&m, 4096, buf.data())) > 0;) {
        Append(p, buf.data(), static_cast<std::size_t>(n), ch);
    }
    p.rate = m.sampleRate;
    drmp3_uninit(&m);
    return ch != 0;
}

void FlacMeta(void* user, drflac_metadata* m) {
    if (m->type != DRFLAC_METADATA_BLOCK_TYPE_VORBIS_COMMENT) {
        return;
    }
    drflac_vorbis_comment_iterator it;
    drflac_init_vorbis_comment_iterator(&it, m->data.vorbis_comment.commentCount, m->data.vorbis_comment.pComments);
    drflac_uint32 length;
    for (const char* c; (c = drflac_next_vorbis_comment(&it, &length)) != nullptr;) {
        Tag(c, length, *static_cast<Pcm*>(user));
    }
}

bool DecodeFlac(const std::vector<u8>& d, Pcm& p) {
    drflac* f = drflac_open_memory_with_metadata(d.data(), d.size(), FlacMeta, &p, nullptr);
    if (!f) {
        return false;
    }
    const unsigned ch = f->channels;
    Reserve(p, f->totalPCMFrameCount);
    std::vector<s16> buf(4096 * std::max(1u, ch));
    for (drflac_uint64 n; ch && (n = drflac_read_pcm_frames_s16(f, 4096, buf.data())) > 0;) {
        Append(p, buf.data(), static_cast<std::size_t>(n), ch);
    }
    p.rate = f->sampleRate;
    drflac_close(f);
    return ch != 0;
}

// ---- resampling to 32728 Hz (ours) ---------------------------------------------------------------

double Bessel0(double x) {
    double sum = 1, term = 1;
    for (int k = 1; k < 30; ++k) {
        term *= (x / (2 * k)) * (x / (2 * k));
        sum += term;
    }
    return sum;
}

// Polyphase windowed sinc (Kaiser, beta 8), 256 phases, cut off a little under the lower Nyquist
void Resample(Pcm& p, unsigned rate) {
    if (p.rate == rate) {
        return;
    }
    const double step = static_cast<double>(p.rate) / rate;          // input samples per output sample
    const double scale = std::min(1.0, 1.0 / step);                  // the filter narrows when going down
    const double cutoff = 0.92 * scale;
    const int half = static_cast<int>(std::ceil(16.0 / scale));      // taps each side, in input samples
    const int taps = 2 * half;
    constexpr int kPhases = 256;
    const double beta = 8.0, norm = Bessel0(beta);
    std::vector<float> table(static_cast<std::size_t>(kPhases + 1) * taps);
    for (int ph = 0; ph <= kPhases; ++ph) {
        const double frac = static_cast<double>(ph) / kPhases;
        double sum = 0;
        float* row = &table[static_cast<std::size_t>(ph) * taps];
        for (int t = 0; t < taps; ++t) {
            const double x = (t - half + 1) - frac;                  // distance from the output point
            const double s = x == 0 ? 1.0 : std::sin(M_PI * cutoff * x) / (M_PI * cutoff * x);
            const double w = x / half;
            const double win = std::fabs(w) >= 1 ? 0.0 : Bessel0(beta * std::sqrt(1 - w * w)) / norm;
            row[t] = static_cast<float>(s * win);
            sum += row[t];
        }
        for (int t = 0; t < taps; ++t) {
            row[t] = static_cast<float>(row[t] / sum);
        }
    }
    const std::size_t in = p.l.size();
    const std::size_t n = static_cast<std::size_t>(static_cast<double>(in) / step);
    std::vector<s16> l(n), r(n);
    for (std::size_t i = 0; i < n; ++i) {
        const double x = static_cast<double>(i) * step;
        const long long base = static_cast<long long>(x);
        const int ph = static_cast<int>(std::lround((x - static_cast<double>(base)) * kPhases));
        const float* row = &table[static_cast<std::size_t>(ph) * taps];
        float sl = 0, sr = 0;
        const long long first = base - half + 1;
        for (int t = 0; t < taps; ++t) {
            const long long k = first + t;
            if (k < 0 || k >= static_cast<long long>(in)) {
                continue;
            }
            sl += row[t] * p.l[static_cast<std::size_t>(k)];
            sr += row[t] * p.r[static_cast<std::size_t>(k)];
        }
        l[i] = static_cast<s16>(std::clamp(std::lround(sl), -32768l, 32767l));
        r[i] = static_cast<s16>(std::clamp(std::lround(sr), -32768l, 32767l));
    }
    for (long long* v : {&p.loop_start, &p.loop_end, &p.loop_length}) {
        if (*v >= 0) {
            *v = static_cast<long long>(std::llround(static_cast<double>(*v) / step));
        }
    }
    std::vector<s16>().swap(p.l);   // free the input before keeping the output
    std::vector<s16>().swap(p.r);
    p.l.swap(l);
    p.r.swap(r);
    p.rate = rate;
}

// ---- DSP-ADPCM encoding (msr2ds music.cpp) -------------------------------------------------------

int Clamp16(int v) {
    return v < -32768 ? -32768 : v > 32767 ? 32767 : v;
}

// 8 predictors (pairs of coefficients, x2048) fitted to the channel: each 14-sample frame's best
// 2nd-order predictor (least squares), clustered into 8 (k-means, louder frames weighing more); the
// encoder then picks the best for each frame. A quiet or short channel keeps a spread of its own.
void Coefficients(const std::vector<s16>& s, s16 coef[16]) {
    static const double Spread[8][2] = {{0, 0}, {0.5, 0}, {1, 0}, {1.5, -0.6}, {1.75, -0.8}, {1.9, -0.93}, {1.2, -0.3},
                                        {-0.5, 0}};
    std::vector<std::array<double, 2>> v;
    std::vector<double> w;
    for (std::size_t f = 0; f + 14 <= s.size(); f += 14) {
        double r11 = 0, r22 = 0, r12 = 0, r1 = 0, r2 = 0, e = 0;
        for (std::size_t n = f; n < f + 14; ++n) {
            const double x = s[n];
            const double x1 = n >= 1 ? s[n - 1] : 0;
            const double x2 = n >= 2 ? s[n - 2] : 0;
            r11 += x1 * x1;
            r22 += x2 * x2;
            r12 += x1 * x2;
            r1 += x * x1;
            r2 += x * x2;
            e += x * x;
        }
        const double det = r11 * r22 - r12 * r12;
        if (e < 14 * 64.0 || det <= 1e-9 * (r11 * r22 + 1)) {
            continue;
        }
        const double a1 = std::clamp((r1 * r22 - r2 * r12) / det, -1.99, 1.99);
        const double a2 = std::clamp((r2 * r11 - r1 * r12) / det, -0.99, 0.99);
        v.push_back({a1, a2});
        w.push_back(std::log1p(e / 14));
    }
    std::array<std::array<double, 2>, 8> c;
    for (int k = 0; k < 8; ++k) {
        c[k] = {Spread[k][0], Spread[k][1]};
    }
    if (v.size() >= 64) {
        for (int iteration = 0; iteration < 24; ++iteration) {
            std::array<std::array<double, 3>, 8> sum{};
            for (std::size_t i = 0; i < v.size(); ++i) {
                int best = 0;
                double bd = std::numeric_limits<double>::max();
                for (int k = 0; k < 8; ++k) {
                    const double d0 = v[i][0] - c[k][0];
                    const double d1 = v[i][1] - c[k][1];
                    const double d = d0 * d0 + d1 * d1;
                    if (d < bd) {
                        bd = d;
                        best = k;
                    }
                }
                sum[best][0] += v[i][0] * w[i];
                sum[best][1] += v[i][1] * w[i];
                sum[best][2] += w[i];
            }
            for (int k = 0; k < 8; ++k) {
                if (sum[k][2] > 0) {
                    c[k] = {sum[k][0] / sum[k][2], sum[k][1] / sum[k][2]};
                }
            }
        }
    }
    for (int k = 0; k < 8; ++k) {
        for (int j = 0; j < 2; ++j) {
            coef[2 * k + j] = static_cast<s16>(std::clamp<long>(std::lround(c[k][j] * 2048), -32768, 32767));
        }
    }
}

// One frame (14 samples, zeros past the end) from the decoder's history: the predictor and scale that
// come closest, as the decoder will play them; the history moves on
void EncodeFrame(const s16 in[14], const s16 coef[16], int& yn1, int& yn2, u8 out[8]) {
    double best = std::numeric_limits<double>::max();
    int bp = 0, bs = 0, by1 = 0, by2 = 0;
    int bn[14] = {};
    for (int p = 0; p < 8; ++p) {
        const int c1 = coef[2 * p], c2 = coef[2 * p + 1];
        int widest = 0;   // the residual with the input as history: where the scale starts
        for (int k = 0, h1 = yn1, h2 = yn2; k < 14; ++k) {
            widest = std::max(widest, std::abs(in[k] - ((c1 * h1 + c2 * h2 + 1024) >> 11)));
            h2 = h1;
            h1 = in[k];
        }
        int start = 0;
        while (start < 12 && widest > (7 << start)) {
            ++start;
        }
        for (int sc = std::max(0, start - 1); sc <= std::min(12, start + 1); ++sc) {
            int h1 = yn1, h2 = yn2, n[14];
            double err = 0;
            for (int k = 0; k < 14 && err < best; ++k) {
                const int pred = c1 * h1 + c2 * h2;
                const long q = std::lround((static_cast<double>(in[k]) * 2048 - pred) / (2048.0 * (1 << sc)));
                n[k] = static_cast<int>(std::clamp<long>(q, -8, 7));
                const int v = Clamp16(((((1 << sc) * n[k]) << 11) + 0x400 + pred) >> 11);
                err += static_cast<double>(in[k] - v) * (in[k] - v);
                h2 = h1;
                h1 = v;
            }
            if (err < best) {
                best = err;
                bp = p;
                bs = sc;
                by1 = h1;
                by2 = h2;
                std::memcpy(bn, n, sizeof bn);
            }
        }
    }
    out[0] = static_cast<u8>(bp << 4 | bs);
    for (int k = 0; k < 7; ++k) {
        out[1 + k] = static_cast<u8>((bn[2 * k] & 15) << 4 | (bn[2 * k + 1] & 15));
    }
    yn1 = by1;
    yn2 = by2;
}

struct Channel {
    std::vector<u8> frames;
    s16 coef[16] = {};
    u8 ps = 0, loop_ps = 0;
    s16 loop_yn1 = 0, loop_yn2 = 0;
};

void Encode(const std::vector<s16>& s, std::size_t loop_start, Channel& c) {
    Coefficients(s, c.coef);
    const std::size_t frames = (s.size() + 13) / 14;
    c.frames.assign(frames * 8, 0);
    int yn1 = 0, yn2 = 0;
    for (std::size_t f = 0; f < frames; ++f) {
        if (f * 14 == loop_start) {
            c.loop_yn1 = static_cast<s16>(yn1);
            c.loop_yn2 = static_cast<s16>(yn2);
        }
        s16 in[14] = {};
        for (std::size_t k = 0; k < 14 && f * 14 + k < s.size(); ++k) {
            in[k] = s[f * 14 + k];
        }
        EncodeFrame(in, c.coef, yn1, yn2, &c.frames[f * 8]);
        if (f == 0) {
            c.ps = c.frames[0];
        }
        if (f * 14 == loop_start) {
            c.loop_ps = c.frames[f * 8];
        }
    }
}

void Put16(std::vector<u8>& b, std::size_t at, unsigned v) {
    b[at] = static_cast<u8>(v);
    b[at + 1] = static_cast<u8>(v >> 8);
}

void Put32(std::vector<u8>& b, std::size_t at, u32 v) {
    for (int i = 0; i < 4; ++i) {
        b[at + i] = static_cast<u8>(v >> (8 * i));
    }
}

std::size_t Align(std::size_t v, std::size_t a) {
    return (v + a - 1) / a * a;
}

// A BCWAV laid out as the game's own are (version 2.1, an INFO block with each channel's coefficients
// and its start and loop contexts, then the DATA block, each channel's frames 0x20-aligned)
bool WriteCwav(const std::string& path, const Channel ch[2], unsigned rate, bool loop, u32 loop_start, u32 samples) {
    std::vector<u8> info(0xC0, 0);
    std::memcpy(info.data(), "INFO", 4);
    Put32(info, 4, 0xC0);
    info[8] = 2;   // DSP-ADPCM
    info[9] = loop ? 1 : 0;
    Put32(info, 0x0C, rate);
    Put32(info, 0x10, loop ? loop_start : 0);
    Put32(info, 0x14, samples);
    Put32(info, 0x1C, 2);
    const std::size_t bytes = Align(ch[0].frames.size(), 0x20);
    const u32 sample_offset[2] = {0x18, static_cast<u32>(0x18 + bytes)};   // from the DATA block's data (+8)
    for (int c = 0; c < 2; ++c) {
        Put16(info, 0x20 + 8 * c, 0x7100);
        Put32(info, 0x24 + 8 * c, static_cast<u32>(0x14 + 0x14 * c));
        const std::size_t ci = 0x30 + 0x14 * static_cast<std::size_t>(c);
        const std::size_t ai = 0x58 + 0x2E * static_cast<std::size_t>(c);
        Put16(info, ci, 0x1F00);
        Put32(info, ci + 4, sample_offset[c]);
        Put16(info, ci + 8, 0x0300);
        Put32(info, ci + 12, static_cast<u32>(ai - ci));
        for (int k = 0; k < 16; ++k) {
            Put16(info, ai + 2 * k, static_cast<unsigned>(static_cast<u16>(ch[c].coef[k])));
        }
        Put16(info, ai + 32, ch[c].ps);
        Put16(info, ai + 38, ch[c].loop_ps);
        Put16(info, ai + 40, static_cast<u16>(ch[c].loop_yn1));
        Put16(info, ai + 42, static_cast<u16>(ch[c].loop_yn2));
    }
    std::vector<u8> data(Align(8 + 0x18 + 2 * bytes, 0x20), 0);
    std::memcpy(data.data(), "DATA", 4);
    Put32(data, 4, static_cast<u32>(data.size()));
    for (int c = 0; c < 2; ++c) {
        std::memcpy(&data[8 + sample_offset[c]], ch[c].frames.data(), ch[c].frames.size());
    }
    std::vector<u8> header(0x40, 0);
    std::memcpy(header.data(), "CWAV", 4);
    Put16(header, 4, 0xFEFF);
    Put16(header, 6, 0x40);
    Put32(header, 8, 0x02010000);
    Put32(header, 0x0C, static_cast<u32>(header.size() + info.size() + data.size()));
    Put16(header, 0x10, 2);
    Put16(header, 0x14, 0x7000);
    Put32(header, 0x18, 0x40);
    Put32(header, 0x1C, static_cast<u32>(info.size()));
    Put16(header, 0x20, 0x7001);
    Put32(header, 0x24, static_cast<u32>(0x40 + info.size()));
    Put32(header, 0x28, static_cast<u32>(data.size()));
    const std::string temporary = path + ".part";   // whole or not at all: a start ended midway leaves no half track
    FILE* f = std::fopen(temporary.c_str(), "wb");
    if (!f) {
        return false;
    }
    bool ok = std::fwrite(header.data(), 1, header.size(), f) == header.size();
    ok = ok && std::fwrite(info.data(), 1, info.size(), f) == info.size();
    ok = ok && std::fwrite(data.data(), 1, data.size(), f) == data.size();
    ok = std::fclose(f) == 0 && ok;
    if (!ok) {
        std::remove(temporary.c_str());
        return false;
    }
    std::remove(path.c_str());   // only ever our own cache file of this exact name
    return std::rename(temporary.c_str(), path.c_str()) == 0;
}

struct Result {
    bool ok = false;
    bool out_of_memory = false;
    std::string note;
};

Result ConvertTrack(const std::string& source, bool loops, const std::string& out) {
    Result r;
    try {
        std::vector<u8> file;
        if (!ReadWhole(source, file)) {
            r.note = "could not be read";
            return r;
        }
        const std::string ext = Extension(source);
        Pcm p;
        const bool decoded = ext == ".ogg"   ? DecodeOgg(file, p)
                             : ext == ".wav" ? DecodeWav(file, p)
                             : ext == ".mp3" ? DecodeMp3(file, p)
                                             : DecodeFlac(file, p);
        std::vector<u8>().swap(file);
        if (!decoded || p.l.empty()) {
            r.note = "is not a " + ext.substr(1) + " file this can read";
            return r;
        }
        if (p.rate < 8000) {
            r.note = "has a sample rate below 8000 Hz";
            return r;
        }
        if (p.l.size() > static_cast<std::size_t>(p.rate) * 60 * 30) {
            r.note = "is longer than 30 minutes";
            return r;
        }
        const unsigned source_rate = p.rate;
        Resample(p, kRate);
        const long long total = static_cast<long long>(p.l.size());
        // The loop: its own, else the whole track where the game's track loops. Its start goes back to a
        // frame's start (up to 13 samples, its end with it: the loop keeps its length), as the game
        // starts a loop at a frame.
        long long start = -1, end = total;
        std::string from = p.loop_from;
        if (p.loop_start >= 0) {
            start = std::min(p.loop_start, total);
            end = p.loop_end > 0 ? p.loop_end : p.loop_length > 0 ? start + p.loop_length : total;
            end = std::min(end, total);
            if (end - start < 14 * 8) {
                start = -1;
                end = total;
                from.clear();
            }
        }
        if (start < 0 && loops) {
            start = 0;
            from = "the whole track";
        }
        if (start >= 0) {
            const long long back = start % 14;
            start -= back;
            end -= back;
            p.l.resize(static_cast<std::size_t>(end));
            p.r.resize(static_cast<std::size_t>(end));
        }
        const std::size_t loop_at = start >= 0 ? static_cast<std::size_t>(start) : std::numeric_limits<std::size_t>::max();
        Channel ch[2];
        Encode(p.l, loop_at, ch[0]);
        std::vector<s16>().swap(p.l);
        Encode(p.r, loop_at, ch[1]);
        const u32 samples = static_cast<u32>(p.r.size());
        std::vector<s16>().swap(p.r);
        if (!WriteCwav(out, ch, kRate, start >= 0, start >= 0 ? static_cast<u32>(start) : 0, samples)) {
            r.note = "could not be written to the cache";
            return r;
        }
        char note[200];
        if (start >= 0) {
            std::snprintf(note, sizeof note, "%u Hz in, %.1f s, looping %.1f-%.1f s (%s)", source_rate,
                          static_cast<double>(samples) / kRate, static_cast<double>(start) / kRate,
                          static_cast<double>(samples) / kRate, from.c_str());
        } else {
            std::snprintf(note, sizeof note, "%u Hz in, %.1f s, not looping (as the game's track)", source_rate,
                          static_cast<double>(samples) / kRate);
        }
        r.ok = true;
        r.note = note;
    } catch (const std::bad_alloc&) {
        r.ok = false;
        r.out_of_memory = true;
        r.note = "ran out of memory";
    }
    return r;
}

// ---- the game's tracks in the RomFS ----------------------------------------------------------------

struct GameTrack {
    u32 meta;            // the entry's offset in the file metadata table
    std::string path;    // "/sounds/streams/music/m_title99.bcwav"
    std::string folder;  // "music"
    std::string stem;    // "m_title99"
    u64 data, size;      // absolute offset in the image, length
    bool loops = true;
    u32 rate = 0, samples = 0;
};

struct Job {
    std::string source, name, out;
    std::vector<std::size_t> targets;   // indexes into the game's tracks
    bool loops = true, cached = false;
    Result result;
    double seconds = 0;
};

struct Replacement {
    u64 start, size;
    std::string path;
};

// The state the RomFS reads use, set once by msr_music_prepare before the game starts
std::vector<u8> g_meta;            // the file metadata table, with the replaced tracks pointed at their files
u64 g_meta_at = 0;                 // where that table is in the image
u64 g_original = 0, g_total = 0;   // the image's own size, and with the converted tracks after it
std::vector<Replacement> g_reps;   // sorted by start
pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
FILE* g_open = nullptr;
std::size_t g_open_index = 0;

std::string ReadName(FILE* f, u64 at, u32 length) {
    std::vector<u8> raw(length);
    if (length && !ReadAt(f, at, raw.data(), length)) {
        return std::string();
    }
    std::string s;
    for (u32 i = 0; i + 1 < length; i += 2) {
        const unsigned c = raw[i] | raw[i + 1] << 8;
        s.push_back(c < 0x80 ? static_cast<char>(c) : '_');
    }
    return s;
}

std::string DirectoryPath(FILE* f, u64 table, u32 offset) {
    std::string path = "/";
    for (int depth = 0; offset != 0 && depth < 32; ++depth) {
        u8 m[0x18];
        if (!ReadAt(f, table + offset, m, sizeof m)) {
            break;
        }
        path = "/" + ReadName(f, table + offset + 0x18, Get32(m + 0x14)) + path;
        offset = Get32(m);
    }
    return path;
}

void ReadTrackInfo(FILE* f, u64 base, GameTrack& t) {
    u8 head[0x60];
    if (t.size < sizeof head || !ReadAt(f, base + t.data, head, sizeof head) || std::memcmp(head, "CWAV", 4) != 0) {
        return;
    }
    const u32 info = Get32(head + 0x18);
    if (info + 0x18 <= sizeof head) {
        t.loops = head[info + 9] != 0;
        t.rate = Get32(head + info + 0x0C);
        t.samples = Get32(head + info + 0x14);
    }
}

void WriteTrackList(const std::string& path, const std::vector<GameTrack>& tracks) {
    FILE* f = std::fopen(path.c_str(), "w");
    if (!f) {
        return;
    }
    std::fprintf(f, "The game's music tracks. Put a track of your own (.ogg, .wav, .mp3 or .flac) in this folder\n");
    std::fprintf(f, "named after one of these (for example m_title99.ogg) and it plays in its place.\n");
    std::fprintf(f, "Delete this file and the next start writes it again.\n\n");
    std::fprintf(f, "%-28s %-8s %-8s %s\n", "name", "folder", "length", "loops");
    std::vector<const GameTrack*> sorted;
    for (const GameTrack& t : tracks) {
        sorted.push_back(&t);
    }
    std::sort(sorted.begin(), sorted.end(), [](const GameTrack* a, const GameTrack* b) { return a->path < b->path; });
    for (const GameTrack* t : sorted) {
        const unsigned secs = t->rate ? t->samples / t->rate : 0;
        char length[16];
        std::snprintf(length, sizeof length, "%u:%02u", secs / 60, secs % 60);
        std::fprintf(f, "%-28s %-8s %-8s %s\n", t->stem.c_str(), t->folder.c_str(), length, t->loops ? "yes" : "no");
    }
    std::fclose(f);
}

// ---- the conversion pool ---------------------------------------------------------------------------

struct Pool {
    std::vector<Job*> jobs;
    std::atomic<std::size_t> next{0};
    std::atomic<int> done{0};
    std::atomic<std::size_t> current{0};
};

void* Worker(void* arg) {
    Pool& pool = *static_cast<Pool*>(arg);
    for (std::size_t i; (i = pool.next++) < pool.jobs.size();) {
        Job& j = *pool.jobs[i];
        pool.current = i;
        const double t0 = Now();
        j.result = ConvertTrack(j.source, j.loops, j.out);
        j.seconds = Now() - t0;
        pool.done++;
    }
    return nullptr;
}

void RunPool(std::vector<Job*>& jobs, int threads, MsrMusicProgress progress, int done_before, int total) {
    if (jobs.empty()) {
        return;
    }
    Pool pool;
    pool.jobs = jobs;
    std::vector<pthread_t> ids;
    const int n = std::max(1, std::min<int>(threads, static_cast<int>(jobs.size())));
    for (int t = 0; t < n; ++t) {
        pthread_t id;
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setstacksize(&attr, 1u << 20);
        if (pthread_create(&id, &attr, Worker, &pool) == 0) {
            ids.push_back(id);
        }
        pthread_attr_destroy(&attr);
    }
    if (ids.empty()) {
        Worker(&pool);
    }
    while (pool.done < static_cast<int>(jobs.size())) {
        if (progress) {
            const std::size_t c = std::min(pool.current.load(), jobs.size() - 1);
            progress(done_before + pool.done, total, jobs[c]->name.c_str());
        }
        usleep(100000);
    }
    for (pthread_t id : ids) {
        pthread_join(id, nullptr);
    }
}

u64 Hash(const std::string& s) {
    u64 h = 1469598103934665603ull;
    for (const char c : s) {
        h = (h ^ static_cast<u8>(c)) * 1099511628211ull;
    }
    return h;
}

} // namespace

extern "C" void msr_music_prepare(const char* dir, MsrMusicProgress progress) {
    const std::string top = dir;
    const std::string music = top + "/music";
    const std::string cache = top + "/music-cache";
    mkdir(music.c_str(), 0777);

    FILE* f = std::fopen((top + "/romfs.bin").c_str(), "rb");
    if (!f) {
        msr_receipt("music: no romfs.bin, music mods are off");
        return;
    }
    constexpr u64 base = 0x1000;   // the SelfNCCH RomFS: romfs.bin from its IVFC level 3
    u8 h[0x28];
    if (!ReadAt(f, base, h, sizeof h) || Get32(h) != 0x28) {
        msr_receipt("music: romfs.bin's header is not as expected, music mods are off");
        std::fclose(f);
        return;
    }
    const u64 dir_table = base + Get32(h + 0x0C);
    const u64 file_table = base + Get32(h + 0x1C);
    const u32 file_table_size = Get32(h + 0x20);
    const u64 data_base = Get32(h + 0x24);   // file data offsets count from here (in the image)
    fseeko(f, 0, SEEK_END);
    const u64 original = static_cast<u64>(ftello(f)) - base;

    // the game's tracks: files under /sounds/streams/ ending in .bcwav
    std::vector<GameTrack> tracks;
    std::map<std::string, std::string> folders;   // directory offset's path, looked up once each
    for (u32 off = 0; off + 0x20 <= file_table_size;) {
        u8 m[0x20];
        if (!ReadAt(f, file_table + off, m, sizeof m)) {
            break;
        }
        const u32 name_length = Get32(m + 0x1C);
        const std::string name = ReadName(f, file_table + off + 0x20, name_length);
        if (Lower(Extension(name)) == ".bcwav") {
            const u32 parent = Get32(m);
            const std::string key = std::to_string(parent);
            if (!folders.count(key)) {
                folders[key] = DirectoryPath(f, dir_table, parent);
            }
            const std::string& folder_path = folders[key];
            if (folder_path.rfind("/sounds/streams/", 0) == 0) {
                GameTrack t;
                t.meta = off;
                t.path = folder_path + name;
                const std::string inner = folder_path.substr(std::strlen("/sounds/streams/"));
                t.folder = inner.empty() ? std::string() : inner.substr(0, inner.size() - 1);
                t.stem = Stem(name);
                t.data = data_base + Get64(m + 0x08);
                t.size = Get64(m + 0x10);
                ReadTrackInfo(f, base, t);
                tracks.push_back(t);
            }
        }
        off += 0x20 + static_cast<u32>(Align(name_length, 4));
    }
    if (tracks.empty()) {
        msr_receipt("music: found none of the game's tracks in romfs.bin, music mods are off");
        std::fclose(f);
        return;
    }
    const std::string list = music + "/game tracks.txt";
    if (FileSize(list) == 0) {
        WriteTrackList(list, tracks);
    }

    // your tracks, matched by name (any letter case) to every game track of that name
    std::vector<std::string> names;
    if (DIR* d = opendir(music.c_str())) {
        while (struct dirent* e = readdir(d)) {
            if (e->d_name[0] != '.' && IsTrack(e->d_name)) {
                names.push_back(e->d_name);
            }
        }
        closedir(d);
    }
    std::sort(names.begin(), names.end());
    std::vector<Job> jobs;
    std::map<std::string, std::string> taken;   // stem -> the file that has it
    for (const std::string& name : names) {
        const std::string stem = Lower(Stem(name));
        if (taken.count(stem)) {
            msr_receipt("music: %s skipped, %s already replaces that track", name.c_str(), taken[stem].c_str());
            continue;
        }
        Job j;
        for (std::size_t i = 0; i < tracks.size(); ++i) {
            if (Lower(tracks[i].stem) == stem) {
                j.targets.push_back(i);
            }
        }
        if (j.targets.empty()) {
            msr_receipt("music: %s: the game has no track named %s (see game tracks.txt)", name.c_str(),
                        Stem(name).c_str());
            continue;
        }
        taken[stem] = name;
        j.name = name;
        j.source = music + "/" + name;
        j.loops = tracks[j.targets[0]].loops;
        struct stat st;
        stat(j.source.c_str(), &st);
        const std::string id = name + "|" + std::to_string(static_cast<long long>(st.st_size)) + "|" +
                               std::to_string(static_cast<long long>(st.st_mtime)) + "|" + (j.loops ? "1" : "0") + "|" +
                               std::to_string(kConverterVersion) + "|" + std::to_string(kRate);
        char file[32];
        std::snprintf(file, sizeof file, "/%016llx.bcwav", static_cast<unsigned long long>(Hash(id)));
        j.out = cache + file;
        jobs.push_back(std::move(j));
    }
    if (jobs.empty()) {
        std::fclose(f);
        return;
    }

    // convert what is not cached: three cores, then one at a time for any that ran out of memory
    mkdir(cache.c_str(), 0777);
    std::vector<Job*> todo;
    for (Job& j : jobs) {
        j.cached = FileSize(j.out) > 0;
        j.result.ok = j.cached;
        if (!j.cached) {
            todo.push_back(&j);
        }
    }
    if (!todo.empty()) {
        const double t0 = Now();
        const int total = static_cast<int>(todo.size());
        RunPool(todo, kThreads, progress, 0, total);
        std::vector<Job*> again;
        for (Job* j : todo) {
            if (j->result.out_of_memory) {
                again.push_back(j);
            }
        }
        RunPool(again, 1, progress, total - static_cast<int>(again.size()), total);
        if (progress) {
            progress(total, total, "done");
        }
        msr_receipt("music: converted %d track%s in %.1f s", total, total == 1 ? "" : "s", Now() - t0);
    }

    // the file table with each replaced track pointed at its converted file, after the image's end
    std::vector<u8> meta(file_table_size);
    if (!ReadAt(f, file_table, meta.data(), meta.size())) {
        msr_receipt("music: could not read romfs.bin's file table, music mods are off");
        std::fclose(f);
        return;
    }
    std::fclose(f);
    u64 at = Align(original, 0x10);
    std::vector<Replacement> reps;
    for (Job& j : jobs) {
        if (!j.result.ok) {
            msr_receipt("music: %s %s, the game's own track plays", j.name.c_str(), j.result.note.c_str());
            continue;
        }
        const u64 size = FileSize(j.out);
        if (size == 0) {
            msr_receipt("music: %s's converted file is missing, the game's own track plays", j.name.c_str());
            continue;
        }
        std::string replaced;
        for (std::size_t i : j.targets) {
            Set64(&meta[tracks[i].meta + 0x08], at - data_base);
            Set64(&meta[tracks[i].meta + 0x10], size);
            replaced += (replaced.empty() ? "" : ", ") + tracks[i].path;
        }
        reps.push_back({at, size, j.out});
        if (j.cached) {
            msr_receipt("music: %s in place of %s (converted before)", j.name.c_str(), replaced.c_str());
        } else {
            msr_receipt("music: %s in place of %s: %s, converted in %.1f s", j.name.c_str(), replaced.c_str(),
                        j.result.note.c_str(), j.seconds);
        }
        at = Align(at + size, 0x10);
    }
    if (reps.empty()) {
        return;
    }
    g_meta.swap(meta);
    g_meta_at = file_table - base;
    g_original = original;
    g_total = at;
    g_reps.swap(reps);
}

extern "C" int msr_music_active(void) {
    return g_reps.empty() ? 0 : 1;
}

extern "C" uint64_t msr_music_romfs_size(uint64_t original) {
    return g_reps.empty() ? original : g_total;
}

extern "C" uint32_t msr_music_romfs_read(FILE* fp, uint64_t base, uint64_t off, uint32_t want, uint8_t* out) {
    if (off >= g_total) {
        return 0;
    }
    want = static_cast<u32>(std::min<u64>(want, g_total - off));
    u32 got = 0;
    // the dump's own bytes, with the changed file table laid over them
    if (off < g_original) {
        const u32 n = static_cast<u32>(std::min<u64>(want, g_original - off));
        if (Seek(fp, base + off) != 0) {
            return 0;
        }
        got = static_cast<u32>(std::fread(out, 1, n, fp));
        const u64 a = std::max<u64>(off, g_meta_at);
        const u64 b = std::min<u64>(off + got, g_meta_at + g_meta.size());
        if (a < b) {
            std::memcpy(out + (a - off), g_meta.data() + (a - g_meta_at), static_cast<std::size_t>(b - a));
        }
        if (got < n) {
            return got;
        }
    }
    // after the image: the converted tracks, zeros between them
    pthread_mutex_lock(&g_lock);
    while (got < want) {
        const u64 pos = off + got;
        auto it = std::upper_bound(g_reps.begin(), g_reps.end(), pos,
                                   [](u64 p, const Replacement& r) { return p < r.start; });
        if (it == g_reps.begin() || pos >= std::prev(it)->start + std::prev(it)->size) {
            const u64 next = it == g_reps.end() ? g_total : it->start;
            const u32 n = static_cast<u32>(std::min<u64>(want - got, next - pos));
            std::memset(out + got, 0, n);
            got += n;
            continue;
        }
        const Replacement& r = *std::prev(it);
        const std::size_t index = static_cast<std::size_t>(std::prev(it) - g_reps.begin());
        if (!g_open || g_open_index != index) {
            if (g_open) {
                std::fclose(g_open);
            }
            g_open = std::fopen(r.path.c_str(), "rb");
            g_open_index = index;
        }
        const u32 n = static_cast<u32>(std::min<u64>(want - got, r.start + r.size - pos));
        if (!g_open || Seek(g_open, pos - r.start) != 0) {
            break;
        }
        const u32 read = static_cast<u32>(std::fread(out + got, 1, n, g_open));
        got += read;
        if (read < n) {
            break;
        }
    }
    pthread_mutex_unlock(&g_lock);
    return got;
}
