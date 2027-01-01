module;

#include <godot_cpp/classes/marshalls.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/fast_noise_lite.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>

module game.host.server;

import misc.string;
import game.util.logging;
import game.util.serializing;
import game.host.init;
import game.world.block;
import game.world.chunk;
import game.world.block.redstone;
import game.world.block.block_data;
import game.world.block.normal_blocks;
import game.world.generation.cave;
import game.world.generation.biome;

using namespace std::literals;

namespace craftbuild {
    auto Server::_ready() -> void {
        start_log_thread();
        init_game();

        tcp_server.instantiate();
        auto const err = tcp_server->listen(8888);

        if (err != OK) {
            log<LogType::ERROR>("Failed to start TCP Server on port 8888");
            return;
        }

        start_scheduler_thread();

        log<LogType::INFO>("TCP Server listening on port 8888...");
    }

    auto Server::_process(f64 delta) -> void {
        server.process(delta);

        if (tcp_server.is_valid() and tcp_server->is_connection_available()) {
            auto client_peer = tcp_server->take_connection();
            if (client_peer.is_valid()) {
                client_peer->set_no_delay(true);
                clients[client_peer].ip_addr = "{}:{}"f(client_peer->get_connected_host().utf8(), client_peer->get_connected_port());
                log<LogType::INFO>("Accepted client: {}"f(clients[client_peer].ip_addr));
            }
        }

        auto disconnected_clients = std::vector<Ref<StreamPeerTCP>>{};
        for (auto& [client_peer, client] : clients) {
            auto buffer = ""s;
            const auto recv_state = client.receive_queue.receive(**client_peer, buffer);

            if (recv_state == ReceiveState::WAITING) continue;
            if (recv_state == ReceiveState::ERROR) {
                log<LogType::WARNING>("Lost connect to client: {}"f(client.ip_addr));

                server.disconnect(client.name);
                disconnected_clients.push_back(client_peer);
                continue;
            }

            auto const message = ReceiveQueue::parse(buffer);
            if (message.content.empty()) continue;

            try {
                if (message.content == "Connect") {
                    auto const& name = message.arguments[0];

                    server.connect(name);
                    client.name = name;

                    const auto player_pos = server.players[client.name].pos;
                    client.send_deque.store({ "Connected", { std::to_string(player_pos.x), std::to_string(player_pos.y), std::to_string(player_pos.z), std::string(VERSION) } });
                }
                else if (message.content == "Chat") {
                    auto const response = server.chat(message.arguments[0]);
                    client.send_deque.store({ "Chat response", { response } });
                }
                else if (message.content == "Get chunk version") {
                    auto const cx = std::stoi(message.arguments[0]);
                    auto const cy = std::stoi(message.arguments[1]);

                    if (auto chunk_ptr = server.get_chunk(cx, cy)) client.send_deque.store({ "Chunk version", { std::to_string(chunk_ptr->chunk_version), message.arguments[0], message.arguments[1]} });
                    else client.send_deque.store({ "Chunk not ready", { message.arguments[0], message.arguments[1] } });
                }
                else if (message.content == "Get chunk data") {
                    auto const cx = std::stoi(message.arguments[0]);
                    auto const cy = std::stoi(message.arguments[1]);

                    auto chunk_ptr = server.get_chunk(cx, cy);
                    if (chunk_ptr and chunk_ptr->generated.load(std::memory_order::acquire)) {
                        auto const world_data = server.serialize_chunk(cx, cy);
                        client.send_deque.store({ "Chunk data", { world_data, message.arguments[0], message.arguments[1] } });
                    }
                    else client.send_deque.store({ "Chunk not ready", { message.arguments[0], message.arguments[1] } });
                }
                else if (message.content == "Set block") {
                    server.set_global_block_id(std::stoi(message.arguments[0]), std::stoi(message.arguments[1]), std::stoi(message.arguments[2]), std::stoi(message.arguments[3]));
                    client.send_deque.store({ "Block set" });
                }
                else if (message.content == "Get players data") {
                    auto const players_data = server.serialize_players();
                    client.send_deque.store({ "Players data", { players_data } });
                }
                else if (message.content == "Update player pos") {
                    auto const pos = Pos3D{
                        fsize(std::stod(message.arguments[1])),
                        fsize(std::stod(message.arguments[2])),
                        fsize(std::stod(message.arguments[3]))
                    };

                    server.update_pos(message.arguments[0], pos);
                    client.send_deque.store({ "Updated" });
                }
                else if (message.content == "Update player rotations") {
                    auto iss = std::istringstream(message.arguments[1], std::ios::binary);

                    auto rot = std::vector<Pos3D<fsize>>{};
                    serializing::deserialize_positions(iss, rot);

                    server.update_rot(message.arguments[0], rot);
                    client.send_deque.store({ "Updated" });
                }
                else if (message.content == "Get time") {
                    client.send_deque.store({ "Time", { std::to_string(server.sun.day_angle), std::to_string(server.sun.day_speed), std::to_string(server.sun.applied_angle) }});
                }
                else client.send_deque.store({ "Invalid message content", { message.content } });
            }
            catch (std::exception const& e) {
                log<LogType::ERROR>("Error processing message: {} - {}"f(message.content, e.what()));
                client.send_deque.store({ "Error", { e.what() } });
            }

            client.send_deque.send(**client_peer);
        }

        for (auto const& client : disconnected_clients) {
            client->disconnect_from_host();
            clients.erase(client);
        }

        LogQueue::flush();
    }

    void Server::_exit_tree() {
        if (tcp_server.is_valid() and tcp_server->is_listening()) tcp_server->stop();

        for (auto& [client_peer, client] : clients) {
            if (not client_peer.is_valid()) continue;
            client_peer->disconnect_from_host();
        }

        clients.clear();
        stop_src.request_stop();
    }

    auto Server::start_log_thread() -> void {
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

	auto Server::start_scheduler_thread() -> void {
		if (scheduler_thread.joinable()) return;

		auto worker = [this, st = stop_src.get_token()] {
			thread_registry::register_thread("Scheduler");
			log<LogType::INFO>("Scheduler thread started");

			while (not st.stop_requested()) {
                if (auto lock1 = std::shared_lock(server.players_mutex); server.online_players.empty()) {
                    lock1.unlock();

                    auto lock2 = std::unique_lock(loop_mutex);
                    loop_cv.wait_for(lock2, 500ms);

                    continue;
                };

                server.schedule();

                auto lock = std::unique_lock(loop_mutex);
                loop_cv.wait_for(lock, cpu_sleep_time);
			}
	    };

		scheduler_thread = jthread(worker);
	}
}