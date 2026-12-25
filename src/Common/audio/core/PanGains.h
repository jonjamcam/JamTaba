#pragma once

#include <cmath>

namespace audio {
struct PanGains {
    float left, right;
};

// Preference indices: original equal power, compensated equal power, stereo balance.
inline PanGains panGains(float pan, int law, bool alreadyPanned = false)
{
    if (law == 2)
        return {pan > 0 ? 1.f - pan : 1.f, pan < 0 ? 1.f + pan : 1.f};

    // A post-pan take already contains the input's center attenuation.
    const double scale = (law == 1 || alreadyPanned) ? 1.0 : 0.7071067811865475;
    const double angle = pan * 0.7853981633974483;
    const double c = std::cos(angle), s = std::sin(angle);
    return {float(scale * (c - s)), float(scale * (c + s))};
}
}
