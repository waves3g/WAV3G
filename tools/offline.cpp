// Offline test harness: reads a WAV, runs the engine, writes a float32 WAV and a region log.
#include "../engine/Wav3gEngine.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <cstdint>
#include <cmath>

struct Wav { int sr = 0, ch = 0; std::vector<std::vector<float>> d; };

static bool readWav (const char* path, Wav& w)
{
    FILE* f = fopen (path, "rb"); if (! f) return false;
    std::vector<unsigned char> b; unsigned char buf[65536]; size_t r;
    while ((r = fread (buf, 1, sizeof buf, f)) > 0) b.insert (b.end(), buf, buf + r);
    fclose (f);
    if (b.size() < 44 || memcmp (&b[0], "RIFF", 4) || memcmp (&b[8], "WAVE", 4)) return false;
    size_t pos = 12; int fmt = 0, bits = 0; const unsigned char* data = nullptr; size_t dlen = 0;
    while (pos + 8 <= b.size())
    {
        uint32_t len; memcpy (&len, &b[pos + 4], 4);
        if (! memcmp (&b[pos], "fmt ", 4))
        {
            uint16_t f16, c16, bi; uint32_t s32;
            memcpy (&f16, &b[pos + 8], 2); memcpy (&c16, &b[pos + 10], 2); memcpy (&s32, &b[pos + 12], 4); memcpy (&bi, &b[pos + 22], 2);
            fmt = f16; w.ch = c16; w.sr = (int) s32; bits = bi;
            if (fmt == 0xFFFE) { uint16_t sub; memcpy (&sub, &b[pos + 32], 2); fmt = sub; }
        }
        else if (! memcmp (&b[pos], "data", 4)) { data = &b[pos + 8]; dlen = std::min<size_t> (len, b.size() - pos - 8); break; }
        pos += 8 + len + (len & 1);
    }
    if (! data || w.ch < 1) return false;
    const size_t bytes = (size_t) bits / 8, frames = dlen / (bytes * (size_t) w.ch);
    w.d.assign ((size_t) w.ch, std::vector<float> (frames));
    for (size_t i = 0; i < frames; ++i)
        for (int c = 0; c < w.ch; ++c)
        {
            const unsigned char* q = data + (i * (size_t) w.ch + (size_t) c) * bytes; float v = 0;
            if (fmt == 3 && bits == 32) memcpy (&v, q, 4);
            else if (bits == 16) { int16_t s; memcpy (&s, q, 2); v = s / 32768.0f; }
            else if (bits == 24) { int32_t s = (q[0] << 8) | (q[1] << 16) | (q[2] << 24); v = (float) (s / 2147483648.0); }
            else if (bits == 32) { int32_t s; memcpy (&s, q, 4); v = (float) (s / 2147483648.0); }
            w.d[(size_t) c][i] = v;
        }
    return true;
}

static void writeWavF32 (const char* path, const Wav& w)
{
    FILE* f = fopen (path, "wb"); const uint32_t frames = (uint32_t) w.d[0].size(), ch = (uint32_t) w.ch;
    const uint32_t dlen = frames * ch * 4, rl = 36 + dlen, fl = 16, sr = (uint32_t) w.sr, br = sr * ch * 4;
    const uint16_t fmt = 3, c16 = (uint16_t) ch, ba = (uint16_t) (ch * 4), bits = 32;
    fwrite ("RIFF", 1, 4, f); fwrite (&rl, 4, 1, f); fwrite ("WAVEfmt ", 1, 8, f); fwrite (&fl, 4, 1, f);
    fwrite (&fmt, 2, 1, f); fwrite (&c16, 2, 1, f); fwrite (&sr, 4, 1, f); fwrite (&br, 4, 1, f); fwrite (&ba, 2, 1, f); fwrite (&bits, 2, 1, f);
    fwrite ("data", 1, 4, f); fwrite (&dlen, 4, 1, f);
    for (uint32_t i = 0; i < frames; ++i) for (uint32_t c = 0; c < ch; ++c) fwrite (&w.d[c][i], 4, 1, f);
    fclose (f);
}

int main (int argc, char** argv)
{
    if (argc < 3) { fprintf (stderr, "usage: offline in.wav out.wav [sens freq widen listen log.csv]\n"); return 1; }
    Wav in; if (! readWav (argv[1], in)) { fprintf (stderr, "cannot read %s\n", argv[1]); return 2; }
    const double sens = argc > 3 ? atof (argv[3]) : 5.0, freq = argc > 4 ? atof (argv[4]) : 0.0, widen = argc > 5 ? atof (argv[5]) : 0.0;
    const bool listen = argc > 6 && atoi (argv[6]) != 0;
    wav3g::Engine e; e.prepare (in.sr, in.ch); e.setSensitivity (sens); e.setFrequency (freq); e.setWiden (widen); e.setListen (listen);
    if (getenv ("WAV3G_PCT")) { e.setSensitivityPercent (atof (getenv ("WAV3G_PCT"))); if (getenv ("WAV3G_CAP")) e.setSensitivity (atof (getenv ("WAV3G_CAP")) * atof (getenv ("WAV3G_PCT")) / 100.0); }
    e.keepLog = argc > 7;
    const int lat = e.latencySamples(); const size_t n = in.d[0].size();
    Wav out = in; for (auto& v : out.d) v.assign (n + (size_t) lat + 16, 0.0f);
    Wav src = in; for (auto& v : src.d) v.resize (n + (size_t) lat + 16, 0.0f);     // flush with zeros
    const int blk = getenv ("WAV3G_BLK") ? atoi (getenv ("WAV3G_BLK")) : 512;
    for (size_t pos = 0; pos < src.d[0].size(); pos += (size_t) blk)
    {
        const int cnt = (int) std::min<size_t> ((size_t) blk, src.d[0].size() - pos);
        const float* ip[2] = { &src.d[0][pos], in.ch > 1 ? &src.d[1][pos] : nullptr };
        float* op[2] = { &out.d[0][pos], in.ch > 1 ? &out.d[1][pos] : nullptr };
        e.process (ip, op, cnt);
    }
    Wav res = in;                                     // remove latency
    for (int c = 0; c < in.ch; ++c) for (size_t i = 0; i < n; ++i) res.d[(size_t) c][i] = out.d[(size_t) c][i + (size_t) lat];
    writeWavF32 (argv[2], res);
    if (argc > 7) { FILE* f = fopen (argv[7], "w"); for (auto& r : e.log) fprintf (f, "%lld,%lld\n", r.first, r.second); fclose (f); }
    printf ("regions repaired: %llu, latency %d samples\n", (unsigned long long) e.repairCounter(), lat);
    return 0;
}
