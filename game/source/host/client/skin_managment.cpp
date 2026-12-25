module;

#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/texture2d.hpp>
#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/standard_material3d.hpp>

module game.host.client.skin_management;

import misc.pos;
import misc.string;
import misc.number;
import game.core;
import game.util.logging;

using namespace std::literals;

namespace craftbuild {
    namespace skin_manager {
        static constexpr auto ATLAS = 64.0f;
        static constexpr auto PIXEL = 1.8f / 32.0f;
        static constexpr auto FEET_Y = 0.1f;

        struct BodyPart {
            std::string_view name;
            Pos3D<fsize> size;
            Pos3D<fsize> pivot;
            Pos3D<fsize> center;
            Pos2D<fsize> uv, overlay_uv;
            f32 grow;
        };

        static constexpr auto PARTS = std::array{
            BodyPart("Head"sv,     { 8,  8, 8 }, {  0, 24, 0  }, { 0,   4, 0 }, {  0,  0 }, { 32,  0 }, 0.50f),
            BodyPart("Body"sv,     { 8, 12, 4 }, {  0, 24, 0  }, { 0,  -6, 0 }, { 16, 16 }, { 16, 32 }, 0.25f),
            BodyPart("RightArm"sv, { 4, 12, 4 }, {  6, 22, 0  }, { 0,  -4, 0 }, { 40, 16 }, { 40, 32 }, 0.25f),
            BodyPart("LeftArm"sv,  { 4, 12, 4 }, { -6, 22, 0  }, { 0,  -4, 0 }, { 32, 48 }, { 48, 48 }, 0.25f),
            BodyPart("RightLeg"sv, { 4, 12, 4 }, {  2, 12, 0  }, { 0,  -6, 0 }, {  0, 16 }, { 0 , 32 }, 0.25f),
            BodyPart("LeftLeg"sv,  { 4, 12, 4 }, { -2, 12, 0  }, { 0,  -6, 0 }, { 16, 48 }, { 0 , 48 }, 0.25f),
        };

        static auto build_box(BodyPart const& part, Pos2D<fsize> const& uv, f32 grow) -> Ref<ArrayMesh> {
            auto const w = part.size.x, h = part.size.y, d = part.size.z;
            auto const half = (part.size * 0.5f + Pos3D(grow, grow, grow)) * PIXEL;
            auto const x = half.x, y = half.y, z = half.z;

            struct Face {
                Pos3D<fsize> normal;
                std::array<Pos3D<fsize>, 4> corners;
                Rect2 rect;
            };

            auto const faces = std::array<Face, 6>{
                Face(Pos3D( 0,  0, -1), std::array{ Pos3D( x,  y, -z), Pos3D(-x,  y, -z), Pos3D(-x, -y, -z), Pos3D( x, -y, -z ) }, Rect2(uv.x + d        , uv.y + d, w, h)), // front
                Face(Pos3D( 0,  0,  1), std::array{ Pos3D(-x,  y,  z), Pos3D( x,  y,  z), Pos3D( x, -y,  z), Pos3D(-x, -y,  z ) }, Rect2(uv.x + 2 * d + w, uv.y + d, w, h)), // back
                Face(Pos3D( 1,  0,  0), std::array{ Pos3D( x,  y,  z), Pos3D( x,  y, -z), Pos3D( x, -y, -z), Pos3D( x, -y,  z ) }, Rect2(uv.x            , uv.y + d, d, h)), // right
                Face(Pos3D(-1,  0,  0), std::array{ Pos3D(-x,  y, -z), Pos3D(-x,  y,  z), Pos3D(-x, -y,  z), Pos3D(-x, -y, -z ) }, Rect2(uv.x + d + w    , uv.y + d, d, h)), // left
                Face(Pos3D( 0,  1,  0), std::array{ Pos3D( x,  y,  z), Pos3D(-x,  y,  z), Pos3D(-x,  y, -z), Pos3D( x,  y, -z ) }, Rect2(uv.x + d        , uv.y,     w, d)), // up
                Face(Pos3D( 0, -1,  0), std::array{ Pos3D( x, -y, -z), Pos3D(-x, -y, -z), Pos3D(-x, -y,  z), Pos3D( x, -y,  z ) }, Rect2(uv.x + d + w    , uv.y,     w, d)), // down
            };

            auto vertices = PackedVector3Array();
            auto normals = PackedVector3Array();
            auto uvs = PackedVector2Array();
            auto indices = PackedInt32Array();

            for (auto const& face : faces) {
                auto const base = i32(vertices.size());
                auto const from = face.rect.position / ATLAS;
                auto const to = (face.rect.position + face.rect.size) / ATLAS;
                auto const face_uvs = std::array<Pos2D<fsize>, 4>{ from, { to.x, from.y }, to, { from.x, to.y } };

                for (auto i : std::views::iota(0, 4)) {
                    vertices.push_back(face.corners[i]);
                    normals.push_back(face.normal);
                    uvs.push_back(face_uvs[i]);
                }

                for (auto i : { 0, 1, 2, 0, 2, 3 }) indices.push_back(base + i);
            }

            auto arrays = Array();
            arrays.resize(Mesh::ARRAY_MAX);
            arrays[Mesh::ARRAY_VERTEX] = vertices;
            arrays[Mesh::ARRAY_NORMAL] = normals;
            arrays[Mesh::ARRAY_TEX_UV] = uvs;
            arrays[Mesh::ARRAY_INDEX] = indices;

            auto mesh = Ref<ArrayMesh>();
            mesh.instantiate();
            mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays);

