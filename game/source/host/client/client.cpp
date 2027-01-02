module;

#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/world3d.hpp>
#include <godot_cpp/classes/multi_mesh.hpp>
#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/input_event.hpp>
#include <godot_cpp/classes/box_shape3d.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/packed_scene.hpp>
#include <godot_cpp/classes/static_body3d.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/shader_material.hpp>
#include <godot_cpp/classes/stream_peer_tcp.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/array_occluder3d.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/classes/collision_shape3d.hpp>
#include <godot_cpp/classes/occluder_instance3d.hpp>
#include <godot_cpp/classes/standard_material3d.hpp>
#include <godot_cpp/classes/multi_mesh_instance3d.hpp>
#include <godot_cpp/classes/concave_polygon_shape3d.hpp>
#include <godot_cpp/variant/node_path.hpp>

module game.host.client;

import misc.raii;
import misc.string;
import game.command;
import game.host.init;
import game.host.client.player;
import game.host.client.texture.atlas_texture;
import game.util.logging;
import game.util.serializing;
import game.world.block;
import game.world.block.redstone;
import game.world.block.block_data;
import game.world.block.normal_blocks;
import game.world.generation.cave;
import game.world.generation.biome;
import game.world.player;

using namespace std::literals;

namespace craftbuild {
    static constexpr auto VOXEL_OPAQUE_SHADER = "res://assets/shaders/visual_opaque.gdshader"fs;
    static constexpr auto VOXEL_CUTOUT_SHADER = "res://assets/shaders/visual_cutout.gdshader"fs;
    static constexpr auto VOXEL_TRANSPARENT_SHADER = "res://assets/shaders/visual_transparent.gdshader"fs;
    static constexpr auto MAX_UPLOADS = 10;
    static constexpr auto NEIGHBOR_OFFSETS = std::array{Pos2D(1, 0), Pos2D(-1, 0), Pos2D(0, 1), Pos2D(0, -1)};
    static constexpr auto LERP_SPEED = 18.0fz;
    
    static auto collect_skin_rotations(Node* node, std::vector<Pos3D<fsize>>& out_rots) -> void {
        auto const count = node->get_child_count();

        for (auto i : std::views::iota(0qw, count)) {
            auto const child = node->get_child(i32(i));
            auto const child_3d = Object::cast_to<Node3D>(child);

            if (child_3d) out_rots.push_back(child_3d->get_rotation());
            if (child->get_child_count() > 0) {
                collect_skin_rotations(child, out_rots);
            }
        }
    }

    static auto apply_skin_rotations(Node* node, std::vector<Pos3D<fsize>> const& in_rots, usize& index, fsize weight) -> void {
        auto const count = node->get_child_count();

        for (auto i : std::views::iota(0qw, count)) {
            if (index >= in_rots.size()) return;

            auto const child = node->get_child(i32(i));
            auto const child_3d = Object::cast_to<Node3D>(child);
            if (child_3d) {
                auto current = child_3d->get_rotation();
                auto target = in_rots[index++];

                current.x = Math::lerp_angle(current.x, target.x, weight);
                current.y = Math::lerp_angle(current.y, target.y, weight);
                current.z = Math::lerp_angle(current.z, target.z, weight);
                child_3d->set_rotation(current);
            }
            if (child->get_child_count() > 0) {
                apply_skin_rotations(child, in_rots, index, weight);
            }
        }
    }

    auto Client::_ready() -> void {
        start_log_thread();
        init_game();

        {
            auto const lock = std::unique_lock(player_mutex);
            player_ptr = get_node<Player>("Player");
        }

        sun_form_ptr = get_node<SunForm>("Sun");

        atlas_texture::build_texture_array();
        setup_voxel_material();

        log<LogType::INFO>("Client initialized");
    }

