/*
 * Copyright (c) 2001,02,03,08 Bernd Walter Computer Technology
 * Copyright (c) 2008 FIZON GmbH
 * All rights reserved.
 *
 * $URL: https://seewolf.fizon.de/svn/projects/matthies/Henry/Server/trunk/contrib/libfizonbase/thread.cc $
 * $Date: 2025-05-16 15:54:27 +0200 (Fri, 16 May 2025) $
 * $Author: ticso $
 * $Rev: 49233 $
 */

#include "bwct.h"

namespace bwct
{

	Thread::Thread()
	{
		id = 0;
	}

	Thread::~Thread()
	{
	}

	void
	Thread::detach()
	{
		pthread_detach(id);
	}

	void
	Thread::terminate()
	{
		// threads are always created detached (see start()), joining one is undefined
		// the cancelled thread deletes its object itself via starthelp()
		if (id != 0) {
			pthread_cancel(id);
		}
	}

	void *
	Thread::starthelp(void *data)
	{
		// set the id from inside the thread, the creator must not touch the object anymore
		((Thread*)data)->id = pthread_self();
		try {
			((Thread*)data)->threadstart();
		} catch (std::exception& e) {
			syslog(LOG_DEBUG, "exception %s:%s",
			    typeid(e).name(), e.what());
		} catch (...) {
			syslog(LOG_DEBUG, "exception");
		}
		((Thread*)data)->threadend();
		delete ((Thread*)data);
	//	pthread_exit(NULL);
		return NULL;
	}

	void
	Thread::start()
	{

		cassert(id == 0);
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
		// Create the thread detached: starthelp() deletes this object when the
		// thread ends, which may happen before pthread_create() returns, so we
		// must not touch any member after a successful pthread_create().
		// TODO make detaching an optional attribute
		s = pthread_attr_setdetachstate(&thread_attr, PTHREAD_CREATE_DETACHED);
		cassert(s == 0);
		pthread_t tid;
		if (pthread_create(&tid, &thread_attr, starthelp, this) != 0) {
			pthread_attr_destroy(&thread_attr);
			throw Error("creating thread failed");
		}
		pthread_attr_destroy(&thread_attr);
	}

	void
	Thread::atforkwipe()
	{
		id = 0;
	}

	void
	Thread::setname(const String& name)
	{
		pthread_setname_np(id, name.c_str());
	}

	void
	Thread::join()
	{
		// threads are always started detached (see start()), so they can't be joined
		throw Error("joining a detached thread is not supported");
	}

	void
	setthreadname(const String& name)
	{
		pthread_setname_np(pthread_self(), name.c_str());
	}

	int
	CV::wait(Mutex &mtx, time_t timeout)
	{
		int ret;
		mtx.locked = false;
		struct timespec ts;
		clock_gettime(CLOCK_REALTIME_FAST, &ts);
		ts.tv_sec += timeout;
		ret = pthread_cond_timedwait(&cv, &mtx.mutex, &ts);
		mtx.locked = true;
		return ret;
	}

	int
	CV::wait(Mutex &mtx)
	{
		int ret;
		mtx.locked = false;
		ret = pthread_cond_wait(&cv, &mtx.mutex);
		mtx.locked = true;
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
