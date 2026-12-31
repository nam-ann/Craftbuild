module;

#include <godot_cpp/core/math.hpp>

module game.command;

import misc.pos;
import misc.string;
import game.util.logging;
import game.world;
import game.world.chunk;
import game.world.block;
import game.world.environment;

using namespace std::literals;
using namespace godot;

namespace craftbuild {
    static inline auto trim(std::string_view str) {
        auto const first = str.find_first_not_of(" \t\n\r");
        if (first == std::string::npos) return ""sv;

        auto const last = str.find_last_not_of(" \t\n\r");
        return str.substr(first, last - first + 1);
    }

    static inline auto tokenize(std::string_view input) -> std::vector<std::string> {
        auto tokens = std::vector<std::string>{};
        auto current_token = ""s;
        bool in_quotes = false;

        for (auto c : input) {
            switch (c) {
            case '\'':
            case '"':
                in_quotes = not in_quotes;

                if (not current_token.empty()) {
                    tokens.emplace_back(std::move(current_token));
                    current_token.clear();
                }
                break;

            case ' ':
                if (in_quotes) current_token += ' ';
                else if (not current_token.empty()) {
                    tokens.emplace_back(std::move(current_token));
                    current_token.clear();
                }
                break;

            default: current_token += c; break;
            }
        }

        if (not current_token.empty()) tokens.emplace_back(std::move(current_token));

        return tokens;
    }

	auto CommandInterpreter::is_valid_coordinate(i64 x, i64 y, i64 z) -> bool {
        return -x <= World::RANGE and x <= World::RANGE and y >= 0 and y <= Chunk::HEIGHT and -z <= World::RANGE and z <= World::RANGE;
    }

    auto CommandInterpreter::execute_command(std::string_view command_line) -> std::string {
        auto const cmd = trim(command_line);
        if (cmd.empty()) return "";

        auto const parts = tokenize(cmd);
        if (parts.empty()) return "";

        if (parts[0] == "set_block") return execute_set_block(parts);
        else if (parts[0] == "fill") return execute_fill(parts);
        else if (parts[0] == "give") return execute_give(parts);
        else if (parts[0] == "time") return execute_time(parts);
        else if (parts[0] == "slot") return execute_slot(parts);
        else if (parts[0] == "gamemode") return execute_gamemode(parts);
        else {
            auto const output ="Invalid command: {}"f(parts[0]);
            log<LogType::ERROR>(output);
            return output;
        }
    }

    auto CommandInterpreter::execute_set_block(std::vector<std::string> const& args) -> std::string {
        if (not world_ptr) return "";

        auto const world = static_cast<World*>(world_ptr);
        auto output = ""s;

        if (args.size() < 5) {
            output = "Must fill atleast (x y z block_type)";
            log<LogType::ERROR>(output);
            return output;
        }

        try {
            auto const x = std::stoi(args[1]);
            auto const y = std::stoi(args[2]);
            auto const z = std::stoi(args[3]);
            auto const& block_type = args[4];

            if (not is_valid_coordinate(x, y, z)) {
                output = "{} outs of bounds"f(Pos3D(x, y, z));
                log<LogType::ERROR>(output);
                return output;
            }

            if (not block_registry::has_block(block_type)) {
                output = "Invalid block: '{}'"f(block_type);
                log<LogType::ERROR>(output);
                return output;
            }

            world->set_global_block_id(block_registry::get_id(block_type), x, y, z);
            output = "Set block {} at {}"f(block_type, Pos3D(x, y, z));
            log<LogType::INFO>(output);
        }
        catch (std::exception const&) {
            output = "Invalid command arguments";
            log<LogType::ERROR>(output);
        }

        return output;
    }

    auto CommandInterpreter::execute_fill(std::vector<std::string> const& args) -> std::string {
        if (not world_ptr) return "";

        auto const world = static_cast<World*>(world_ptr);
        auto output = ""s;

        if (args.size() < 8) {
            output = "Must fill atleast (x1 y1 z1 x2 y2 z2 block_type)";
            log<LogType::ERROR>(output);
            return output;
        }

        try {
            auto const x1 = std::stoi(args[1]);
            auto const y1 = std::stoi(args[2]);
            auto const z1 = std::stoi(args[3]);
            auto const x2 = std::stoi(args[4]);
            auto const y2 = std::stoi(args[5]);
            auto const z2 = std::stoi(args[6]);
            auto const& block_type = args[7];

            if (not block_registry::has_block(block_type)) {
                output = "Invalid block: '{}'"f(block_type);
                log<LogType::ERROR>(output);
                return output;
            }

            auto const min_x = std::min(x1, x2);
            auto const max_x = std::max(x1, x2);
            auto const min_y = std::min(y1, y2);
            auto const max_y = std::max(y1, y2);
            auto const min_z = std::min(z1, z2);
            auto const max_z = std::max(z1, z2);

            if (not is_valid_coordinate(min_x, min_y, min_z) or not is_valid_coordinate(max_x, max_y, max_z)) {
                output = "{} or {}outs of bounds"f(Pos3D(min_x, min_y, min_z), Pos3D(max_x, max_y, max_z));
                log<LogType::ERROR>(output);
                return output;
            }

            auto block_count = 0;
            for (auto x : std::views::iota(min_x, max_x)) {
                for (auto y : std::views::iota(min_y, max_y)) {
                    for (auto z : std::views::iota(min_z, max_z)) {
                        world->set_global_block_id(block_registry::get_id(block_type), x, y, z);
                        block_count++;
                    }
                }
            }

            output = "Filled {} blocks {} from {} to {}"f(block_count, block_type, Pos3D(min_x, min_y, min_z), Pos3D(max_x, max_y, max_z));
            log<LogType::INFO>(output);
        }
        catch (std::exception const&) {
            output = "Invalid command arguments";
            log<LogType::ERROR>(output);
        }

        return output;
    }