    auto Client::_process(f64 delta) -> void {
        if (not player_ptr) return;

		auto const player_pos = player_ptr->get_global_position();
        player_x.store(player_pos.x, std::memory_order::relaxed);
        player_y.store(player_pos.y, std::memory_order::relaxed);
        player_z.store(player_pos.z, std::memory_order::relaxed);

        auto const& player_name = static_cast<Player*>(player_ptr)->data.name;
        static auto last_sent_pos = Pos3D<fsize>();

        if (not world_ptr) {
            if (player_pos.distance_squared_to(last_sent_pos) > 0.01fz * 0.01fz) {
                last_sent_pos = player_pos;
                send_deque.store({ "Update player pos", { player_name, std::to_string(player_pos.x), std::to_string(player_pos.y), std::to_string(player_pos.z)} });
            }

            {
                static auto last_sent_get_player_request = std::chrono::steady_clock::now();
                auto const elapsed = std::chrono::steady_clock::now() - last_sent_get_player_request;

                if (elapsed >= 50ms) {
                    last_sent_get_player_request = std::chrono::steady_clock::now();

                    auto rotations = std::vector<Pos3D<fsize>>{};
                    collect_skin_rotations(player_ptr, rotations);

                    auto oss = std::ostringstream(std::ios::binary);
                    serializing::serialize_positions(oss, rotations);

                    send_deque.store({ "Update player rotations", { player_name, oss.str() }});
                    send_deque.store({ "Get players data", { player_name } });
                }
            }

            {
                static auto last_sent_get_time_request = std::chrono::steady_clock::now();
                auto const elapsed = std::chrono::steady_clock::now() - last_sent_get_time_request;

                if (elapsed >= 10s) {
                    last_sent_get_time_request = std::chrono::steady_clock::now();
                    send_deque.store({ "Get time",{ player_name } });
                }
            }
        }
        else {
            world_ptr->process(delta);

            static auto last_update = std::chrono::steady_clock::now();
            auto const elapsed = std::chrono::steady_clock::now() - last_update;

            if (elapsed >= 50ms) {
                last_update = std::chrono::steady_clock::now();

                if (player_pos.distance_squared_to(last_sent_pos) > 0.01fz * 0.01fz) {
                    last_sent_pos = player_pos;
                    world_ptr->update_pos(player_name, player_pos);
                }

                {
                    auto const& player_data = [&] -> decltype(auto) {
                        auto const lock = std::shared_lock(world_ptr->players_mutex);
                        return world_ptr->players[player_name];
                    }();

                    auto const lock = std::unique_lock(player_mutex);

                    auto const player = static_cast<Player*>(player_ptr);
                    player->data = player_data;
                }

                if (sun_form_ptr) sun_form_ptr->sun = world_ptr->sun;
            }
        }

        auto to_simulate_chunk = std::vector<Pos2D<i32>>{};

        {
            auto const lock = std::scoped_lock(to_simulate_chunk_mutex);
            to_simulate_chunk.swap(to_simulate_chunk_queue);
        }

        for (auto chunk_pos : to_simulate_chunk) {
            auto const chunk_form_ptr = get_form(chunk_pos.x, chunk_pos.y);

            if (not chunk_form_ptr) continue;
			auto& chunk_form = *chunk_form_ptr;

            auto const lock = std::unique_lock(chunk_form.data_mutex);

            upload_chunk_collision(chunk_form);
            upload_chunk_occluder(chunk_form);
        }

        auto prioritized_chunk = std::vector<Pos2D<i32>>{};

        {
            auto const lock = std::scoped_lock(prioritized_chunk_mutex);
            prioritized_chunk.swap(prioritized_chunk_queue);
        }

        static auto deferred_chunks = std::vector<Pos2D<i32>>{};
        if (not prioritized_chunk.empty()) deferred_chunks.insert_range(deferred_chunks.begin(), prioritized_chunk);

        auto const state = upload_meshes(deferred_chunks);
        switch (state) {
        case UploadState::MORE: break;
        case UploadState::ENOUGH:
            deferred_chunks.clear();
            return;
        case UploadState::REMAIN:
            deferred_chunks.erase(deferred_chunks.begin(), deferred_chunks.begin() + MAX_UPLOADS);
            return;
        }

        for (auto&& [queue, mutex] : std::views::zip(ready_chunk_queues, ready_chunk_mutexes)) {
            auto chunks_to_upload = std::vector<Pos2D<i32>>{};
            {
                auto const lock = std::scoped_lock(mutex);
                queue.swap(chunks_to_upload);
            }

            auto const state = upload_meshes(chunks_to_upload);
            switch (state) {
            case UploadState::MORE: break;
            case UploadState::ENOUGH: return;
            case UploadState::REMAIN:
                deferred_chunks.append_range(chunks_to_upload | std::views::drop(MAX_UPLOADS));
                return;
            }
        }
    }

    auto Client::_exit_tree() -> void {
		stop_src.request_stop();
        loop_cv.notify_all();
    }

    auto Client::init_singleplayer() -> void {
        if (not player_ptr) return;

        log<LogType::INFO>("Initializing world...");

        auto const& player_name = static_cast<Player*>(player_ptr)->data.name;

        world_ptr = std::make_unique<World>();
        world_ptr->connect(player_name);

        {
            auto const& player_data = [&] -> decltype(auto) {
                auto const lock = std::shared_lock(world_ptr->players_mutex);
                return world_ptr->players[player_name];
            }();

            player_ptr->set_global_position(player_data.pos);

            auto const lock = std::unique_lock(player_mutex);

            auto const player = static_cast<Player*>(player_ptr);
            player->data = player_data;
        }

        start_scheduler_thread();
    }

    auto Client::init_multiplayer() -> void { start_network_thread(); }

    auto Client::setup_voxel_material() -> void {
        static auto const g_voxel_opaque_shader = to_gstring(VOXEL_OPAQUE_SHADER);
        static auto const g_voxel_cutout_shader = to_gstring(VOXEL_CUTOUT_SHADER);
        static auto const g_voxel_transparent_shader = to_gstring(VOXEL_TRANSPARENT_SHADER);
        
        static auto const create_mat = [](Ref<ShaderMaterial>& mat, std::string_view path, String const& g_path) {
            auto shader = Ref<Shader>();
            shader.instantiate();

            if (FileAccess::file_exists(g_path)) {
                auto const file = FileAccess::open(g_path, FileAccess::READ);

                if (file.is_valid()) shader->set_code(file->get_as_text());
                else log<LogType::ERROR>("Failed to open shader file at: {}"f(path));
            }
            else log<LogType::ERROR>("Shader file not found at: {}"f(path));

            mat.instantiate();
            mat->set_shader(shader);
            mat->set_shader_parameter("u_texture_array", atlas_texture::atlas_texture);
        };

        create_mat(world_opaque_material, VOXEL_OPAQUE_SHADER, g_voxel_opaque_shader);
        create_mat(world_cutout_material, VOXEL_CUTOUT_SHADER, g_voxel_cutout_shader);
        create_mat(world_transparent_material, VOXEL_TRANSPARENT_SHADER, g_voxel_transparent_shader);
    }

