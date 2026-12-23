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

#define UCAST(T, v) if (not std::in_range<T>(v)) { throw "literal out of range for " #T; } return T(v)
#define SCAST(T, v) if (v > std::numeric_limits<T>::max() + 1ull) { throw "literal out of range for " #T; } return T(v)

	consteval auto operator"" b  (unsigned long long v) -> i8  { SCAST(i8 , v); }
	consteval auto operator"" w  (unsigned long long v) -> i16 { SCAST(i16, v); }
	consteval auto operator"" dw (unsigned long long v) -> i32 { SCAST(i32, v); }
	consteval auto operator"" qw (unsigned long long v) -> i64 { SCAST(i64, v); }
	consteval auto operator"" ub (unsigned long long v) -> u8  { UCAST(u8 , v); }
	consteval auto operator"" uw (unsigned long long v) -> u16 { UCAST(u16, v); }
	consteval auto operator"" udw(unsigned long long v) -> u32 { UCAST(u32, v); }
	consteval auto operator"" uqw(unsigned long long v) -> u64 { UCAST(u64, v); }

#undef UCAST
#undef SCAST
}