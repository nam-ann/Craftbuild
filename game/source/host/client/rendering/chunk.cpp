module;

#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>

module game.host.client.rendering.chunk;

import misc.raii;
import misc.string;
import misc.bitset;
import game.util.logging;
import game.world.block;
import game.world.block.block_data;

// Greedy Meshing is understandable but code :(

namespace craftbuild {
    constexpr FaceMask::FaceMask() = default;
    constexpr FaceMask::FaceMask(i32 layer, bool back_face, RenderingType render_type) : layer(layer), back_face(back_face), render_type(render_type) {}

    constexpr auto FaceMask::operator==(FaceMask const&) const -> bool = default;

    auto ChunkForm::clear() noexcept -> void {
        try {
            if (mesh_instance) mesh_instance->queue_free();
            if (collision_body) collision_body->queue_free();
            if (collision_shape) collision_shape->queue_free();
            if (occluder_instance) occluder_instance->queue_free();
            if (multi_mesh_instance) multi_mesh_instance->queue_free();
            if (dynamic_body) dynamic_body->queue_free();

            mesh_instance = nullptr;
            collision_body = nullptr;
            collision_shape = nullptr;
            occluder_instance = nullptr;
            multi_mesh_instance = nullptr;
            dynamic_body = nullptr;
        }
        catch (std::exception const& e) { log<LogType::ERROR>("Exception occurred while clearing ChunkForm: {}"f(e.what())); }
        catch (...) { log<LogType::ERROR>("Unknown exception occurred while clearing ChunkForm"); }
    }

    auto ChunkForm::simplify() noexcept -> void {
        try {
            if (collision_body) collision_body->queue_free();
            if (collision_shape) collision_shape->queue_free();
            if (occluder_instance) occluder_instance->queue_free();

            collision_body = nullptr;
            collision_shape = nullptr;
            occluder_instance = nullptr;
        }
        catch (std::exception const& e) { log<LogType::ERROR>("Exception occurred while simplifying ChunkForm: {}"f(e.what())); }
        catch (...) { log<LogType::ERROR>("Unknown exception occurred while simplifying ChunkForm"); }
    }

    auto GeometryData::swap(GeometryData& other) noexcept -> void {
        occluder_faces.swap(other.occluder_faces);
        collision_faces.swap(other.collision_faces);
    }

    struct MeshData final {
        std::vector<Pos3D<fsize>> vertices;
        std::vector<Pos3D<fsize>> normals;
        std::vector<i32> indices;
        std::vector<Pos2D<fsize>> uvs;
        std::vector<Pos2D<fsize>> uvs_layer;
    };

    struct MeshesData final {
        MeshData opaque_mesh;
        MeshData cutout_mesh;
        MeshData transparent_mesh;
    };