    auto Client::start_log_thread() -> void {
        if (log_thread.joinable()) return;

        auto worker = [this, st = stop_src.get_token()] {
            thread_registry::register_thread("Log");
            log<LogType::INFO>("Log thread started");

            while (not st.stop_requested()) {
                LogQueue::flush();

                auto lock = std::unique_lock(loop_mutex);
                loop_cv.wait_for(lock, 1s);
            }

            LogQueue::flush();
        };

        log_thread = jthread(worker);
    }

    auto Client::start_network_thread() -> void {
        if (network_thread.joinable() or not player_ptr) return;

        auto const& player_name = static_cast<Player*>(player_ptr)->data.name;

        auto worker = [this, &player_name, st = stop_src.get_token()] {
            thread_registry::register_thread("Network");
            log<LogType::INFO>("Network thread started");

            auto client_peer = Ref<StreamPeerTCP>();
            client_peer.instantiate();

            log<LogType::INFO>("Connecting to server...");

        RECONNECT:
            client_peer->disconnect_from_host();
            
            if (auto err = client_peer->connect_to_host(std::get<0>(server_socket), std::get<1>(server_socket)); err != OK) {
                log<LogType::ERROR>("Connect failed");
                log<LogType::INFO>("Reconnecting to server...");
                goto RECONNECT;
            }

            client_peer->set_no_delay(true);

            while (not stop_src.stop_requested()) {
                client_peer->poll();
                auto status = client_peer->get_status();
                auto lock = std::unique_lock(loop_mutex, std::defer_lock);

                switch (status) {
                case StreamPeerTCP::STATUS_CONNECTED: goto BREAK;

                case StreamPeerTCP::STATUS_ERROR:
                case StreamPeerTCP::STATUS_NONE:
                    log<LogType::WARNING>("Lost connect to server");
                    log<LogType::INFO>("Reconnecting to server...");
                    goto RECONNECT;
                }

                lock.lock();
                loop_cv.wait_for(lock, 10ms);

                continue;

            BREAK:
                break;
            }

            send_deque.store({ "Connect", { player_name }});
            auto buffer = ""s;

            while (not stop_src.stop_requested()) {
                send_deque.send(**client_peer);
                std::ranges::fill(buffer, 0);

                auto const recv_state = receive_queue.receive(**client_peer, buffer);

                switch (recv_state) {
                case ReceiveState::WAITING:
                    {
                        auto lock = std::unique_lock(loop_mutex);
                        loop_cv.wait_for(lock, 100ms);
                        continue;
                    }

                case ReceiveState::ERROR:
                    log<LogType::WARNING>("Lost connect to server");
                    log<LogType::INFO>("Reconnecting to server...");
                    goto RECONNECT;
                }

                auto const message = ReceiveQueue::parse(buffer);
                if (message.content.empty()) continue;

                if (message.content == "Connected") {
                    log<LogType::INFO>("Connected to server");

                    auto player_pos = Pos3D{
                        fsize(std::stod(message.arguments[0])),
                        fsize(std::stod(message.arguments[1])),
                        fsize(std::stod(message.arguments[2]))
                    };

                    if (auto const& server_version = message.arguments[3]; server_version != std::string_view(VERSION)) {
                        log<LogType::WARNING>("Server version({}) mismatch with current version({})"f(server_version, VERSION));
                    }

                    {
                        auto const lock = std::unique_lock(player_mutex);
                        player_ptr->call_deferred("set_global_position", Vector3(player_pos));
                    }
                    break;
                }

                auto lock = std::unique_lock(loop_mutex);
                loop_cv.wait_for(lock, 10ms);
            }

            requested_chunks.clear();
            start_scheduler_thread();

            auto last_time = std::chrono::steady_clock::now();

            while (not stop_src.stop_requested()) {
                auto const now = std::chrono::steady_clock::now();
                auto const delta = std::chrono::duration<double>(now - last_time).count();

                send_deque.send(**client_peer);
                std::ranges::fill(buffer, 0);

                auto const recv_state = receive_queue.receive(**client_peer, buffer);
                switch (recv_state) {
                case ReceiveState::WAITING:
                    {
                        auto lock = std::unique_lock(loop_mutex);
                        loop_cv.wait_for(lock, 100ms);
                        continue;
                    }

                case ReceiveState::ERROR:
                    log<LogType::WARNING>("Lost connect to server");
                    log<LogType::INFO>("Reconnecting to server...");
                    goto RECONNECT;
                }

                auto message = ReceiveQueue::parse(buffer);
                if (message.content.empty()) continue;

                try {
                    if (message.content == "Chunk version") {
                        auto const chunk_version = u8(std::stoi(message.arguments[0]));
                        auto const [cx_str, cy_str] = std::tuple(&message.arguments[1], &message.arguments[2]);
                        auto const [cx, cy] = std::tuple(std::stoi(*cx_str), std::stoi(*cy_str));

                        if (auto chunk = get_chunk(cx, cy); not chunk or chunk->chunk_version != chunk_version) {
                            send_deque.prioritize({ "Get chunk data",{ *cx_str, *cy_str } });
                        }
                    }
                    else if (message.content == "Chunk data") {
                        // Unzip
                        if (buffer.size() < sizeof(u32)) {
                            log<LogType::ERROR>("Received chunk data is too small({}). Packet might be corrupted"f(buffer.size()));
                            continue;
                        }

                        // Deserialize
                        auto const [cx, cy] = std::tuple(std::stoi(message.arguments[1]), std::stoi(message.arguments[2]));
                        auto& chunk = *get_or_create_chunk(cx, cy);

                        auto const& data = message.arguments[0];
                        auto iss = std::istringstream(data, std::ios::binary);

                        serializing::deserialize_chunk(iss, chunk);

                        iss.read(reinterpret_cast<char*>(&chunk.chunk_version), sizeof chunk.chunk_version);

						if (auto const nf = get_form(cx, cy)) nf->dirty.store(true, std::memory_order::release);

                        for (auto const& o : NEIGHBOR_OFFSETS) {
                            auto const neighbor_pos = Pos2D(cx + o.x, cy + o.y);

                            auto const nc = get_chunk(neighbor_pos.x, neighbor_pos.y);
                            auto const nf = get_form(neighbor_pos.x, neighbor_pos.y);
                            if (nf and nc and nc->generated.load(std::memory_order::acquire)) nf->dirty.store(true, std::memory_order::release);
                        }

                        auto const lock = std::scoped_lock(requested_chunks_mutex);
                        requested_chunks.erase({ cx, cy });
                    }
                    else if (message.content == "Chunk not ready") {
                        auto const lock = std::scoped_lock(requested_chunks_mutex);
                        requested_chunks.erase({ std::stoi(message.arguments[0]), std::stoi(message.arguments[1]) });
                    }
                    else if (message.content == "Players data") {
                        auto iss = std::istringstream(message.arguments[0], std::ios::binary);

                        auto player_count = 0uqw;
                        iss.read(reinterpret_cast<char*>(&player_count), sizeof player_count);

                        for (auto i : std::views::iota(0uqw, player_count)) {
                            auto player_data = PlayerData();

                            serializing::deserialize_player(iss, player_data);

                            auto const weight = std::clamp(fsize(delta * LERP_SPEED), 0.0fz, 1.0fz);
                            if (player_data.name == player_name) {
                                {
                                    auto const lock = std::shared_lock(player_mutex);
                                    if (not player_ptr) continue;
                                }

                                auto player = static_cast<Player*>(player_ptr);

                                auto const lock = std::unique_lock(player_mutex);
                                player->data = player_data;
                            }
                            else {
                                auto player = static_cast<Player*>(other_players[player_data.name]);
                                if (not player) {
                                    player = memnew(Player);
                                    player->other_player = true;

                                    add_child(player);
                                }

                                player->data = player_data;

                                auto idx = 0uz;
                                apply_skin_rotations(player, player_data.rotations, idx, weight);
                            }
                        }
                    }
                    else if (message.content == "Time") {
                        if (sun_form_ptr) {
                            sun_form_ptr->sun.day_angle = std::stof(message.arguments[0]);
                            sun_form_ptr->sun.day_speed = std::stof(message.arguments[1]);
                            sun_form_ptr->sun.applied_angle = std::stof(message.arguments[2]);

                            sun_form_ptr->apply_time();
                        }
                    }
                    else if (message.content == "Chat response") call_deferred("emit_signal", "chat_output", to_gstring(message.arguments[0]));
                }
                catch (std::exception const& e) {
                    log<LogType::ERROR>("Error processing message: {} - {}"f(message.content, e.what()));
                }

                auto lock = std::unique_lock(loop_mutex);
                loop_cv.wait_for(lock, 10ms);
            }

            client_peer->disconnect_from_host();
        };

        network_thread = jthread(worker);
    }

