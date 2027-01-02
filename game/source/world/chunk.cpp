module;

#include <godot_cpp/classes/fast_noise_lite.hpp>

module game.world.chunk;

import misc.raii;
import misc.string;
import game.util.logging;
import game.world.block.block_data;
import game.world.generation.cave;

namespace craftbuild {
    void Chunk::clear() {
        memset(block_ids.data(), 0, sizeof block_ids);
        memset(blocks.data(), 0, sizeof blocks);
        block_ids_size = 0;

        tag_ids.clear();
        meta_ids.clear();
        id2block.clear();
        extended_block_id.clear();
    }

    auto Chunk::column_seed(i32 seed, i32 x, i32 z) noexcept -> u32 {
        auto h = u32(seed);
        h ^= u32(x) + 0x9e3779b9u + (h << 6) + (h >> 2);
        h ^= u32(z) + 0x85ebca6bu + (h << 6) + (h >> 2);
        h ^= h >> 16;
        h *= 0x7feb352du;
        h ^= h >> 15;
        h *= 0x846ca68bu;
        h ^= h >> 16;
        return h;
    }

    auto Chunk::smoothstep(f32 value) -> f32 {
        value = std::clamp(value, 0.0f, 1.0f);
        return value * value * (3.0f - 2.0f * value);
    }

    auto Chunk::lerp_biome(Biome const& a, Biome const& b, f32 t) -> Biome {
        return {
            a.base_noise + (b.base_noise - a.base_noise) * t,
            a.base_height + (b.base_height - a.base_height) * t,
            a.detail_noise + (b.detail_noise - a.detail_noise) * t,
            a.detail_height + (b.detail_height - a.detail_height) * t,
            a.temperature + (b.temperature - a.temperature) * t,
            i32(std::round(f32(a.min_height) + f32(b.min_height - a.min_height) * t))
        };
    }

    auto Chunk::select_biome_at(i32 wx, i32 wz, Ref<FastNoiseLite> noise, usize biome_count) -> Biome {
        if (biome_count == 0) return { 0.01f, 40.0f, 0.4f, 4.0f, 60.0f, 0 };

        auto const biome_noise_val = noise->get_noise_2d(
            fsize(wx + 10000) * 0.005f,
            fsize(wz + 10000) * 0.005f
        );

        auto const normalized = (biome_noise_val + 1.0f) * 0.5f;
        auto const biome_idx = std::clamp(usize(normalized * biome_count), usize(0), biome_count - 1);
        
        return biome_registry::get_biome(biome_idx);
    }

    auto Chunk::get_blended_biome(i32 wx, i32 wz, Ref<FastNoiseLite> noise, usize biome_count) -> Biome {
        if (biome_count <= 1) return select_biome_at(wx, wz, noise, biome_count);

        static constexpr auto BLEND_CELL_SIZE = 96;
        auto const cell_xf = f32(wx) / f32(BLEND_CELL_SIZE);
        auto const cell_zf = f32(wz) / f32(BLEND_CELL_SIZE);
        auto const cell_x = i32(std::floor(cell_xf));
        auto const cell_z = i32(std::floor(cell_zf));
        auto const tx = smoothstep(cell_xf - f32(cell_x));
        auto const tz = smoothstep(cell_zf - f32(cell_z));

        auto const x0 = cell_x * BLEND_CELL_SIZE;
        auto const z0 = cell_z * BLEND_CELL_SIZE;
        auto const x1 = x0 + BLEND_CELL_SIZE;
        auto const z1 = z0 + BLEND_CELL_SIZE;

        auto const b00 = select_biome_at(x0, z0, noise, biome_count);
        auto const b10 = select_biome_at(x1, z0, noise, biome_count);
        auto const b01 = select_biome_at(x0, z1, noise, biome_count);
        auto const b11 = select_biome_at(x1, z1, noise, biome_count);

        auto const bx0 = lerp_biome(b00, b10, tx);
        auto const bx1 = lerp_biome(b01, b11, tx);

        return lerp_biome(bx0, bx1, tz);
    }

    auto Chunk::set_block(Pos3D<u8> const& pos, std::string_view block) -> void {
        set_block(pos, block_registry::get_id(block));
    }
    auto Chunk::set_block(Pos3D<u8> const& pos, u32 block_id) -> void {
        auto _ = RAII([&] {
            set_block_metadatas(pos, block_registry::get_block(block_id).init_metadatas());
            set_block_tags(pos, block_registry::get_block(block_id).init_tags());
        });

        if (block_ids_size >= 255) {
            extended_block_id[pos] = block_id;
            return;
        }

        if (id2block.contains(block_id)) {
            blocks[pos.x][pos.y][pos.z] = id2block[block_id];
            return;
        }

        blocks[pos.x][pos.y][pos.z] = block_ids_size;
        id2block[block_id] = block_ids_size;
        block_ids[block_ids_size++] = block_id;
    }

