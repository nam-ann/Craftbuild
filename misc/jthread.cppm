export module misc.jthread;

import std;

template <typename T>
concept JThreadCallable = requires (T t) { t(); };

export class jthread {
	std::thread thread;

public:
	using id = std::thread::id;

	jthread(JThreadCallable auto&& func) : thread(std::forward<decltype(func)>(func)) {}
	~jthread() { join(); };

	auto join() -> void { if (thread.joinable()) thread.join(); }
	auto detach() -> void { if (thread.joinable()) thread.detach(); }
	auto get_id() const noexcept -> std::thread::id { return thread.get_id(); }

	auto swap(jthread& other) noexcept -> void { thread.swap(other.thread); }
};