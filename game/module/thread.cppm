export module game.thread;

import std;

import misc.string;
import misc.number;
import misc.jthread;

export namespace craftbuild {
	namespace thread_registry {
		inline std::unordered_map<jthread::id, std::string> threads;
		inline std::mutex threads_mutex;

        auto register_thread(std::string_view thread_name) -> void;
        auto get_name(jthread::id const& thread_id) -> std::string;
	};

    template <typename T>
    concept ThreadPoolCallable = requires (T t, usize i) { t(i); };

    class ThreadPool final {
        std::condition_variable cv;
        std::stop_source src;
        mutable std::mutex mutex;

        std::vector<jthread> workers;
        std::queue<std::function<void(usize)>> tasks;

    public:
        ThreadPool(usize n);
        ~ThreadPool();

        auto enqueue(ThreadPoolCallable auto&& f) -> void {
            {
                auto lock = std::lock_guard(mutex);
                tasks.emplace(std::forward<decltype(f)>(f));
            }
            cv.notify_one();
        }
    };
}
