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
#include <atomic>
#include <mutex>
#include <condition_variable>
#include <exception>
#include <optional>
#include <vector>
#include <deque>
#include <iterator>
#include <algorithm>

namespace bwct
{

	/*
	 * Pool of worker threads.
	 * Threadpool() starts no threads: safe as a global object and across
	 * fork(), the threads are started later with start(), e.g. in the child
	 * after fork(). Without running workers AddJob() and the parallel_*()
	 * calls do their work in the calling thread.
	 * Threads don't survive fork(): in the child a started pool is
	 * stopped, its workers don't exist there. Queued jobs are dropped in
	 * the child (the parent still does them, their futures give
	 * std::future_error), new jobs run in the calling thread until
	 * start() is called in the child. The future of a job that was
	 * running in a worker at the time of fork() never gets ready in the
	 * child.
	 */
	class Threadpool : public Base {
	private:
		Mutex queue_mtx;
		CV queue_cv;
		// serializes start() and stop()
		std::mutex control_mtx;
		Array<std::thread> workers;
		// not an Array: pop_front() has to be cheap with many waiting jobs
		std::deque<std::function<void()>> queue;
		std::atomic<int> active_workers{0};
		std::atomic<int> num_workers{0};
		// workers take jobs, changed under queue_mtx
		std::atomic<bool> running{false};
		bool stop_threads = false;

		void worker();

		// fork(): pthread_atfork() handlers for all pools, see threadpool.cc
		static void fork_prepare() noexcept;
		static void fork_parent() noexcept;
		static void fork_child() noexcept;
		void after_fork_child(std::deque<std::function<void()>>& dropped) noexcept;

		// state of one parallel_*() call, shared by the caller and its
		// helper jobs: a helper that only starts after the call returned
		// finds no chunk left and touches nothing but this state
		struct ParallelState {
			std::atomic<size_t> next{0};
			std::atomic<bool> failed{false};
			size_t chunks = 0;
			size_t done = 0;
			std::exception_ptr error;
			std::mutex mtx;
			std::condition_variable cv;
		};
		template <class Chunk>
		static void parallel_work(ParallelState& st, Chunk& chunk);
		template <class Chunk>
		void parallel_chunks(size_t chunks, Chunk& chunk);
		size_t parallel_numchunks(size_t n, size_t chunks);
		template <class It>
		static std::vector<It> parallel_bounds(It first, It last, size_t& chunks);

	public:
		template <typename F, typename... Args>
		auto AddJob(F&& f, Args&&... args) -> std::future<decltype(f(args...))>;

		// no threads yet, see start()
		Threadpool();
		// starts num threads at once, as start(num)
		Threadpool(int num);
		~Threadpool();

		// starts num worker threads, Error if already started
		void start(int num);
		// the queued jobs are finished, the workers end and jobs run in the
		// calling thread again; not from a job of this pool (Error)
		void stop();
		[[nodiscard]] bool started() const noexcept
		{
			return running;
		}

		int get_active()
		{
			return active_workers;
		}

		int get_inactive()
		{
			return num_workers - active_workers;
		}

		int get_num()
		{
			return num_workers;
		}

		/*
		 * Parallel loops: the range is split into chunks, the calling thread
		 * and up to get_num() workers of the pool take chunks until none
		 * is left, the call returns when all chunks are done.
		 * - chunks: number of parts, 0 = 4 per thread (caller + workers),
		 *   more parts balance elements of different cost better
		 * - the caller works on the chunks itself: nested calls and calls
		 *   from a job of the same pool can't deadlock, a pool with 0
		 *   workers runs everything in the caller
		 * - an exception thrown by f is rethrown in the caller after all
		 *   started chunks are finished, chunks not started yet are skipped
		 * - f is called concurrently: write only to the element (or index)
		 *   it is given, no insert/erase on the container meanwhile
		 * - reductions: reduce must be associative, the chunk results are
		 *   combined in order: init, chunk 0, chunk 1, ...
		 */
		// f(i) for every i in [0, n)
		template <class F>
		void parallel_for(size_t n, F&& f, size_t chunks = 0);
		// f(*it) for every element of [first, last), also forward iterators
		// (AArray, Array::existing()), they are walked once to split them
		template <class It, class F>
		void parallel_for_each(It first, It last, F&& f, size_t chunks = 0);
		template <class C, class F>
		void parallel_for_each(C& c, F&& f, size_t chunks = 0);
		// init reduce transform(*it) reduce ..., like std::transform_reduce
		template <class It, class T, class R, class Tr>
		[[nodiscard]] T parallel_transform_reduce(It first, It last, T init, R reduce, Tr transform, size_t chunks = 0);
		// init reduce *it reduce ..., like std::reduce
		template <class It, class T, class R = std::plus<>>
		[[nodiscard]] T parallel_reduce(It first, It last, T init, R reduce = R(), size_t chunks = 0);
		// init reduce transform(i) for every i in [0, n)
		template <class T, class R, class Tr>
		[[nodiscard]] T parallel_reduce_n(size_t n, T init, R reduce, Tr transform, size_t chunks = 0);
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
		if (!running) {
			// not started or stopped: run in the calling thread
			async = false;
		} else if (get_inactive() == 0) {
			// test if we are already running by one of our workers
			auto thread = std::this_thread::get_id();
			for (const auto& worker : workers) {
				if (thread == worker.get_id()) {
					async = false;
					break;
				}
			}
		}
		if (async) {
			queue.push_back(std::move(wrapper_func));
			queue_cv.signal();
			mtx.unlock();
		} else {
			mtx.unlock();
			(*job)();
		}

		return result;
	}