    auto Client::start_scheduler_thread() -> void {
        auto worker = [this, st = stop_src.get_token()] {
            thread_registry::register_thread("Scheduler");
            log<LogType::INFO>("Scheduler thread started");

            auto last_unload_time = std::chrono::steady_clock::now();
            while (not st.stop_requested()) {
                if (world_ptr) world_ptr->schedule();
                submit_jobs();

                if (auto now = std::chrono::steady_clock::now(); std::chrono::duration_cast<std::chrono::seconds>(now - last_unload_time).count() >= 5) {
                    update_distant_chunks();
                    last_unload_time = now;
                }

                auto lock = std::unique_lock(loop_mutex);
                loop_cv.wait_for(lock, cpu_sleep_time);
            }
        };

        scheduler_thread = jthread(worker);
    }

    auto Client::submit_jobs() -> void {
        auto const p_cx = i64(std::floor(player_x.load(std::memory_order::relaxed) / Chunk::WIDTH));
        auto const p_cy = i64(std::floor(player_z.load(std::memory_order::relaxed) / Chunk::WIDTH));

        auto get_chunk_server_or_not = +[](Client& self, Pos2D<i32> const& chunk_pos) {
            auto chunk = self.world_ptr->get_chunk(chunk_pos.x, chunk_pos.y);
            self.set_chunk(chunk, chunk_pos.x, chunk_pos.y);
            return chunk;
        };

        if (not world_ptr) {
            get_chunk_server_or_not = +[](Client& self, Pos2D<i32> const& chunk_pos) {
                auto const lock = std::scoped_lock(self.requested_chunks_mutex);
                if (not self.requested_chunks.contains({ chunk_pos.x, chunk_pos.y })) {
                    self.send_deque.store({ "Get chunk version", { std::to_string(chunk_pos.x), std::to_string(chunk_pos.y) } });
                    self.requested_chunks.insert({ chunk_pos.x, chunk_pos.y });
                }
                return self.get_chunk(chunk_pos.x, chunk_pos.y);
            };
        }

        auto const mats = std::array{world_opaque_material, world_cutout_material, world_transparent_material};

		auto get_neighbors = [&](Pos2D<i32> const& chunk_pos) {
			return std::array{
				std::shared_ptr<Chunk const>(get_chunk(chunk_pos.x + 1, chunk_pos.y)),
				std::shared_ptr<Chunk const>(get_chunk(chunk_pos.x - 1, chunk_pos.y)),
				std::shared_ptr<Chunk const>(get_chunk(chunk_pos.x, chunk_pos.y + 1)),
				std::shared_ptr<Chunk const>(get_chunk(chunk_pos.x, chunk_pos.y - 1))
			};
        };

        auto process_cell = [&](i32 x, i32 z) {
            auto const chunk_pos = Pos2D(p_cx + x, p_cy + z);
			auto const center = Pos2D(p_cx, p_cy);

            {
                auto const lock = std::scoped_lock(pending_jobs_mutex);
                if (pending_mesh_jobs.contains(chunk_pos)) return;
            }

            auto& form = get_or_create_form(chunk_pos.x, chunk_pos.y);

            if (not form.dirty.load(std::memory_order::acquire)) return;

            auto const chunk_ptr = get_chunk_server_or_not(*this, chunk_pos);

            if (not chunk_ptr or not chunk_ptr->generated.load(std::memory_order::acquire)) return;
            auto& chunk = *chunk_ptr;

            {
                auto const lock = std::scoped_lock(pending_jobs_mutex);
                pending_mesh_jobs.insert(chunk_pos);
            }

            auto const neighbors = get_neighbors(chunk_pos);
            auto const lod = get_lod(chunk_pos, center);

            mesh_pool.enqueue([this, mats, &form, neighbors, &chunk, lod, st = stop_src.get_token()](usize i) {
                {
                    auto _ = RAII([&] {
                        auto const lock = std::scoped_lock(pending_jobs_mutex);
                        pending_mesh_jobs.erase(chunk.chunk_pos);
                    });

                    if (not st.stop_requested()) {
                        form.generate_form(chunk, neighbors, mats, lod);

                        auto const lock = std::scoped_lock(ready_chunk_mutexes[i]);
                        ready_chunk_queues[i].push_back(chunk.chunk_pos);
                    }
                }

                auto lock = std::unique_lock(loop_mutex);
                loop_cv.wait_for(lock, 10ms);
            });
        };

        auto process_prioritized = [&](i32 x, i32 z) {
            auto const chunk_pos = Pos2D(p_cx + x, p_cy + z);
            auto const center = Pos2D(p_cx, p_cy);

            {
                auto const lock = std::scoped_lock(pending_jobs_mutex);
                if (pending_mesh_jobs.contains(chunk_pos)) return;
            }

            auto& form = get_or_create_form(chunk_pos.x, chunk_pos.y);

            if (not form.dirty.load(std::memory_order::acquire)) return;

            auto const chunk_ptr = get_chunk_server_or_not(*this, chunk_pos);

            if (not chunk_ptr or not chunk_ptr->generated.load(std::memory_order::acquire)) return;
            auto& chunk = *chunk_ptr;

            {
                auto const lock = std::scoped_lock(pending_jobs_mutex);
                pending_mesh_jobs.insert(chunk_pos);
            }

            auto const neighbors = get_neighbors(chunk_pos);
            auto const lod = get_lod(chunk_pos, center);
            
            mesh_pool.dequeue([this, mats, &form, neighbors, &chunk, lod, st = stop_src.get_token()](usize) {
                {
                    auto _ = RAII([&] {
                        auto const lock = std::scoped_lock(pending_jobs_mutex);
                        pending_mesh_jobs.erase(chunk.chunk_pos);
                    });

                    if (not st.stop_requested()) {
                        form.generate_form(chunk, neighbors, mats, lod);

                        auto const lock = std::scoped_lock(prioritized_chunk_mutex);
                        prioritized_chunk_queue.push_back(chunk.chunk_pos);
                    }
                }

                auto lock = std::unique_lock(loop_mutex);
                loop_cv.wait_for(lock, 10ms);
            });
        };

        constexpr static auto rng = [] consteval {
            constexpr static auto r = std::views::iota(-1b, 1b);
            return std::views::cartesian_product(r, r);
        }();

        for (auto [x, z] : rng) process_prioritized(x, z);

        for (auto r : std::views::iota(2dw, i32(render_distance) + 1)) {
            for (auto x : std::views::iota(-r, r + 1)) {
                process_cell(x, -r);
                process_cell(x,  r);
            }
            for (auto z : std::views::iota(-r + 1, r)) {
                process_cell(-r, z);
                process_cell( r, z);
            }
        }
    }

