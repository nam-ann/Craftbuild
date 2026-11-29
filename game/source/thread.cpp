module game.thread;

namespace std { namespace views = ranges::views; }

namespace craftbuild {
    namespace thread_registry {
        auto register_thread(std::string_view thread_name) -> void {
            auto const lock = std::lock_guard(threads_mutex);
            threads[std::this_thread::get_id()] = thread_name;
        }

        auto get_name(std::jthread::id const& thread_id) -> std::string {
            auto const lock = std::lock_guard(threads_mutex);
            auto it = threads.find(thread_id);
            if (it == threads.end()) return "Main";
            return it->second;
        }
    }

    ThreadPool::ThreadPool(usize n) {
        workers.reserve(n);

        for (usize i : std::views::iota(0uz, n)) {
            workers.emplace_back([this, i](std::stop_token stop) {
                while (true) {
                    std::function<void(usize)> task;
                    {
                        auto lock = std::unique_lock(mutex);
                        cv.wait(lock, [this, stop] { return stop.stop_requested() or not tasks.empty(); });

                        if (stop.stop_requested() and tasks.empty()) return;

                        task.swap(tasks.front());
                        tasks.pop();
                    }
                    task(i);
                }
            }, src.get_token());
        }
    }

    ThreadPool::~ThreadPool() { src.request_stop(); cv.notify_all(); }
}