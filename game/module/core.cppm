module;

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/wrapped.hpp>
#include <godot_cpp/core/defs.hpp>
#include <godot_cpp/core/math_defs.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector3.hpp>
#include <godot_cpp/variant/vector3i.hpp>

export module game.core;

import std;

import misc.pos;
import misc.string;
import misc.number;

using namespace godot;

export namespace craftbuild {
    using fsize = godot::real_t;

    consteval auto operator"" fz(long double value) { return fsize(value); }

    inline constexpr auto VERSION = "26.8"fs;
    inline constexpr auto FULL_VERSION = "indev " + VERSION;

    inline auto craftbuild_debug = true;
    inline auto log_verbose = true;
    inline auto colored_log = true;

    inline auto simulate_distance = 8udw;
    inline auto render_distance = 32udw;
    inline auto cpu_sleep_time = std::chrono::milliseconds(180udw);

    inline constexpr auto MATH_PI = 3.1415926535897932384626433833fz;
    inline constexpr auto MATH_TAU = 6.2831853071795864769252867666fz;
    inline constexpr auto MAXIMUM_CAMERA_ANGLE = 2.001fz;

    inline constexpr auto SUN_YAW = -0.75fz;
    inline constexpr auto SUN_ANGLE_STEP = 0.002fz;

    auto to_gstring(std::string_view s) -> String { return String::utf8(s.data(), s.size()); }
    auto to_sstring(String const& s) -> std::string { auto const cs = s.utf8(); return std::string(cs.get_data(), cs.length()); }
    
    auto get_lod(Pos2D<i32> const& chunk_pos, Pos2D<i32> const& center) -> u8 {
        auto const distance = std::max(std::abs(chunk_pos.x - center.x), std::abs(chunk_pos.y - center.y));

        if (distance <= 16) return 1;
        if (distance <= 32) return 2;
		if (distance <= 64) return 4;
        return 8;
    }
}

template <typename T>
struct std::hash<Ref<T>> final {
    usize operator()(Ref<T> const& value) const { return usize(*value); }
};

template <typename CharT>
struct std::formatter<CharStringT<CharT>, CharT> : formatter<basic_string_view<CharT>, CharT> {
    auto format(CharStringT<CharT> const& str, auto& ctx) const {
        auto const sv = basic_string_view<CharT>(str.get_data(), str.length());
        return formatter<basic_string_view<CharT>, CharT>::format(sv, ctx);
    }
};

template <>
struct std::formatter<Vector3> : formatter<string_view> {
    auto format(Vector3 const& v, auto& ctx) const {
        return formatter<string_view>::format("({} {} {})"f(v.x, v.y, v.z), ctx);
    }
};

template <>
struct std::formatter<Vector3i> : formatter<string_view> {
    auto format(Vector3i const& v, auto& ctx) const {
        return formatter<string_view>::format("({} {} {})"f(v.x, v.y, v.z), ctx);
    }
};