module game.util.threading;

import misc.string;
import game.util.logging;

using namespace std::literals;

namespace craftbuild {
    namespace thread_registry {
        auto register_thread(std::string_view thread_name) -> void {
            auto const lock = std::scoped_lock(threads_mutex);
            threads[std::this_thread::get_id()] = thread_name;
        }

        auto get_name(jthread::id const& thread_id) -> std::string_view {
            auto const lock = std::scoped_lock(threads_mutex);
            auto it = threads.find(thread_id);
            if (it == threads.end()) return "Main"sv;
            return it->second;
        }
    }

    ThreadPool::ThreadPool(usize n) { resize(n); }
    ThreadPool::~ThreadPool() { stop_all(); }

    auto ThreadPool::resize(usize n) -> void {
        workers.reserve(n);

        for (auto i : std::views::iota(0uz, n)) {
            workers.emplace_back([this, i, st = src.get_token()] {
                while (true) {
                    std::function<void(usize)> task;
                    {
                        auto lock = std::unique_lock(mutex);
                        cv.wait(lock, [this, st] { return st.stop_requested() or not tasks.empty(); });

                        if (st.stop_requested() and tasks.empty()) return;

                        task.swap(tasks.front());
                        tasks.pop_front();
                    }

                    try { task(i); }
                    catch (std::exception const& e) { log<LogType::ERROR>("Exception occurred in worker {}: {}"f(i, e.what())); }
                    catch (...) { log<LogType::ERROR>("Unknown exception occurred in worker {}"f(i)); }
                }
            });
        }
    }

	auto ThreadPool::join_all() -> void { workers.clear(); }
	auto ThreadPool::stop_all() -> void { src.request_stop(); cv.notify_all(); }
}