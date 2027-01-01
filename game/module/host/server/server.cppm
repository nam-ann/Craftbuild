module;

#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/tcp_server.hpp>
#include <godot_cpp/classes/fast_noise_lite.hpp>
#include <godot_cpp/classes/stream_peer_tcp.hpp>

export module game.host.server;

import std;

import misc.pos;
import misc.number;
import misc.jthread;
import game.core;
import game.world;
import game.util.networking;

using namespace godot;

export namespace craftbuild {
    struct Client final {
        ReceiveQueue receive_queue;
        SendDeque send_deque;
        std::string name;
        std::string ip_addr;
    };

    class Server final : public Node {
        GDCLASS(Server, Node)

        std::stop_source stop_src;

        Ref<TCPServer> tcp_server;
        World server;
        std::unordered_map<Ref<StreamPeerTCP>, Client> clients;

        std::condition_variable loop_cv;
        mutable std::mutex loop_mutex;

        jthread log_thread;
        jthread scheduler_thread;

    public:
        auto _ready() -> void override;
        auto _process(f64 delta) -> void override;
        auto _exit_tree() -> void override;

        auto start_log_thread() -> void;
		auto start_scheduler_thread() -> void;

		static auto _bind_methods() -> void {}
    };
}