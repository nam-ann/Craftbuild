module;

#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>

module game.host.client.rendering.chunk;

import misc.raii;
import misc.string;
import game.util.logging;
import game.world.block;
import game.world.block.block_data;

// Sorry, but I don't really understand what tf is generate_mesh doing, but I still can upgrade it btw
// Greedy Meshing is easy to understand but code :(

namespace craftbuild {
    constexpr FaceMask::FaceMask() = default;
    constexpr FaceMask::FaceMask(i32 layer, bool back_face, RenderingType render_type) : layer(layer), back_face(back_face), render_type(render_type) {}

    constexpr auto FaceMask::operator==(FaceMask const&) const -> bool = default;

    auto ChunkForm::clear() noexcept -> void {
        try {
            for (auto& mesh_instance : mesh_instances) {
                if (mesh_instance) mesh_instance->queue_free();
                mesh_instance = nullptr;
            }

            if (collision_body) collision_body->queue_free();
            if (collision_shape) collision_shape->queue_free();
            if (occluder_instance) occluder_instance->queue_free();
            if (multi_mesh_instance) multi_mesh_instance->queue_free();
            if (dynamic_body) dynamic_body->queue_free();

            collision_body = nullptr;
            collision_shape = nullptr;
            occluder_instance = nullptr;
            multi_mesh_instance = nullptr;
            dynamic_body = nullptr;
        }
        catch (...) { log<LogType::ERROR>("Exception occurred while clearing ChunkForm"); }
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
        catch (...) { log<LogType::ERROR>("Exception occurred while simplifying ChunkForm"); }
    }

    static auto get_submesh_index(u8 y) -> u8 { return std::clamp(y / (Chunk::HEIGHT / 4), 0, 3); }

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