    auto CommandInterpreter::execute_give(std::vector<std::string> const& args) -> std::string {
        if (not world_ptr) return "";

        auto const world = static_cast<World*>(world_ptr);
        auto output = ""s;

        if (args.size() < 3) {
            output = "Must fill atleast (player_name item_name)";
            log<LogType::ERROR>(output);
            return output;
        }

        auto amount = 1ll;
        if (args.size() >= 4) {
            try {
                amount = std::stoi(args[3]);
                if (amount <= 0) {
                    output = "Amount cannot be negative";
                    log<LogType::ERROR>(output);
                    return output;
                }
                if (amount > 64) {
                    output = "Maximum for a stack is 64";
                    log<LogType::WARNING>(output);
                }
            }
            catch (std::exception const&) {
                output = "Invalid command arguments";
                log<LogType::ERROR>(output);
                return output;
            }
        }

        if (not block_registry::has_block(args[2])) {
            output = "Invalid block: '{}'"f(args[2]);
            log<LogType::ERROR>(output);
            return output;
        }

        auto& player = world->players[args[1]];
        player.hotbar[player.selected_slot] = block_registry::get_id(args[2]);

        output = "Gave {} {} {} (s)"f(args[1], amount, args[2]);
        log<LogType::INFO>(output);
        return output;
    }

    auto CommandInterpreter::execute_time(std::vector<std::string> const& args) -> std::string {
        if (not world_ptr) return "";

        auto const world = static_cast<World*>(world_ptr);
        auto& sun = world->sun;
        auto output = ""s;
        
        if (args.size() < 3) {
            output = "Must fill atleast (what when)";
            log<LogType::ERROR>(output);
            return output;
        }

        if (args[1] == "set") {
            try {
                sun.day_angle = std::stof(args[2]);
            }
            catch (std::exception const&) {
                if (args[2] == "morning")        sun.day_angle = 2.78f;
                else if (args[2] == "day")       sun.day_angle = 3.14f;
                else if (args[2] == "noon")      sun.day_angle = 4.20f;
                else if (args[2] == "afternoon") sun.day_angle = 5.20f;
                else if (args[2] == "night")     sun.day_angle = 0.0f;
                else if (args[2] == "midnight")  sun.day_angle = 1.20f;
                else {
                    output = "Invalid date time";
                    log<LogType::ERROR>(output);
                    return output;
                }
            }

            auto const snapped = f32(Math::snapped(sun.day_angle, SUN_ANGLE_STEP));
            if (snapped != sun.applied_angle) sun.applied_angle = snapped;

            output = "Set time to {}"f(args[2]);
        }
        else {
            output = "Invalid command arguments";
            log<LogType::ERROR>(output);
            return output;
        }

        log<LogType::INFO>(output);
        return output;
    }

    auto CommandInterpreter::execute_slot(std::vector<std::string> const& args) -> std::string {
        if (not world_ptr) return "";

        auto const world = static_cast<World*>(world_ptr);
        auto output = ""s;

        if (args.size() < 3) {
            output = "Must fill atleast (player_name slot)";
            log<LogType::ERROR>(output);
            return output;
        }

        auto& player = world->players[args[1]];

        try {
            player.selected_slot = std::stoi(args[2]) % PlayerData::HOTBAR_SIZE;
        }
        catch (std::exception const&) {
            output = "Invalid slot";
            log<LogType::ERROR>(output);
            return output;
        }

        auto const block = block_registry::get_name(player.hotbar[player.selected_slot]);

        output = "Selected slot {}: {}"f(player.selected_slot, block);
        log<LogType::INFO>(output);

        return output;
    }

    auto CommandInterpreter::execute_gamemode(std::vector<std::string> const& args) -> std::string {
        if (not world_ptr) return "";

        auto const world = static_cast<World*>(world_ptr);
        auto output = ""s;

        if (args.size() < 3) {
            output = "Must fill atleast (player_name gamemode)";
            log<LogType::ERROR>(output);
            return output;
        }

        auto& player = world->players[args[1]];

        try {
            player.gamemode = Gamemode(std::stoi(args[2]) % 4);
        }
        catch (std::exception const&) {
            if (args[2] == "creative")       player.gamemode = Gamemode::CREATIVE;
            else if (args[2] == "survival")  player.gamemode = Gamemode::SURVIVAL;
            else if (args[2] == "adventure") player.gamemode = Gamemode::ADVENTURE;
            else if (args[2] == "spectator") player.gamemode = Gamemode::SPECTATOR;
            else {
                output = "Invalid gamemode";
                log<LogType::ERROR>(output);
                return output;
            }
        }

        output = "Changed gamemode to {}"f(args[2]);

        log<LogType::INFO>(output);
        return output;
    }
}