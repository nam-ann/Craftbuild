module;

#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/classes/file_access.hpp>

module game.util.serializing;

import misc.number;
import misc.string;
import game.util.logging;

using namespace std::literals;
using namespace godot;

// Almost same as networking.cpp

namespace craftbuild {
    auto serializing::serialize_positions(std::ostream& os, std::vector<Pos3D<fsize>> const& pos) -> void {
        auto const size = u64(pos.size());
        os.write(reinterpret_cast<char const*>(&size), sizeof size);
        
        for (auto const& e : pos) {
            auto const p = Pos3D<f64>(e);

            os.write(reinterpret_cast<char const*>(&p.x), sizeof p.x);
            os.write(reinterpret_cast<char const*>(&p.y), sizeof p.y);
            os.write(reinterpret_cast<char const*>(&p.z), sizeof p.z);
        }
    }

    auto serializing::deserialize_positions(std::istream& is, std::vector<Pos3D<fsize>>& pos) -> void {
        auto size = 0uqw;
        is.read(reinterpret_cast<char*>(&size), sizeof size);

        pos.resize(size);
        for (auto& e : pos) {
            auto p = Pos3D<f64>();

            is.read(reinterpret_cast<char*>(&p.x), sizeof p.x);
            is.read(reinterpret_cast<char*>(&p.y), sizeof p.y);
            is.read(reinterpret_cast<char*>(&p.z), sizeof p.z);

            e = p;
        }
    }

    auto serializing::serialize_player(std::ostream& os, PlayerData const& player) -> void {
        auto name_len = u64(player.name.size());

        os.write(reinterpret_cast<char const*>(&name_len), sizeof name_len);
        os.write(reinterpret_cast<char const*>(player.name.data()), name_len);

        os.write(reinterpret_cast<char const*>(&player.hp), sizeof player.hp);
        os.write(reinterpret_cast<char const*>(&player.pos), sizeof player.pos);
        os.write(reinterpret_cast<char const*>(&player.hotbar), sizeof player.hotbar);
        os.write(reinterpret_cast<char const*>(&player.gamemode), sizeof player.gamemode);
        os.write(reinterpret_cast<char const*>(&player.selected_slot), sizeof player.selected_slot);

        serialize_positions(os, player.rotations);
    }

    auto serializing::deserialize_player(std::istream& is, PlayerData& player) -> void {
        auto name_len = 0uqw;

        is.read(reinterpret_cast<char*>(&name_len), sizeof name_len);
        player.name.resize(name_len);

        is.read(reinterpret_cast<char*>(player.name.data()), name_len);
        is.read(reinterpret_cast<char*>(&player.hp), sizeof player.hp);
        is.read(reinterpret_cast<char*>(&player.pos), sizeof player.pos);
        is.read(reinterpret_cast<char*>(&player.hotbar), sizeof player.hotbar);
        is.read(reinterpret_cast<char*>(&player.gamemode), sizeof player.gamemode);
        is.read(reinterpret_cast<char*>(&player.selected_slot), sizeof player.selected_slot);

        deserialize_positions(is, player.rotations);
    }

