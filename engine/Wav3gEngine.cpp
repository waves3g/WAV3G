#include "Wav3gEngine.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace wav3g
{
namespace
{
constexpr double kPi = 3.14159265358979323846;

// ---- constants shared with the Python reference ---------------------------------
constexpr double BLOCK_MS = 8.0, LEFT_MS = 30.0, RIGHT_MS = 44.0;
constexpr double MAX_REGION_MS = 40.0, MAX_SPIKE_MS = 12.0;
constexpr double BASE_MARGIN_MS = 0.25, MERGE_GAP_MS = 0.6;
constexpr double LP_HZ = 2500.0, ABS_MIN_RESIDUAL = 1.5e-4;
constexpr double WIDEN_LEFT = 0.5, WIDEN_RIGHT = 1.5;
constexpr double BURST_HP_HZ = 1200.0, BURST_FRAME_MS = 1.0, BURST_BASE_MS = 40.0;
constexpr double BURST_PCT = 20.0, BURST_FLOOR_DB = -85.0, BURST_MIN_PEAK_DB = -66.0;
constexpr double SEG_MS = 1.5;
constexpr int    SEG_SPAN = 3;

inline int msToSamples (double ms, double sr) { return (int) std::nearbyint (ms * 1e-3 * sr); }

double medianOf (const double* v, int n, std::vector<double>& tmp)
{
    tmp.assign (v, v + n);
    const int h = n / 2;
    std::nth_element (tmp.begin(), tmp.begin() + h, tmp.begin() + n);
    const double upper = tmp[(size_t) h];
    if (n % 2 == 1) return upper;
    const double lower = *std::max_element (tmp.begin(), tmp.begin() + h);
    return 0.5 * (lower + upper);
}

double thresholdFactor (double sens) { return 22.0 * std::pow (4.5 / 22.0, sens / 10.0); }
double burstDHi (double sens)        { return 30.0 - 1.6 * sens; }

// runs of a boolean mask: [start, end)
void runsOf (const char* m, int n, std::vector<Region>& out)
{
    out.clear();
    int i = 0;
    while (i < n)
    {
        if (m[i]) { int s = i; while (i < n && m[i]) ++i; out.push_back ({ s, i }); }
        else ++i;
    }
}

} // namespace

// =====================================================================================
void Engine::prepare (double sampleRate, int numChannels)
{
    sr = sampleRate;
    ch = std::max (1, std::min (kMaxChannels, numChannels));
    p = (int) std::max (16.0, std::min (96.0, std::nearbyint (32.0 * sr / 48000.0)));
    B = msToSamples (BLOCK_MS, sr);
    L = msToSamples (LEFT_MS, sr);
    R = msToSamples (RIGHT_MS, sr);
    W = L + B + R;
    maxlen   = msToSamples (MAX_REGION_MS, sr);
    maxspike = msToSamples (MAX_SPIKE_MS, sr);
    margin   = msToSamples (BASE_MARGIN_MS, sr);
    mergeGap = msToSamples (MERGE_GAP_MS, sr);
    frameF   = std::max (8, msToSamples (BURST_FRAME_MS, sr));
    segL     = std::max (8, msToSamples (SEG_MS, sr));

    for (int c = 0; c < kMaxChannels; ++c)
    {
        hist[c].assign ((size_t) L, 0.0);
        win[c].assign ((size_t) W, 0.0);
        coef[c].assign ((size_t) p + 1, 0.0);
    }
    ef.assign ((size_t) W, 0.0); eb = ef; tmpA = ef; tmpB = ef; tmpC = ef;
    sigF = ef; sigB = ef; zf = ef; zb = ef; hp = ef; work1 = ef; work2 = ef;
    const size_t nfMax = (size_t) (W / frameF + 2);
    frameDb.assign (nfMax, 0.0); frameDbf = frameDb; frameBase = frameDb;
    maskA.assign ((size_t) W, 0); maskB = maskA; maskC = maskA; gmask = maskA;
    const size_t mMax = (size_t) maxlen + 64;
    bandA.assign (mMax * (size_t) (p + 1), 0.0);
    cvec.assign (mMax + (size_t) p + 8, 0.0);
    rhs.assign (mMax, 0.0); yvec = rhs; uvec = rhs;
    medTmp.assign ((size_t) W + 8, 0.0); pieceA.assign (mMax, 0.0); histTmp.assign ((size_t) (L + B), 0.0);
    pctTmp.assign ((size_t) (2 * (int) std::nearbyint (BURST_BASE_MS / BURST_FRAME_MS) + 1), 0.0);
    lowA.assign ((size_t) W, 0);
    for (auto* v : { &regsAll, &spikesA, &burstsA, &candA, &mergedA, &runsTmp, &regs0A, &regsB }) v->reserve (4096);
    infoA.reserve (4096);
    events.reserve (1024);
    reset();
}

void Engine::reset()
{
    for (int c = 0; c < kMaxChannels; ++c)
    {
        std::fill (hist[c].begin(), hist[c].end(), 0.0);
        inq[c].clear(); origq[c].clear(); outq[c].clear();
        for (int i = 0; i < B + R; ++i) outq[c].push_back (0.0f);
    }
    blockAbs = 0;
    repaired = 0;
    log.clear();
    events.clear();
}

// -------------------------------------------------------------------------------------
void Engine::process (const float* const* in, float* const* out, int n)
{
    events.clear();
    for (int i = 0; i < n; ++i)
    {
        for (int c = 0; c < ch; ++c)
        {
            const double v = (double) in[c][i];
            inq[c].push_back (v);
            origq[c].push_back (v);
        }
        while ((int) inq[0].size() >= B + R)
        {
            analyseBlock();
        }
        for (int c = 0; c < ch; ++c)
        {
            float o = 0.0f;
            if (! outq[c].empty()) { o = outq[c].front(); outq[c].pop_front(); }
            out[c][i] = o;     // safe even if in == out: the input sample was read above
        }
    }
}

// -------------------------------------------------------------------------------------
void Engine::arCoeffs (const double* w, int n, std::vector<double>& a, const std::vector<double>* gain)
{
    // Hann-windowed autocorrelation -> Levinson-Durbin
    std::vector<double>& xw = work1;
    for (int i = 0; i < n; ++i)
    {
        const double hann = 0.5 - 0.5 * std::cos (2.0 * kPi * ((double) i + 0.5) / (double) n);
        xw[(size_t) i] = w[i] * (gain ? (*gain)[(size_t) i] : 1.0) * hann;
    }
    double r[128];
    for (int k = 0; k <= p; ++k)
    {
        const double* x0 = xw.data();
        const int cnt = n - k;
        double s0 = 0.0, s1 = 0.0, s2 = 0.0, s3 = 0.0;
        int i = 0;
        for (; i + 4 <= cnt; i += 4)
        {
            s0 += x0[i] * x0[i + k];
            s1 += x0[i + 1] * x0[i + 1 + k];
            s2 += x0[i + 2] * x0[i + 2 + k];
            s3 += x0[i + 3] * x0[i + 3 + k];
        }
        for (; i < cnt; ++i) s0 += x0[i] * x0[i + k];
        r[k] = (s0 + s1) + (s2 + s3);
    }
    r[0] = r[0] * (1.0 + 1e-6) + 1e-12;
    for (int k = 0; k <= p; ++k)
    {
        const double x = 2.0 * kPi * 40.0 / 48000.0 * (double) k;
        r[k] *= std::exp (-0.5 * x * x);
    }
    // Levinson
    double A[130], Anew[130];
    for (int i = 0; i <= p; ++i) A[i] = 0.0;
    A[0] = 1.0;
    double err = r[0];
    for (int i = 1; i <= p; ++i)
    {
        double acc = r[i];
        for (int j = 1; j < i; ++j) acc += A[j] * r[i - j];
        const double k = -acc / err;
        for (int j = 0; j <= p; ++j) Anew[j] = A[j];
        for (int j = 1; j < i; ++j) Anew[j] = A[j] + k * A[i - j];
        Anew[i] = k;
        for (int j = 0; j <= p; ++j) A[j] = Anew[j];
        err *= (1.0 - k * k);
        if (err <= 0.0) break;
    }
    for (int i = 0; i <= p; ++i) a[(size_t) i] = A[i];
}

void Engine::residualFwd (const double* w, int n, const std::vector<double>& a, double* e) const
{
    for (int i = 0; i < n; ++i)
    {
        if (i < p) { e[i] = 0.0; continue; }
        const double* ap = a.data();
        const double* wp = w + i;
        double s0 = 0.0, s1 = 0.0, s2 = 0.0, s3 = 0.0;
        int k = 0;
        for (; k + 4 <= p + 1; k += 4)
        {
            s0 += ap[k] * wp[-k];
            s1 += ap[k + 1] * wp[-k - 1];
            s2 += ap[k + 2] * wp[-k - 2];
            s3 += ap[k + 3] * wp[-k - 3];
        }
        for (; k <= p; ++k) s0 += ap[k] * wp[-k];
        e[i] = (s0 + s1) + (s2 + s3);
    }
}

void Engine::residualBwd (const double* w, int n, const std::vector<double>& a, double* e) const
{
    for (int i = 0; i < n; ++i)
    {
        if (i > n - 1 - p) { e[i] = 0.0; continue; }
        const double* ap = a.data();
        const double* wp = w + i;
        double s0 = 0.0, s1 = 0.0, s2 = 0.0, s3 = 0.0;
        int k = 0;
        for (; k + 4 <= p + 1; k += 4)
        {
            s0 += ap[k] * wp[k];
            s1 += ap[k + 1] * wp[k + 1];
            s2 += ap[k + 2] * wp[k + 2];
            s3 += ap[k + 3] * wp[k + 3];
        }
        for (; k <= p; ++k) s0 += ap[k] * wp[k];
        e[i] = (s0 + s1) + (s2 + s3);
    }
}

void Engine::bandWeight (double* e, int n, bool reverse) const
{
    if (std::fabs (freq) < 1e-9) return;
    const double alpha = 1.0 - std::exp (-2.0 * kPi * LP_HZ / sr);
    const double g = std::pow (2.0, freq / 5.0 * 1.5);
    double acc = 0.0;
    if (reverse)
        for (int i = n - 1; i >= 0; --i) { acc += alpha * (e[i] - acc); const double lo = acc; e[i] = lo / g + (e[i] - lo) * g; }
    else
        for (int i = 0; i < n; ++i)      { acc += alpha * (e[i] - acc); const double lo = acc; e[i] = lo / g + (e[i] - lo) * g; }
}

void Engine::robustAr (const double* w, int n, const std::vector<Region>& extra, std::vector<double>& a)
{
    arCoeffs (w, n, a, nullptr);
    residualFwd (w, n, a, tmpA.data());
    for (int i = p; i < n; ++i) tmpB[(size_t) (i - p)] = std::fabs (tmpA[(size_t) i]);
    const double sig0 = std::max (1.4826 * medianOf (tmpB.data(), n - p, medTmp), 1e-9);
    std::vector<double>& g = tmpB;      // gain mask reused
    bool any = false;
    for (int i = 0; i < n; ++i) g[(size_t) i] = 1.0;
    for (int i = p; i < n; ++i)
        if (std::fabs (tmpA[(size_t) i]) > 10.0 * sig0)
        {
            const int s0 = std::max (0, i - p), e0 = std::min (n, i + 2);
            for (int j = s0; j < e0; ++j) g[(size_t) j] = 0.0;
            any = true;
        }
    for (const Region& rg : extra)
    {
        const int s0 = std::max (0, rg.start - 2), e0 = std::min (n, rg.end + 2);
        for (int j = s0; j < e0; ++j) g[(size_t) j] = 0.0;
        any = true;
    }
    if (any) arCoeffs (w, n, a, &g);
}

void Engine::localSigma (const double* e, int n, double* sigma)
{
    const int Lg = segL;
    const int nseg = n / Lg;
    std::vector<double>& med = work2;           // size >= nseg
    for (int k = 0; k < nseg; ++k)
    {
        for (int i = 0; i < Lg; ++i) tmpC[(size_t) i] = std::fabs (e[k * Lg + i]);
        med[(size_t) k] = medianOf (tmpC.data(), Lg, medTmp);
    }
    // median of +-SEG_SPAN neighbours, edges replicated
    std::vector<double>& sm = hp;               // scratch (not used during this call)
    for (int k = 0; k < nseg; ++k)
    {
        double v[2 * SEG_SPAN + 1];
        for (int d = -SEG_SPAN; d <= SEG_SPAN; ++d)
        {
            int idx = k + d; idx = std::max (0, std::min (nseg - 1, idx));
            v[d + SEG_SPAN] = med[(size_t) idx];
        }
        std::sort (v, v + 2 * SEG_SPAN + 1);
        sm[(size_t) k] = v[SEG_SPAN];
    }
    const double c0 = 0.5 * Lg;
    for (int i = 0; i < n; ++i)
    {
        double val;
        const double pos = ((double) i - c0) / (double) Lg;      // position in segment-centre units
        if (pos <= 0.0) val = sm[0];
        else if (pos >= (double) (nseg - 1)) val = sm[(size_t) (nseg - 1)];
        else
        {
            const int k = (int) std::floor (pos);
            const double centre = (k + 0.5) * Lg;
            const double frac = ((double) i - centre) / (double) Lg;
            val = sm[(size_t) k] + (sm[(size_t) (k + 1)] - sm[(size_t) k]) * frac;
        }
        sigma[i] = std::max (val * 1.4826, 3e-6);
    }
}

// -------------------------------------------------------------------------------------
static void hysteresisMask (const double* v, int n, double hi, double lo, char* out, std::vector<Region>& tmpRuns, std::vector<char>& low)
{
    for (int i = 0; i < n; ++i) { low[(size_t) i] = v[i] > lo; out[i] = 0; }
    runsOf (low.data(), n, tmpRuns);
    for (const Region& r : tmpRuns)
    {
        double mx = v[r.start];
        for (int i = r.start; i < r.end; ++i) mx = std::max (mx, v[i]);
        if (mx > hi) for (int i = r.start; i < r.end; ++i) out[i] = 1;
    }
}

static void closeGaps (char* mask, int n, int gap, std::vector<Region>& tmpRuns)
{
    runsOf (mask, n, tmpRuns);
    for (size_t i = 0; i + 1 < tmpRuns.size(); ++i)
        if (tmpRuns[i + 1].start - tmpRuns[i].end <= gap)
            for (int j = tmpRuns[i].end; j < tmpRuns[i + 1].start; ++j) mask[j] = 1;
}

static bool isPulseTrainMember (size_t i, const std::vector<std::pair<int,double>>& info, double sr)
{
    const double tol = 0.15;
    const double ci = info[i].first, ai = info[i].second;
    for (size_t j = 0; j < info.size(); ++j)
    {
        if (j == i) continue;
        const double cj = info[j].first, aj = info[j].second;
        const double d = cj - ci, ad = std::fabs (d);
        if (! (0.0025 * sr <= ad && ad <= 0.014 * sr)) continue;
        const double ratio = aj / ai;
        if (! (0.35 <= ratio && ratio <= 2.8)) continue;
        for (size_t k = 0; k < info.size(); ++k)
        {
            if (k == i || k == j) continue;
            const double ck = info[k].first, ak = info[k].second;
            const double targets[2] = { ci - d, cj + d };
            for (double t : targets)
                if (std::fabs (ck - t) <= tol * ad && 0.35 <= ak / ai && ak / ai <= 2.8)
                    return true;
        }
    }
    return false;
}

void Engine::detectSpikes (const double* w, int n, const std::vector<double>& a, int /*lo*/, int /*hi*/, std::vector<Region>& out)
{
    out.clear();
    residualFwd (w, n, a, ef.data());
    residualBwd (w, n, a, eb.data());
    bandWeight (ef.data(), n, false);
    bandWeight (eb.data(), n, true);
    const double T   = thresholdFactor (sens);
    const double Tlo = std::max (0.35 * T, 4.0);
    localSigma (ef.data(), n, sigF.data());
    localSigma (eb.data(), n, sigB.data());
    for (int i = 0; i < n; ++i)
    {
        zf[(size_t) i] = std::fabs (ef[(size_t) i]) / sigF[(size_t) i];
        zb[(size_t) i] = std::fabs (eb[(size_t) i]) / sigB[(size_t) i];
    }
    std::vector<Region>& tmpRuns = runsTmp;
    hysteresisMask (zf.data(), n, T, Tlo, maskA.data(), tmpRuns, lowA);
    hysteresisMask (zb.data(), n, T, Tlo, maskB.data(), tmpRuns, lowA);
    for (int i = 0; i < p; ++i)      { maskA[(size_t) i] = 0; maskB[(size_t) i] = 0; }
    for (int i = n - p; i < n; ++i)  { maskA[(size_t) i] = 0; maskB[(size_t) i] = 0; }
    const int gap = std::max (2, (int) (0.15e-3 * sr));
    closeGaps (maskA.data(), n, gap, tmpRuns);
    closeGaps (maskB.data(), n, gap, tmpRuns);
    for (int i = 0; i < n; ++i) maskC[(size_t) i] = maskA[(size_t) i] && maskB[(size_t) i];
    std::vector<Region>& regs0 = regs0A;
    runsOf (maskC.data(), n, regs0);

    std::vector<Region>& regs = regsB;
    std::vector<std::pair<int,double>>& info = infoA;
    regs.clear(); info.clear();
    for (const Region& r : regs0)
    {
        double best = -1.0; int bk = 0;
        for (int i = r.start; i < r.end; ++i)
        {
            const double v = std::max (std::fabs (ef[(size_t) i]), std::fabs (eb[(size_t) i]));
            if (v > best) { best = v; bk = i - r.start; }
        }
        if (best < ABS_MIN_RESIDUAL) continue;
        regs.push_back (r);
        info.push_back ({ r.start + bk, best });
    }
    for (size_t i = 0; i < regs.size(); ++i)
    {
        if (regs[i].end - regs[i].start > maxspike) continue;
        if (isPulseTrainMember (i, info, sr)) continue;
        out.push_back (regs[i]);
    }
}

// -------------------------------------------------------------------------------------
void Engine::detectBursts (const double* w, int n, std::vector<Region>& out)
{
    out.clear();
    // --- high-pass biquad (RBJ), transposed direct form II
    const double fc = BURST_HP_HZ * std::pow (2.0, freq / 5.0);
    const double q = 0.7071067811865476;
    const double w0 = 2.0 * kPi * fc / sr, cw = std::cos (w0), sw = std::sin (w0), alpha = sw / (2.0 * q);
    const double a0 = 1.0 + alpha;
    const double b0 = ((1.0 + cw) / 2.0) / a0, b1 = (-(1.0 + cw)) / a0, b2 = ((1.0 + cw) / 2.0) / a0;
    const double a1 = (-2.0 * cw) / a0, a2 = (1.0 - alpha) / a0;
    double z1 = 0.0, z2 = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double x = w[i];
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        hp[(size_t) i] = y;
    }
    const int F = frameF;
    const int nf = n / F;
    for (int k = 0; k < nf; ++k)
    {
        double e = 0.0, ef2 = 0.0;
        for (int i = 0; i < F; ++i)
        {
            const double hv = hp[(size_t) (k * F + i)], wv = w[k * F + i];
            e += hv * hv; ef2 += wv * wv;
        }
        e /= F; ef2 /= F;
        frameDb[(size_t) k]  = 10.0 * std::log10 (e + 1e-14);
        frameDbf[(size_t) k] = 10.0 * std::log10 (ef2 + 1e-14);
    }
    const int half = (int) std::nearbyint (BURST_BASE_MS / BURST_FRAME_MS);
    {
        std::vector<double>& v = pctTmp;
        const double q01 = BURST_PCT / 100.0;
        for (int k = 0; k < nf; ++k)
        {
            for (int d = -half; d <= half; ++d)
            {
                int idx = k + d;
                const double val = idx < 0 ? frameDb[0] : (idx >= nf ? frameDb[(size_t) (nf - 1)] : frameDb[(size_t) idx]);
                v[(size_t) (d + half)] = val;
            }
            std::sort (v.begin(), v.end());
            const double vi = (double) (v.size() - 1) * q01;
            const int lo = (int) std::floor (vi);
            const double gamma = vi - lo;
            const double hi = v[(size_t) std::min ((int) v.size() - 1, lo + 1)];
            frameBase[(size_t) k] = std::max (v[(size_t) lo] + (hi - v[(size_t) lo]) * gamma, BURST_FLOOR_DB);
        }
    }

    const double Dhi = burstDHi (sens);
    const double Dlo = std::max (6.0, 0.4 * Dhi);
    const int maxf = (int) std::nearbyint (30.0 / BURST_FRAME_MS);
    const double drop = 25.0, vowelDb = 18.0;

    auto grow = [&] (int k, bool useBase, double thrConst, int loLim, int hiLim, int& s0, int& e0)
    {
        auto thr = [&] (int i) { return useBase ? frameBase[(size_t) i] + Dlo : thrConst; };
        int hold = 0, lastOk = k;
        for (int i = k - 1; i >= loLim; --i)
        {
            if (frameDb[(size_t) i] > thr (i)) { lastOk = i; hold = 0; }
            else { ++hold; if (hold > 2) break; }
        }
        s0 = lastOk;
        hold = 0; lastOk = k;
        for (int i = k + 1; i <= hiLim; ++i)
        {
            if (frameDb[(size_t) i] > thr (i)) { lastOk = i; hold = 0; }
            else { ++hold; if (hold > 2) break; }
        }
        e0 = lastOk;
    };

    int k = 2;
    while (k < nf - 2)
    {
        const bool hot = frameDb[(size_t) k] > frameBase[(size_t) k] + Dhi && frameDb[(size_t) k] > BURST_MIN_PEAK_DB;
        if (! hot) { ++k; continue; }
        const int loLim = std::max (2, k - maxf), hiLim = std::min (nf - 3, k + maxf);
        int s1, e1;
        grow (k, true, 0.0, loLim, hiLim, s1, e1);
        int kp = s1;
        for (int i = s1; i <= e1; ++i) if (frameDb[(size_t) i] > frameDb[(size_t) kp]) kp = i;
        const double peak = frameDb[(size_t) kp];
        const double thrx = std::max (frameBase[(size_t) kp] + Dlo, peak - drop);
        int s2, e2;
        grow (kp, false, thrx, loLim, hiLim, s2, e2);
        const int nxt = e2 + 1;
        bool ok = (e2 + 1 - s2) <= maxf && e2 + 1 < nf - 2;
        if (ok && e1 - s1 + 1 > 2 * maxf) ok = false;
        if (ok)
        {
            const int c0 = e2 + 3, c1 = std::min (nf, e2 + 15);
            if (c1 > c0)
            {
                double mxA = frameDbf[(size_t) c0];
                for (int i = c0; i < c1; ++i) mxA = std::max (mxA, frameDbf[(size_t) i]);
                double mxB = frameDbf[(size_t) s2];
                for (int i = s2; i <= e2; ++i) mxB = std::max (mxB, frameDbf[(size_t) i]);
                if (mxA > mxB - vowelDb) ok = false;
            }
        }
        if (ok) out.push_back ({ s2 * F, (e2 + 1) * F });
        k = std::max (nxt, k + 1);
    }
}

