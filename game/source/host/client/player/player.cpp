module;

#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/shader.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/world3d.hpp>
#include <godot_cpp/classes/box_mesh.hpp>
#include <godot_cpp/classes/camera3d.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/input_event.hpp>
#include <godot_cpp/classes/spring_arm3d.hpp>
#include <godot_cpp/classes/shader_material.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/input_event_key.hpp>
#include <godot_cpp/classes/cylinder_shape3d.hpp>
#include <godot_cpp/classes/character_body3d.hpp>
#include <godot_cpp/classes/collision_shape3d.hpp>
#include <godot_cpp/classes/input_event_mouse_motion.hpp>
#include <godot_cpp/classes/input_event_mouse_button.hpp>
#include <godot_cpp/classes/physics_direct_space_state3d.hpp>
#include <godot_cpp/classes/physics_ray_query_parameters3d.hpp>
#include <godot_cpp/variant/vector3.hpp>
#include <godot_cpp/variant/vector3i.hpp>
#include <godot_cpp/variant/dictionary.hpp>

module game.host.client.player;

import misc.string;
import game.util.logging;
import game.host.client;
import game.host.client.player.skin;
import game.host.client.texture.atlas_texture;
import game.host.client.rendering.chunk;
import game.world.chunk;

namespace craftbuild {
    static constexpr auto PIVOT_DEADZONE = 0.785398fz;
    static constexpr auto SELECTION_BOX_SHADER = "res://assets/shaders/selection_box.gdshader"fs;

    auto Player::_ready() -> void {
        // Collision
        if (auto collision = get_node<CollisionShape3D>("Shape")) {
            auto capsule = memnew(CylinderShape3D);
            capsule->set_radius(0.3f);
            capsule->set_height(1.8f);

            collision->set_shape(capsule);
            collision->set_position(Pos3D(0.0fz, 1.0fz, 0.0fz));

            set_collision_layer(0);
            set_collision_layer_value(2, true);
        }

        // Selection box
        selection_box = memnew(MeshInstance3D);
        selection_box->set_scale(Pos3D(1.001fz, 1.001fz, 1.001fz));

        auto selection_mesh = memnew(BoxMesh);
        selection_mesh->set_size(Pos3D(1.001fz, 1.001fz, 1.001fz));

        selection_box->set_mesh(selection_mesh);
        selection_box->set_material_override(create_selection_box_material());

        // Load skin
        skin_manager::load_skin(*this, "res://assets/textures/skin/creeper_boy.png");

        // Camera
        pivot = get_node<Node3D>("Skin/Head");

        if (not other_player) {
            fp_camera = get_node<Camera3D>("Camera");
            fp_camera->set_position(Pos3D(0.0fz, 1.8fz, 0.0fz));

            arm = memnew(SpringArm3D);
            tp_camera = memnew(Camera3D);

            pivot->add_child(arm);
            arm->add_child(tp_camera);
        }
        else {
            set_physics_process(false);
            set_process_input(false);
        }
        
		// World reference
        client_ptr = Object::cast_to<Client>(get_parent());

        if (not client_ptr) {
            set_process(false);
            set_physics_process(false);
            set_process_input(false);
        }

        log<LogType::INFO>("Player initialized");
    }

