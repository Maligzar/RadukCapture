// ============================================================
//  The working focal length, measured on Jupiter (DiscFocalLength.h)
//
//    1. The arithmetic: 221.7 px across a 45" disc at 2.0 um is 2032 mm.
//    2. A blurred, limb-darkened, oblate disc reads its own radius; the
//       steepest fall alone reads it small.
//    3. With a 10 degree phase the lit limb still reads it.
//    4. Seeing that changes frame to frame: the sharpest frames read the
//       disc, the average of them all reads it larger, and the difference
//       is in the uncertainty.
//    5. A 16-bit Bayer SER, end to end, with its frame times.
//    6. SER ticks to a UTC label.
//
//  The same synthetic discs as tools/disc_focal_length.py --self-test.
// ============================================================

#include "core/DiscFocalLength.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>

using namespace raduk::core;
using namespace raduk::core::discfl;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-62s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}
static std::string F(double v, int d = 2) { char b[48]; snprintf(b, sizeof(b), "%.*f", d, v); return b; }

// A limb-darkened oblate disc, a phase defect on the +u end, Gaussian
// blur, at sub-pixel accuracy (oversampled).
static Image Synth(int w, int h, double cx, double cy, double R, double q, double phiDeg,
                   double p, double sigma, double phaseDeg, double peak, double bg, int os = 3) {
    std::vector<double> hi((size_t)w * h, 0.0);
    const double phi = phiDeg * kPi / 180.0, cp = std::cos(phaseDeg * kPi / 180.0);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            double acc = 0;
            for (int j = 0; j < os; ++j)
                for (int i = 0; i < os; ++i) {
                    const double xx = x + (i + 0.5) / os - 0.5, yy = y + (j + 0.5) / os - 0.5;
                    double u = 0, v = 0;
                    const double rho = EllipseRho(xx, yy, cx, cy, phi, q, &u, &v) / R;
                    if (rho >= 1.0) continue;
                    if (phaseDeg > 0) {
                        const double uu = u / R, vv = v / (q * R);
                        if (uu > std::sqrt((std::max)(0.0, 1 - vv * vv)) * cp) continue;
                    }
                    acc += peak * std::pow(std::sqrt(1 - rho * rho), p);
                }
            hi[(size_t)y * w + x] = acc / (os * os);
        }
    const int k = (int)(5 * sigma) + 1;
    std::vector<double> ker(2 * k + 1);
    double ks = 0;
    for (int i = -k; i <= k; ++i) { ker[i + k] = std::exp(-0.5 * (i / sigma) * (i / sigma)); ks += ker[i + k]; }
    for (double& e : ker) e /= ks;
    std::vector<double> t(hi.size(), 0.0);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            double a = 0;
            for (int i = -k; i <= k; ++i) { const int xx = x + i; if (xx >= 0 && xx < w) a += ker[i + k] * hi[(size_t)y * w + xx]; }
            t[(size_t)y * w + x] = a;
        }
    Image o; o.w = w; o.h = h; o.px.resize(hi.size());
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            double a = 0;
            for (int i = -k; i <= k; ++i) { const int yy = y + i; if (yy >= 0 && yy < h) a += ker[i + k] * t[(size_t)yy * w + x]; }
            o.at(x, y) = (float)(a + bg);
        }
    return o;
}

// One seeing-blurred frame: a Gaussian core and wider wings, noise.
static Image Seeing(int w, int h, double cx, double cy, double R, double core, std::mt19937& rng) {
    const Image a = Synth(w, h, cx, cy, R, kJupiterAxisRatio, 30, 1.2, core, 9.77, 900, 40, 2);
    const Image b = Synth(w, h, cx, cy, R, kJupiterAxisRatio, 30, 1.2, core * 2.5, 9.77, 900, 40, 2);
    std::normal_distribution<double> nz(0.0, 15.0);
    Image o = a;
    for (size_t i = 0; i < o.px.size(); ++i) o.px[i] = (float)(0.75 * a.px[i] + 0.25 * b.px[i] + nz(rng));
    return o;
}

static void Put32(FILE* f, int32_t v) { fwrite(&v, 4, 1, f); }
static void Put64(FILE* f, int64_t v) { fwrite(&v, 8, 1, f); }

