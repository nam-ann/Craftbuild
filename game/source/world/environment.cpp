module;

#include <defs.hpp>

DISABLE_WARNING
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/vector3.hpp>
#include <godot_cpp/classes/sky.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/box_mesh.hpp>
#include <godot_cpp/classes/texture2d.hpp>
#include <godot_cpp/classes/quad_mesh.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/environment.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/world_environment.hpp>
#include <godot_cpp/classes/directional_light3d.hpp>
#include <godot_cpp/classes/standard_material3d.hpp>
#include <godot_cpp/classes/procedural_sky_material.hpp>
ENABLE_WARNING

module game.world.environment;

import misc.pos;
import misc.string;
import game.util.logging;

namespace craftbuild {
    static constexpr auto SUN_YAW = -0.75f;
    static constexpr auto SUN_ENERGY = 1.0f;
    static constexpr auto SUN_ANGLE_STEP = 0.002f;
    static constexpr auto SUN_TEXTURE = "res://assets/textures/environment/sun.png"fs;

    static constexpr auto SKY_ENERGY = 1.0f;
    static constexpr auto BG_ENERGY = 1.0f;

    static constexpr auto SHADOW_DISTANCE = 292.0f;
    static constexpr auto FOG_BEGIN_RATIO = 0.4f;
    static constexpr auto FOG_END_RATIO = 1.0f;

    static constexpr auto CLOUD_HEIGHT = 256.0fz;
    static constexpr auto CLOUD_THICKNESS = 4.0fz;
    static constexpr auto CLOUD_SHADER = "res://assets/shaders/cloud.gdshader"fs;

    auto CraftSky::create_cloud_material() -> void {
        static auto g_cloud_shader = to_gstring(CLOUD_SHADER);

        auto shader = Ref<Shader>();
        shader.instantiate();

        if (FileAccess::file_exists(g_cloud_shader)) {
            auto const file = FileAccess::open(g_cloud_shader, FileAccess::READ);

            if (file.is_valid()) shader->set_code(file->get_as_text());
            else log<LogType::ERROR>("Failed to open shader file at: {}"f(CLOUD_SHADER));
        }
        else log<LogType::ERROR>("Shader file not found at: {}"f(CLOUD_SHADER));

        cloud_material.instantiate();
        cloud_material->set_shader(shader);
        cloud_material->set_render_priority(1);
    }

    auto CraftSky::_ready() -> void {
        sky_material.instantiate();
        sky_material->set_sky_curve(0.35f);
        sky_material->set_sky_energy_multiplier(SKY_ENERGY);
        sky_material->set_ground_curve(0.1f);
        sky_material->set_ground_energy_multiplier(1.0f);
        sky_material->set_sun_angle_max(14.0f);
        sky_material->set_sun_curve(0.08f);
        sky_material->set_use_debanding(true);

        auto sky = Ref<Sky>();
        sky.instantiate();
        sky->set_radiance_size(Sky::RADIANCE_SIZE_256);
        sky->set_process_mode(Sky::PROCESS_MODE_REALTIME);
        sky->set_material(sky_material);

        environment.instantiate();
        environment->set_background(Environment::BG_SKY);
        environment->set_sky(sky);
        environment->set_bg_energy_multiplier(BG_ENERGY);
        environment->set_ambient_source(Environment::AMBIENT_SOURCE_SKY);
        environment->set_ambient_light_color(Color(0.18f, 0.22f, 0.35f));
        environment->set_reflection_source(Environment::REFLECTION_SOURCE_SKY);
        environment->set_tonemapper(Environment::TONE_MAPPER_LINEAR);
        environment->set_tonemap_exposure(1.0f);

        environment->set_adjustment_enabled(true);
        environment->set_adjustment_saturation(1.08f);
        environment->set_adjustment_contrast(1.0f);

        environment->set_glow_enabled(true);
        environment->set_glow_blend_mode(Environment::GLOW_BLEND_MODE_SOFTLIGHT);
        environment->set_glow_intensity(0.4f);
        environment->set_glow_bloom(0.05f);
        environment->set_glow_hdr_bleed_threshold(1.0f);

        environment->set_fog_enabled(true);
        environment->set_fog_mode(Environment::FOG_MODE_DEPTH);
        environment->set_fog_density(1.0f);
        environment->set_fog_light_energy(SKY_ENERGY * BG_ENERGY);
        environment->set_fog_sky_affect(0.0f);

        create_cloud_material();

        auto const cloud_size = render_distance * 16 * 3.0f;

        auto box = Ref<BoxMesh>();
        box.instantiate();
        box->set_size(Pos3D(cloud_size, CLOUD_THICKNESS, cloud_size));
        box->set_material(cloud_material);

        cloud_material->set_shader_parameter("cloud_thickness", CLOUD_THICKNESS);
        cloud_material->set_shader_parameter("cloud_radius", cloud_size * 0.5f);

        auto clouds = memnew(MeshInstance3D);
        clouds->set_name("Clouds");
        clouds->set_mesh(box);
        clouds->set_position(Pos3D(0.0fz, CLOUD_HEIGHT, 0.0fz));
        clouds->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
        clouds->set_extra_cull_margin(16384.0f);
        add_child(clouds);

        reset_fog_distance();
        set_time_of_day(1.0f);
        set_environment(environment);
    }

    auto CraftSky::reset_fog_distance() -> void {
        auto const block_distance = render_distance * 16;

        environment->set_fog_depth_begin(block_distance * FOG_BEGIN_RATIO);
        environment->set_fog_depth_end(block_distance * FOG_END_RATIO);
    }