    auto Player::_process(f64 delta) -> void {
        hit = raycast_block();

        if (hit.is_empty()) {
            if (selection_box->get_parent() == client_ptr) client_ptr->remove_child(selection_box);
        }
        else {
            if (selection_box->get_parent() != client_ptr) client_ptr->add_child(selection_box);

            auto const hit_pos = Vector3(hit["position"]);
            auto const normal = Vector3(hit["normal"]);

            auto const pos_float = hit_pos - normal * 0.001fz;
            auto const block_pos = Pos3D<fsize>(pos_float.floor());

            selection_box->set_position(block_pos + 0.5fz);
        }

        if (other_player) return;

        switch (person) {
        case Person::FIRST:
            fp_camera->set_current(true);
            break;

        case Person::THIRD_FRONT:
            arm->set_length(-2.5f);
            tp_camera->set_current(true);
            tp_camera->look_at(get_global_position() + Pos3D(0.0fz, 1.8fz, 0.0fz), Pos3D(0.0fz, 1.0fz, 0.0fz), false);
            break;

        case Person::THIRD_BACK:
            arm->set_length(2.5f);
            tp_camera->set_current(true);
            tp_camera->look_at(get_global_position() + Pos3D(0.0fz, 1.8fz, 0.0fz), Pos3D(0.0fz, 1.0fz, 0.0fz), false);
            break;
        }

        if (auto skin = get_node<Node3D>("Skin")) {
            auto const mode = person == Person::FIRST
                ? GeometryInstance3D::SHADOW_CASTING_SETTING_SHADOWS_ONLY
                : GeometryInstance3D::SHADOW_CASTING_SETTING_ON;

            auto const vel = get_velocity();
            auto const h_speed = std::sqrt(vel.x * vel.x + vel.z * vel.z) * 2.0fz;

            arm_phase = fsize(std::fmod(arm_phase + delta * h_speed, MATH_TAU));

            auto const target = std::min(h_speed / fsize(speed), 1.0fz);
            swing += (target - swing) * f32(1.0 - std::exp(-10.0 * delta));

            auto const angle = MATH_PI * 0.25f * swing * std::cos(arm_phase);

            for (auto j : std::views::iota(0, skin->get_child_count())) {
                auto const part = Object::cast_to<Node3D>(skin->get_child(j));
                auto const part_name = to_sstring(part->get_name());

                if (part_name == "LeftArm" or part_name == "RightLeg") {
                    auto rotate = part->get_rotation();

                    rotate.x = -angle;
                    part->set_rotation(rotate);
                }
                else if (part_name == "RightArm" or part_name == "LeftLeg") {
                    auto rotate = part->get_rotation();

                    rotate.x = angle;
                    part->set_rotation(rotate);
                }

                for (auto i : std::views::iota(0, part->get_child_count())) {
                    auto layer = Object::cast_to<MeshInstance3D>(part->get_child(i));
                    if (not layer) continue;

                    layer->set_cast_shadows_setting(mode);
                }
            }
        }
    }

    auto Player::_physics_process(f64 delta) -> void {
        if (data.gamemode == Gamemode::SPECTATOR) return;

		auto const client = static_cast<Client*>(client_ptr);
        if (client->pausing.load(std::memory_order::relaxed)) return;

        auto velocity = get_velocity();
        auto input = Input::get_singleton();

        auto const chatting = client->chatting.load(std::memory_order::relaxed);

        auto const key_space = not chatting and input->is_key_pressed(KEY_SPACE);
        auto const key_shift = not chatting and input->is_key_pressed(KEY_SHIFT);
        auto const key_ctrl = not chatting and input->is_key_pressed(KEY_CTRL);
        auto const key_w = not chatting and input->is_key_pressed(KEY_W);
        auto const key_d = not chatting and input->is_key_pressed(KEY_D);
        auto const key_s = not chatting and input->is_key_pressed(KEY_S);
        auto const key_a = not chatting and input->is_key_pressed(KEY_A);

        auto const is_grounded = is_on_floor();

        running = key_w and (key_ctrl or running);
        auto const current_speed = running ? speed * 2.0f : speed;

        auto forward = -pivot->get_global_transform().basis.get_column(2);
        auto right = pivot->get_global_transform().basis.get_column(0);

        auto forward_input = (key_w ? 1.0f : 0.0f) - (key_s ? 1.0f : 0.0f);
        auto strafe_input = (key_d ? 1.0f : 0.0f) - (key_a ? 1.0f : 0.0f);

        auto wish_dir = (forward * forward_input) + (right * strafe_input);
        wish_dir.y = 0;
        if (wish_dir.length() > 0) wish_dir = wish_dir.normalized();

        auto const accel = is_grounded ? 18.0f : 6.0f;
        auto const decel = is_grounded ? 22.0f : 2.0f;

        if (key_w and not key_s) {
            body_yaw = fsize(Math::lerp_angle(f64(body_yaw), f64(mouse_yaw), 1.0 - std::exp(-10.0 * delta)));

            auto const offset = fsize(Math::wrapf(mouse_yaw - body_yaw, -MATH_PI, MATH_PI));
            auto const look = Pos3D(mouse_pitch, offset, 0.0fz);

            set_rotation(Pos3D(0.0fz, body_yaw, 0.0fz));
            pivot->set_rotation(look);
            fp_camera->set_rotation(look);
        }

        // Gravity & Jump
        if (not can_fly) {
            auto const has_input = wish_dir.length_squared() > 0.0f;
            auto const blend = has_input ? accel : decel;

            auto const target_xz = wish_dir * current_speed;
            velocity.x = velocity.x + (target_xz.x - velocity.x) * fsize(std::min(blend * delta, 1.0));
            velocity.z = velocity.z + (target_xz.z - velocity.z) * fsize(std::min(blend * delta, 1.0));

            if (is_grounded) {
                if (velocity.y < 0.0f) velocity.y = -0.1f;
                if (key_space) velocity.y = jump_velocity;
                if (data.gamemode == Gamemode::CREATIVE and key_space and not jump_was_pressed) {
                    can_fly = true;
                    velocity.y = 0.0f;
                }
            }
            else if (data.gamemode == Gamemode::CREATIVE and key_space and not jump_was_pressed) {
                can_fly = true;
                velocity.y = 0.0f;
            }
            else velocity.y -= fsize(gravity * delta);
        }
        else {
            auto const has_h_input = wish_dir.length_squared() > 0.0f;
            auto const h_blend = has_h_input ? accel : decel;
            auto const target_xz = wish_dir * current_speed;
            velocity.x = velocity.x + (target_xz.x - velocity.x) * fsize(std::min(h_blend * delta, 1.0));
            velocity.z = velocity.z + (target_xz.z - velocity.z) * fsize(std::min(h_blend * delta, 1.0));

            auto wish_y = 0.0f;
            if (key_space) wish_y = speed;
            if (key_shift) wish_y = -speed;

            auto const has_v_input = (wish_y != 0.0f);
            auto const v_blend = has_v_input ? accel : decel;
            velocity.y = velocity.y + (wish_y - velocity.y) * fsize(std::min(v_blend * delta, 1.0));

            if (is_grounded and not key_space) can_fly = false;
        }

        jump_was_pressed = key_space;

        set_velocity(velocity);
        move_and_slide();
    }

