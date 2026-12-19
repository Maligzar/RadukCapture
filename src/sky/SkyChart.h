#pragma once
// ============================================================
// SkyChart.h -- the sky map's all-sky projection, in one place
// ============================================================
//
// Zenith at the centre, the horizon at the rim, altitude linear in
// between (azimuthal equidistant). North at the top and EAST ON THE
// RIGHT: the sky drawn as the ground lies, seen from above, so the
// map matches the operator standing at the scope with the top of the
// screen towards north.
//
// The owner, 2026-12-17 under the sky (relayed 2026-12-19): "When I am
// facing North and the Scope is East the map was showing East and West
// on the wrong sides of the screen." Phase 63 had drawn East on the
// LEFT, the convention of a chart held overhead and read looking up.
// That is right for a chart, wrong for this map: the operator reads it
// standing up, facing the horizon, beside a mount whose azimuth runs
// clockwise from north. It also disagreed with the zoomed view, which
// has always put increasing azimuth (east of north) on the right, so
// zooming in mirrored the sky.
//
// Pure: no Windows, so tests/sky_map_orientation.cpp pins it.
// ============================================================

#include <cmath>

namespace raduk::sky {

// alt, az in degrees (az from north through east). cx, cy: the centre;
// rimPx: the horizon's radius. Screen y grows downwards.
inline void AllSkyToXY(double altDeg, double azDeg, float cx, float cy, float rimPx,
                       float& px, float& py) {
    const double kPi = 3.14159265358979323846;
    const float r   = (float)((90.0 - altDeg) / 90.0) * rimPx;   // 0 at the zenith
    const float azR = (float)(azDeg * kPi / 180.0);
    px = cx + r * std::sin(azR);   // east (az 90) to the right
    py = cy - r * std::cos(azR);   // north (az 0) at the top
}

// The inverse. az comes back in [0, 360).
inline void AllSkyFromXY(float px, float py, float cx, float cy, float rimPx,
                         float& altDeg, float& azDeg) {
    const double kPi = 3.14159265358979323846;
    const float dx = px - cx, dy = py - cy;
    const float r  = std::sqrt(dx * dx + dy * dy);
    altDeg = 90.0f - (rimPx > 0.0f ? r / rimPx : 0.0f) * 90.0f;
    float a = (float)(std::atan2(dx, -dy) * 180.0 / kPi);
    if (a < 0.0f) a += 360.0f;
    if (a >= 360.0f) a -= 360.0f;
    azDeg = a;
}

// Where a compass letter goes, as a unit offset from the centre on the
// screen (y down): the same projection at the horizon, so labels and
// objects can never disagree.
inline void CompassDir(double azDeg, float& ux, float& uy) {
    AllSkyToXY(0.0, azDeg, 0.0f, 0.0f, 1.0f, ux, uy);
}

} // namespace raduk::sky
