module game.util.serializing;

namespace craftbuild {
	auto serializing::serialize_chunk(std::ostream& os, std::shared_ptr<Chunk> const& chunk_ptr) -> void {
        auto const chunk_exists = chunk_ptr and chunk_ptr->generated.load(std::memory_order::acquire);
        os.write(reinterpret_cast<char const*>(&chunk_exists), sizeof chunk_exists);

        if (not chunk_exists) return;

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
	}

    auto serializing::deserialize_chunk(std::istream& is, Chunk& chunk) -> void {
        bool chunk_exists = true;
        is.read(reinterpret_cast<char*>(&chunk_exists), sizeof chunk_exists);

        if (not chunk_exists) return;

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
                u32 key = 0;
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

        is.read(reinterpret_cast<char*>(&chunk.chunk_version), sizeof chunk.chunk_version);

        chunk.chunk_version = 1;
        chunk.generated.store(true, std::memory_order::release);
        chunk.dirty.store(true, std::memory_order::release);
    }
}