	auto serializing::serialize_chunk(std::ostream& final_os, std::shared_ptr<Chunk> const& chunk_ptr, bool zip) -> void {
        auto const chunk_exists = chunk_ptr and chunk_ptr->generated.load(std::memory_order::acquire);
        final_os.write(reinterpret_cast<char const*>(&chunk_exists), sizeof chunk_exists);

        if (not chunk_exists) return;

        final_os.write(reinterpret_cast<char const*>(&zip), sizeof zip);
        
        auto oss = std::ostringstream(std::ios::binary);
        auto& os = zip ? oss : final_os;

        auto& chunk = *chunk_ptr;
        auto const data_lock = std::shared_lock(chunk.data_mutex);

        os.write(reinterpret_cast<char const*>(&chunk.blocks), sizeof chunk.blocks);

        os.write(reinterpret_cast<char const*>(&chunk.block_ids_size), sizeof chunk.block_ids_size);
        os.write(reinterpret_cast<char const*>(&chunk.block_ids), sizeof chunk.block_ids);

        auto const id2block_size = u8(chunk.id2block.size());
        os.write(reinterpret_cast<char const*>(&id2block_size), sizeof(u8));
        for (auto const& [global_id, local_id] : chunk.id2block) {
            os.write(reinterpret_cast<char const*>(&global_id), sizeof(u32));
            os.write(reinterpret_cast<char const*>(&local_id), sizeof(u8));
        }

        auto const meta_size = u64(chunk.meta_ids.size());
        os.write(reinterpret_cast<char const*>(&meta_size), sizeof meta_size);
        for (auto const& [pos, meta_storages] : chunk.meta_ids) {
            os.write(reinterpret_cast<char const*>(&pos.x), sizeof pos.x);
            os.write(reinterpret_cast<char const*>(&pos.y), sizeof pos.y);
            os.write(reinterpret_cast<char const*>(&pos.z), sizeof pos.z);

            auto const meta_storages_size = u64(meta_storages.size());
            os.write(reinterpret_cast<char const*>(&meta_storages_size), sizeof meta_storages_size);
            for (auto const& [key, value] : meta_storages) {
                os.write(reinterpret_cast<char const*>(&key), sizeof key);

                auto const data_size = u64(value.size());
                os.write(reinterpret_cast<char const*>(&data_size), sizeof data_size);
                os.write(reinterpret_cast<char const*>(value.data()), data_size);
            }
        }

        auto const tag_size = u64(chunk.tag_ids.size());
        os.write(reinterpret_cast<char const*>(&tag_size), sizeof tag_size);
        for (auto const& [pos, tag_storages] : chunk.tag_ids) {
            os.write(reinterpret_cast<char const*>(&pos.x), sizeof pos.x);
            os.write(reinterpret_cast<char const*>(&pos.y), sizeof pos.y);
            os.write(reinterpret_cast<char const*>(&pos.z), sizeof pos.z);

            auto const tag_storages_size = u64(tag_storages.size());
            os.write(reinterpret_cast<char const*>(&tag_storages_size), sizeof tag_storages_size);
            for (auto key : tag_storages) {
                os.write(reinterpret_cast<char const*>(&key), sizeof key);
            }
        }

        auto extended_block_size = u64(chunk.extended_block_id.size());
        os.write(reinterpret_cast<char const*>(&extended_block_size), sizeof extended_block_size);

        for (auto const& [pos, block_id] : chunk.extended_block_id) {
            os.write(reinterpret_cast<char const*>(&pos.x), sizeof pos.x);
            os.write(reinterpret_cast<char const*>(&pos.y), sizeof pos.y);
            os.write(reinterpret_cast<char const*>(&pos.z), sizeof pos.z);

            os.write(reinterpret_cast<char const*>(&block_id), sizeof block_id);
        }

        if (zip) {
            auto raw_data = oss.str();
            auto uncompressed_size = u32(raw_data.size());

            auto pba = PackedByteArray();
            pba.resize(uncompressed_size);
            std::memcpy(pba.ptrw(), raw_data.data(), uncompressed_size);

            auto compressed_pba = pba.compress(FileAccess::COMPRESSION_ZSTD);

            auto final_payload = ""s;
            final_payload.resize(sizeof uncompressed_size + compressed_pba.size());

            std::memcpy(final_payload.data(), &uncompressed_size, sizeof uncompressed_size);
            std::memcpy(final_payload.data() + sizeof uncompressed_size, compressed_pba.ptr(), compressed_pba.size());

            auto payload_size = u64(final_payload.size());

            final_os.write(reinterpret_cast<char const*>(&payload_size), sizeof payload_size);
            final_os.write(final_payload.data(), payload_size);
        }
	}