            return mesh;
        }

        auto load_skin(Player& player, std::string_view path) -> bool {
            auto const texture = Ref<Texture2D>(ResourceLoader::get_singleton()->load(to_gstring(path)));
            if (texture.is_null()) {
                log<LogType::ERROR>("Failed to load skin: {}"f(path));
                return false;
            }

            if (texture->get_width() != 64 or texture->get_height() != 64) {
                log<LogType::ERROR>("Skin must be 64x64: {}"f(path));
                return false;
            }

            build_model(player, texture, true);
            log<LogType::INFO>("Skin loaded: {}"f(path));
            return true;
        }

        auto create_skin_material(Ref<Texture2D> const& texture, bool overlay) -> Ref<StandardMaterial3D> {
            auto mat = Ref<StandardMaterial3D>();
            mat.instantiate();
            mat->set_texture(StandardMaterial3D::TEXTURE_ALBEDO, texture);
            mat->set_texture_filter(BaseMaterial3D::TEXTURE_FILTER_NEAREST);

            if (overlay) {
                mat->set_transparency(BaseMaterial3D::TRANSPARENCY_ALPHA_SCISSOR);
                mat->set_cull_mode(BaseMaterial3D::CULL_DISABLED);
            }

            return mat;
        }

        auto build_model(Node3D& owner, Ref<Texture2D> const& texture, bool first_person) -> void {
            if (auto old = owner.get_node_or_null("Skin")) {
                owner.remove_child(old);
                old->queue_free();
            }

            auto const base_mat = create_skin_material(texture, false);
            auto const overlay_mat = create_skin_material(texture, true);

            auto root = memnew(Node3D);
            root->set_name("Skin");
            root->set_position(Pos3D(0.0fz, FEET_Y, 0.0fz));
            owner.add_child(root);

            for (auto const& part : PARTS) {
                auto joint = memnew(Node3D);
                joint->set_name(to_gstring(part.name));
                joint->set_position(part.pivot * PIXEL);
                root->add_child(joint);

                auto add_layer = [&](Vector2 const& uv, f32 grow, Ref<StandardMaterial3D> const& mat) {
                    auto layer = memnew(MeshInstance3D);
                    layer->set_mesh(build_box(part, uv, grow));
                    layer->set_material_override(mat);
                    layer->set_position(part.center * PIXEL);

                    if (first_person and part.name == "Head") {
                        layer->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_SHADOWS_ONLY);
                    }

                    joint->add_child(layer);
                };

                add_layer(part.uv, 0.0f, base_mat);
                add_layer(part.overlay_uv, part.grow, overlay_mat);
            }
        }
    }
}