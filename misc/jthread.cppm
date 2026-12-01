export module misc.jthread;

import std;

template <typename T>
concept JThreadCallable = requires (T t) { t(); };

export class jthread {
	std::thread thread;

public:
	using id = std::thread::id;

	jthread() noexcept = default;
	jthread(jthread const&) = delete;
	jthread(jthread&& other) noexcept : thread(std::move(other.thread)) {}
	jthread(JThreadCallable auto&& func) : thread(std::forward<decltype(func)>(func)) {}
	~jthread() { join(); };

	auto operator=(jthread const&) -> jthread & = delete;
	auto operator=(jthread&& other) noexcept -> jthread& { join(); thread = std::move(other.thread); return *this; }

	auto join() -> void { if (joinable()) thread.join(); }
	auto detach() -> void { if (joinable()) thread.detach(); }
	auto get_id() const noexcept -> std::thread::id { return thread.get_id(); }
	auto joinable() noexcept -> bool { return thread.joinable(); }
	auto swap(jthread& other) noexcept -> void { thread.swap(other.thread); }
};