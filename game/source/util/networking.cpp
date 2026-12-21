module;

#include <defs.hpp>

DISABLE_WARNING
#include <godot_cpp/classes/stream_peer_tcp.hpp>
ENABLE_WARNING

module game.util.networking;

import misc.string;
import misc.number;
import game.util.logging;

using namespace std::literals;

// Wire format (integers are u64):
//
//   frame   := payload_len | payload
//   payload := content_len | content | arg_count | (arg_len | arg)*
//
// No end marker and no separator bytes, so content/arguments may hold any byte.

namespace craftbuild {
    constexpr static auto HEADER_SIZE = sizeof(u64);
    constexpr static auto MAX_FRAME_SIZE = 4uz * 1024 * 1024 * 1024; // 4 GB

    static auto write_string(std::ostream& os, std::string_view str) -> void {
        auto const str_size = u64(str.size());
        os.write(reinterpret_cast<char const*>(&str_size), sizeof str_size);
        os.write(str.data(), str.size());
    }

    static auto read_string(std::istream& is, usize limit, std::string& out) -> bool {
        auto len = 0uqw;
        if (not is.read(reinterpret_cast<char*>(&len), sizeof len) or len > limit) return false;

        out.resize(len);
        return bool(is.read(out.data(), len));
    }

    enum class Extract { INCOMPLETE, COMPLETE, INVALID };

    // Pull one complete frame out of the front of `buffer`, if there is one.
    static auto extract_frame(std::string& buffer, std::string& out) -> Extract {
        if (buffer.size() < HEADER_SIZE) return Extract::INCOMPLETE;

        auto len = 0uqw;
        std::memcpy(&len, buffer.data(), sizeof len);

        if (len > MAX_FRAME_SIZE) return Extract::INVALID;
        if (buffer.size() - HEADER_SIZE < len) return Extract::INCOMPLETE;

        out.assign(reinterpret_cast<char const*>(buffer.data()) + HEADER_SIZE, len);
        buffer.erase(buffer.begin(), buffer.begin() + std::ptrdiff_t(HEADER_SIZE + len));
        return Extract::COMPLETE;
    }

    auto Message::swap(Message& other) -> void {
        arguments.swap(other.arguments);
        content.swap(other.content);
    }

    auto SendDeque::prioritize(Message const& message) -> void {
        auto const lock = std::lock_guard(msg_mutex);
        msg.push_front(message);
    }

    auto SendDeque::store(Message const& message) -> void {
        auto const lock = std::lock_guard(msg_mutex);
        msg.push_back(message);
    }

    auto SendDeque::send(StreamPeerTCP& peer) -> void {
        if (peer.get_status() != StreamPeerTCP::STATUS_CONNECTED) return;

        auto message = Message();
        {
            auto const lock = std::lock_guard(msg_mutex);
            if (msg.empty()) return;

            message.swap(msg.front());
            msg.pop_front();
        }

        if (message.content.empty()) return;

        auto oss = std::ostringstream(std::ios::binary);
        write_string(oss, message.content);

        auto const arg_size = u64(message.arguments.size());
        oss.write(reinterpret_cast<char const*>(&arg_size), sizeof arg_size);
        for (auto const& arg : message.arguments) write_string(oss, arg);

        auto const payload = oss.str();

        // frame = 8-byte length + payload, written straight into the byte array
        auto const payload_len = u64(payload.size());
        auto data = PackedByteArray();
        data.resize(i64(HEADER_SIZE + payload.size()));
        std::memcpy(data.ptrw(), &payload_len, HEADER_SIZE);
        std::memcpy(data.ptrw() + HEADER_SIZE, payload.data(), payload.size());

        // put_data blocks until everything is written or the connection fails.
        // On failure the stream may hold a partial frame, so re-queueing would
        // corrupt it; the connection is dead anyway, so just drop the message.
        if (auto const err = peer.put_data(data); err != OK) {
            log<LogType::ERROR>("Failed to send message: {}"f(message.content));
        }
    }

    auto ReceiveQueue::receive(StreamPeerTCP& peer, std::string& out_data) -> ReceiveState {
        // A previous read may already have left a whole frame in the buffer.
        switch (extract_frame(buffer, out_data)) {
        case Extract::COMPLETE: return ReceiveState::COMPLETE;
        case Extract::INVALID:  return ReceiveState::ERROR;
        case Extract::INCOMPLETE: break;
        }

        peer.poll();
        if (peer.get_status() != StreamPeerTCP::STATUS_CONNECTED) return ReceiveState::ERROR;

        auto const available = peer.get_available_bytes();
        if (available <= 0) return ReceiveState::WAITING;

        auto const res = peer.get_partial_data(available);
        if (Error(i32(res[0])) != OK) return ReceiveState::ERROR;

        auto const chunk = PackedByteArray(res[1]);
        auto const read_bytes = usize(chunk.size());
        if (read_bytes == 0) return ReceiveState::WAITING;

        buffer.append(reinterpret_cast<char const*>(chunk.ptr()), read_bytes);

        switch (extract_frame(buffer, out_data)) {
        case Extract::COMPLETE: return ReceiveState::COMPLETE;
        case Extract::INVALID:  return ReceiveState::ERROR;
        case Extract::INCOMPLETE: break;
        }
        return ReceiveState::WAITING;
    }

    // `data` is one payload as produced by receive() (length header already stripped).
    auto ReceiveQueue::parse(std::string_view data) -> Message {
        auto iss = std::istringstream(std::string(data), std::ios::binary);

        auto message = Message();
        if (not read_string(iss, data.size(), message.content) or message.content.empty()) return Message("");

        auto count = 0uqw;
        if (not iss.read(reinterpret_cast<char*>(&count), sizeof count)) return Message("");

        // Each argument needs at least HEADER_SIZE bytes, so this bounds the reserve against bogus counts.
        if (count > data.size() / HEADER_SIZE) return Message("");
        message.arguments.reserve(count);

        for (auto _ : std::views::iota(0uqw, count)) {
            auto arg = ""s;
            if (not read_string(iss, data.size(), arg)) return Message("");
            message.arguments.emplace_back(std::move(arg));
        }

        if (iss.peek() != std::istringstream::traits_type::eof()) {
            log<LogType::WARNING>("There's left-over, the frame might be malformed");
        }

        return message;
    }
}