    auto Client::upload_meshes(std::vector<Pos2D<i32>> const& chunks_to_upload) -> UploadState {
        auto const p_cx = i64(std::floor(player_x.load(std::memory_order::relaxed) / Chunk::WIDTH));
        auto const p_cy = i64(std::floor(player_z.load(std::memory_order::relaxed) / Chunk::WIDTH));

        auto const rng = chunks_to_upload.size() <= MAX_UPLOADS
            ? std::ranges::subrange(chunks_to_upload)
            : std::ranges::subrange(chunks_to_upload | std::views::take(MAX_UPLOADS));

        for (auto const& chunk_pos : rng) {
            auto const chunk_form_ptr = get_form(chunk_pos.x, chunk_pos.y);

			if (not chunk_form_ptr) continue;
			auto& chunk_form = *chunk_form_ptr;

            auto chunk_data_ptr = std::unique_ptr<RenderingData>();
            {
                auto const lock = std::scoped_lock(chunk_form.rendering_mutex);
                if (not chunk_form.pending_rendering_data) continue;

                chunk_data_ptr.swap(chunk_form.pending_rendering_data);
            }

            auto const dx = u64(std::abs(chunk_pos.x - p_cx));
            auto const dy = u64(std::abs(chunk_pos.y - p_cy));

            auto& chunk_data = *chunk_data_ptr;

            if (chunk_data.mesh.is_valid() and chunk_data.mesh->get_surface_count() > 0) {
                auto const lock = std::unique_lock(chunk_form.data_mutex);
                update_chunk_mesh(chunk_form, chunk_pos, chunk_data.mesh->get_mesh());
            }

            if (not chunk_data.complex_instance.empty()) {
                auto const lock = std::unique_lock(chunk_form.data_mutex);

                if (not chunk_form.mesh_instance) update_chunk_mesh(chunk_form, chunk_pos, nullptr);
                if (not chunk_form.dynamic_body) {
                    chunk_form.dynamic_body = memnew(StaticBody3D);
                    chunk_form.mesh_instance->add_child(chunk_form.dynamic_body);
                }
                else while (chunk_form.dynamic_body->get_child_count() > 0) {
                    auto child = chunk_form.dynamic_body->get_child(0);
                    chunk_form.dynamic_body->remove_child(child);
                    child->queue_free();
                }

                auto grouped_instances = std::unordered_map<u32, std::vector<ComplexBlockInstance>>();
                for (auto&& inst : chunk_data.complex_instance) {
                    auto box = Ref<BoxShape3D>();
                    box.instantiate();
                    box->set_size(Vector3(1.0f, 0.1f, 1.0f));

                    auto col_shape = memnew(CollisionShape3D);
                    col_shape->set_shape(box);
                    col_shape->set_position(Vector3(inst.local_pos.x + 0.5f, inst.local_pos.y + 0.5f, inst.local_pos.z + 0.5f));

                    chunk_form.dynamic_body->add_child(col_shape);
                    grouped_instances[inst.block_id].emplace_back(std::move(inst));
                }

                for (auto const& [id, instances] : grouped_instances) {
                    if (id >= block_registry::registry.size()) continue;

                    auto multimesh = Ref<MultiMesh>();
                    multimesh.instantiate();
                    multimesh->set_transform_format(MultiMesh::TRANSFORM_3D);
                    multimesh->set_mesh(block_registry::registry[id].mesh);
                    multimesh->set_instance_count(i32(instances.size()));

                    for (auto i : std::views::iota(0uz, instances.size())) {
                        auto const& inst = instances[i];
                        auto transform = Transform3D();
                        transform.origin = Vector3(inst.local_pos.x, inst.local_pos.y + 0.01f, inst.local_pos.z);
                        multimesh->set_instance_transform(i32(i), transform);
                    }

                    if (not chunk_form.multi_mesh_instance) {
                        chunk_form.multi_mesh_instance = memnew(MultiMeshInstance3D);
                        chunk_form.mesh_instance->add_child(chunk_form.multi_mesh_instance);
                    }

                    chunk_form.multi_mesh_instance->set_multimesh(multimesh);
                }
            }

            if (dx <= simulate_distance and dy <= simulate_distance) {
                auto const lock = std::unique_lock(chunk_form.data_mutex);

                upload_chunk_collision(chunk_form);
                upload_chunk_occluder(chunk_form);
            }
        }

        return chunks_to_upload.size() == MAX_UPLOADS
            ? UploadState::ENOUGH : chunks_to_upload.size() > MAX_UPLOADS
            ? UploadState::REMAIN : UploadState::MORE;
    }

