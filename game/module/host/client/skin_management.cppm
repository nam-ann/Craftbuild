module;

#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/texture2d.hpp>
#include <godot_cpp/classes/standard_material3d.hpp>

export module game.host.client.skin_management;

import std;
import game.host.client.player;

using namespace godot;

export namespace craftbuild {
    namespace skin_manager {
        auto load_skin(Player& player, std::string_view path) -> bool;
        auto create_skin_material(Ref<Texture2D> const& texture, bool overlay) -> Ref<StandardMaterial3D>;
        auto build_model(Node3D& owner, Ref<Texture2D> const& texture, bool first_person) -> void;
    };
}
