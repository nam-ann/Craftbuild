module;

#include <godot_cpp/core/math.hpp>

module game.world.environment;

import misc.pos;
import game.util.logging;

namespace craftbuild {
    auto Sun::process(f64 delta) -> void {
        day_angle = Math::fposmod(day_angle + day_speed * f32(delta), f32(MATH_TAU));

        auto const snapped = f32(Math::snapped(day_angle, SUN_ANGLE_STEP));
        if (snapped == applied_angle) return;

        applied_angle = snapped;
    }
}