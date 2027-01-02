module;

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/importer_mesh.hpp>
#include <godot_cpp/classes/static_body3d.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/shader_material.hpp>
#include <godot_cpp/classes/collision_shape3d.hpp>
#include <godot_cpp/classes/occluder_instance3d.hpp>
#include <godot_cpp/classes/multi_mesh_instance3d.hpp>

export module game.host.client.rendering.chunk;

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

    struct RenderingData final {
        Ref<ImporterMesh> mesh;
        std::vector<ComplexBlockInstance> complex_instance;
    };

    enum class RenderingType : u8 { OPAQUE, CUTOUT, TRANSPARENT };

    struct FaceMask final {
        i32 layer = 0dw;
        bool back_face = false;
        RenderingType render_type = RenderingType::OPAQUE;

        constexpr FaceMask();
        constexpr FaceMask(i32 layer, bool back_face, RenderingType render_type);

        constexpr auto operator==(FaceMask const& other) const -> bool;
    };

    struct GeometryData {
        std::vector<Pos3D<fsize>> collision_faces;
        std::vector<Pos3D<fsize>> occluder_faces;

        auto swap(GeometryData& other) noexcept -> void;
    };

    struct ChunkForm final {
        MeshInstance3D* mesh_instance = nullptr;
        StaticBody3D* collision_body = nullptr;
        CollisionShape3D* collision_shape = nullptr;
        OccluderInstance3D* occluder_instance = nullptr;

        MultiMeshInstance3D* multi_mesh_instance = nullptr;
        StaticBody3D* dynamic_body = nullptr;
        mutable std::shared_mutex data_mutex;

        GeometryData geometry_data;
        mutable std::mutex geometry_mutex;

        std::unique_ptr<RenderingData> pending_rendering_data;
        mutable std::mutex rendering_mutex;

        std::atomic<bool> dirty = true;
        std::atomic<u8> current_lod = 0ub;

        std::atomic<u8> meshed_version = 0ub;

        auto clear() noexcept -> void;
        auto simplify() noexcept -> void;

        auto generate_form(Chunk const& chunk, std::array<std::shared_ptr<Chunk const>, 4> const& neighbors, std::array<Ref<ShaderMaterial>, 3> const& mats, u8 lod) -> void;
    };
}