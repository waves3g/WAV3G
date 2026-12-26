// WAV3G Mouth De-Click - DSP engine (no JUCE dependency).
// Mirrors the Python reference implementation (src/declick.py) step by step.
#pragma once
#include <cstdint>
#include <vector>
#include <deque>
#include <utility>

namespace wav3g
{

struct Region { int start, end; };   // [start, end) in window coordinates

class Engine
{
public:
    static constexpr int kMaxChannels = 2;

    // Allocates everything. Not real-time safe: call from prepareToPlay.
    void prepare (double sampleRate, int numChannels);
    void reset();

    // Parameters (may be changed at any time; read at every analysis block).
    void setSensitivity (double v) { sens = v; }      // 0..10
    void setFrequency   (double v) { freq = v; }      // -5..+5
    void setWiden       (double v) { widen = v; }     // 0..10 ms
    void setListen      (bool v)   { listen = v; }    // output only what is removed

    // One-knob "smart" mode used by the plugin: 0..100 %. Derives sensitivity (with a safe
    // musical maximum), the detection frequency tilt and the repair width, and scales the
    // repair width per click with the click's own duration.
    // 0..50 % is linear up to internal 3.5 (unchanged feel); 50..100 % rises only to kMaxInternalSens,
    // so the top of the fader stays musical (it used to sound too aggressive: T/K/P/S got eaten).
    static constexpr double kMidInternalSens = 3.5;   // what 50 % means
    static constexpr double kMaxInternalSens = 5.0;   // what 100 % means
    void setSensitivityPercent (double pct)
    {
        const double s01 = pct < 0.0 ? 0.0 : (pct > 100.0 ? 1.0 : pct * 0.01);
        autoWiden = true;
        sens = s01 <= 0.5 ? kMidInternalSens * (s01 / 0.5)
                          : kMidInternalSens + (kMaxInternalSens - kMidInternalSens) * ((s01 - 0.5) / 0.5);
        const double e = sens / 7.0;        // effective strength 0..1 on the old scale
        freq  = 1.0 + 1.5 * e;              // tilt detection towards 3..10 kHz, stronger when more sensitive
        widen = 0.15 + 0.85 * e;            // ~1.2 ms .. ~3.5 ms total repair window
    }

    int  latencySamples() const { return B + R; }
    // Number of regions repaired since the last call of resetRepairCounter().
    uint64_t repairCounter() const { return repaired; }
    void     resetRepairCounter()  { repaired = 0; }

    // Processes n samples. in/out may alias. numChannels as given to prepare().
    void process (const float* const* in, float* const* out, int n);

    // For tests: absolute (input timeline) start/end of every repaired region.
    std::vector<std::pair<long long,long long>> log;
    bool keepLog = false;

    // Real-time safe: regions repaired during the last process() call (input timeline, samples).
    const std::vector<std::pair<long long,long long>>& lastEvents() const { return events; }

private:
    // ---- configuration
    double sr = 48000.0;
    int ch = 1;
    int p = 32;                        // AR order
    int B = 0, L = 0, R = 0, W = 0;    // block, history, look-ahead, window length
    int maxlen = 0, maxspike = 0, margin = 0, mergeGap = 0;
    int frameF = 48;                   // burst frame length in samples
    int segL = 66;                     // local sigma segment length
    double sens = 5.0, freq = 0.0, widen = 0.0;
    bool listen = false;
    static constexpr double kListenGain = 4.0;   // +12 dB in LISTEN so the short removed clicks are audible, soft-limited
    bool autoWiden = false;
    std::vector<std::pair<long long,long long>> events;
    uint64_t repaired = 0;
    long long blockAbs = 0;            // absolute input index of the current block start

    // ---- streaming state (per channel)
    std::vector<double> hist[kMaxChannels];       // L samples of repaired history
    std::deque<double>  inq[kMaxChannels];        // pending input (repaired in look-ahead)
    std::deque<double>  origq[kMaxChannels];      // untouched copy, for listen mode
    std::deque<float>   outq[kMaxChannels];       // finished output
    bool primed = false;

    // ---- scratch (allocated in prepare)
    std::vector<double> win[kMaxChannels];        // window copy (analysis, never modified)
    std::vector<double> coef[kMaxChannels];       // AR coefficients
    std::vector<double> ef, eb, tmpA, tmpB, tmpC, sigF, sigB, zf, zb, hp;
    std::vector<double> frameDb, frameDbf, frameBase, work1, work2;
    std::vector<char>   maskA, maskB, maskC, gmask;
    std::vector<double> bandA, bandB;             // banded Cholesky storage
    std::vector<double> cvec, rhs, yvec, uvec;
    std::vector<double> medTmp, pieceA, histTmp, pctTmp;
    std::vector<char>   lowA;
    std::vector<Region> regsAll, spikesA, burstsA, candA, mergedA, runsTmp, regs0A, regsB;
    std::vector<std::pair<int,double>> infoA;

    // ---- algorithm steps
    void analyseBlock();
    void arCoeffs (const double* w, int n, std::vector<double>& a, const std::vector<double>* gain);
    void robustAr (const double* w, int n, const std::vector<Region>& extra, std::vector<double>& a);
    void residualFwd (const double* w, int n, const std::vector<double>& a, double* e) const;
    void residualBwd (const double* w, int n, const std::vector<double>& a, double* e) const;
    void bandWeight (double* e, int n, bool reverse) const;
    void localSigma (const double* e, int n, double* sigma);
    void detectSpikes (const double* w, int n, const std::vector<double>& a, int lo, int hi,
                       std::vector<Region>& out);
    void detectBursts (const double* w, int n, std::vector<Region>& out);
    bool lsarInterpolate (const double* w, int n, const std::vector<double>& a, int s, int e, double* u);
};

} // namespace wav3g
