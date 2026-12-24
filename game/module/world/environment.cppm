export module game.world.environment;

import misc.pos;
import misc.number;
import game.core;

using namespace godot;

export namespace craftbuild {
    struct Sun final {
        f32 day_angle = -0.8f;
        f32 day_speed = 0.002f;
        f32 applied_angle = -1.0f;

        auto process(f64 delta) -> void;
    };
}