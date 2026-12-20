#pragma once
// ============================================================
// AlignBodies.h -- the planets and the Moon in MOUNT CONTROL's ALIGN list
//
// 2026-12-19, the planet ALIGN bug. The ALIGN list kept its own planet
// table, apart from the sky map's. Its Jupiter and Saturn rows held
// elements referred to the J2000 equinox, and the code then took off a
// second 26 years of precession meant for of-date elements. An ALIGN on a
// centred Saturn at 20:01 told the hand control RA 0.50322 h, Dec
// +0.5317 (J2000) where the sky map, whose GoTo had just put Saturn in
// the frame, said 0.52732 h, +0.6816: 0.39 degrees, three frame heights.
// Jupiter was 0.39 degrees off the same way. Venus, Mars, Uranus and
// Neptune happened to be right, and the Moon was a separate cruder model
// with no parallax.
//
// So there is one ephemeris. The planets come from PlanetRADec, the
// Moon from LunarViewAt with the site (topocentric, as the sky map
// draws it), both already J2000: nothing here converts anything. A
// GoTo from the map and an ALIGN on the same body at the same moment
// get the same coordinates, and tests/align_bodies.cpp holds them to it.
//
// Pure: no window, no mount, no clock. The caller passes the time.
// ============================================================

#include <string>
#include <vector>
#include "SkyObject.h"

namespace raduk::sky {

struct AlignBody {
    std::string name;
    double raJ2000H  = 0.0;   // hours, J2000, the same as the sky map's
    double decJ2000  = 0.0;   // degrees, J2000
};

// The Moon first, then the planets in the sky map's order (Mercury to
// Neptune), for jdUt seen from site. A site that is not set gives the
// geocentric Moon, as the map does.
inline std::vector<AlignBody> AlignBodiesAt(double jdUt, const LunarObserver& site) {
    std::vector<AlignBody> out;
    out.reserve(1 + sizeof(kPlanets) / sizeof(kPlanets[0]));

    const LunarView moon = LunarViewAt(jdUt, site);
    out.push_back({"Moon", moon.raHours, moon.decDeg});

    for (const auto& p : kPlanets) {
        AlignBody b;
        b.name = p.name;
        PlanetRADec(p, jdUt, b.raJ2000H, b.decJ2000);
        out.push_back(b);
    }
    return out;
}

} // namespace raduk::sky
