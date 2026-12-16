/*
 * Copyright (c) 2001,02,03,08 Bernd Walter Computer Technology
 * Copyright (c) 2008 FIZON GmbH
 * All rights reserved.
 *
 */

#include "bwct.h"
#ifdef __GLIBCXX__
#include <cxxabi.h>
#endif

namespace bwct
{

	// the Thread object of the calling thread, set in starthelp()
	static thread_local Thread *current_thread = NULL;

	Thread::Thread()
	{
		id = 0;
		joinable = false;
		started = false;
	}

	Thread::~Thread()
	{
		// a running joinable thread still uses this object
		abort_assert(!joinable || !started);
	}

	void
	Thread::detach()
	{
		pthread_detach(id);
	}

	void
	Thread::terminate()
	{
		// a cancelled detached thread deletes its object itself via starthelp(),
		// a cancelled joinable thread must still be joined (join() returns PTHREAD_CANCELED)
		if (id != 0) {
			pthread_cancel(id);
		}
	}

	void *
	Thread::starthelp(void *data)
	{
		Thread *thr = (Thread*)data;
		// for a joinable thread the object stays valid until join() returned
		const bool detached = !thr->joinable;
		current_thread = thr;
		if (detached) {
			// set the id from inside the thread, the creator must not touch the object anymore
			thr->id = pthread_self();
		}
		// for joinable threads pthread_create() sets the id
		if (!thr->startname.empty()) {
			setthreadname(thr->startname);
		}
		thr->retvalue = NULL;
		try {
			thr->retvalue = thr->threadstart();
#ifdef __GLIBCXX__
		} catch (abi::__forced_unwind&) {
			// pthread_cancel() (terminate()) unwinds the stack with this
			// exception, it must be rethrown, otherwise glibc aborts the process
			thr->threadend();
			current_thread = NULL;
			if (detached) {
				delete thr;
			}
			throw;
#endif
		} catch (std::exception& e) {
			syslog(LOG_DEBUG, "exception %s:%s",
			    typeid(e).name(), e.what());
		} catch (...) {
			syslog(LOG_DEBUG, "exception");
		}
		thr->threadend();
		current_thread = NULL;
		if (detached) {
			delete thr;
			return NULL;
		}
		return thr->retvalue;
	}

	void
	Thread::start()
	{

		cassert(id == 0);
		if (joinable && started) {
			throw Error("thread already started");
		}
		pthread_attr_t thread_attr;
		int s;
		size_t tmp_size=0;
		s = pthread_attr_init(&thread_attr);
		cassert(s == 0);
		//s = pthread_attr_getstacksize(&thread_attr , &tmp_size);
		//cassert(s == 0);
		tmp_size = 8ULL * 1024 * 1024; // FreeBSD default on amd64 has 2MB
		s = pthread_attr_setstacksize(&thread_attr , tmp_size);
		cassert(s == 0);
		tmp_size = 1ULL * 1024 * 1024;
		s = pthread_attr_setguardsize(&thread_attr , tmp_size);
		cassert(s == 0);
		if (joinable) {
			// the object lives until join(), pthread_create() sets the id
			s = pthread_attr_setdetachstate(&thread_attr, PTHREAD_CREATE_JOINABLE);
			cassert(s == 0);
			started = true;
			if (pthread_create(&id, &thread_attr, starthelp, this) != 0) {
				started = false;
				id = 0;
				pthread_attr_destroy(&thread_attr);
				throw Error("creating thread failed");
			}
		} else {
			// Create the thread detached: starthelp() deletes this object when the
			// thread ends, which may happen before pthread_create() returns, so we
			// must not touch any member after a successful pthread_create().
			s = pthread_attr_setdetachstate(&thread_attr, PTHREAD_CREATE_DETACHED);
			cassert(s == 0);
			pthread_t tid;
			if (pthread_create(&tid, &thread_attr, starthelp, this) != 0) {
				pthread_attr_destroy(&thread_attr);
				throw Error("creating thread failed");
			}
		}
		pthread_attr_destroy(&thread_attr);
	}

