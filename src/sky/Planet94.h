#pragma once
// ============================================================
// Planet94.h -- where the planets really are (2026-12-19)
//
// The sky map, GoTo and ALIGN worked planets out from Meeus's mean
// orbital elements. Mean elements leave out the planets' pull on each
// other, and for the outer planets that is not small: on 2026-12-19
// Uranus came out 1.0 degree and Neptune 0.6 degree from where they
// were, Saturn 0.09 and Mars up to 0.16. An ALIGN on Uranus taught the
// mount a degree of error; a GoTo to Uranus "landed" only because it
// shared it.
//
// This is the planetary theory of Simon, Bretagnon, Chapront,
// Chapront-Touze, Francou and Laskar (A&A 282, 663, 1994): mean
// elements with the main periodic terms in the semi-major axis and the
// mean longitude. Their own figures against JPL DE102 over 1800-2050,
// heliocentric longitude: Mercury 4", Venus 5", Earth-Moon 6", Mars
// 17", Jupiter 71", Saturn 81", Uranus 86", Neptune 11". Geocentric,
// that is about a minute of arc at worst, a fifth of this camera's
// frame height.
//
// The function Plan94 below is a translation of ERFA's eraPlan94
// (position only; tables copied unchanged, by tools from the source),
// so it keeps ERFA's licence, which is reproduced at the end of this
// file. It is derived from SOFA, not SOFA itself.
//
// GeocentricJ2000 puts it together the way an observer sees it:
//   - TT, not UT (69 s matters little here, but it is free);
//   - the Earth, not the Earth-Moon barycentre: the barycentre less the
//     Moon's share (1 / 82.3 of the Moon's vector, ~4,700 km), with the
//     Moon from LunarGeometry's Meeus Ch.47 series;
//   - light time, iterated: Saturn is seen where it was 80 minutes ago.
// The answer is astrometric J2000, the app's standard: no precession,
// nutation or aberration (aberration's 20" is the one omission a
// careful reader would notice, and it is far below what GoTo can show).
//
// Pure: no window, no clock, no allocation.
// ============================================================

#include <cmath>
#include "LunarGeometry.h"