    auto Chunk::tag_block(Pos3D<u8> const& pos, std::string_view tag) -> void {
		return tag_block(pos, tag_registry::get_id(tag));
    }
    auto Chunk::tag_block(Pos3D<u8> const& pos, u32 tag_id) -> void {
        tag_ids[pos].insert(tag_id);
    }

    auto Chunk::set_block_tags(Pos3D<u8> const& pos, bitset const& tags) -> void {
        if (not tags) tag_ids.erase(pos);
        else tag_ids[pos] = tags;
    }

    auto Chunk::set_block_metadata(Pos3D<u8> const& pos, std::string_view meta, std::string_view meta_data) -> void {
        return set_block_metadata(pos, meta_registry::get_id(meta), meta_data);
    }
    auto Chunk::set_block_metadata(Pos3D<u8> const& pos, u32 meta_id, std::string_view meta_data) -> void {
        meta_ids[pos][meta_id] = meta_data;
    }

    auto Chunk::set_block_metadatas(Pos3D<u8> const& pos, std::unordered_map<u32, std::string_view> const& metas) -> void {
        if (metas.empty()) meta_ids.erase(pos);
        else meta_ids[pos] = metas
            | std::views::transform([](auto const& pair) { return std::pair(pair.first, std::string(pair.second)); })
			| std::ranges::to<std::unordered_map<u32, std::string>>();
    }
    auto Chunk::set_block_metadatas(Pos3D<u8> const& pos, std::unordered_map<u32, std::string> const& metas) -> void {
        if (metas.empty()) meta_ids.erase(pos);
        else meta_ids[pos] = metas;
    }

    auto Chunk::has_tag(Pos3D<u8> const& pos, std::string_view tag) const -> bool {
		return has_tag(pos, tag_registry::get_id(tag));
    }
    auto Chunk::has_tag(Pos3D<u8> const& pos, u32 tag_id) const -> bool {
        auto const valid = pos.x < WIDTH and pos.y < HEIGHT and pos.z < WIDTH;
        return valid and tag_ids.contains(pos) and tag_ids.at(pos).contains(tag_id);
    }

    bool Chunk::has_metadata(Pos3D<u8> const& pos, std::string_view meta, std::string_view meta_data) const {
        return has_metadata(pos, meta_registry::get_id(meta), meta_data);
    }
    bool Chunk::has_metadata(Pos3D<u8> const& pos, u32 tag_id, std::string_view tag_data) const {
        if (pos.x >= WIDTH or pos.y >= HEIGHT or pos.z >= WIDTH) return false;
        return meta_ids.contains(pos) and meta_ids.at(pos).contains(tag_id);
    }

    auto Chunk::get_block(Pos3D<u8> const& pos) const -> u32 {
        if (pos.x >= WIDTH or pos.y >= HEIGHT or pos.z >= WIDTH) return 0;

        if (extended_block_id.contains(pos)) return extended_block_id.at(pos);
        return block_ids[blocks[pos.x][pos.y][pos.z]];
    }

    auto Chunk::get_tag(Pos3D<u8> const& pos) const -> bitset const* {
        if (pos.x >= WIDTH or pos.y >= HEIGHT or pos.z >= WIDTH) return nullptr;
        return tag_ids.contains(pos) ? &tag_ids.at(pos) : nullptr;
    }

    auto Chunk::get_metadata(Pos3D<u8> const& pos) const -> std::unordered_map<u32, std::string> const* {
        if (pos.x >= WIDTH or pos.y >= HEIGHT or pos.z >= WIDTH) return nullptr;
        return meta_ids.contains(pos) ? &meta_ids.at(pos) : nullptr;
    }

