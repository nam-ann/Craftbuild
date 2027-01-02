export module game.util.threading;

import std;

import misc.number;
import misc.jthread;

export namespace craftbuild {
	namespace thread_registry {
		inline std::unordered_map<jthread::id, std::string> threads;
		inline std::mutex threads_mutex;

        auto register_thread(std::string_view thread_name) -> void;
        auto get_name(jthread::id const& thread_id) -> std::string_view;
	};

    template <typename T>
    concept ThreadPoolCallable = requires (T t, usize i) { t(i); };

    class ThreadPool final {
        std::condition_variable cv;
        std::stop_source src;
        mutable std::mutex mutex;

        std::vector<jthread> workers;
        std::deque<std::function<void(usize)>> tasks;

    public:
        ThreadPool(usize n);
        ~ThreadPool();

        auto resize(usize n) -> void;

        auto enqueue(ThreadPoolCallable auto&& f) -> void {
            {
                auto lock = std::scoped_lock(mutex);
                tasks.emplace_back(std::forward<decltype(f)>(f));
            }
            cv.notify_one();
        }
        auto dequeue(ThreadPoolCallable auto&& f) -> void {
            {
                auto lock = std::scoped_lock(mutex);
                tasks.emplace_front(std::forward<decltype(f)>(f));
            }
            cv.notify_one();
        }

        auto join_all() -> void;
        auto stop_all() -> void;
    };
}
