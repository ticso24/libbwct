/*
 * Copyright (c) 2025 Bernd Walter Computer Technology
 * Copyright (c) 2025 FIZON GmbH
 * All rights reserved.
 *
 */

#include "bwct.h"

namespace bwct
{


	void
	Threadpool::worker()
	{
		Mutex::Guard mtx(queue_mtx);
		while (!stop_threads || queue.max >= 0) {
			if (queue.max >= 0) {
				auto job = std::move(queue[0]);
				queue.pop_front();
				active_workers++;
				mtx.unlock();
				job();
				mtx.lock();
				active_workers--;
			} else {
				queue_cv.wait(queue_mtx);
			}
		}
	}

	Threadpool::Threadpool()
	{
	}

	Threadpool::Threadpool(int num)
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