    auto Client::upload_chunk_collision(ChunkForm& chunk_form) -> void {
        if (not chunk_form.mesh_instance) return;

        {
            auto const lock = std::scoped_lock(chunk_form.geometry_mutex);
            if (chunk_form.geometry_data.collision_faces.empty()) return;
        }

        if (not chunk_form.collision_body) {
            chunk_form.collision_body = memnew(StaticBody3D);
            chunk_form.mesh_instance->add_child(chunk_form.collision_body);
        }

        if (not chunk_form.collision_shape) {
            chunk_form.collision_shape = memnew(CollisionShape3D);
            chunk_form.collision_body->add_child(chunk_form.collision_shape);
        }

        static auto collision_faces = PackedVector3Array();

        {
            auto const lock = std::scoped_lock(chunk_form.geometry_mutex);

            collision_faces.resize(chunk_form.geometry_data.collision_faces.size());

            std::memcpy(collision_faces.ptrw(), chunk_form.geometry_data.collision_faces.data(), chunk_form.geometry_data.collision_faces.size() * sizeof(Pos3D<f32>));
        }

        auto concave = Ref<ConcavePolygonShape3D>();

        concave.instantiate();
        concave->set_faces(collision_faces);

        chunk_form.collision_shape->set_shape(concave);
    }

    auto Client::upload_chunk_occluder(ChunkForm& chunk_form) -> void {
        if (not chunk_form.mesh_instance) return;

        {
            auto const lock = std::scoped_lock(chunk_form.geometry_mutex);
            if (chunk_form.geometry_data.occluder_faces.empty()) return;
        }

        if (not chunk_form.occluder_instance) {
            chunk_form.occluder_instance = memnew(OccluderInstance3D);
            chunk_form.mesh_instance->add_child(chunk_form.occluder_instance);
        }

        static auto occluder_faces = PackedVector3Array();
        static auto occluder_indices = PackedInt32Array();

        {
            auto const lock = std::scoped_lock(chunk_form.geometry_mutex);

            occluder_faces.resize(chunk_form.geometry_data.occluder_faces.size());
            occluder_indices.resize(chunk_form.geometry_data.occluder_faces.size());

            std::memcpy(occluder_faces.ptrw(), chunk_form.geometry_data.occluder_faces.data(), chunk_form.geometry_data.occluder_faces.size() * sizeof(Pos3D<f32>));
            std::ranges::iota(occluder_indices.ptrw(), occluder_indices.ptrw() + chunk_form.geometry_data.occluder_faces.size(), 0dw);
        }

        auto occluder_array = Ref<ArrayOccluder3D>();

        occluder_array.instantiate();
        occluder_array->set_arrays(occluder_faces, occluder_indices);

        chunk_form.occluder_instance->set_occluder(occluder_array);
    }

