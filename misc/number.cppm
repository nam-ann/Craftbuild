export module misc.number;

import std;

export {
	using i8 = std::int8_t;
	using i16 = std::int16_t;
	using i32 = std::int32_t;
	using i64 = std::int64_t;
	using u8 = std::uint8_t;
	using u16 = std::uint16_t;
	using u32 = std::uint32_t;
	using u64 = std::uint64_t;
	using f32 = float;
	using f64 = double;
	using usize = std::size_t;

#define CAST(T, v) if (not std::in_range<T>(v)) { throw "literal out of range for " #v; } return T(v)

	consteval auto operator"" b  (unsigned long long v) -> i8  { CAST(i8 , v); }
	consteval auto operator"" w  (unsigned long long v) -> i16 { CAST(i16, v); }
	consteval auto operator"" dw (unsigned long long v) -> i32 { CAST(i32, v); }
	consteval auto operator"" qw (unsigned long long v) -> i64 { CAST(i64, v); }
	consteval auto operator"" ub (unsigned long long v) -> u8  { CAST(u8 , v); }
	consteval auto operator"" uw (unsigned long long v) -> u16 { CAST(u16, v); }
	consteval auto operator"" udw(unsigned long long v) -> u32 { CAST(u32, v); }
	consteval auto operator"" uqw(unsigned long long v) -> u64 { CAST(u64, v); }

#undef CAST
}