	void
	Thread::atforkwipe()
	{
		id = 0;
		started = false;
	}

	void
	Thread::setjoinable(bool njoinable)
	{
		// for a detached thread the object may already be gone after start()
		if (started) {
			throw Error("setjoinable() after start()");
		}
		joinable = njoinable;
	}

	bool
	Thread::isjoinable() const
	{
		return joinable;
	}

	void
	Thread::setname(const String& name)
	{
		if (current_thread == this) {
			// called by the thread itself
			setthreadname(name);
		} else if (joinable && started) {
			// the object and its id stay valid until join()
			setthreadname(id, name);
		} else {
			// Not started yet, the new thread sets its name in starthelp().
			// A started detached thread may already have deleted this object,
			// so only the thread itself may name it.
			cassert(joinable || id == 0);
			startname = name;
		}
	}

	void *
	Thread::join()
	{
		if (!joinable) {
			// a detached thread deletes its object itself when it ends
			throw Error("joining a detached thread is not supported");
		}
		if (!started) {
			throw Error("joining a thread that is not running");
		}
		if (current_thread == this) {
			throw Error("a thread can't join itself");
		}
		void *ret = NULL;
		int err = pthread_join(id, &ret);
		if (err != 0) {
			throw Error(S + "pthread_join failed: " + strerror(err));
		}
		id = 0;
		started = false;
		return ret;
	}

	void
	setthreadname(const String& name)
	{
		setthreadname(pthread_self(), name);
	}

	void
	setthreadname(pthread_t tid, const String& name)
	{
#if defined(__linux__)
		// Linux allows at most 15 characters, a longer name fails with ERANGE
		String shortname = (name.length() > 15) ? name.substr(0, 15) : name;
		pthread_setname_np(tid, shortname.c_str());
#elif defined(__APPLE__)
		// macOS can only name the calling thread
		if (pthread_equal(tid, pthread_self())) {
			pthread_setname_np(name.c_str());
		}
#else
		pthread_setname_np(tid, name.c_str());
#endif
	}

	int
	CV::wait(Mutex &mtx, time_t timeout)
	{
		int ret;
		mtx.locked.store(false, std::memory_order_relaxed);
		struct timespec ts;
#ifdef __APPLE__
		ts.tv_sec = timeout;
		ts.tv_nsec = 0;
		ret = pthread_cond_timedwait_relative_np(&cv, &mtx.mutex, &ts);
#else
		// the condition variable uses CLOCK_MONOTONIC, see CV::CV()
		clock_gettime(CLOCK_MONOTONIC, &ts);
		ts.tv_sec += timeout;
		ret = pthread_cond_timedwait(&cv, &mtx.mutex, &ts);
#endif
		mtx.locked.store(true, std::memory_order_relaxed);
		return ret;
	}

	int
	CV::wait(Mutex &mtx)
	{
		int ret;
		mtx.locked.store(false, std::memory_order_relaxed);
		ret = pthread_cond_wait(&cv, &mtx.mutex);
		mtx.locked.store(true, std::memory_order_relaxed);
		return ret;
	}

	cyclic::cyclic(uint64_t nperiod)
	{
		period = nperiod;
	}

	cyclic::~cyclic()
	{
		// TODO terminate thread
		// a started cyclic thread runs forever and must not be deleted from outside
	}

	void *
	cyclic::threadstart()
	{
		for (;;) {
			// a failing job must neither end the cycle nor abort the process
			try {
				job();
			} catch (std::exception& e) {
				syslog(LOG_ERR, "cyclic job exception %s:%s", typeid(e).name(), e.what());
			}
			if (period != 0) {
				usleep(period);
			}
		}
		return NULL;
	}

	void
	cyclic::threadend()
	{
	}
}