    auto Client::update_chunk_mesh(ChunkForm& chunk_form, Pos2D<i32> const& pos, Ref<ArrayMesh> const& mesh) -> void {
        if (not chunk_form.mesh_instance) {
            auto mi = memnew(MeshInstance3D);
            mi->set_position(Vector3(fsize(pos.x * Chunk::WIDTH), 0, fsize(pos.y * Chunk::WIDTH)));
            add_child(mi);
            chunk_form.mesh_instance = mi;
        }

        chunk_form.mesh_instance->set_mesh(mesh);
    }

    auto Client::update_distant_chunks() -> void {
        auto const p_cx = i64(std::floor(player_x.load(std::memory_order::relaxed) / Chunk::WIDTH));
        auto const p_cy = i64(std::floor(player_z.load(std::memory_order::relaxed) / Chunk::WIDTH));

        auto const unload_dist = render_distance + 4;
        auto const simplify_dist = simulate_distance + 2;

        {
            auto const lock = std::unique_lock(chunks_mutex);
            auto it = chunks.begin();

            while (it != chunks.end()) {
                auto& [chunk_pos, chunk_pair] = *it;
                auto& [chunk, chunk_form] = chunk_pair;

                if (not chunk or not chunk->generated.load(std::memory_order::acquire)) {
                    ++it;
                    continue;
                }

                auto const dx = u64(std::abs(chunk_pos.x - p_cx));
                auto const dy = u64(std::abs(chunk_pos.y - p_cy));

                auto const same_lod = chunk_form.current_lod.load(std::memory_order::acquire) == get_lod(chunk_pos, Pos2D(p_cx, p_cy));
                auto const same_version = chunk_form.meshed_version.load(std::memory_order::acquire) == chunk->chunk_version.load(std::memory_order::acquire);
                
				if (not same_lod or not same_version) chunk_form.dirty.store(true, std::memory_order::release);

                if (dx > unload_dist or dy > unload_dist) {
                    {
                        auto const lock = std::scoped_lock(pending_jobs_mutex);
                        if (pending_mesh_jobs.contains(chunk_pos)) {
                            ++it;
                            continue;
                        }
                    }

                    {
                        auto const lock = std::unique_lock(chunk_form.data_mutex);
                        chunk_form.clear();
                    }

                    it = chunks.erase(it);
                    continue;
                }

                if (dx <= simulate_distance and dy <= simulate_distance) {
                    auto const lock = std::shared_lock(chunk_form.data_mutex);

                    if (not chunk_form.occluder_instance or not chunk_form.collision_body or not chunk_form.collision_shape) {
                        auto const lock = std::scoped_lock(to_simulate_chunk_mutex);
                        to_simulate_chunk_queue.push_back(chunk_pos);
                    }
                }
                else if (dx > simplify_dist or dy > simplify_dist) {
                    auto const lock = std::unique_lock(chunk_form.data_mutex);
                    chunk_form.simplify();
                }

                ++it;
            }
        }
    }

    auto Client::get_chunk(i32 cx, i32 cy) -> std::shared_ptr<Chunk> {
        auto const cpos = Pos2D(cx, cy);

        auto const lock = std::shared_lock(chunks_mutex);
        auto it = chunks.find(cpos);

        if (it == chunks.end()) return nullptr;
        return std::get<0>(it->second);
    }

    auto Client::get_or_create_chunk(i32 cx, i32 cy) -> std::shared_ptr<Chunk> {
        auto const chunk_pos = Pos2D(cx, cy);
        {
            auto const lock = std::shared_lock(chunks_mutex);
            auto it = chunks.find(chunk_pos);
            if (it != chunks.end()) return std::get<0>(it->second);
        }

        auto chunk_ptr = std::make_shared<Chunk>();
        chunk_ptr->chunk_pos = chunk_pos;

        auto const lock = std::unique_lock(chunks_mutex);

        auto& chunk = std::get<0>(chunks[chunk_pos]);
        chunk.swap(chunk_ptr);

        return chunk;
    }

    auto Client::get_form(i32 cx, i32 cy) -> ChunkForm* {
        auto const cpos = Pos2D(cx, cy);

        std::shared_lock lock(chunks_mutex);
        if (not chunks.contains(cpos)) return nullptr;

        return &std::get<1>(chunks[cpos]);
    }

    auto Client::get_or_create_form(i32 cx, i32 cy) -> ChunkForm& {
        auto const cpos = Pos2D(cx, cy);

        std::unique_lock lock(chunks_mutex);
        return std::get<1>(chunks[cpos]);
    }
    
    auto Client::get_global_block_id(i32 wx, i32 wy, i32 wz) -> u32 {
        if (wy < 0 or wy >= Chunk::HEIGHT) return block_registry::get_id("Air");

        auto const cx = i32(std::floor(f32(wx) / Chunk::WIDTH));
        auto const cy = i32(std::floor(f32(wz) / Chunk::WIDTH));
        auto const cpos = Pos2D(cx, cy);

        auto chunk = get_chunk(cx, cy);
        if (not chunk) return block_registry::get_id("Air");

        auto const lx = (wx % Chunk::WIDTH + Chunk::WIDTH) % Chunk::WIDTH;
        auto const lz = (wz % Chunk::WIDTH + Chunk::WIDTH) % Chunk::WIDTH;

		auto const lock = std::shared_lock(chunk->data_mutex);
        return chunk->get_block(Pos3D(u8(lx), u8(wy), u8(lz)));
    }

