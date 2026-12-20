export module game.util.logging;

import std;

import misc.number;
import game.core;

using namespace godot;

export namespace craftbuild {
    struct LogQueue final {
        inline static std::string file_queue;
        inline static std::mutex log_mutex;

        static auto store(std::string_view log, std::string_view file_log) -> void;
        static auto flush() -> void;
    };

    enum class LogType : u8 {
        NORMAL,
        VERBOSE,
        INFO,
        WARNING,
        ERROR
    };

    template <LogType LOG_TYPE>
    auto log(std::string_view message, std::source_location __loc__ = std::source_location::current()) -> void;
}