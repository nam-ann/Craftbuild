export module misc.method;

import std;

export template <class T, class Signature>
class method;

template <class T, typename R, typename... Args>
class method<T, R(Args...)> final {
	using U = std::remove_reference_t<T>;

	U* instance;
	R(U::* func)(Args...);

public:
	constexpr method() noexcept = delete;
	constexpr method(U& instance, R(U::* func)(Args...)) noexcept : instance(&instance), func(func) {}
	constexpr method(method const&) noexcept = default;
	constexpr method(method&&) noexcept = default;
	~method() noexcept = default;

	auto operator=(method const&) noexcept -> method& = default;
	auto operator=(method&&) noexcept -> method& = default;

	auto operator()(Args... args) const -> R {
		// instance may not be null, func should always be valid
		return (instance->*func)(std::forward<Args>(args)...);
	}

	auto swap(method& other) noexcept -> void {
		std::swap(instance, other.instance);
		std::swap(func, other.func);
	}
};

export template <class T, typename R, typename... Args>
method(T&, R(T::*)(Args...)) -> method<T, R(Args...)>;