    auto serializing::deserialize_chunk(std::istream& first_is, Chunk& chunk) -> void {
        auto chunk_exists = false;
        first_is.read(reinterpret_cast<char*>(&chunk_exists), sizeof chunk_exists);

        if (not chunk_exists) return;

        auto zip = false;
        first_is.read(reinterpret_cast<char*>(&zip), sizeof zip);

        auto iss = std::istringstream(std::ios::binary);

        if (zip) {
            auto payload = ""s;
            auto payload_size = 0uqw;

            first_is.read(reinterpret_cast<char*>(&payload_size), sizeof payload_size);
            payload.resize(payload_size);

            first_is.read(payload.data(), payload_size);

            auto uncompressed_size = 0u;
            std::memcpy(&uncompressed_size, payload.data(), sizeof(u32));

            auto const compressed_size = u64(payload.size() - sizeof(u32));
            auto compressed_pba = PackedByteArray();
            compressed_pba.resize(compressed_size);
            std::memcpy(compressed_pba.ptrw(), payload.data() + sizeof(u32), compressed_size);

            auto const decompressed_pba = compressed_pba.decompress(uncompressed_size, FileAccess::COMPRESSION_ZSTD);

            if (decompressed_pba.is_empty() and uncompressed_size > 0) {
                log<LogType::ERROR>("Failed to decompress chunk data. Packet might be corrupted");
                return;
            }

            auto const data = std::string(reinterpret_cast<char const*>(decompressed_pba.ptr()), decompressed_pba.size());
            iss = std::istringstream(data, std::ios::binary);
        }

        auto& is = zip ? iss : first_is;

        auto const data_lock = std::unique_lock(chunk.data_mutex);
        chunk.clear();

        is.read(reinterpret_cast<char*>(&chunk.blocks), sizeof chunk.blocks);

        is.read(reinterpret_cast<char*>(&chunk.block_ids_size), sizeof chunk.block_ids_size);
        is.read(reinterpret_cast<char*>(&chunk.block_ids), sizeof chunk.block_ids);

        auto id2block_size = 0ub;
        is.read(reinterpret_cast<char*>(&id2block_size), sizeof id2block_size);
        chunk.id2block.reserve(id2block_size);
        for (auto j : std::views::iota(0ub, id2block_size)) {
            auto global_id = 0u;
            is.read(reinterpret_cast<char*>(&global_id), sizeof global_id);
            is.read(reinterpret_cast<char*>(&chunk.id2block[global_id]), sizeof chunk.id2block[global_id]);
        }

        auto meta_size = 0uqw;
        is.read(reinterpret_cast<char*>(&meta_size), sizeof meta_size);
        for (auto j : std::views::iota(0uqw, meta_size)) {
            auto pos = Pos3D<u8>();

            is.read(reinterpret_cast<char*>(&pos.x), sizeof pos.x);
            is.read(reinterpret_cast<char*>(&pos.y), sizeof pos.y);
            is.read(reinterpret_cast<char*>(&pos.z), sizeof pos.z);

            auto& meta_storages = chunk.meta_ids[pos];

            auto meta_storages_size = 0uqw;
            is.read(reinterpret_cast<char*>(&meta_storages_size), sizeof meta_storages_size);
            for (auto k : std::views::iota(0uqw, meta_storages_size)) {
                auto key = 0u;
                is.read(reinterpret_cast<char*>(&key), sizeof key);

                auto& value = meta_storages[key];

                auto data_size = 0uqw;
                is.read(reinterpret_cast<char*>(&data_size), sizeof data_size);
                value.resize(data_size);
                is.read(reinterpret_cast<char*>(value.data()), data_size);
            }
        }

        auto tag_size = 0uqw;
        is.read(reinterpret_cast<char*>(&tag_size), sizeof tag_size);
        for (auto j : std::views::iota(0uqw, tag_size)) {
            auto pos = Pos3D<u8>();

            is.read(reinterpret_cast<char*>(&pos.x), sizeof pos.x);
            is.read(reinterpret_cast<char*>(&pos.y), sizeof pos.y);
            is.read(reinterpret_cast<char*>(&pos.z), sizeof pos.z);

            auto& tag_storages = chunk.tag_ids[pos];

            auto tag_storages_size = 0uqw;
            is.read(reinterpret_cast<char*>(&tag_storages_size), sizeof tag_storages_size);
            for (auto k : std::views::iota(0uqw, tag_storages_size)) {
                auto key = 0udw;
                is.read(reinterpret_cast<char*>(&key), sizeof key);
                tag_storages.insert(key);
            }
        }

        auto extended_block_size = 0uqw;
        is.read(reinterpret_cast<char*>(&extended_block_size), sizeof extended_block_size);

        for (auto j : std::views::iota(0uqw, extended_block_size)) {
            auto pos = Pos3D<u8>();

            is.read(reinterpret_cast<char*>(&pos.x), sizeof pos.x);
            is.read(reinterpret_cast<char*>(&pos.y), sizeof pos.y);
            is.read(reinterpret_cast<char*>(&pos.z), sizeof pos.z);

            is.read(reinterpret_cast<char*>(&chunk.extended_block_id[pos]), sizeof chunk.extended_block_id[pos]);
        }

        chunk.chunk_version = 1;
        chunk.generated.store(true, std::memory_order::release);
        chunk.dirty.store(true, std::memory_order::release);
    }
}