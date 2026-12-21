export module game.util.serializing;

import std;
import game.world.chunk;

export namespace craftbuild {
	namespace serializing {
		auto serialize_chunk(std::ostream& os, std::shared_ptr<Chunk> const& chunk_ptr, bool zip = false) -> void;
		auto deserialize_chunk(std::istream& is, Chunk& chunk) -> void;
	}
}