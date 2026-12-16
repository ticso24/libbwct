/*
 * Copyright (c) 2001,02,03,08 Bernd Walter Computer Technology
 * Copyright (c) 2008 FIZON GmbH
 * All rights reserved.
 *
 */

#ifndef _THREAD
#define _THREAD

namespace bwct
{
	class Thread;
	class Mutex;
	class CV;
}

#include "bwct.h"
#include <pthread.h>

namespace bwct
{

	class Thread : public Base {
	protected:
		~Thread();
		void *retvalue;
		void terminate();
	private:
		pthread_t id;
		// set by setname() before start(), applied by the new thread itself
		String startname;
		// see setjoinable()
		bool joinable;
		// written by the creator only, valid for joinable threads
		bool started;
		Thread(Thread&& src) = delete;
		void detach();
		virtual void threadend() = 0;
		static void *starthelp(void *data);
	public:
		virtual void *threadstart() = 0;
		friend class Listen;
		Thread();
		Thread(const Thread& cpy) = delete;
		Thread& operator=(const Thread& cpy) = delete;
		Thread& operator=(const Thread&& cpy) = delete;
		virtual void start();
		// Threads are detached by default and delete themselves when they end.
		// A joinable thread (setjoinable(true) before start()) does not delete
		// itself: the owner must call join() and then delete the object, which
		// needs a public destructor in the derived class.
		void setjoinable(bool njoinable = true);
		[[nodiscard]] bool isjoinable() const;
		// waits for a joinable thread, returns the value of threadstart() or
		// PTHREAD_CANCELED after terminate(), the thread can be started again
		void *join();
		void atforkwipe();
		void setname(const String& name);
	};

	void setthreadname(const String& name);
	void setthreadname(pthread_t tid, const String& name);

	class Mutex : public Base {
	private:
		pthread_mutex_t mutex;
		// only the owning thread writes locked, islocked() may read it from
		// any thread: atomic avoids the data race, relaxed costs nothing
		std::atomic<bool> locked;
		bool dead;
	public:
		class Guard : public Base {
		private:
			Mutex *mtx;
			bool locked;
		public:
			Guard(Mutex& nmtx, bool lck = true);
			~Guard();
			// a copy would unlock twice
			Guard(const Guard&) = delete;
			Guard& operator=(const Guard&) = delete;
			void lock();
			[[nodiscard]] int trylock();
			void unlock();
			bool islocked();
		};

		friend class CV;
		Mutex();
		~Mutex();
		// a pthread_mutex_t must not be copied
		Mutex(const Mutex &src) = delete;
		Mutex& operator=(const Mutex &src) = delete;
		int lock();
		[[nodiscard]] int trylock();
		int unlock();
		bool islocked();
		void setdead();
	};

	class CV : public Base {
	private:
		pthread_cond_t cv;
	public:
		CV();
		~CV();
		// a pthread_cond_t must not be copied
		CV(const CV &src) = delete;
		CV& operator=(const CV &src) = delete;
		int wait(Mutex &mtx);
		int wait(Mutex &mtx, time_t timeout);
		int signal();
		int broadcast();
	};

	class RW_Lock : public Base {
	private:
		pthread_rwlock_t rwlock;
	// clang++: error: private field 'attr' is not used [-Werror,-Wunused-private-field]
	//	pthread_rwlockattr_t attr;
	public:
		class Guard : public Base {
		private:
			RW_Lock *rw_lock;
			bool locked;
		public:
			Guard(RW_Lock& nrw_lock);
			~Guard();
			// a copy would unlock twice
			Guard(const Guard&) = delete;
			Guard& operator=(const Guard&) = delete;
			void rdlock();
			void wrlock();
			[[nodiscard]] int tryrdlock();
			[[nodiscard]] int trywrlock();
			void unlock();
			bool islocked();
		};
		RW_Lock();
		~RW_Lock();
		// a pthread_rwlock_t must not be copied
		RW_Lock(const RW_Lock&) = delete;
		RW_Lock& operator=(const RW_Lock&) = delete;
		void rdlock();
		void wrlock();
		void unlock();
		[[nodiscard]] int tryrdlock();
		[[nodiscard]] int trywrlock();
	};

	class cyclic : public Thread {
	private:
		uint64_t period;
		virtual void *threadstart();
		virtual void threadend();
	public:
		cyclic(uint64_t nperiod);
		~cyclic();
		virtual void job() = 0;
	};

	template <class T>
	class a_global : public Base {
	private:
		Mutex mtx;
		// atomic for the double checked locking in init()
		// the object is intentionally never freed: it may still be used
		// by other globals during static destruction
		std::atomic<T*> ptr;
	public:
		a_global() : ptr(nullptr) {
		}
		void init() {
			if (ptr.load(std::memory_order_acquire) == NULL) {
				Mutex::Guard mutex(mtx);
				if (ptr.load(std::memory_order_relaxed) == NULL) {
					ptr.store(new T, std::memory_order_release);
				}
				mutex.unlock();
			}
		}
		bool isinit() const {
			return (ptr.load(std::memory_order_acquire) != NULL);
		}
		T* operator->() {
			init();
			return ptr.load(std::memory_order_acquire);
		}
	};

	// Mutex, CV and RW_Lock are thin wrappers around pthread functions and are used
	// on every guarded access: inline, so the compiler can drop the extra call