    auto Chunk::generate_terrain(i32 seed, Ref<FastNoiseLite> noise) -> void {
        auto const AIR     = block_registry::get_id("Air");
        auto const DIRT    = block_registry::get_id("Dirt");
        auto const WATER   = block_registry::get_id("Air"); // placeholder
        auto const GRASS   = block_registry::get_id("Grass Block");
        auto const STONE   = block_registry::get_id("Stone");
        auto const BEDROCK = block_registry::get_id("Bedrock");
        auto const CHEESE_CAVE = cave_registry::get_cave(cave_registry::get_id("Large Cavern"));

        auto new_block_ids = std::array<u32, 256>{};
        auto new_block_ids_size = 0ub;

        auto new_id2block = std::unordered_map<u32, u8>();
        auto new_extended_block_id = std::unordered_map<Pos3D<u8>, u32>();
        auto new_blocks = multi_array<u8, WIDTH, HEIGHT, WIDTH>{};

        auto new_tag_ids = std::unordered_map<Pos3D<u8>, bitset>();
        auto new_meta_ids = std::unordered_map<Pos3D<u8>, std::unordered_map<u32, std::string>>();

        auto iadd_block_metadatas = [&new_meta_ids](Pos3D<u8> const& pos, std::unordered_map<u32, std::string_view> const& metas) {
            if (metas.empty()) new_meta_ids.erase(pos);
            else new_meta_ids[pos] = metas
                | std::views::transform([](auto const& pair) { return std::pair(pair.first, std::string(pair.second)); })
                | std::ranges::to<std::unordered_map<u32, std::string>>();
        };
        auto iadd_block_tags = [&new_tag_ids](Pos3D<u8> const& pos, bitset const& tags) {
            if (not tags) new_tag_ids.erase(pos);
            else new_tag_ids[pos] = tags;
        };

        auto iadd_block = [&](Pos3D<u8> const& pos, u32 block_id) {
            auto _ = RAII([&] {
                iadd_block_metadatas(pos, block_registry::get_block(block_id).init_metadatas());
                iadd_block_tags(pos, block_registry::get_block(block_id).init_tags());
            });

            if (new_block_ids_size >= 255) {
                new_extended_block_id[pos] = block_id;
                return;
            }

            if (new_id2block.contains(block_id)) {
                new_blocks[pos.x][pos.y][pos.z] = new_id2block[block_id];
                return;
            }

            new_blocks[pos.x][pos.y][pos.z] = new_block_ids_size;
            new_id2block[block_id] = new_block_ids_size;
            new_block_ids[new_block_ids_size++] = block_id;
        };

        auto const biome_count = biome_registry::registry.size();
        for (auto x : std::views::iota(0ub, WIDTH)) {
            for (auto z : std::views::iota(0ub, WIDTH)) {
                auto const global_x = chunk_pos.x * WIDTH + x;
                auto const global_z = chunk_pos.y * WIDTH + z;

                auto const current_biome = get_blended_biome(global_x, global_z, noise, biome_count);

                auto const base_noise = noise->get_noise_2d(fsize(global_x) * current_biome.base_noise, fsize(global_z) * current_biome.base_noise);
                auto const base_elevation = ((base_noise + 1.0f) * 0.5f) * current_biome.base_height;
                
                auto detail_elevation = 0.0f;
                if (current_biome.detail_noise > 0.0f and current_biome.detail_height > 0.0f) {
                    auto const detail_noise = noise->get_noise_2d(fsize(global_x) * current_biome.detail_noise, fsize(global_z) * current_biome.detail_noise);
                    detail_elevation = detail_noise * current_biome.detail_height;
                }

                auto const terrain_base_y = current_biome.min_height + base_elevation + detail_elevation;
                auto solid_depth = -1;

                for (auto y : std::views::iota(0ub, HEIGHT) | std::views::reverse) {
                    if (y == 0) {
                        iadd_block({ x, y, z }, BEDROCK);
                        continue;
                    }

                    auto const cave_noise = noise->get_noise_3d(
                        global_x * CHEESE_CAVE.frequency,
                        y * CHEESE_CAVE.frequency,
                        global_z * CHEESE_CAVE.frequency
                    );

                    auto const noise_3d = noise->get_noise_3d(
                        fsize(global_x) * 0.2f,
                        fsize(y) * 0.3f,
                        fsize(global_z) * 0.2f
                    );

                    auto const density = terrain_base_y - f32(y) + (noise_3d * 25.0f);
                    auto block_id = AIR;

                    if (cave_noise <= CHEESE_CAVE.threshold) {
                        if (density > current_biome.base_height * 0.005f) {
                            if (solid_depth == -1) {
                                block_id = GRASS;
                                solid_depth = 1;
                            }
                            else if (solid_depth < 4) {
                                block_id = DIRT;
                                solid_depth++;
                            }
                            else block_id = STONE;
                        }
                        else {
                            if (y <= 62) block_id = WATER;
                            solid_depth = -1;
                        }
                    }

                    iadd_block({ x, y, z }, block_id);
                }
            }
        }

        {
            auto lock = std::unique_lock(data_mutex);
            blocks.swap(new_blocks);
            block_ids.swap(new_block_ids);

            block_ids_size = new_block_ids_size;
            id2block.swap(new_id2block);
            extended_block_id.swap(new_extended_block_id);

            meta_ids.swap(new_meta_ids);
            tag_ids.swap(new_tag_ids);
        }

        generated.store(true, std::memory_order::release);
        ++chunk_version;
    }
}