    auto ChunkForm::generate_mesh(Chunk& chunk, std::array<std::shared_ptr<Chunk>, 4> neighbors, std::array<Ref<ShaderMaterial>, 3> mats) -> void {
        auto chunk_data_ptr = std::make_unique<RenderingDatas>();
        auto& chunk_data = *chunk_data_ptr;

        static auto const reserve = [](MeshData& mesh_data) {
            mesh_data.vertices.reserve(1024);
            mesh_data.normals.reserve(1024);
            mesh_data.indices.reserve(1536);
            mesh_data.uvs.reserve(1024);
            mesh_data.uvs_layer.reserve(1024);
        };

        auto meshes_data = std::array<MeshesData, 4>();

        for (auto&& [data, mesh] : std::views::zip(chunk_data, meshes_data)) {
            reserve(mesh.opaque_mesh);
            reserve(mesh.cutout_mesh);
            reserve(mesh.transparent_mesh);
            data.collision_faces.reserve(1536);
            data.occluder_faces.reserve(1536);
        }

        auto const AIR = block_registry::get_id("Air");
        auto const CUTOUT = tag_registry::get_id("cutout");
        auto const TRANSPARENT = tag_registry::get_id("transparent");

        auto mutexes_to_lock = std::vector<std::shared_mutex*>{};
        mutexes_to_lock.reserve(5);
        mutexes_to_lock.push_back(&data_mutex);
        for (auto i : std::views::iota(0, 4)) if (neighbors[i]) mutexes_to_lock.push_back(&neighbors[i]->data_mutex);

        std::ranges::sort(mutexes_to_lock);

        auto const result = std::ranges::unique(mutexes_to_lock);
        mutexes_to_lock.resize(result.begin() - mutexes_to_lock.begin());

        auto locks = std::vector<std::shared_lock<std::shared_mutex>>{};
        for (auto* m : mutexes_to_lock) locks.emplace_back(std::shared_lock(*m));

        auto is_complex_block = [this, AIR](u32 id) -> bool {
            return block_registry::get_block(id).get_texture_layer(Face::TOP) == -1;
        };

        auto block_n_tag = [this, &chunk, &neighbors](i32 bx, u8 by, i32 bz) -> std::optional<std::tuple<u32, std::unordered_set<u32> const*>> {
            if (bx < Chunk::WIDTH and bx >= 0 and bz < Chunk::WIDTH and bz >= 0) {
                auto const pos = Pos3D(u8(bx), by, u8(bz));
                return std::tuple(chunk.get_block(pos), chunk.get_tag(pos));
            }

            auto const nid = bx >= Chunk::WIDTH ? 0 :
                             bx <  0            ? 1 :
                             bz >= Chunk::WIDTH ? 2 :
                             bz <  0            ? 3 : 0;

            auto const& neighbor_ptr = neighbors[nid];
            if (not neighbor_ptr) return std::nullopt;

            auto& neighbor = *neighbor_ptr;
            if (not neighbor.generated.load(std::memory_order::acquire)) return std::nullopt;

            auto lz = u8((bz % Chunk::WIDTH + Chunk::WIDTH) % Chunk::WIDTH);
            auto lx = u8((bx % Chunk::WIDTH + Chunk::WIDTH) % Chunk::WIDTH);

            auto const pos = Pos3D(lx, by, lz);
            return std::tuple(neighbor.get_block(pos), neighbor.get_tag(pos));
        };

        auto render_type = [this, AIR, CUTOUT, TRANSPARENT, &is_complex_block, &block_n_tag](i32 bx, u8 by, i32 bz) -> RenderingType {
            auto const block = block_n_tag(bx, by, bz);

            if (not block) return RenderingType::CUTOUT;
            auto const [id, tag_ptr] = block.value();

            if (id == AIR) return RenderingType::CUTOUT;
            if (is_complex_block(id)) return RenderingType::TRANSPARENT;

            return tag_ptr and tag_ptr->contains(CUTOUT) ? RenderingType::CUTOUT :
                   tag_ptr and tag_ptr->contains(TRANSPARENT) ? RenderingType::TRANSPARENT : RenderingType::OPAQUE;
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

        auto get_block_layer = [this, &chunk, AIR, &is_complex_block](u8 bx, u8 by, u8 bz, Face face) -> i32 {
            auto const id = chunk.get_block({ bx, by, bz });
            if (id == AIR or is_complex_block(id)) return -1;

            return block_registry::get_block(id).get_texture_layer(face);
        };

        static constexpr auto dims = std::array{Chunk::WIDTH, Chunk::HEIGHT, Chunk::WIDTH};
        static constexpr auto front_faces = std::array{Face::RIGHT, Face::TOP,    Face::FRONT};
        static constexpr auto back_faces  = std::array{Face::LEFT,  Face::BOTTOM, Face::BACK};

        auto mask = std::vector<FaceMask>{};
        mask.resize(Chunk::HEIGHT * Chunk::WIDTH);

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

                        auto const avg_y = u8(start[1]);
                        auto const s_idx = get_submesh_index(avg_y);

                        auto& data = chunk_data[s_idx];
                        auto& mesh_data = meshes_data[s_idx];
                        auto& mesh =
                            current_face.render_type == RenderingType::OPAQUE ? mesh_data.opaque_mesh :
                            current_face.render_type == RenderingType::CUTOUT ? mesh_data.cutout_mesh : mesh_data.transparent_mesh;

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

                        auto& vertices = mesh.vertices;
                        auto& normals = mesh.normals;
                        auto& indices = mesh.indices;
                        auto& uvs = mesh.uvs;
                        auto& uvs_layer = mesh.uvs_layer;

                        auto& collision_faces = data.collision_faces;
                        auto& occluder_faces = data.occluder_faces;

                        auto vertex_offset = vertices.size();

                        if (not current_face.back_face) {
                            vertices.push_back(p0); vertices.push_back(p1);
                            vertices.push_back(p2); vertices.push_back(p3);

                            uvs.push_back(get_uv(p0));
                            uvs.push_back(get_uv(p1));
                            uvs.push_back(get_uv(p2));
                            uvs.push_back(get_uv(p3));
                        }
                        else {
                            vertices.push_back(p0); vertices.push_back(p3);
                            vertices.push_back(p2); vertices.push_back(p1);

                            uvs.push_back(get_uv(p0));
                            uvs.push_back(get_uv(p3));
                            uvs.push_back(get_uv(p2));
                            uvs.push_back(get_uv(p1));
                        }

                        auto normal = Pos3D(0.0fz, 0.0fz, 0.0fz);

                        (d == 0 ? normal.x : d == 1 ? normal.y : normal.z) = current_face.back_face ? -1.0fz : 1.0fz;

                        for (auto n : std::views::iota(0, 4)) normals.push_back(normal);

                        auto layer_uv = Pos2D(f32(current_face.layer), 0.0f);
                        for (auto n : std::views::iota(0, 4)) uvs_layer.push_back(layer_uv);

                        indices.push_back(i32(vertex_offset)); indices.push_back(i32(vertex_offset + 2)); indices.push_back(i32(vertex_offset + 1));
                        indices.push_back(i32(vertex_offset)); indices.push_back(i32(vertex_offset + 3)); indices.push_back(i32(vertex_offset + 2));

                        collision_faces.push_back(vertices[vertex_offset]);
                        collision_faces.push_back(vertices[vertex_offset + 2]);
                        collision_faces.push_back(vertices[vertex_offset + 1]);
                        collision_faces.push_back(vertices[vertex_offset + 0]);
                        collision_faces.push_back(vertices[vertex_offset + 3]);
                        collision_faces.push_back(vertices[vertex_offset + 2]);

                        if (current_face.render_type == RenderingType::OPAQUE) {
                            occluder_faces.push_back(vertices[vertex_offset]);
                            occluder_faces.push_back(vertices[vertex_offset + 2]);
                            occluder_faces.push_back(vertices[vertex_offset + 1]);
                            occluder_faces.push_back(vertices[vertex_offset + 0]);
                            occluder_faces.push_back(vertices[vertex_offset + 3]);
                            occluder_faces.push_back(vertices[vertex_offset + 2]);
                        }

                        for (auto v_idx : std::views::iota(0, height))
                            for (auto u_idx : std::views::iota(0, width))
                                mask[i + u_idx + (j + v_idx) * dims[u]] = FaceMask(-1, false, RenderingType::OPAQUE);

                        i += width;
                    }
                }
            }
        }

        for (auto x : std::views::iota(0ub, Chunk::WIDTH)) {
            for (auto y : std::views::iota(0ub, Chunk::HEIGHT)) {
                for (auto z : std::views::iota(0ub, Chunk::WIDTH)) {
                    auto const id = chunk.get_block({ x, y, z });

                    if (not is_complex_block(id)) continue;
                    chunk_data[get_submesh_index(y)].complex_instance.push_back(ComplexBlockInstance(id, { x, y, z }));
                }
            }
        }

        auto vertices = PackedVector3Array();
        auto normals = PackedVector3Array();
        auto indices = PackedInt32Array();
        auto uvs = PackedVector2Array();
        auto uvs_layer = PackedVector2Array();

        auto create_array = [&](MeshData const& data) -> Array {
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

            array[Mesh::ARRAY_VERTEX] = vertices;
            array[Mesh::ARRAY_NORMAL] = normals;
            array[Mesh::ARRAY_INDEX] = indices;
            array[Mesh::ARRAY_TEX_UV] = uvs;
            array[Mesh::ARRAY_TEX_UV2] = uvs_layer;

            return array;
        };

        for (auto&& [mesh, data] : std::views::zip(meshes_data, *chunk_data_ptr)) {
            auto& opaque_mesh = mesh.opaque_mesh;
            auto& cutout_mesh = mesh.cutout_mesh;
            auto& transparent_mesh = mesh.transparent_mesh;

            data.mesh.instantiate();

            if (not opaque_mesh.vertices.empty()) {
                data.mesh->add_surface(Mesh::PRIMITIVE_TRIANGLES, create_array(opaque_mesh), {}, {}, mats[0]);
            }

            if (not cutout_mesh.vertices.empty()) {
                data.mesh->add_surface(Mesh::PRIMITIVE_TRIANGLES, create_array(cutout_mesh), {}, {}, mats[1]);
            }

            if (not transparent_mesh.vertices.empty()) {
                data.mesh->add_surface(Mesh::PRIMITIVE_TRIANGLES, create_array(transparent_mesh), {}, {}, mats[2]);
            }
        }

        {
            auto lock = std::unique_lock(mesh_mutex);
            pending_meshes_data.swap(chunk_data_ptr);
        }

        chunk.dirty.store(false, std::memory_order::release);
    }
}