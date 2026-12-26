export module game.world.player;

import misc.pos;
import misc.string;
import misc.number;
import game.core;

export namespace craftbuild {
    enum class Gamemode : u8 { SURVIVAL, CREATIVE, ADVENTURE, SPECTATOR };

    struct PlayerData final {
        std::string name;
        Pos3D<fsize> pos;

        inline static constexpr auto HOTBAR_SIZE = 9ub;
        std::array<u32, HOTBAR_SIZE> hotbar = { 0, 0, 0, 0, 0, 0, 0, 0, 0 };
        u8 selected_slot = 0;
        std::unordered_map<std::string, i32> inventory;
        i8 hp = 20;

        Gamemode gamemode = Gamemode::SURVIVAL;
        std::vector<Pos3D<fsize>> rotations;
    };
}