int main() {
    printf("Disc focal length\n");
    const double q = kJupiterAxisRatio;

    // 1
    const Focal fa = FocalFromDisc(221.7, 0.0, 45.0, 2.0);
    Check(std::fabs(fa.arcsecPx - 0.2030) < 0.0002 && std::fabs(fa.focalMm - 2032.4) < 1.0,
          "45\" across 221.7 px at 2.0 um: 0.203\"/px, 2032 mm", F(fa.arcsecPx, 4) + "\", " + F(fa.focalMm, 1) + " mm");
    const Focal fs = FocalFromDisc(200.0, 2.0, 40.0, 2.0);
    Check(std::fabs(fs.sigmaMm - fs.focalMm * 0.01) < 0.01, "a 1% diameter error is a 1% focal length error",
          F(fs.sigmaMm, 1) + " mm");
    Check(FocalFromDisc(0, 0, 40, 2).focalMm == 0 && FocalFromDisc(200, 0, 0, 2).focalMm == 0 &&
          FocalFromDisc(200, 0, 40, 0).focalMm == 0, "nothing on a missing input");

    // 2
    const double R = 55.43;
    const Image still = Synth(170, 150, 84.3, 74.7, R, q, 23, 0.8, 1.5, 0.0, 200, 8);
    const StackMeasure ms = MeasureStack(still, q);
    Check(ms.ok && std::fabs(ms.R - R) < 0.15, "a blurred limb-darkened disc: R within 0.15 px",
          F(ms.R, 3) + " vs " + F(R, 3));
    Check(ms.ok && ms.edgeA < R - 0.5, "the steepest fall alone would read it small", F(ms.edgeA, 3));
    Check(ms.ok && std::fabs(ms.phiDeg - 23.0) < 2.0, "the equator's direction is found", F(ms.phiDeg, 1) + " deg");
    Check(ms.ok && std::fabs(ms.freeQ - q) < 0.01, "and its oblateness, fitted freely", F(ms.freeQ, 4));

    // 3
    const Image ph = Synth(170, 150, 84.3, 74.7, R, q, 23, 0.8, 1.5, 10.0, 200, 8);
    const StackMeasure mp = MeasureStack(ph, q);
    Check(mp.ok && std::fabs(mp.R - R) < 0.2, "with a 10 degree phase the lit limb still reads R",
          F(mp.R, 3) + " (unlit end " + F(mp.edgeAOther, 3) + ")");
    Check(mp.ok && mp.edgeAOther < mp.edgeA, "and the unlit end is the one left out");

    // 4
    std::mt19937 rng(11);
    std::lognormal_distribution<double> core(std::log(2.6), 0.35);
    std::normal_distribution<double> jit(0.0, 3.0);
    Stacker st(160);
    const double R4 = 40.0;
    for (int k = 0; k < 160; ++k) {
        const double c = std::clamp(core(rng), 1.2, 7.0);
        st.Add(Seeing(200, 160, 100 + jit(rng), 80 + jit(rng), R4, c, rng));
    }
    const DiscResult d4 = MeasureStacker(st, 2, 30, q);
    const double want4 = 4.0 * R4;
    Check(d4.ok && std::fabs(d4.diameterPx - want4) < 0.008 * want4,
          "changing seeing: the sharpest 30 frames read the disc within 0.8%",
          F(d4.diameterPx) + " vs " + F(want4) + (d4.ok ? "" : " (" + d4.why + ")"));
    Check(d4.ok && d4.widerTierPx > d4.diameterPx, "and the average of all of them reads it larger",
          F(d4.widerTierPx));
    Check(d4.ok && d4.sigmaPx >= 0.99 * std::fabs(d4.widerTierPx - d4.diameterPx),
          "and that difference is in the uncertainty", "+/- " + F(d4.sigmaPx));

    // 5: a 16-bit RGGB SER, green carrying the disc, R and B dimmer.
    const std::string path = "disc_focal_length_test.ser";
    {
        FILE* f = fopen(path.c_str(), "wb");
        const int gw = 130, gh = 130, n = 40;
        fwrite("LUCAM-RECORDER", 1, 14, f);
        Put32(f, 0); Put32(f, ser::BAYER_RGGB); Put32(f, 1);
        Put32(f, 2 * gw); Put32(f, 2 * gh); Put32(f, 16); Put32(f, n);
        char zero[120] = {0};
        fwrite(zero, 1, 120, f);
        Put64(f, 0); Put64(f, 639000000000000000LL);
        std::vector<int64_t> stamps;
        std::normal_distribution<double> nz(0.0, 2.0);
        for (int k = 0; k < n; ++k) {
            const Image g = Synth(gw, gh, 65.2 + 0.3 * (k % 3), 64.6 - 0.2 * (k % 2), 27.7, q, 40, 0.8, 1.3, 0.0, 900, 30, 2);
            std::vector<uint16_t> fr((size_t)4 * gw * gh);
            for (int y = 0; y < gh; ++y)
                for (int x = 0; x < gw; ++x) {
                    const double v = g.at(x, y) * 60.0;
                    auto put = [&](int xx, int yy, double val) {
                        fr[(size_t)yy * 2 * gw + xx] = (uint16_t)std::clamp(std::lround(val + nz(rng)), 0L, 65535L);
                    };
                    put(2 * x, 2 * y, 0.6 * v); put(2 * x + 1, 2 * y, v);
                    put(2 * x, 2 * y + 1, v);   put(2 * x + 1, 2 * y + 1, 0.6 * v);
                }
            fwrite(fr.data(), 2, fr.size(), f);
            stamps.push_back(639000000000000000LL + (int64_t)k * 50000);
        }
        for (int64_t s : stamps) Put64(f, s);
        fclose(f);
    }
    const DiscResult ds = MeasureSer(path, 2000, 40, q);
    const double want5 = 4.0 * 27.7;
    Check(ds.ok && std::fabs(ds.diameterPx - want5) < 0.5, "16-bit Bayer SER: 110.8 sensor px across",
          F(ds.diameterPx) + " +/- " + F(ds.sigmaPx) + (ds.ok ? "" : " (" + ds.why + ")"));
    Check(ds.ok && ds.sensorPxPerImagePx == 2, "measured on the green sites, reported in sensor px");
    Check(ds.ok && ds.midTicks > 639000000000000000LL && ds.midTicks < 639000000000000000LL + 40 * 50000LL,
          "the trailer's frame times give the mid-time", TicksToUtc(ds.midTicks));
    remove(path.c_str());
    const DiscResult none = MeasureSer("no_such_file.ser");
    Check(!none.ok && !none.why.empty(), "a missing file says why", none.why);

    // 6
    Check(TicksToUtc(639000000000000000LL) == "2025-11-29 08:00 UTC", "SER ticks to UTC",
          TicksToUtc(639000000000000000LL));
    Check(std::fabs(TicksToJd(639000000000000000LL) - 2461008.833333) < 1e-5, "and to a Julian date",
          F(TicksToJd(639000000000000000LL), 6));
    Check(TicksToUtc(0).empty(), "nothing for no time");

    printf("\n%s\n", g_fail ? "FAILED" : "all passed");
    return g_fail ? 1 : 0;
}
