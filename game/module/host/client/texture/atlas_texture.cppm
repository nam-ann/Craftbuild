module;

#include <godot_cpp/classes/texture2d_array.hpp>

export module game.host.client.texture.atlas_texture;

import misc.number;

using namespace godot;

export namespace craftbuild {
    inline constexpr auto IMAGE_SIZE = 16ub;

	namespace atlas_texture {
		inline auto atlas_texture = Ref<Texture2DArray>();
		auto build_texture_array() -> void;
	};
}