    auto Client::set_chunk(std::shared_ptr<Chunk>& chunk, i32 cx, i32 cy) -> void {
        auto const cpos = Pos2D(cx, cy);

        auto const lock = std::unique_lock(chunks_mutex);
		std::get<0>(chunks[cpos]) = chunk;
    }

    auto Client::set_global_block_id(u32 block_id, i32 wx, i32 wy, i32 wz) -> void {
        if (wy < 0 or wy >= Chunk::HEIGHT) return;
        if (not world_ptr) send_deque.store({ "Set block", { std::to_string(block_id), std::to_string(wx), std::to_string(wy), std::to_string(wz) } });
        
        auto const cx = i32(std::floor(f32(wx) / Chunk::WIDTH));
        auto const cy = i32(std::floor(f32(wz) / Chunk::WIDTH));
        auto const cpos = Pos2D(cx, cy);

        auto chunk = get_chunk(cx, cy);
        if (not chunk) return;

        auto const lx = (wx % Chunk::WIDTH + Chunk::WIDTH) % Chunk::WIDTH;
        auto const lz = (wz % Chunk::WIDTH + Chunk::WIDTH) % Chunk::WIDTH;

		auto const lock = std::unique_lock(chunk->data_mutex);
        chunk->set_block({ u8(lx), u8(wy), u8(lz) }, block_id);
    }

    auto Client::pause() -> void {
        auto input = Input::get_singleton();
        input->set_mouse_mode(Input::MOUSE_MODE_VISIBLE);
        pausing.store(true, std::memory_order::relaxed);
    }
    auto Client::resume() -> void {
        auto input = Input::get_singleton();
        input->set_mouse_mode(Input::MOUSE_MODE_CAPTURED);
        pausing.store(false, std::memory_order::relaxed);
    }

    auto Client::start_chat() -> void {
        auto input = Input::get_singleton();
        input->set_mouse_mode(Input::MOUSE_MODE_VISIBLE);
        chatting.store(true, std::memory_order::relaxed);
    }

    auto Client::chat(String const msg) -> void {
        if (not world_ptr) send_deque.store({ "Chat", { to_sstring(msg) } });
        else {
            auto const output = world_ptr->chat(to_sstring(msg));
			emit_signal("chat_output", to_gstring(output));
        }

        auto input = Input::get_singleton();
        input->set_mouse_mode(Input::MOUSE_MODE_CAPTURED);
        chatting.store(false, std::memory_order::relaxed);
    }

	auto Client::get_player_position() -> Vector3 {
        return { player_x.load(std::memory_order::relaxed), player_y.load(std::memory_order::relaxed), player_z.load(std::memory_order::relaxed) };
	}

    auto Client::set_seed_and_world_name(i32 seed, String const name) -> void {
        if (world_ptr) world_ptr->set_seed_and_world_name(seed, to_sstring(name));
    }

    auto Client::set_player_name(String const name) -> void {
        if (player_ptr) static_cast<Player*>(player_ptr)->data.name = to_sstring(name);
    }
    
    auto Client::set_simulate_distance(u32 sd) -> void { simulate_distance = sd; }
    auto Client::set_render_distance(u32 rd) -> void { render_distance = rd; }
    auto Client::set_cpu_sleep_time(u32 stc) -> void { cpu_sleep_time = std::chrono::milliseconds(stc); }
    auto Client::set_server_socket(String ip, i32 port) -> void { server_socket = std::tuple(ip, port); }
    
    auto Client::set_zip_world_save(bool zws) -> void {
        if (world_ptr) world_ptr->set_zip_world_save(zws);
    }
    
    void Client::_bind_methods() {
        ADD_SIGNAL(MethodInfo("chat_output", PropertyInfo(Variant::STRING, "line")));
        ClassDB::bind_method(D_METHOD("init"), &Client::_ready);
        ClassDB::bind_method(D_METHOD("init_singleplayer"), &Client::init_singleplayer);
        ClassDB::bind_method(D_METHOD("init_multiplayer"), &Client::init_multiplayer);
        ClassDB::bind_method(D_METHOD("process"), &Client::_process);
        ClassDB::bind_method(D_METHOD("pause_game"), &Client::pause);
        ClassDB::bind_method(D_METHOD("resume_game"), &Client::resume);
        ClassDB::bind_method(D_METHOD("start_chat"), &Client::start_chat);
        ClassDB::bind_method(D_METHOD("chat", "msg"), &Client::chat);
        ClassDB::bind_method(D_METHOD("get_player_position"), &Client::get_player_position);
        ClassDB::bind_method(D_METHOD("set_seed_and_world_name", "seed", "name"), &Client::set_seed_and_world_name);
        ClassDB::bind_method(D_METHOD("set_player_name", "name"), &Client::set_player_name);
        ClassDB::bind_method(D_METHOD("set_simulate_distance", "sd"), &Client::set_simulate_distance);
        ClassDB::bind_method(D_METHOD("set_render_distance", "rd"), &Client::set_render_distance);
        ClassDB::bind_method(D_METHOD("set_cpu_sleep_time", "stc"), &Client::set_cpu_sleep_time);
        ClassDB::bind_method(D_METHOD("set_server_socket", "stc"), &Client::set_server_socket);
        ClassDB::bind_method(D_METHOD("set_zip_world_save", "stc"), &Client::set_zip_world_save);
    }
}
