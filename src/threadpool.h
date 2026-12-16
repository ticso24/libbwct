/*
 * Copyright (c) 2001,02,03,08 Bernd Walter Computer Technology
 * Copyright (c) 2008 FIZON GmbH
 * All rights reserved.
 *
 */

#ifndef _THREADPOOL
#define _THREADPOOL

#define WITH_POOL

#ifdef WITH_POOL
#include <thread>
#include <future>
#include <functional>
#include <tuple>

namespace bwct
{

	class Threadpool : public Base {
	private:
		Mutex queue_mtx;
		CV queue_cv;
		Array<std::thread> workers;
		Array<std::function<void()>> queue;
		int active_workers;
		bool stop_threads;

		void worker();

	public:
		template <typename F, typename... Args>
		auto AddJob(F&& f, Args&&... args) -> std::future<decltype(f(args...))>;

		Threadpool(int num);
		~Threadpool();

		int get_active()
		{
			return active_workers;
		}

		int get_inactive()
		{
			return workers.max + 1 - active_workers;
		}

		int get_num()
		{
			return workers.max + 1;
		}
	};

	template <typename F, typename... Args>
	auto
	Threadpool::AddJob(F&& f, Args&&... args) -> std::future<decltype(f(args...))>
	{
		using R = decltype(f(args...));
		// a lambda instead of std::bind (uses the deprecated std::result_of
		// in libstdc++): like std::bind, f and the arguments are stored as
		// copies and passed as lvalues, std::make_tuple() unwraps std::ref()
		auto job = std::make_shared<std::packaged_task<R()>>(
		    [func = std::forward<F>(f),
		    params = std::make_tuple(std::forward<Args>(args)...)]() mutable -> R {
			return std::apply(func, params);
		});
		auto wrapper_func = [job]() { (*job)(); };
		// take the future before a worker can run the job
		std::future<R> result = job->get_future();
		bool async = true;

		Mutex::Guard mtx(queue_mtx);
		if (get_inactive() == 0) {
			// test if we are already running by one of our workers
			auto thread = std::this_thread::get_id();
			for (int i = 0; async && i <= workers.max; i++) {
				if (thread == workers[i].get_id()) {
					async = false;
				}
			}
		}
		if (async) {
			queue << wrapper_func;
			queue_cv.signal();
			mtx.unlock();
		} else {
			mtx.unlock();
			(*job)();
		}

		return result;
	}

}

#endif

#endif /* !_THREADPOOL */