    auto ChunkForm::generate_form(Chunk const& chunk, std::array<std::shared_ptr<Chunk const>, 4> const& neighbor_ptrs, std::array<Ref<ShaderMaterial>, 3> const& mats, u8 lod) -> void {
        thread_local auto [geometry, meshes_data] = [] {
            auto geometry = GeometryData();
            auto meshes_data = MeshesData();

            static constexpr auto reserve = [](MeshData& mesh_data) {
                mesh_data.vertices.reserve(4096);
                mesh_data.normals.reserve(4096);
                mesh_data.indices.reserve(6144);
                mesh_data.uvs.reserve(4096);
                mesh_data.uvs_layer.reserve(4096);
            };

            reserve(meshes_data.opaque_mesh);
            reserve(meshes_data.cutout_mesh);
            reserve(meshes_data.transparent_mesh);

            geometry.collision_faces.reserve(6144);
            geometry.occluder_faces.reserve(6144);

            return std::tuple(geometry, meshes_data);
        }();

        static constexpr auto clear = [](MeshData& mesh_data) {
            mesh_data.vertices.clear();
            mesh_data.normals.clear();
            mesh_data.indices.clear();
            mesh_data.uvs.clear();
            mesh_data.uvs_layer.clear();
        };

        clear(meshes_data.opaque_mesh);
        clear(meshes_data.cutout_mesh);
        clear(meshes_data.transparent_mesh);

        geometry.collision_faces.clear();
        geometry.occluder_faces.clear();

        auto const AIR = block_registry::get_id("Air");
        auto const CUTOUT = tag_registry::get_id("cutout");
        auto const TRANSPARENT = tag_registry::get_id("transparent");

        auto mutexes_to_lock = std::array<std::shared_mutex*, 5>{};
        mutexes_to_lock.back() = &chunk.data_mutex;
        for (auto&& [c, m] : std::views::zip(neighbor_ptrs, mutexes_to_lock)) if (c) m = &c->data_mutex;

        std::ranges::sort(mutexes_to_lock);

        auto locks = std::array<std::shared_lock<std::shared_mutex>, 5>{};
        for (auto&& [l, m] : std::views::zip(locks, mutexes_to_lock)) if (m) l = std::shared_lock(*m);

        auto is_complex_block = [this, AIR](u32 id) -> bool {
            return block_registry::get_block(id).get_texture_layer(Face::TOP) == -1;
        };

        auto representative = [&chunk, AIR, TRANSPARENT, CUTOUT, lod, &is_complex_block](u8 x, u8 y, u8 z) -> Pos3D<u8> {
            x = u8(x - x % lod);
            y = u8(y - y % lod);
            z = u8(z - z % lod);

            auto best = Pos3D<u8>(x, y, z);
            auto best_rank = 0;

            for (auto dy : std::views::iota(0, std::min<i32>(lod, Chunk::HEIGHT - y)) | std::views::reverse) {
                for (auto dx : std::views::iota(0, i32(lod))) {
                    for (auto dz : std::views::iota(0, i32(lod))) {
                        auto const pos = Pos3D(u8(x + dx), u8(y + dy), u8(z + dz) );
                        auto const id = chunk.get_block(pos);
                        if (id == AIR or is_complex_block(id)) continue;

                        auto const tags = chunk.get_tag(pos);
                        auto const rank = tags and tags->contains(TRANSPARENT) ? 1 : tags and tags->contains(CUTOUT) ? 2 : 3;

                        if (rank == 3) return pos;
                        if (rank > best_rank) { best = pos; best_rank = rank; }
                    }
                }
            }

            return best;
        };

        thread_local auto cache = std::vector<std::optional<Pos3D<u8>>>();

        auto const w = Chunk::WIDTH / lod;
        auto const h = (Chunk::HEIGHT + lod - 1) / lod;
        if (lod > 1) cache.assign(w * h * w, std::nullopt);

        auto pick = [&lod, &chunk, w, h, &representative](u8 x, u8 y, u8 z) -> Pos3D<u8> {
            if (lod == 1) return Pos3D(x, y, z);

            auto& slot = cache[(y / lod * w + z / lod) * w + x / lod];
            if (not slot) slot = representative(x, y, z);

            return slot.value();
        };

        auto neighbors = std::array<Chunk const*, 4>{};

        std::ranges::transform(neighbor_ptrs, neighbors.begin(), [](auto const& c) {
            if (not c) return (Chunk const*)(nullptr);

            auto& neighbor = *c;
            if (not neighbor.generated.load(std::memory_order::acquire)) return (Chunk const*)(nullptr);

			return &neighbor;
        });

        thread_local auto tag_cache = std::vector<std::optional<bitset>>{};

        tag_cache.assign(block_registry::registry.size(), std::nullopt);

        auto block_n_tag = [this, &chunk, &neighbors, &pick](i32 bx, u8 by, i32 bz) -> std::optional<std::tuple<u32, bitset*>> {
            if (bx < Chunk::WIDTH and bx >= 0 and bz < Chunk::WIDTH and bz >= 0) {
                auto const pos = pick(u8(bx), by, u8(bz));
                auto const id = chunk.get_block(pos);

                auto& tag = tag_cache[id];
                if (not tag) {
                    auto const tag_ptr = chunk.get_tag(pos);
                    tag = tag_ptr ? *tag_ptr : bitset{};
                }

                return std::tuple(id, &tag.value());
            }

            auto const nid = bx >= Chunk::WIDTH ? 0 :
                             bx <  0            ? 1 :
                             bz >= Chunk::WIDTH ? 2 :
                             bz <  0            ? 3 : 0;

            auto const neighbor_ptr = neighbors[nid];

            if (not neighbor_ptr) return std::nullopt;
			auto& neighbor = *neighbor_ptr;

            auto lz = u8((bz % Chunk::WIDTH + Chunk::WIDTH) % Chunk::WIDTH);
            auto lx = u8((bx % Chunk::WIDTH + Chunk::WIDTH) % Chunk::WIDTH);

            auto const pos = Pos3D(lx, by, lz);
            auto const id = neighbor.get_block(pos);

            auto& tag = tag_cache[id];
            if (not tag) {
                auto const tag_ptr = neighbor.get_tag(pos);
                tag = tag_ptr ? *tag_ptr : bitset{};
            }

            return std::tuple(id, &tag.value());
        };

        auto render_type = [this, AIR, CUTOUT, TRANSPARENT, &is_complex_block, &block_n_tag](i32 bx, u8 by, i32 bz) -> RenderingType {
			auto const block = block_n_tag(bx, by, bz);

            if (not block) return RenderingType::CUTOUT;
            auto const [id, tag] = block.value();

            if (id == AIR) return RenderingType::CUTOUT;
            if (is_complex_block(id)) return RenderingType::TRANSPARENT;

            return tag->contains(CUTOUT)      ? RenderingType::CUTOUT :
                   tag->contains(TRANSPARENT) ? RenderingType::TRANSPARENT : RenderingType::OPAQUE;
        };

        auto visible = [AIR, &render_type](Pos3D<i32> current, Pos3D<i32> neighbor) {
            auto curr_type = render_type(current.x, current.y, current.z);
            auto neigh_type = render_type(neighbor.x, neighbor.y, neighbor.z);

            switch (curr_type) {
            case RenderingType::OPAQUE:
            case RenderingType::CUTOUT:
                return neigh_type != RenderingType::OPAQUE;
                break;
            case RenderingType::TRANSPARENT:
                return neigh_type != RenderingType::OPAQUE and current != neighbor;
                break;
            }

            return false;
        };

        auto get_block_layer = [this, &chunk, AIR, &is_complex_block, &pick](u8 bx, u8 by, u8 bz, Face face) -> i32 {
            auto const id = chunk.get_block(pick(bx, by, bz));
            if (id == AIR or is_complex_block(id)) return -1;

            return block_registry::get_block(id).get_texture_layer(face);
        };

        static constexpr auto dims = std::array{Chunk::WIDTH, Chunk::HEIGHT, Chunk::WIDTH};
        static constexpr auto front_faces = std::array{Face::RIGHT, Face::TOP,    Face::FRONT};
        static constexpr auto back_faces  = std::array{Face::LEFT,  Face::BOTTOM, Face::BACK};

        auto mask = std::array<FaceMask, Chunk::HEIGHT* Chunk::WIDTH>{};

        for (auto d : std::views::iota(0, 3)) {
            auto const u = (d + 1) % 3;
            auto const v = (d + 2) % 3;

            auto x = std::array<i32, 3>{};
            auto q = std::array<i32, 3>{};
            q[d] = 1;
            x[d] = -1;

            while (x[d] < dims[d]) {
                auto const _ = RAII([&x, d] { ++x[d]; });

                std::ranges::fill(mask, FaceMask(-1, false, RenderingType::OPAQUE));

                x[v] = 0;
                while (x[v] < dims[v]) {
                    auto const _ = RAII([&x, v] { ++x[v]; });

                    x[u] = 0;
                    while (x[u] < dims[u]) {
                        auto const _ = RAII([&x, u] { ++x[u]; });

                        auto const a = Pos3D(x[0], x[1], x[2]);
                        auto const b = Pos3D(x[0] + q[0], x[1] + q[1], x[2] + q[2]);

                        if (x[d] >= 0 and visible(a, b)) {
                            auto const layer = get_block_layer(x[0], x[1], x[2], front_faces[d]);
                            if (layer >= 0) mask[x[u] + x[v] * dims[u]] = FaceMask(layer, false, render_type(a.x, a.y, a.z));
                        }
                        else if (x[d] + 1 < dims[d] and visible(b, a)) {
                            auto const layer = get_block_layer(x[0] + q[0], x[1] + q[1], x[2] + q[2], back_faces[d]);
                            if (layer >= 0) mask[x[u] + x[v] * dims[u]] = FaceMask(layer, true, render_type(b.x, b.y, b.z));
                        }
                    }
                }

                for (auto j : std::views::iota(0ub, dims[v])) {
                    auto i = 0uqw;

                    while (i < dims[u]) {
                        auto const current_face = mask[i + j * dims[u]];
                        if (current_face.layer < 0) {
                            ++i;
                            continue;
                        }

                        auto width = 1;
                        while (i + width < dims[u] and mask[i + width + j * dims[u]] == current_face) ++width;

                        auto height = 1;
                        while (j + height < dims[v]) {
                            for (auto k : std::views::iota(0, width)) {
                                if (mask[(i + k) + (j + height) * dims[u]] != current_face) goto CANT_GROW_MORE;
                            }
                            ++height;
                        }

                    CANT_GROW_MORE:

                        auto du = std::array<f32, 3>{}; du[u] = f32(width);
                        auto dv = std::array<f32, 3>{}; dv[v] = f32(height);

                        auto start = std::array<f32, 3>{};
                        start[d] = f32(x[d] + 1);
                        start[u] = f32(i);
                        start[v] = f32(j);

                        auto& mesh =
                            current_face.render_type == RenderingType::OPAQUE ? meshes_data.opaque_mesh :
                            current_face.render_type == RenderingType::CUTOUT ? meshes_data.cutout_mesh : meshes_data.transparent_mesh;

                        auto const p0 = Pos3D(start[0], start[1], start[2]);
                        auto const p1 = Pos3D(start[0] + du[0], start[1] + du[1], start[2] + du[2]);
                        auto const p2 = Pos3D(start[0] + du[0] + dv[0], start[1] + du[1] + dv[1], start[2] + du[2] + dv[2]);
                        auto const p3 = Pos3D(start[0] + dv[0], start[1] + dv[1], start[2] + dv[2]);

                        auto get_uv = [&p0, current_face, width, height, d](Pos3D<f32> const& p) -> Pos2D<fsize> {
                            auto const dx = p.x - p0.x;
                            auto const dy = p.y - p0.y;
                            auto const dz = p.z - p0.z;

                            auto const result =
                                d == 0 ? Pos2D(current_face.back_face ? height - dz : dz, width - dy) :
                                d == 1 ? Pos2D(dx, current_face.back_face ? height - dz : dz) :
                                Pos2D(current_face.back_face ? width - dx : dx, height - dy);

                            return result;
                        };

                        auto const vertex_offset = mesh.vertices.size();

                        if (not current_face.back_face) {
                            mesh.vertices.append_range(std::array{p0, p1, p2, p3});
                            mesh.uvs.append_range(std::array{get_uv(p0), get_uv(p1), get_uv(p2), get_uv(p3)});
                        }
                        else {
                            mesh.vertices.append_range(std::array{p0, p3, p2, p1});
                            mesh.uvs.append_range(std::array{get_uv(p0), get_uv(p3), get_uv(p2), get_uv(p1)});
                        }

                        auto normal = Pos3D(0.0fz, 0.0fz, 0.0fz);

                        (d == 0 ? normal.x : d == 1 ? normal.y : normal.z) = current_face.back_face ? -1.0fz : 1.0fz;

                        mesh.normals.append_range(std::views::repeat(normal, 4));
                        mesh.uvs_layer.append_range(std::views::repeat(Pos2D(f32(current_face.layer), 0.0f), 4));

                        mesh.indices.append_range(std::array{
                            i32(vertex_offset), i32(vertex_offset + 2), i32(vertex_offset + 1),
                            i32(vertex_offset), i32(vertex_offset + 3), i32(vertex_offset + 2)
                        });

                        geometry.collision_faces.append_range(std::array{
                            mesh.vertices[vertex_offset], mesh.vertices[vertex_offset + 2], mesh.vertices[vertex_offset + 1],
                            mesh.vertices[vertex_offset], mesh.vertices[vertex_offset + 3], mesh.vertices[vertex_offset + 2]
                        });

                        if (current_face.render_type == RenderingType::OPAQUE) {
                            geometry.occluder_faces.append_range(std::array{
                                mesh.vertices[vertex_offset], mesh.vertices[vertex_offset + 2], mesh.vertices[vertex_offset + 1],
                                mesh.vertices[vertex_offset], mesh.vertices[vertex_offset + 3], mesh.vertices[vertex_offset + 2]
                            });
                        }

                        for (auto v_idx : std::views::iota(0, height))
                            for (auto u_idx : std::views::iota(0, width))
                                mask[i + u_idx + (j + v_idx) * dims[u]] = FaceMask(-1, false, RenderingType::OPAQUE);

                        i += width;
                    }
                }
            }
        }

        {
            auto const lock = std::scoped_lock(geometry_mutex);
            geometry_data.swap(geometry);
        }

        auto chunk_data = std::make_unique<RenderingData>();

        for (auto x : std::views::iota(0ub, Chunk::WIDTH)) {
            for (auto y : std::views::iota(0ub, Chunk::HEIGHT)) {
                for (auto z : std::views::iota(0ub, Chunk::WIDTH)) {
                    auto const id = chunk.get_block({ x, y, z });

                    if (not is_complex_block(id)) continue;
                    chunk_data->complex_instance.emplace_back(id, Pos3D(x, y, z));
                }
            }
        }

        auto create_array = [](MeshData const& data) -> Array {
            auto vertices = PackedVector3Array();
            auto normals = PackedVector3Array();
            auto indices = PackedInt32Array();
            auto uvs = PackedVector2Array();
            auto uvs_layer = PackedVector2Array();

            vertices.resize(data.vertices.size());
            normals.resize(data.normals.size());
            indices.resize(data.indices.size());
            uvs.resize(data.uvs.size());
            uvs_layer.resize(data.uvs_layer.size());

            std::memcpy(vertices.ptrw(), data.vertices.data(), data.vertices.size() * sizeof(Pos3D<f32>));
            std::memcpy(normals.ptrw(), data.normals.data(), data.normals.size() * sizeof(Pos3D<f32>));
            std::memcpy(indices.ptrw(), data.indices.data(), data.indices.size() * sizeof(i32));
            std::memcpy(uvs.ptrw(), data.uvs.data(), data.uvs.size() * sizeof(Pos2D<f32>));
            std::memcpy(uvs_layer.ptrw(), data.uvs_layer.data(), data.uvs_layer.size() * sizeof(Pos2D<f32>));

            auto array = Array();
            array.resize(Mesh::ARRAY_MAX);

            array[Mesh::ARRAY_VERTEX]  = std::move(vertices);
            array[Mesh::ARRAY_NORMAL]  = std::move(normals);
            array[Mesh::ARRAY_INDEX]   = std::move(indices);
            array[Mesh::ARRAY_TEX_UV]  = std::move(uvs);
            array[Mesh::ARRAY_TEX_UV2] = std::move(uvs_layer);

            return array;
        };

        auto& opaque_mesh = meshes_data.opaque_mesh;
        auto& cutout_mesh = meshes_data.cutout_mesh;
        auto& transparent_mesh = meshes_data.transparent_mesh;

        if (not opaque_mesh.vertices.empty() or not cutout_mesh.vertices.empty() or not transparent_mesh.vertices.empty()) {
            chunk_data->mesh.instantiate();

            for (auto&& [part, mat] : std::views::zip(std::array{&opaque_mesh, &cutout_mesh, &transparent_mesh}, mats)) {
                if (part->vertices.empty()) continue;
                chunk_data->mesh->add_surface(Mesh::PRIMITIVE_TRIANGLES, create_array(*part), {}, {}, mat);
            }

            {
                auto lock = std::scoped_lock(rendering_mutex);
                pending_rendering_data.swap(chunk_data);
            }
        }

		current_lod.store(lod, std::memory_order::release);
        dirty.store(false, std::memory_order::release);

		meshed_version.store(chunk.chunk_version.load(std::memory_order::acquire), std::memory_order::release);
    }
}