	template <class Chunk>
	void
	Threadpool::parallel_work(ParallelState& st, Chunk& chunk)
	{
		for (;;) {
			size_t k = st.next.fetch_add(1);
			if (k >= st.chunks) {
				return;
			}
			if (!st.failed) {
				try {
					chunk(k);
				} catch (...) {
					std::lock_guard<std::mutex> g(st.mtx);
					if (!st.error) {
						st.error = std::current_exception();
					}
					st.failed = true;
				}
			}
			std::lock_guard<std::mutex> g(st.mtx);
			if (++st.done == st.chunks) {
				st.cv.notify_all();
			}
		}
	}

	template <class Chunk>
	void
	Threadpool::parallel_chunks(size_t chunks, Chunk& chunk)
	{
		if (chunks == 0) {
			return;
		}
		auto st = std::make_shared<ParallelState>();
		st->chunks = chunks;
		Chunk* cp = &chunk;
		size_t helpers = std::min(chunks - 1, (size_t)std::max(get_num(), 0));
		for (size_t i = 0; i < helpers; i++) {
			try {
				(void)AddJob([st, cp]() { parallel_work(*st, *cp); });
			} catch (...) {
				// no more helpers, the caller does the rest
				break;
			}
		}
		parallel_work(*st, chunk);
		std::unique_lock<std::mutex> lk(st->mtx);
		st->cv.wait(lk, [&st] { return st->done == st->chunks; });
		// take the exception out of the shared state: a helper starting
		// later may release the state, the exception belongs to us alone
		std::exception_ptr error = std::move(st->error);
		st->error = nullptr;
		lk.unlock();
		if (error) {
			std::rethrow_exception(error);
		}
	}

	inline size_t
	Threadpool::parallel_numchunks(size_t n, size_t chunks)
	{
		if (chunks == 0) {
			chunks = 4 * ((size_t)std::max(get_num(), 0) + 1);
		}
		return std::min(chunks, n);
	}

	template <class It>
	std::vector<It>
	Threadpool::parallel_bounds(It first, It last, size_t& chunks)
	{
		// chunks + 1 bounds, the first n % chunks parts one element larger
		size_t n = (size_t)std::distance(first, last);
		std::vector<It> bounds;
		bounds.reserve(chunks + 1);
		bounds.push_back(first);
		for (size_t k = 0; k < chunks; k++) {
			size_t len = n / chunks + (k < n % chunks ? 1 : 0);
			first = std::next(first, (typename std::iterator_traits<It>::difference_type)len);
			bounds.push_back(first);
		}
		return bounds;
	}

	template <class F>
	void
	Threadpool::parallel_for(size_t n, F&& f, size_t chunks)
	{
		chunks = parallel_numchunks(n, chunks);
		auto chunk = [n, chunks, &f](size_t k) {
			size_t begin = n / chunks * k + std::min(k, n % chunks);
			size_t end = begin + n / chunks + (k < n % chunks ? 1 : 0);
			for (size_t i = begin; i < end; i++) {
				f(i);
			}
		};
		parallel_chunks(chunks, chunk);
	}

	template <class It, class F>
	void
	Threadpool::parallel_for_each(It first, It last, F&& f, size_t chunks)
	{
		chunks = parallel_numchunks((size_t)std::distance(first, last), chunks);
		std::vector<It> bounds = parallel_bounds(first, last, chunks);
		auto chunk = [&bounds, &f](size_t k) {
			for (It it = bounds[k]; it != bounds[k + 1]; ++it) {
				f(*it);
			}
		};
		parallel_chunks(chunks, chunk);
	}

	template <class C, class F>
	void
	Threadpool::parallel_for_each(C& c, F&& f, size_t chunks)
	{
		parallel_for_each(std::begin(c), std::end(c), std::forward<F>(f), chunks);
	}

	template <class It, class T, class R, class Tr>
	T
	Threadpool::parallel_transform_reduce(It first, It last, T init, R reduce, Tr transform, size_t chunks)
	{
		chunks = parallel_numchunks((size_t)std::distance(first, last), chunks);
		std::vector<It> bounds = parallel_bounds(first, last, chunks);
		// one slot per chunk, each written by one thread only
		std::vector<std::optional<T>> results(chunks);
		auto chunk = [&bounds, &results, &reduce, &transform](size_t k) {
			It it = bounds[k];
			T acc(transform(*it));
			for (++it; it != bounds[k + 1]; ++it) {
				acc = reduce(std::move(acc), transform(*it));
			}
			results[k].emplace(std::move(acc));
		};
		parallel_chunks(chunks, chunk);
		for (auto& r : results) {
			init = reduce(std::move(init), std::move(*r));
		}
		return init;
	}

	template <class It, class T, class R>
	T
	Threadpool::parallel_reduce(It first, It last, T init, R reduce, size_t chunks)
	{
		return parallel_transform_reduce(first, last, std::move(init), reduce,
		    [](const auto& x) -> const auto& { return x; }, chunks);
	}

	template <class T, class R, class Tr>
	T
	Threadpool::parallel_reduce_n(size_t n, T init, R reduce, Tr transform, size_t chunks)
	{
		chunks = parallel_numchunks(n, chunks);
		std::vector<std::optional<T>> results(chunks);
		auto chunk = [n, chunks, &results, &reduce, &transform](size_t k) {
			size_t begin = n / chunks * k + std::min(k, n % chunks);
			size_t end = begin + n / chunks + (k < n % chunks ? 1 : 0);
			T acc(transform(begin));
			for (size_t i = begin + 1; i < end; i++) {
				acc = reduce(std::move(acc), transform(i));
			}
			results[k].emplace(std::move(acc));
		};
		parallel_chunks(chunks, chunk);
		for (auto& r : results) {
			init = reduce(std::move(init), std::move(*r));
		}
		return init;
	}

}

#endif

#endif /* !_THREADPOOL */
