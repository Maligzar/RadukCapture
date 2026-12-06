// track_learn: the pointing model learns along a held lock (2026-12-06).
//
// The owner tracked Jupiter for hours and the model had one point from it,
// the moment of lock. This drives TrackLearner along Jupiter's arc that
// night (east of the meridian up to culmination at 69 deg) and checks the
// points it asks for: spaced, none while the lock is not held, and a new
// lock starting afresh.
#include "core/AltAzPointingModel.h"
#include "core/TrackLearn.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace raduk::core;

static int g_fail = 0;
static void Check(bool ok, const char* what, const std::string& got = "") {
    std::printf("  [%s] %-66s %s\n", ok ? "PASS" : "FAIL", what, got.c_str());
    if (!ok) ++g_fail;
}

// Jupiter seen from about 34 N, Dec +13.4: alt/az for an hour angle (deg).
static void Jupiter(double haDeg, double& alt, double& az) {
    const double d = 3.14159265358979 / 180.0, lat = 34.3 * d, dec = 13.4 * d, h = haDeg * d;
    const double sa = std::sin(lat) * std::sin(dec) + std::cos(lat) * std::cos(dec) * std::cos(h);
    alt = std::asin(sa) / d;
    const double y = -std::cos(dec) * std::sin(h);
    const double x = std::sin(dec) * std::cos(lat) - std::cos(dec) * std::cos(h) * std::sin(lat);
    az = std::fmod(std::atan2(y, x) / d + 360.0, 360.0);
}

int main() {
    std::printf("The pointing model learns along a held lock (2026-12-06)\n");
    {
        TrackLearner tl;
        AltAzPointingModel model;
        double t = 0;
        int asked = 0;
        std::vector<double> alts, azs;
        // From 4 h east of the meridian to culmination, a lock held throughout, a tick every 30 s.
        for (double ha = -60.0; ha <= 0.0; ha += 0.125, t += 30.0) {
            double alt, az; Jupiter(ha, alt, az);
            if (tl.Due(true, alt, az, t)) {
                ++asked; tl.Took(alt, az, t); alts.push_back(alt); azs.push_back(az);
                AltAzPoint p; p.tAlt = alt; p.tAz = az; p.mAlt = alt - 0.3; p.mAz = az + 0.5; p.t = t; p.src = "track";
                model.AddMerging(p, 1.0);
            }
        }
        char b[96]; std::snprintf(b, sizeof b, "%d points", asked);
        Check(asked >= 10 && asked <= 40, "four hours of one lock gives a point every few degrees", b);
        bool spaced = true;
        for (size_t i = 1; i < alts.size(); ++i)
            if (TrackLearner::Sep(alts[i], azs[i], alts[i - 1], azs[i - 1]) < TrackLearner::kSpacingDeg - 1e-9) spaced = false;
        Check(spaced, "each at least 3 deg from the last");
        Check(model.Points().size() == (size_t)asked, "none merged away: they are further apart than a degree");
        double azLo = 360, azHi = 0, altLo = 90, altHi = 0;
        for (size_t i = 0; i < alts.size(); ++i) {
            azLo = std::fmin(azLo, azs[i]); azHi = std::fmax(azHi, azs[i]);
            altLo = std::fmin(altLo, alts[i]); altHi = std::fmax(altHi, alts[i]);
        }
        std::snprintf(b, sizeof b, "az %.0f-%.0f, alt %.0f-%.0f", azLo, azHi, altLo, altHi);
        Check(azHi - azLo >= AltAzPointingModel::kAzSpreadDeg && altHi - altLo >= AltAzPointingModel::kAltSpreadDeg,
              "the arc spreads enough for the tilt and collimation terms", b);
        model.Fit();
        Check(model.TermsUsed() >= 4, "and the model fits more than its zero points from it",
              std::to_string(model.TermsUsed()) + " terms");
        std::snprintf(b, sizeof b, "rms %.2f'", model.RmsArcmin());
        Check(model.RmsArcmin() < 1.0, "fitting the arc's offset closely", b);
    }
    {
        TrackLearner tl;
        Check(!tl.Due(true, 40, 100, 0), "the first held tick takes nothing (the lock took its point)");
        Check(!tl.Due(true, 45, 100, 60), "5 deg on, but only a minute: not yet");
        Check(tl.Due(true, 45, 100, 130), "5 deg on and two minutes: a point");
        tl.Took(45, 100, 130);
        Check(!tl.Due(true, 46, 100, 400), "1 deg on: not yet, however long");
        Check(!tl.Due(false, 50, 100, 500), "the lock lost: nothing");
        Check(!tl.Due(true, 60, 100, 600), "locked again: starts afresh, nothing at once");
        Check(tl.Due(true, 64, 100, 800), "then spaced from the new lock");
    }
    if (g_fail) { std::printf("track_learn: %d FAILED\n", g_fail); return 1; }
    std::printf("track_learn: all passed\n");
    return 0;
}