    auto Player::_input(Ref<InputEvent> const& event) -> void {
        auto client = static_cast<Client*>(client_ptr);
        if (client->pausing.load(std::memory_order::relaxed) or client->chatting.load(std::memory_order::relaxed)) return;

        // Mouse look
        if (auto mm = Object::cast_to<InputEventMouseMotion>(event.ptr())) {
            auto const rel = mm->get_relative();

            mouse_pitch = std::clamp(mouse_pitch - rel.y * sensitivity, -MATH_PI / MAXIMUM_CAMERA_ANGLE, MATH_PI / MAXIMUM_CAMERA_ANGLE);
            mouse_yaw = fsize(Math::wrapf(mouse_yaw - rel.x * sensitivity, -MATH_PI, MATH_PI));

            auto offset = fsize(Math::wrapf(mouse_yaw - body_yaw, -MATH_PI, MATH_PI));

            if (std::abs(offset) > PIVOT_DEADZONE) {
                auto const clamped = std::clamp(offset, -PIVOT_DEADZONE, PIVOT_DEADZONE);
                body_yaw = fsize(Math::wrapf(body_yaw + offset - clamped, -MATH_PI, MATH_PI));
                offset = clamped;
            }

            set_rotation(Pos3D(0.0fz, body_yaw, 0.0fz));

            auto const rotation = Pos3D(mouse_pitch, offset, 0.0fz);
            pivot->set_rotation(rotation);
            fp_camera->set_rotation(rotation);
        }

        // Mouse click/roll
        if (auto mb = Object::cast_to<InputEventMouseButton>(event.ptr())) {
            if (mb->is_pressed()) {
                // Mouse roll
                if (mb->get_button_index() == MOUSE_BUTTON_WHEEL_UP)   cycle_hotbar(-1);
                if (mb->get_button_index() == MOUSE_BUTTON_WHEEL_DOWN) cycle_hotbar(1);
                
                // Mouse click
                auto mid = mb->get_button_index() == MOUSE_BUTTON_MIDDLE;
                auto left = mb->get_button_index() == MOUSE_BUTTON_LEFT;
                auto right = mb->get_button_index() == MOUSE_BUTTON_RIGHT;

                if (not hit.is_empty()) {
                    auto const hit_pos = Vector3(hit["position"]);
                    auto const normal = Vector3(hit["normal"]);

                    auto const pos_float = hit_pos - normal * 0.001f;
                    auto block_pos = Vector3i(pos_float.floor());

                    auto target_block_id = client->get_global_block_id(block_pos.x, block_pos.y, block_pos.z);
                    log<LogType::VERBOSE>("Looking at block id: {} at {}"f(target_block_id, block_pos));

                    if (mid and data.gamemode == Gamemode::CREATIVE) {
                        client->chat(to_gstring("/give {} '{}'"f(data.name, block_registry::get_name(target_block_id))));
                    }

                    if (left or right) {
                        auto AIR = block_registry::get_id("Air");
                        auto block = get_selected_block_id();

                        if (left) client->set_global_block_id(AIR, block_pos.x, block_pos.y, block_pos.z);
                        if (right and block != AIR) {
                            auto face = get_face(normal);
                            switch (face) {
                            case Face::TOP:    block_pos.y += 1;  break;
                            case Face::BOTTOM: block_pos.y += -1; break;
                            case Face::LEFT:   block_pos.x += 1;  break;
                            case Face::RIGHT:  block_pos.x += -1; break;
                            case Face::FRONT:  block_pos.z += 1;  break;
                            case Face::BACK:   block_pos.z += -1; break;
                            }

                            if (not would_collide_with_player(block_pos)) client->set_global_block_id(block, block_pos.x, block_pos.y, block_pos.z);
                        }

                        auto const cx = i32(std::floor(f32(block_pos.x) / Chunk::WIDTH));
                        auto const cy = i32(std::floor(f32(block_pos.z) / Chunk::WIDTH));

                        if (auto chunk_form = client->get_form(cx, cy)) {
                            chunk_form->dirty.store(true, std::memory_order::release);

                            auto mark_neighbor = [&](Pos2D<i32> const& offset) {
                                if (auto neighbor_form = client->get_form(cx + offset.x, cy + offset.y)) {
                                    neighbor_form->dirty.store(true, std::memory_order::release);
                                }
                            };

                            switch (block_pos.x - cx * Chunk::WIDTH) {
                            case 0:                mark_neighbor({ -1, 0 }); break;
                            case Chunk::WIDTH - 1: mark_neighbor({  1, 0 }); break;
                            }

                            switch (block_pos.z - cy * Chunk::WIDTH) {
                            case 0:                mark_neighbor({ 0, -1 }); break;
                            case Chunk::WIDTH - 1: mark_neighbor({ 0,  1 }); break;
                            }
                        }
                    }
                }
            }
        }

        if (auto input = Object::cast_to<InputEventKey>(event.ptr())) {
            static auto gamemode_toggled = false;
            static auto f5_toggled = false;

            if (input->is_pressed()) {
                auto const keycode = input->get_keycode_with_modifiers();

                if (keycode == (KEY_F4 | KEY_F3) and not gamemode_toggled) {
                    client->chat(to_gstring("/gamemode {} {}"f(data.name, (u8(data.gamemode) + 1) % 4)));
                    can_fly = false;
                    gamemode_toggled = true;
                }
                else if (keycode == KEY_F5 and not f5_toggled) {
                    person = Person((u8(person) + 1) % 3);

                    log<LogType::INFO>("Changed camera to {}"f(i32(person)));
                    f5_toggled = true;
                }
            }
            else {
                gamemode_toggled = false;
                f5_toggled = false;
            }
            if (data.gamemode == Gamemode::SPECTATOR) can_fly = true;
        }

        for (auto i : std::views::iota(0, 9)) {
            auto key = Key(KEY_1 + i);
            if (Input::get_singleton()->is_key_pressed(key)) {
                if (event->is_pressed() and not event->is_echo()) select_slot(i);
            }
        }
    }

