module;

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/fast_noise_lite.hpp>

export module game.world.chunk;

import std;

import misc.pos;
import misc.number;
import misc.bitset;
import misc.multi_array;
import game.core;
import game.world.block;
import game.world.generation.biome;
import game.world.generation.terrain;

using namespace godot;

export namespace craftbuild {
    class Chunk final {
    public:
        inline static constexpr auto WIDTH  = 16ub;
        inline static constexpr auto HEIGHT = 255ub;

        std::array<u32, 256> block_ids;
        u8 block_ids_size = 0ub;

        std::unordered_map<u32, u8> id2block;

        std::unordered_map<Pos3D<u8>, bitset> tag_ids;
        std::unordered_map<Pos3D<u8>, std::unordered_map<u32, std::string>> meta_ids;
        std::unordered_map<Pos3D<u8>, u32> extended_block_id;
        multi_array<u8, WIDTH, HEIGHT, WIDTH> blocks;

        Pos2D<i32> chunk_pos;
        TrapezoidHeight height_provider{ VerticalAnchor::absolute(18), VerticalAnchor::absolute(38), 8 };
        std::atomic<bool> generated = false;
        mutable std::shared_mutex data_mutex;

        std::atomic<u8> chunk_version = 0ub;

        auto clear() -> void;

        static auto column_seed(i32 seed, i32 x, i32 z) noexcept -> u32;
        static auto smoothstep(f32 value) -> f32;
        static auto lerp_biome(Biome const& a, Biome const& b, f32 t) -> Biome;
        static auto select_biome_at(i32 wx, i32 wz, Ref<FastNoiseLite> noise, usize biome_count) -> Biome;
        static auto get_blended_biome(i32 wx, i32 wz, Ref<FastNoiseLite> noise, usize biome_count) -> Biome;

        auto set_block(Pos3D<u8> const& pos, std::string_view block) -> void;
        auto set_block(Pos3D<u8> const& pos, u32 block_id) -> void;

        auto tag_block(Pos3D<u8> const& pos, std::string_view tag) -> void;
        auto tag_block(Pos3D<u8> const& pos, u32 tag_id) -> void;

        auto set_block_tags(Pos3D<u8> const& pos, bitset const& tags) -> void;

        auto set_block_metadata(Pos3D<u8> const& pos, std::string_view meta, std::string_view meta_data = "") -> void;
        auto set_block_metadata(Pos3D<u8> const& pos, u32 meta_id, std::string_view meta_data = "") -> void;

        auto set_block_metadatas(Pos3D<u8> const& pos, std::unordered_map<u32, std::string> const& metas) -> void;
        auto set_block_metadatas(Pos3D<u8> const& pos, std::unordered_map<u32, std::string_view> const& metas) -> void;

        auto has_tag(Pos3D<u8> const& pos, std::string_view tag) const -> bool;
        auto has_tag(Pos3D<u8> const& pos, u32 tag_id) const -> bool;

        auto has_metadata(Pos3D<u8> const& pos, std::string_view meta, std::string_view meta_data = "") const -> bool;
        auto has_metadata(Pos3D<u8> const& pos, u32 meta_id, std::string_view meta_data = "") const -> bool;

        auto get_block(Pos3D<u8> const& pos) const -> u32;
        auto get_tag(Pos3D<u8> const& pos) const -> bitset const*;
        auto get_metadata(Pos3D<u8> const& pos) const -> std::unordered_map<u32, std::string> const*;

        auto generate_terrain(i32 seed, Ref<FastNoiseLite> noise) -> void;
    };
}