namespace raduk::sky {

// Heliocentric position, au, mean equator and equinox of J2000.
// np: 1 Mercury, 2 Venus, 3 Earth-Moon barycentre, 4 Mars, 5 Jupiter,
// 6 Saturn, 7 Uranus, 8 Neptune. jdTdb is a TDB (TT) Julian date.
// False for any other np, with pos zeroed.
inline bool Plan94(double jdTdb, int np, double pos[3]) {
    constexpr double D2PI  = 6.283185307179586476925287;
    constexpr double DAS2R = 4.848136811095359935899141e-6;
    constexpr double DJ00  = 2451545.0;
    constexpr double DJM   = 365250.0;
    // Sin and cos of J2000.0 mean obliquity (IAU 1976)
    constexpr double SINEPS = 0.3977771559319137;
    constexpr double COSEPS = 0.9174820620691818;
    constexpr int KMAX = 10;

    pos[0] = pos[1] = pos[2] = 0.0;
    if (np < 1 || np > 8) return false;

    static constexpr double a[][3] = {
        {  0.3870983098,           0.0,     0.0 },
        {  0.7233298200,           0.0,     0.0 },
        {  1.0000010178,           0.0,     0.0 },
        {  1.5236793419,         3e-10,     0.0 },
        {  5.2026032092,     19132e-10, -39e-10 },
        {  9.5549091915, -0.0000213896, 444e-10 },
        { 19.2184460618,     -3716e-10, 979e-10 },
        { 30.1103868694,    -16635e-10, 686e-10 }
    };
    static constexpr double dlm[][3] = {
        { 252.25090552, 5381016286.88982,  -1.92789 },
        { 181.97980085, 2106641364.33548,   0.59381 },
        { 100.46645683, 1295977422.83429,  -2.04411 },
        { 355.43299958,  689050774.93988,   0.94264 },
        {  34.35151874,  109256603.77991, -30.60378 },
        {  50.07744430,   43996098.55732,  75.61614 },
        { 314.05500511,   15424811.93933,  -1.75083 },
        { 304.34866548,    7865503.20744,   0.21103 }
    };
    static constexpr double e[][3] = {
        { 0.2056317526,  0.0002040653,    -28349e-10 },
        { 0.0067719164, -0.0004776521,     98127e-10 },
        { 0.0167086342, -0.0004203654, -0.0000126734 },
        { 0.0934006477,  0.0009048438,    -80641e-10 },
        { 0.0484979255,  0.0016322542, -0.0000471366 },
        { 0.0555481426, -0.0034664062, -0.0000643639 },
        { 0.0463812221, -0.0002729293,  0.0000078913 },
        { 0.0094557470,  0.0000603263,           0.0 }
    };
    static constexpr double pi[][3] = {
        {  77.45611904,  5719.11590,   -4.83016 },
        { 131.56370300,   175.48640, -498.48184 },
        { 102.93734808, 11612.35290,   53.27577 },
        { 336.06023395, 15980.45908,  -62.32800 },
        {  14.33120687,  7758.75163,  259.95938 },
        {  93.05723748, 20395.49439,  190.25952 },
        { 173.00529106,  3215.56238,  -34.09288 },
        {  48.12027554,  1050.71912,   27.39717 }
    };
    static constexpr double dinc[][3] = {
        { 7.00498625, -214.25629,   0.28977 },
        { 3.39466189,  -30.84437, -11.67836 },
        {        0.0,  469.97289,  -3.35053 },
        { 1.84972648, -293.31722,  -8.11830 },
        { 1.30326698,  -71.55890,  11.95297 },
        { 2.48887878,   91.85195, -17.66225 },
        { 0.77319689,  -60.72723,   1.25759 },
        { 1.76995259,    8.12333,   0.08135 }
    };
    static constexpr double omega[][3] = {
        {  48.33089304,  -4515.21727,  -31.79892 },
        {  76.67992019, -10008.48154,  -51.32614 },
        { 174.87317577,  -8679.27034,   15.34191 },
        {  49.55809321, -10620.90088, -230.57416 },
        { 100.46440702,   6362.03561,  326.52178 },
        { 113.66550252,  -9240.19942,  -66.23743 },
        {  74.00595701,   2669.15033,  145.93964 },
        { 131.78405702,   -221.94322,   -0.78728 }
    };
    static constexpr double kp[][9] = {
     {   69613, 75645, 88306, 59899, 15746, 71087, 142173,  3086,    0 },
     {   21863, 32794, 26934, 10931, 26250, 43725,  53867, 28939,    0 },
     {   16002, 21863, 32004, 10931, 14529, 16368,  15318, 32794,    0 },
     {    6345,  7818, 15636,  7077,  8184, 14163,   1107,  4872,    0 },
     {    1760,  1454,  1167,   880,   287,  2640,     19,  2047, 1454 },
     {     574,     0,   880,   287,    19,  1760,   1167,   306,  574 },
     {     204,     0,   177,  1265,     4,   385,    200,   208,  204 },
     {       0,   102,   106,     4,    98,  1367,    487,   204,    0 }
    };
    static constexpr double ca[][9] = {
     {       4,    -13,    11,   -9,    -9,   -3,     -1,     4,     0 },
     {    -156,     59,   -42,    6,    19,  -20,    -10,   -12,     0 },
     {      64,   -152,    62,   -8,    32,  -41,     19,   -11,     0 },
     {     124,    621,  -145,  208,    54,  -57,     30,    15,     0 },
     {  -23437,  -2634,  6601, 6259, -1507,-1821,   2620, -2115, -1489 },
     {   62911,-119919, 79336,17814,-24241,12068,   8306, -4893,  8902 },
     {  389061,-262125,-44088, 8387,-22976,-2093,   -615, -9720,  6633 },
     { -412235,-157046,-31430,37817, -9740,  -13,  -7449,  9644,     0 }
    };
    static constexpr double sa[][9] = {
     {     -29,    -1,     9,     6,    -6,     5,     4,     0,     0 },
     {     -48,  -125,   -26,   -37,    18,   -13,   -20,    -2,     0 },
     {    -150,   -46,    68,    54,    14,    24,   -28,    22,     0 },
     {    -621,   532,  -694,   -20,   192,   -94,    71,   -73,     0 },
     {  -14614,-19828, -5869,  1881, -4372, -2255,   782,   930,   913 },
     {  139737,     0, 24667, 51123, -5102,  7429, -4095, -1976, -9566 },
     { -138081,     0, 37205,-49039,-41901,-33872,-27037,-12474, 18797 },
     {       0, 28492,133236, 69654, 52322,-49577,-26430, -3593,     0 }
    };
    static constexpr double kq[][10] = {
     {   3086,15746,69613,59899,75645,88306, 12661,  2658,    0,     0 },
     {  21863,32794,10931,   73, 4387,26934,  1473,  2157,    0,     0 },
     {     10,16002,21863,10931, 1473,32004,  4387,    73,    0,     0 },
     {     10, 6345, 7818, 1107,15636, 7077,  8184,   532,   10,     0 },
     {     19, 1760, 1454,  287, 1167,  880,   574,  2640,   19,  1454 },
     {     19,  574,  287,  306, 1760,   12,    31,    38,   19,   574 },
     {      4,  204,  177,    8,   31,  200,  1265,   102,    4,   204 },
     {      4,  102,  106,    8,   98, 1367,   487,   204,    4,   102 }
    };
    static constexpr double cl[][10] = {
     {      21,   -95, -157,   41,   -5,   42,  23,  30,      0,     0 },
     {    -160,  -313, -235,   60,  -74,  -76, -27,  34,      0,     0 },
     {    -325,  -322,  -79,  232,  -52,   97,  55, -41,      0,     0 },
     {    2268,  -979,  802,  602, -668,  -33, 345, 201,    -55,     0 },
     {    7610, -4997,-7689,-5841,-2617, 1115,-748,-607,   6074,   354 },
     {  -18549, 30125,20012, -730,  824,   23,1289,-352, -14767, -2062 },
     { -135245,-14594, 4197,-4030,-5630,-2898,2540,-306,   2939,  1986 },
     {   89948,  2103, 8963, 2695, 3682, 1648, 866,-154,  -1963,  -283 }
    };
    static constexpr double sl[][10] = {
     {   -342,   136,  -23,   62,   66,  -52, -33,    17,     0,     0 },
     {    524,  -149,  -35,  117,  151,  122, -71,   -62,     0,     0 },
     {   -105,  -137,  258,   35, -116,  -88,-112,   -80,     0,     0 },
     {    854,  -205, -936, -240,  140, -341, -97,  -232,   536,     0 },
     { -56980,  8016, 1012, 1448,-3024,-3710, 318,   503,  3767,   577 },
     { 138606,-13478,-4964, 1441,-1319,-1482, 427,  1236, -9167, -1918 },
     {  71234,-41116, 5334,-4935,-1848,   66, 434, -1748,  3780,  -701 },
     { -47645, 11647, 2166, 3194,  679,    0,-244,  -419, -2531,    48 }
    };

    auto anpm = [](double ang) {             // eraAnpm: into -pi..+pi
        constexpr double DPI = 3.141592653589793238462643;
        double w = std::fmod(ang, 2.0 * DPI);
        if (std::fabs(w) >= DPI) w -= (ang < 0.0 ? -2.0 * DPI : 2.0 * DPI);
        return w;
    };

    const int n = np - 1;
    const double t = (jdTdb - DJ00) / DJM;   // Julian millennia from J2000

    double da = a[n][0] + (a[n][1] + a[n][2] * t) * t;
    double dl = (3600.0 * dlm[n][0] + (dlm[n][1] + dlm[n][2] * t) * t) * DAS2R;
    const double de = e[n][0] + (e[n][1] + e[n][2] * t) * t;
    const double dp = anpm((3600.0 * pi[n][0] + (pi[n][1] + pi[n][2] * t) * t) * DAS2R);
    const double di = (3600.0 * dinc[n][0] + (dinc[n][1] + dinc[n][2] * t) * t) * DAS2R;
    const double dom = anpm((3600.0 * omega[n][0] + (omega[n][1] + omega[n][2] * t) * t) * DAS2R);

    // The periodic terms.
    const double dmu = 0.35953620 * t;
    for (int k = 0; k < 8; k++) {
        const double arga = kp[n][k] * dmu;
        const double argl = kq[n][k] * dmu;
        da += (ca[n][k] * std::cos(arga) + sa[n][k] * std::sin(arga)) * 1e-7;
        dl += (cl[n][k] * std::cos(argl) + sl[n][k] * std::sin(argl)) * 1e-7;
    }
    {
        const double arga = kp[n][8] * dmu;
        da += t * (ca[n][8] * std::cos(arga) + sa[n][8] * std::sin(arga)) * 1e-7;
    }
    for (int k = 8; k < 10; k++) {
        const double argl = kq[n][k] * dmu;
        dl += t * (cl[n][k] * std::cos(argl) + sl[n][k] * std::sin(argl)) * 1e-7;
    }
    dl = std::fmod(dl, D2PI);

    // Kepler's equation for the eccentric anomaly.
    const double am = dl - dp;
    double ae = am + de * std::sin(am);
    double dae = 1.0;
    for (int k = 0; k < KMAX && std::fabs(dae) > 1e-12; k++) {
        dae = (am - ae + de * std::sin(ae)) / (1.0 - de * std::cos(ae));
        ae += dae;
    }

    // True anomaly and distance.
    const double ae2 = ae / 2.0;
    const double at = 2.0 * std::atan2(std::sqrt((1.0 + de) / (1.0 - de)) * std::sin(ae2),
                                       std::cos(ae2));
    const double r = da * (1.0 - de * std::cos(ae));

    const double si2 = std::sin(di / 2.0);
    const double xq = si2 * std::cos(dom);
    const double xp = si2 * std::sin(dom);
    const double tl = at + dp;
    const double xsw = std::sin(tl);
    const double xcw = std::cos(tl);
    const double xm2 = 2.0 * (xp * xcw - xq * xsw);
    const double ci2 = std::cos(di / 2.0);

    // J2000 ecliptic, then rotated to equatorial.
    const double x = r * (xcw - xm2 * xp);
    const double y = r * (xsw + xm2 * xq);
    const double z = r * (-xm2 * ci2);
    pos[0] = x;
    pos[1] = y * COSEPS - z * SINEPS;
    pos[2] = y * SINEPS + z * COSEPS;
    return true;
}

// Plan94's number for a planet's name; 0 for anything else.
inline int Plan94Index(const char* name) {
    static const char* const kNames[] = {
        "Mercury", "Venus", "", "Mars", "Jupiter", "Saturn", "Uranus", "Neptune"};
    for (int i = 0; i < 8; i++) {
        const char* p = name; const char* q = kNames[i];
        while (*p && *p == *q) { ++p; ++q; }
        if (*q == '\0' && *p == '\0' && i != 2) return i + 1;
    }
    return 0;
}

// The Earth's heliocentric position, au, J2000 equatorial.
inline LVec EarthHelioJ2000(double jdTd) {
    constexpr double kAuKmP94 = 149597870.7;
    constexpr double EMRAT = 81.30056;        // Earth/Moon mass ratio
    double emb[3];
    Plan94(jdTd, 3, emb);
    const LunarEcliptic m = MoonEclipticAt(jdTd);
    const double lam = DegToRad(m.lonDeg), bet = DegToRad(m.latDeg);
    const LVec ecl{std::cos(bet) * std::cos(lam), std::cos(bet) * std::sin(lam), std::sin(bet)};
    const LVec moon = DateToJ2000(RotX(ecl, MeanObliquityRad(jdTd)), jdTd) * (m.distKm / kAuKmP94);
    return LVec{emb[0], emb[1], emb[2]} - moon * (1.0 / (1.0 + EMRAT));
}

struct PlanetGeo {
    double raHours = 0.0, decDeg = 0.0;   // astrometric J2000, geocentric
    double distAU  = 0.0;                 // Earth to planet
    double helioAU = 0.0;                 // Sun to planet
    double sunAU   = 0.0;                 // Earth to Sun
};

// A planet seen from the centre of the Earth at jdUt, light time
// included. False for a name Plan94 does not know.
inline bool GeocentricJ2000(const char* name, double jdUt, PlanetGeo& out) {
    constexpr double C_AU_PER_DAY = 173.1446326846693;
    const int np = Plan94Index(name);
    if (np == 0) return false;
    const double td = JdTdFromUt(jdUt);
    const LVec earth = EarthHelioJ2000(td);
    double p[3];
    double tau = 0.0;
    LVec g;
    for (int i = 0; i < 3; i++) {            // light time: 3 passes is plenty
        Plan94(td - tau, np, p);
        g = LVec{p[0], p[1], p[2]} - earth;
        tau = g.Len() / C_AU_PER_DAY;
    }
    VecToRaDec(g, out.raHours, out.decDeg);
    out.distAU  = g.Len();
    out.helioAU = std::sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
    out.sunAU   = earth.Len();
    return true;
}

} // namespace raduk::sky

