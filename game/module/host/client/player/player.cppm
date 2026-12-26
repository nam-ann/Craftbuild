module;

#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/camera3d.hpp>
#include <godot_cpp/classes/spring_arm3d.hpp>
#include <godot_cpp/classes/input_event.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/shader_material.hpp>
#include <godot_cpp/classes/character_body3d.hpp>

export module game.host.client.player;

import std;

import misc.pos;
import misc.number;
import game.core;
import game.world.block;
import game.world.player;

using namespace godot;

export namespace craftbuild {
    enum class Person : u8 { FIRST, THIRD_FRONT, THIRD_BACK };

    class Player final : public CharacterBody3D {
        GDCLASS(Player, CharacterBody3D)

    public:
        // Movement
        fsize speed = 4.0fz;
        fsize gravity = 24.0fz;
        fsize jump_velocity = 8.0fz;
        fsize arm_phase = 0.0fz;
        fsize swing = 0.0fz;
        bool can_fly = false;
        bool jump_was_pressed = false;
        bool running = false;

        // Camera
        Node3D* pivot;
        SpringArm3D* arm;
        Camera3D* fp_camera;
        Camera3D* tp_camera;
        fsize sensitivity = 0.0043fz;
        fsize mouse_pitch = 0.0fz;
        fsize mouse_yaw = 0.0fz;
        fsize body_yaw = 0.0fz;
        Person person = Person::FIRST;
        
        // Gameplay
        PlayerData data;
        bool other_player = false;

        // World
        Node3D* client_ptr;
        Dictionary hit;
        MeshInstance3D* selection_box;

    public:
        auto _ready() -> void override;
        auto _process(f64 delta) -> void override;
        auto _physics_process(f64 delta) -> void override;
        auto _input(Ref<InputEvent> const& event) -> void override;

        auto would_collide_with_player(Pos3D<i32> const& block_pos) const -> bool;
        auto create_selection_box_material() -> Ref<ShaderMaterial>;
        auto raycast_block(fsize max_distance = 5.0f) -> Dictionary;
        auto get_face(Pos3D<fsize> const& n) -> Face;

        auto cycle_hotbar(i16 dir) -> void;
        auto select_slot(u8 slot) -> void;
        auto get_selected_block_id() const -> u32;

        auto save_data(std::ostream& os) -> void;
        auto load_data(std::istream& is) -> void;

        static auto _bind_methods() -> void;
    };
}
