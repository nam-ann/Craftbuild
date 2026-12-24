module;

#include <godot_cpp/variant/color.hpp>

export module misc.rgba;

import std;

import misc.string;
import misc.number;

using namespace godot;

export struct RGBA final {
    f32 r, g, b, a;

    inline constexpr RGBA() noexcept = default;
    inline constexpr RGBA(RGBA const&) noexcept = default;
    inline constexpr RGBA(f32 r, f32 g, f32 b, f32 a = 1.0f) : r(r), g(g), b(b), a(a) {}
    inline RGBA(Color const& color) noexcept : r(color.r), g(color.g), b(color.b), a(color.a) {}

#define def_operator(op) inline constexpr auto operator op##=(RGBA const& other) -> RGBA& { r op##= other.r, g op##= other.g, b op##= other.b, a op##= other.a; return *this; }

    def_operator(+);
    def_operator(-);
    def_operator(*);
    def_operator(/);

#undef def_operator
#define def_operator(op) inline constexpr auto operator op(RGBA const& other) const -> RGBA { return RGBA(*this) op##= other; }

    def_operator(+);
    def_operator(-);
    def_operator(*);
    def_operator(/);

#undef def_operator

    inline constexpr auto lerp(RGBA const& other, f32 weight) const noexcept -> RGBA {
        auto result = RGBA();

        result.r = std::lerp(r, other.r, weight);
        result.g = std::lerp(g, other.g, weight);
        result.b = std::lerp(b, other.b, weight);
        result.a = std::lerp(a, other.a, weight);

        return result;
    }

    inline operator Color() const noexcept { return Color(r, g, b, a); }

    inline constexpr auto operator[](u8 i) noexcept -> f32* {
        switch (i) {
        case 0: return &r;
        case 1: return &g;
        case 2: return &b;
        case 3: return &a;
        default: return nullptr;
        }
    }

    inline constexpr auto operator[](u8 i) const noexcept -> f32 const* {
        switch (i) {
        case 0: return &r;
        case 1: return &g;
        case 2: return &b;
        case 3: return &a;
        default: return nullptr;
        }
    }

    inline constexpr auto operator==(RGBA const&) const noexcept -> bool = default;
};


template <>
struct std::hash<RGBA> final {
    auto operator()(RGBA const& rgba) const noexcept -> usize {
        return hash<f32>()(rgba.r) ^ (hash<f32>()(rgba.g) << 32) ^ (hash<f32>()(rgba.b) << 16) ^ (hash<f32>()(rgba.a) << 8);
    }
};

template <>
struct std::formatter<RGBA> final : formatter<string> {
    auto format(RGBA const& rgba, auto& ctx) const {
        return formatter<string>::format("({}, {}, {}, {})"f(rgba.r, rgba.g, rgba.b, rgba.a), ctx);
    }
};