// ------------------------------------------------------------------
// Plan94 is translated from ERFA's eraPlan94, which carries this
// notice. The rest of this file is RadukCapture's.
//
//  Copyright (C) 2013-2023, NumFOCUS Foundation.
//  All rights reserved.
//
//  This library is derived, with permission, from the International
//  Astronomical Union's "Standards of Fundamental Astronomy" library,
//  available from http://www.iausofa.org.
//
//  The ERFA version is intended to retain identical functionality to
//  the SOFA library, but made distinct through different function and
//  file names, as set out in the SOFA license conditions.  The SOFA
//  original has a role as a reference standard for the IAU and IERS,
//  and consequently redistribution is permitted only in its unaltered
//  state.  The ERFA version is not subject to this restriction and
//  therefore can be included in distributions which do not support the
//  concept of "read only" software.
//
//  Although the intent is to replicate the SOFA API (other than
//  replacement of prefix names) and results (with the exception of
//  bugs;  any that are discovered will be fixed), SOFA is not
//  responsible for any errors found in this version of the library.
//
//  If you wish to acknowledge the SOFA heritage, please acknowledge
//  that you are using a library derived from SOFA, rather than SOFA
//  itself.
//
//
//  TERMS AND CONDITIONS
//
//  Redistribution and use in source and binary forms, with or without
//  modification, are permitted provided that the following conditions
//  are met:
//
//  1 Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
//
//  2 Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in
//    the documentation and/or other materials provided with the
//    distribution.
//
//  3 Neither the name of the Standards Of Fundamental Astronomy Board,
//    the International Astronomical Union nor the names of its
//    contributors may be used to endorse or promote products derived
//    from this software without specific prior written permission.
//
//  THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
//  "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
//  LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS
//  FOR A PARTICULAR PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE
//  COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT,
//  INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING,
//  BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
//  LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
//  CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
//  LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN
//  ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
//  POSSIBILITY OF SUCH DAMAGE.
//
// ------------------------------------------------------------------