    auto Player::would_collide_with_player(Pos3D<i32> const& block_pos) const -> bool {
        auto player_pos = get_position();

        auto min_x = player_pos.x - 0.3f;
        auto max_x = player_pos.x + 0.3f;
        auto min_y = player_pos.y;
        auto max_y = player_pos.y + 1.8f;
        auto min_z = player_pos.z - 0.3f;
        auto max_z = player_pos.z + 0.3f;

        auto block_min_x = fsize(block_pos.x);
        auto block_max_x = fsize(block_pos.x + 1.0fz);
        auto block_min_y = fsize(block_pos.y);
        auto block_max_y = fsize(block_pos.y + 0.8fz);
        auto block_min_z = fsize(block_pos.z);
        auto block_max_z = fsize(block_pos.z + 1.0fz);

        return max_x > block_min_x and min_x < block_max_x and max_y > block_min_y and min_y < block_max_y and max_z > block_min_z and min_z < block_max_z;
    }

    auto Player::create_selection_box_material() -> Ref<ShaderMaterial> {
        static auto const g_selection_box_shader = to_gstring(SELECTION_BOX_SHADER);

        auto shader = Ref<Shader>();
        shader.instantiate();

        if (FileAccess::file_exists(g_selection_box_shader)) {
            auto file = FileAccess::open(g_selection_box_shader, FileAccess::READ);
            if (file.is_valid()) {
                auto shader_code = file->get_as_text();
                shader->set_code(shader_code);
            }
            else log<LogType::ERROR>("Failed to open shader file at: {}"f(SELECTION_BOX_SHADER));
        }
        else log<LogType::ERROR>("Shader file not found at: {}"f(SELECTION_BOX_SHADER));

        auto mat = Ref<ShaderMaterial>();
        mat.instantiate();
        mat->set_shader(shader);

        return mat;
    }

