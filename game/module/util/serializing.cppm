export module game.util.serializing;

import std;

import misc.pos;
import game.core;
import game.world.chunk;

export namespace craftbuild {
	namespace serializing {
		auto serialize_positions(std::ostream& os, std::vector<Pos3D<fsize>> const& vec) -> void;
		auto deserialize_positions(std::istream& is, std::vector<Pos3D<fsize>>& vec) -> void;

		auto serialize_chunk(std::ostream& os, std::shared_ptr<Chunk> const& chunk_ptr, bool zip = false) -> void;
		auto deserialize_chunk(std::istream& is, Chunk& chunk) -> void;
	}
}