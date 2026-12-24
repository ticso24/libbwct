/*
 * Copyright (c) 2025 Bernd Walter Computer Technology
 * Copyright (c) 2025 FIZON GmbH
 * All rights reserved.
 *
 */

#include "bwct.h"
#include <new>
#include <pthread.h>

namespace bwct
{


	void
	Threadpool::worker()
	{
		Mutex::Guard mtx(queue_mtx);
		while (!stop_threads || !queue.empty()) {
			if (!queue.empty()) {
				auto job = std::move(queue.front());
				queue.pop_front();
				active_workers++;
				mtx.unlock();
				job();
				// destruct the job without the lock: something it holds
				// may use this pool in its destructor
				job = nullptr;
				mtx.lock();
				active_workers--;
			} else {
				queue_cv.wait(queue_mtx);
			}
		}
	}

	namespace
	{
		// all pools, for the fork() handlers; never destructed, global
		// pools are destructed at exit() in any order
		struct Pools {
			std::mutex mtx;
			std::vector<Threadpool*> list;
		};

		Pools&
		pools()
		{
			static Pools* p = new Pools;
			return *p;
		}
	}

	// fork() keeps the queue of every pool consistent for the child
	void
	Threadpool::fork_prepare() noexcept
	{
		Pools& p = pools();
		p.mtx.lock();
		for (Threadpool* pool : p.list) {
			pool->queue_mtx.lock();
		}
	}

	void
	Threadpool::fork_parent() noexcept
	{
		Pools& p = pools();
		for (Threadpool* pool : p.list) {
			pool->queue_mtx.unlock();
		}
		p.mtx.unlock();
	}

	void
	Threadpool::fork_child() noexcept
	{
		Pools& p = pools();
		// destructed at the end, when all pools can be used again
		std::deque<std::function<void()>> dropped;
		for (Threadpool* pool : p.list) {
			pool->after_fork_child(dropped);
		}
		// locked by fork_prepare(), the thread that called fork() owns it
		// in the child as well
		p.mtx.unlock();
	}

	// only the thread that called fork() exists in the child: the workers
	// are gone, without this exit() crashed in ~Threadpool() (join() of a
	// thread that doesn't exist) and AddJob() queued jobs nobody did
	void
	Threadpool::after_fork_child(std::deque<std::function<void()>>& dropped) noexcept
	{
		if (!workers.empty()) {
			// neither join(), detach() nor ~thread() for threads that don't
			// exist here: the old elements are left behind
			new (&workers) Array<std::thread>();
		}
		// the parent does these jobs
		for (auto& job : queue) {
			dropped.push_back(std::move(job));
		}
		queue.clear();
		running = false;
		stop_threads = false;
		num_workers = 0;
		active_workers = 0;
		// the waiting workers are still registered in the condition variable
		// (pthread_cond_destroy() would wait for them) and a thread that
		// doesn't exist here may have held control_mtx
		new (&queue_cv) CV();
		new (&control_mtx) std::mutex();
		// locked by fork_prepare(), see fork_child()
		queue_mtx.unlock();
	}

	Threadpool::Threadpool()
	{
		static std::once_flag once;
		std::call_once(once, [] {
			pthread_atfork(fork_prepare, fork_parent, fork_child);
		});
		Pools& p = pools();
		std::lock_guard<std::mutex> lk(p.mtx);
		p.list.push_back(this);
	}

	Threadpool::Threadpool(int num) : Threadpool()
	{
		start(num);
	}

	Threadpool::~Threadpool()
	{
		// wait for the workers to stop before we destruct ourself
		try {
			stop();
		} catch (...) {
			// destructed by one of our own workers, nothing we can do
		}
		Pools& p = pools();
		std::lock_guard<std::mutex> lk(p.mtx);
		p.list.erase(std::find(p.list.begin(), p.list.end(), this));
	}

	void
	Threadpool::start(int num)
	{
		std::lock_guard<std::mutex> ctl(control_mtx);
		Mutex::Guard mtx(queue_mtx);
		if (running) {
			throw Error("Threadpool::start: already started");
		}
		if (num < 0) {
			throw Error(S + "Threadpool::start: invalid number of threads " + num);
		}
		// the workers wait for queue_mtx until we are done
		try {
			for (int i = 0; i < num; i++) {
				workers.push_back(std::thread([this]() { this->worker(); }));
				num_workers++;
			}
		} catch (...) {
			// keep the threads we got, stop() ends them
			running = (num_workers > 0);
			throw;
		}
		running = (num_workers > 0);
	}

	void
	Threadpool::stop()
	{
		std::lock_guard<std::mutex> ctl(control_mtx);
		Array<std::thread> old;
		{
			Mutex::Guard mtx(queue_mtx);
			if (workers.empty()) {
				return;
			}
			auto self = std::this_thread::get_id();
			for (const auto& w : workers) {
				if (w.get_id() == self) {
					throw Error("Threadpool::stop: called by a job of this pool");
				}
			}
			// new jobs run in the calling thread from now on, the queued
			// ones are still done by the workers
			running = false;
			stop_threads = true;
			queue_cv.broadcast();
			old = std::move(workers);
		}
		for (auto& w : old) {
			w.join();
		}
		Mutex::Guard mtx(queue_mtx);
		stop_threads = false;
		num_workers = 0;
	}

}