	inline
	Mutex::Mutex()
	{
		locked.store(false, std::memory_order_relaxed);
		dead = false;
		pthread_mutex_init(&mutex, NULL);
	}

	inline
	Mutex::~Mutex()
	{
		abort_assert (!locked.load(std::memory_order_relaxed));
		pthread_mutex_destroy(&mutex);
	}

	inline int
	Mutex::lock()
	{
		cassert (!dead);
		// pthread_mutex_lock() never returns EINTR, any error is final
		int res = pthread_mutex_lock(&mutex);
		if (res != 0) {
			throw Error(S + "pthread_mutex_lock failed: " + get_strerror(res));
		}
		cassert (!locked.load(std::memory_order_relaxed));
		locked.store(true, std::memory_order_relaxed);
		return 0;
	}

	inline int
	Mutex::trylock()
	{
		int ret;

		cassert (!dead);
		ret = pthread_mutex_trylock(&mutex);
		if (ret == 0) {
			cassert (!locked.load(std::memory_order_relaxed));
			locked.store(true, std::memory_order_relaxed);
		}
		return ret;
	}

	inline int
	Mutex::unlock()
	{
		cassert (!dead);
		cassert (locked.load(std::memory_order_relaxed));
		locked.store(false, std::memory_order_relaxed);
		return pthread_mutex_unlock(&mutex);
	}

	inline bool
	Mutex::islocked()
	{
		cassert (!dead);
		return locked.load(std::memory_order_relaxed);
	}

	inline void
	Mutex::setdead()
	{
		dead = true;
	}

	inline
	Mutex::Guard::Guard(Mutex& nmtx, bool lck)
	{
		mtx = &nmtx;
		locked = false;
		if (lck)
			lock();
	}

	inline bool
	Mutex::Guard::islocked()
	{
		return locked;
	}

	inline
	Mutex::Guard::~Guard()
	{
		if (locked)
			mtx->unlock();
	}

	inline void
	Mutex::Guard::lock()
	{
		cassert (!locked);
		mtx->lock();
		locked = true;
	}

	inline int
	Mutex::Guard::trylock()
	{
		int ret;
		cassert (!locked);
		ret = mtx->trylock();
		if (ret == 0) {
			locked = true;
		}
		return ret;
	}

	inline void
	Mutex::Guard::unlock()
	{
		cassert (locked == 1);
		mtx->unlock();
		locked = false;
	}

	inline
	CV::CV()
	{
#ifdef __APPLE__
		// no pthread_condattr_setclock(), wait() uses a relative timeout
		pthread_cond_init(&cv, NULL);
#else
		// timeouts must not change with the wall clock (NTP, settimeofday)
		pthread_condattr_t attr;
		pthread_condattr_init(&attr);
		pthread_condattr_setclock(&attr, CLOCK_MONOTONIC);
		pthread_cond_init(&cv, &attr);
		pthread_condattr_destroy(&attr);
#endif
	}

	inline
	CV::~CV()
	{
		pthread_cond_destroy(&cv);
	}

	inline int
	CV::signal()
	{
		return pthread_cond_signal(&cv);
	}

	inline int
	CV::broadcast()
	{
		return pthread_cond_broadcast(&cv);
	}

	inline
	RW_Lock::RW_Lock()
	{
		pthread_rwlock_init(&rwlock, NULL);
	}

	inline
	RW_Lock::~RW_Lock()
	{
		pthread_rwlock_destroy(&rwlock);
	}

	inline void
	RW_Lock::rdlock()
	{
		pthread_rwlock_rdlock(&rwlock);
	}

	inline void
	RW_Lock::wrlock()
	{
		pthread_rwlock_wrlock(&rwlock);
	}

	inline void
	RW_Lock::unlock()
	{
		pthread_rwlock_unlock(&rwlock);
	}

	inline int
	RW_Lock::tryrdlock()
	{
		return pthread_rwlock_tryrdlock(&rwlock);
	}

	inline int
	RW_Lock::trywrlock()
	{
		return pthread_rwlock_trywrlock(&rwlock);
	}

	inline
	RW_Lock::Guard::Guard(RW_Lock& nrw_lock)
	{
		rw_lock = &nrw_lock;
		locked = false;
	}

	inline bool
	RW_Lock::Guard::islocked()
	{
		return locked;
	}

	inline
	RW_Lock::Guard::~Guard()
	{
		if (locked)
			rw_lock->unlock();
	}

	inline void
	RW_Lock::Guard::rdlock()
	{
		cassert (!locked);
		rw_lock->rdlock();
		locked = true;
	}

	inline void
	RW_Lock::Guard::wrlock()
	{
		cassert (!locked);
		rw_lock->wrlock();
		locked = true;
	}

	inline int
	RW_Lock::Guard::tryrdlock()
	{
		int ret;
		cassert (!locked);
		ret = rw_lock->tryrdlock();
		if (ret == 0) {
			locked = true;
		}
		return ret;
	}

	inline int
	RW_Lock::Guard::trywrlock()
	{
		int ret;
		cassert (!locked);
		ret = rw_lock->trywrlock();
		if (ret == 0) {
			locked = true;
		}
		return ret;
	}

	inline void
	RW_Lock::Guard::unlock()
	{
		cassert (locked == 1);
		rw_lock->unlock();
		locked = false;
	}
}

#endif /* !_THREAD */
