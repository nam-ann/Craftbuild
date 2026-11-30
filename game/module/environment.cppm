module;

#include <defs.hpp>

DISABLE_WARNING
#include <godot_cpp/classes/environment.hpp>
#include <godot_cpp/classes/shader_material.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/world_environment.hpp>
#include <godot_cpp/classes/directional_light3d.hpp>
#include <godot_cpp/classes/procedural_sky_material.hpp>
ENABLE_WARNING

export module game.environment;

import misc.pos;
import misc.string;
import misc.number;
import game.core;
import game.logger;

using namespace godot;

export namespace craftbuild {
    class CraftSky final : public WorldEnvironment {
        GDCLASS(CraftSky, WorldEnvironment)

        Ref<Environment> environment;
        Ref<ShaderMaterial> cloud_material;
        Ref<ProceduralSkyMaterial> sky_material;

    public:
        auto _ready() -> void override;

        auto create_cloud_material() -> void;
        auto set_time_of_day(f32 sun_height) -> void;
        auto reset_fog_distance() -> void;

        static auto _bind_methods() -> void {};
    };

    class Sun final : public DirectionalLight3D {
        GDCLASS(Sun, DirectionalLight3D)

        f32 day_angle = -0.8f;
        f32 day_speed = 0.001f;
        f32 applied_angle = -1.0f;

        CraftSky* craft_sky = nullptr;
        MeshInstance3D* disc = nullptr;

        auto apply_time() -> void;

    public:
        auto _ready() -> void override;
        auto _process(f64 delta) -> void override;

        static auto _bind_methods() -> void {};
    };
}