// -------------------------------------------------------------------------------------
// Least-squares AR interpolation of w[s,e) (banded Cholesky, bandwidth p).
bool Engine::lsarInterpolate (const double* w, int n, const std::vector<double>& a, int s, int e, double* u)
{
    const int m = e - s;
    if (m <= 0 || m > maxlen + 32 || s < p || e + p > n) return false;
    // c[j] = residual at n0+j with the unknowns set to zero, j in [0, m+p)
    for (int j = 0; j < m + p; ++j)
    {
        const int nn = s + j;
        double acc = 0.0;
        for (int k = 0; k <= p; ++k)
        {
            const int idx = nn - k;
            if (idx >= s && idx < e) continue;          // unknown -> zero
            acc += a[(size_t) k] * w[idx];
        }
        cvec[(size_t) j] = acc;
    }
    double ra[130];
    for (int k = 0; k <= p; ++k)
    {
        double acc = 0.0;
        for (int i = 0; i + k <= p; ++i) acc += a[(size_t) i] * a[(size_t) (i + k)];
        ra[k] = acc;
    }
    for (int i = 0; i < m; ++i)
    {
        double acc = 0.0;
        for (int k = 0; k <= p; ++k) acc -= a[(size_t) k] * cvec[(size_t) (i + k)];
        rhs[(size_t) i] = acc;
    }
    // banded Cholesky: Lb[i*(p+1) + d] = L(i, i-d)
    const int bw = p + 1;
    double* Lb = bandA.data();
    for (int i = 0; i < m; ++i)
    {
        const int j0 = std::max (0, i - p);
        for (int j = j0; j <= i; ++j)
        {
            double sum = ra[i - j] + (i == j ? 1e-12 : 0.0);
            const int k0 = std::max (std::max (0, i - p), std::max (0, j - p));
            for (int k = k0; k < j; ++k) sum -= Lb[(size_t) i * bw + (size_t) (i - k)] * Lb[(size_t) j * bw + (size_t) (j - k)];
            if (i == j)
            {
                if (sum <= 0.0) return false;
                Lb[(size_t) i * bw] = std::sqrt (sum);
            }
            else Lb[(size_t) i * bw + (size_t) (i - j)] = sum / Lb[(size_t) j * bw];
        }
    }
    for (int i = 0; i < m; ++i)
    {
        double sum = rhs[(size_t) i];
        for (int k = std::max (0, i - p); k < i; ++k) sum -= Lb[(size_t) i * bw + (size_t) (i - k)] * yvec[(size_t) k];
        yvec[(size_t) i] = sum / Lb[(size_t) i * bw];
    }
    for (int i = m - 1; i >= 0; --i)
    {
        double sum = yvec[(size_t) i];
        for (int k = i + 1; k <= std::min (m - 1, i + p); ++k) sum -= Lb[(size_t) k * bw + (size_t) (k - i)] * uvec[(size_t) k];
        uvec[(size_t) i] = sum / Lb[(size_t) i * bw];
    }
    for (int i = 0; i < m; ++i)
    {
        if (! std::isfinite (uvec[(size_t) i])) return false;
        u[i] = uvec[(size_t) i];
    }
    return true;
}