    auto CraftSky::set_time_of_day(f32 sun_height) -> void {
        if (sky_material.is_null() or environment.is_null()) return;

        const auto day = f32(Math::smoothstep(-0.15f, 0.25f, sun_height));
        const auto dusk = 1.0f - f32(Math::smoothstep(0.0f, 0.35f, f32(Math::abs(sun_height))));

        const auto top = Color(0.02f, 0.04f, 0.11f).lerp(Color(0.40f, 0.69f, 1.00f), day).lerp(Color(0.50f, 0.52f, 0.84f), dusk * 0.6f);
        const auto horizon = Color(0.05f, 0.09f, 0.18f).lerp(Color(0.80f, 0.94f, 1.00f), day).lerp(Color(1.00f, 0.66f, 0.48f), dusk * 0.8f);
        const auto ground = Color(0.02f, 0.03f, 0.06f).lerp(Color(0.52f, 0.64f, 0.72f), day);

        sky_material->set_sky_top_color(top);
        sky_material->set_sky_horizon_color(horizon);
        sky_material->set_ground_horizon_color(horizon);
        sky_material->set_ground_bottom_color(ground);

        environment->set_fog_light_color(horizon);
        environment->set_ambient_light_sky_contribution(Math::lerp(0.4f, 1.0f, day));
        environment->set_ambient_light_energy(Math::lerp(0.6f, 0.4f, day));

        auto const cloud = Color(0.12f, 0.15f, 0.25f).lerp(Color(1.00f, 1.00f, 1.00f), day).lerp(Color(1.00f, 0.74f, 0.62f), dusk * 0.7f);
        if (cloud_material.is_valid()) cloud_material->set_shader_parameter("cloud_color", cloud);

        environment->set_fog_light_color(horizon);
        environment->set_ambient_light_sky_contribution(Math::lerp(0.4f, 1.0f, day));
        environment->set_ambient_light_energy(Math::lerp(0.6f, 0.4f, day));
    }

    auto Sun::_ready() -> void {
        set_param(Light3D::PARAM_INDIRECT_ENERGY, 0.55f);
        set_sky_mode(DirectionalLight3D::SKY_MODE_LIGHT_ONLY);

        set_shadow(true);
        set_shadow_mode(DirectionalLight3D::SHADOW_PARALLEL_4_SPLITS);
        set_blend_splits(true);
        set_param(Light3D::PARAM_SHADOW_MAX_DISTANCE, SHADOW_DISTANCE);
        set_param(Light3D::PARAM_SHADOW_SPLIT_1_OFFSET, 0.08f);
        set_param(Light3D::PARAM_SHADOW_SPLIT_2_OFFSET, 0.2f);
        set_param(Light3D::PARAM_SHADOW_SPLIT_3_OFFSET, 0.5f);
        set_param(Light3D::PARAM_SHADOW_FADE_START, 0.85f);
        set_param(Light3D::PARAM_SHADOW_BIAS, 0.05f);
        set_param(Light3D::PARAM_SHADOW_NORMAL_BIAS, 1.2f);

        auto const parent = get_parent();
        auto const player = parent->get_node<Node3D>("Player");

        craft_sky = parent->get_node<CraftSky>("CraftSky");

        disc = memnew(MeshInstance3D);
        disc->set_name("SunDisc");

        auto quad = Ref<QuadMesh>();
        quad.instantiate();
        quad->set_size(Pos2D(1024.0fz, 1024.0fz));
        disc->set_mesh(quad);

        add_child(disc);

        disc->set_position(Pos3D(0.0fz, 0.0fz, 1600.0fz));
        disc->look_at(player->get_global_position(), get_global_transform().basis.get_column(1), true);
        disc->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);

        auto mat = Ref<StandardMaterial3D>();
        mat.instantiate();
        mat->set_flag(BaseMaterial3D::FLAG_DISABLE_FOG, true);
        mat->set_cull_mode(BaseMaterial3D::CULL_DISABLED);
        mat->set_shading_mode(BaseMaterial3D::SHADING_MODE_UNSHADED);
        mat->set_transparency(BaseMaterial3D::TRANSPARENCY_ALPHA);
        mat->set_texture_filter(BaseMaterial3D::TEXTURE_FILTER_NEAREST);

        static auto const G_SUN_TEXTURE = to_gstring(SUN_TEXTURE);

        auto tex = ResourceLoader::get_singleton()->load(G_SUN_TEXTURE);
        if (tex.is_valid()) mat->set_texture(BaseMaterial3D::TEXTURE_ALBEDO, tex);

        disc->set_surface_override_material(0, mat);
    }

    auto Sun::_process(f64 delta) -> void {
        day_angle = Math::fposmod(day_angle + day_speed * f32(delta), f32(MATH_TAU));

        const auto snapped = f32(Math::snapped(day_angle, SUN_ANGLE_STEP));
        if (snapped == applied_angle) return;

        applied_angle = snapped;
        apply_time();
    }

    auto Sun::apply_time() -> void {
        set_rotation(Vector3(applied_angle, SUN_YAW, 0.0f));

        const auto height = f32(-Math::sin(applied_angle));
        const auto strength = f32(Math::smoothstep(-0.02f, 0.15f, height));
        const auto noon = f32(Math::smoothstep(0.0f, 0.45f, height));

        set_color(Color(1.0f, 0.55f, 0.28f).lerp(Color(1.0f, 0.96f, 0.87f), noon));
        set_param(Light3D::PARAM_ENERGY, SUN_ENERGY * strength);
        set_shadow(strength > 0.001f);

        if (craft_sky) craft_sky->set_time_of_day(height);
    }
}