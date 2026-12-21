module;

#include <defs.hpp>

DISABLE_WARNING
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/importer_mesh.hpp>
#include <godot_cpp/classes/static_body3d.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/shader_material.hpp>
#include <godot_cpp/classes/collision_shape3d.hpp>
#include <godot_cpp/classes/occluder_instance3d.hpp>
#include <godot_cpp/classes/multi_mesh_instance3d.hpp>
ENABLE_WARNING

export module game.host.client.chunk_render;

import std;

import misc.pos;
import misc.number;
import game.core;
import game.world.chunk;

using namespace godot;

export namespace craftbuild {
    struct ComplexBlockInstance final {
        u32 block_id;
        Pos3D<u8> local_pos;
    };

    struct RenderData final {
        Ref<ImporterMesh> mesh;
        std::vector<Pos3D<fsize>> collision_faces;
        std::vector<Pos3D<fsize>> occluder_faces;
        std::vector<ComplexBlockInstance> complex_instance;
    };

    using RenderDatas = std::array<RenderData, 4>;

    enum class RenderType : u8 { OPAQUE, CUTOUT, TRANSPARENT };

    struct FaceMask final {
        i32 layer = 0dw;
        bool back_face = false;
        RenderType render_type = RenderType::OPAQUE;

        constexpr FaceMask();
        constexpr FaceMask(i32 layer, bool back_face, RenderType render_type);

        constexpr auto operator==(const FaceMask& other) const -> bool;
    };

    struct ChunkRender final {
        std::array<MeshInstance3D*, 4> mesh_instances;
        StaticBody3D* collision_body = nullptr;
        CollisionShape3D* collision_shape = nullptr;
        OccluderInstance3D* occluder_instance = nullptr;

        MultiMeshInstance3D* multi_mesh_instance = nullptr;
        StaticBody3D* dynamic_body = nullptr;
        mutable std::shared_mutex data_mutex;

        std::unique_ptr<RenderDatas> pending_meshes_data = nullptr;
        mutable std::shared_mutex mesh_mutex;

        auto clear() noexcept -> void;
        auto simplify() noexcept -> void;

        auto generate_mesh(Chunk& chunk, std::array<std::shared_ptr<Chunk>, 4> neighbors, std::array<Ref<ShaderMaterial>, 3> mats) -> void;
    };
}