// -------------------------------------------------------------------------------------
void Engine::analyseBlock()
{
    const int lo = L, hi = L + B;
    std::vector<Region>& regs = regsAll; std::vector<Region>& spikes = spikesA; std::vector<Region>& bursts = burstsA;
    regs.clear();
    for (int c = 0; c < ch; ++c)
    {
        double* w = win[c].data();
        std::memcpy (w, hist[c].data(), sizeof (double) * (size_t) L);
        for (int i = 0; i < B + R; ++i) w[L + i] = inq[c][(size_t) i];

        detectBursts (w, W, bursts);
        robustAr (w, W, bursts, coef[c]);
        detectSpikes (w, W, coef[c], lo, hi, spikes);
        regs.insert (regs.end(), spikes.begin(), spikes.end());
        regs.insert (regs.end(), bursts.begin(), bursts.end());
    }

    // ---- finalise: ownership, widening, merging
    const int extl0 = margin + (int) std::nearbyint (WIDEN_LEFT  * widen * 1e-3 * sr);
    const int extr0 = margin + (int) std::nearbyint (WIDEN_RIGHT * widen * 1e-3 * sr);
    std::vector<Region>& cand = candA; cand.clear();
    for (const Region& r : regs)
    {
        if (! (lo <= r.start && r.start < hi)) continue;
        int extl = extl0, extr = extr0;
        if (autoWiden)   // scale the repair width with the click's own duration
        {
            const double lenMs = (r.end - r.start) * 1000.0 / sr;
            const double k = std::min (1.5, std::max (0.7, lenMs / 1.0));
            extl = margin + (int) std::nearbyint (WIDEN_LEFT  * widen * k * 1e-3 * sr);
            extr = margin + (int) std::nearbyint (WIDEN_RIGHT * widen * k * 1e-3 * sr);
        }
        cand.push_back ({ std::max (lo, r.start - extl), std::min (W - p - 2, r.end + extr) });
    }
    std::sort (cand.begin(), cand.end(), [] (const Region& x, const Region& y) { return x.start != y.start ? x.start < y.start : x.end < y.end; });
    std::vector<Region>& merged = mergedA; merged.clear();
    for (const Region& r : cand)
    {
        if (! merged.empty() && r.start - merged.back().end <= mergeGap) merged.back().end = std::max (merged.back().end, r.end);
        else merged.push_back (r);
    }
    std::vector<double>& piece = pieceA;
    int done = 0;
    for (const Region& r : merged)
    {
        if (r.end - r.start > maxlen || r.end <= r.start) continue;
        bool any = false;
        for (int c = 0; c < ch; ++c)
        {
            if (lsarInterpolate (win[c].data(), W, coef[c], r.start, r.end, piece.data()))
            {
                for (int i = 0; i < r.end - r.start; ++i) inq[c][(size_t) (r.start - L + i)] = piece[(size_t) i];
                any = true;
            }
        }
        if (any)
        {
            ++done;
            if (keepLog) log.push_back ({ blockAbs + r.start - L, blockAbs + r.end - L });
            if (events.size() < events.capacity()) events.push_back ({ blockAbs + r.start - L, blockAbs + r.end - L });
        }
    }
    repaired += (uint64_t) done;

    // ---- emit the finished block, update history
    for (int c = 0; c < ch; ++c)
    {
        for (int i = 0; i < B; ++i)
        {
            const double v = inq[c].front(), o = origq[c].front();
            inq[c].pop_front(); origq[c].pop_front();
            outq[c].push_back ((float) (listen ? std::tanh (kListenGain * (o - v)) : v));
            hist[c][(size_t) i] = v;                      // temporary: collect the B new samples in the first B slots
        }
        // history = last L samples of (old history + new B samples)
        std::vector<double>& tmp = histTmp;
        std::memcpy (tmp.data(), win[c].data(), sizeof (double) * (size_t) L);   // old history
        // new samples were stored in hist[c][0..B) above; copy them behind
        for (int i = 0; i < B; ++i) tmp[(size_t) L + (size_t) i] = hist[c][(size_t) i];
        std::memcpy (hist[c].data(), tmp.data() + B, sizeof (double) * (size_t) L);
    }
    blockAbs += B;
}

} // namespace wav3g