    auto Player::raycast_block(fsize max_distance) -> Dictionary {
        if (not pivot) return Dictionary();

        auto const camera = pivot->get_viewport()->get_camera_3d();

        auto screen_center = camera->get_viewport()->get_visible_rect().get_center();
        auto origin = camera->project_ray_origin(screen_center);
        auto direction = camera->project_ray_normal(screen_center);
        auto end = origin + direction * max_distance;

        auto space_state = pivot->get_world_3d()->get_direct_space_state();
        auto query = PhysicsRayQueryParameters3D::create(origin, end);

        query->set_collision_mask(1); 

        return space_state->intersect_ray(query);
    }

    auto Player::get_face(Pos3D<fsize> const& n) -> Face {
        if (n == Pos3D(0.0fz, 1.0fz, 0.0fz))  return Face::TOP;
        if (n == Pos3D(0.0fz, -1.0fz, 0.0fz)) return Face::BOTTOM;
        if (n == Pos3D(1.0fz, 0.0fz, 0.0fz))  return Face::LEFT;
        if (n == Pos3D(-1.0fz, 0.0fz, 0.0fz)) return Face::RIGHT;
        if (n == Pos3D(0.0fz, 0.0fz, 1.0fz))  return Face::FRONT;
        if (n == Pos3D(0.0fz, 0.0fz, -1.0fz)) return Face::BACK;
        return Face::TOP;
    }

    auto Player::cycle_hotbar(i16 dir) -> void {
        select_slot((data.selected_slot + dir + PlayerData::HOTBAR_SIZE) % PlayerData::HOTBAR_SIZE);
    }

    void Player::select_slot(u8 slot) {
        auto client = static_cast<Client*>(client_ptr);
        if (not client) return;

        data.selected_slot = slot;
        client->chat(to_gstring("/slot {} {}"f(data.name, slot)));
    }

    u32 Player::get_selected_block_id() const {
        return data.hotbar[data.selected_slot];
    }

    void Player::save_data(std::ostream& os) {
        os.write(reinterpret_cast<char const*>(&speed), sizeof(f32));
        os.write(reinterpret_cast<char const*>(&gravity), sizeof(f32));
        os.write(reinterpret_cast<char const*>(&jump_velocity), sizeof(f32));
        os.write(reinterpret_cast<char const*>(&can_fly), sizeof(bool));
        os.write(reinterpret_cast<char const*>(&running), sizeof(bool));
        os.write(reinterpret_cast<char const*>(&data.gamemode), sizeof(Gamemode));
        os.write(reinterpret_cast<char const*>(&data.hotbar), sizeof(u32) * PlayerData::HOTBAR_SIZE);
        os.write(reinterpret_cast<char const*>(&data.selected_slot), sizeof(u8));
    }

    void Player::load_data(std::istream& is) {
        is.read(reinterpret_cast<char*>(&speed), sizeof(f32));
        is.read(reinterpret_cast<char*>(&gravity), sizeof(f32));
        is.read(reinterpret_cast<char*>(&jump_velocity), sizeof(f32));
        is.read(reinterpret_cast<char*>(&can_fly), sizeof(bool));
        is.read(reinterpret_cast<char*>(&running), sizeof(bool));
        is.read(reinterpret_cast<char*>(&data.gamemode), sizeof(Gamemode));
        is.read(reinterpret_cast<char*>(&data.hotbar), sizeof(u32) * PlayerData::HOTBAR_SIZE);
        is.read(reinterpret_cast<char*>(&data.selected_slot), sizeof(u8));
    }

    void Player::_bind_methods() {}
}
