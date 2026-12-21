/*
 * Copyright (c) 2001,02,03,04,08 Bernd Walter Computer Technology
 * Copyright (c) 2008 FIZON GmbH
 * All rights reserved.
 *
 */

#ifndef _TOOL
#define _TOOL

#if __has_include(<pthread_np.h>)
#include <pthread_np.h>
#endif
#include <cstdint>

namespace bwct
{

	class Base;
	class String;
	class Mutex;

	template <class T>
	class Array;

	template <class T>
	class SArray;

	template <class T>
	class List;

#ifndef BWCT_DEBUG
	#define dbg_beep()
	#define dbg_beepme()
	#define wassert(test)
	// release: no check, but the expression is still compiled (unevaluated),
	// so variables only used in assertions don't cause unused warnings
	#define cassert(test)		do { (void)sizeof((test) ? 1 : 0); } while (0)
	#define cassertm(test, msg)	do { (void)sizeof((test) ? 1 : 0); } while (0)
#endif /* !BWCT_DEBUG */

	#define dbg_stacksize() do {									\
		pthread_attr_t attr;									\
		pthread_attr_init(&attr);								\
		pthread_attr_get_np(pthread_self(), &attr);						\
		size_t guardsize;									\
		pthread_attr_getguardsize(&attr, &guardsize);						\
		size_t stacksize;									\
		void* stackbase;									\
		pthread_attr_getstack(&attr, &stackbase, &stacksize);					\
		pthread_attr_destroy(&attr);								\
		void* stackpointer = &stackbase;							\
		size_t stackleft = (size_t)((char*)stackpointer - (char*)stackbase);			\
		if (stackleft < 1000)									\
			abort();									\
		syslog (LOG_DEBUG, "dbg_stacksize: %p stacksize=%lld guardsize=%lld stackleft=%lld stackbase=%p stackpointer=%p %s@%d in %s",			\
		    pthread_self(), (long long)stacksize, (long long)guardsize, (long long)stackleft, stackbase, stackpointer, __FILE__, __LINE__, __func__);	\
	} while (0)

	#define dbg_stacksizeme() do {									\
		pthread_attr_t attr;									\
		pthread_attr_init(&attr);								\
		pthread_attr_get_np(pthread_self(), &attr);						\
		size_t guardsize;									\
		pthread_attr_getguardsize(&attr, &guardsize);						\
		size_t stacksize;									\
		void* stackbase;									\
		pthread_attr_getstack(&attr, &stackbase, &stacksize);					\
		pthread_attr_destroy(&attr);								\
		void* stackpointer = &stackbase;							\
		size_t stackleft = (size_t)((char*)stackpointer - (char*)stackbase);			\
		if (stackleft < 1000)									\
			abort();									\
		syslog (LOG_DEBUG, "dbg_stacksize: %p stacksize=%lld guardsize=%lld stackleft=%lld stackbase=%p stackpointer=%p %s %s@%d in %s",			\
		    pthread_self(), (long long)stacksize, (long long)guardsize, (long long)stackleft, stackbase, stackpointer, tinfo().c_str(), __FILE__, __LINE__, __func__);	\
	} while (0)

#ifdef BWCT_DEBUG
	#define dbg_beep() do {							\
		syslog (LOG_DEBUG, "dbg_beep: %p %s@%d in %s",			\
		    pthread_self(), __FILE__, __LINE__, __func__);		\
	} while (0)

	#define dbg_beepme() do {								\
		syslog (LOG_DEBUG, "dbg_beep: %p %s %s@%d in %s",			\
		    pthread_self(), tinfo().c_str(), __FILE__, __LINE__, __func__);	\
	} while (0)

	#define wassert(test)							\
	do { if (!(test)) {								\
		syslog (LOG_CRIT,						\
		    "assertion (%s) failed: %s@%d in %s",			\
		    #test, __FILE__, __LINE__, __func__);			\
	} } while (0)

#endif /* BWCT_DEBUG */

#ifdef FREEDEBUG
	#define free(ptr);							\
		syslog (LOG_DEBUG,						\
		    "free(%s) called: %s@%d ind %s ptr=%p",			\
			#ptr, __FILE__, __LINE__, __func__, ptr);		\
		free(ptr);
#endif /* FREEDEBUG */

	#define TError(str)							\
		throw Error(tinfo() + ": " + str + " : " +			\
		    __FILE__ + "@" + __LINE__ + " in " + __func__)

	#define XError(str)							\
		throw Error(S + str + " : " +					\
		    __FILE__ + "@" + __LINE__ + " in " + __func__)


	#define LL(v) ((long long)(v))

	#ifndef MIN
	# define MIN(a, b) (((a) < (b)) ? (a) : (b))
	#endif

	#ifndef MAX
	# define MAX(a, b) (((a) < (b)) ? (b) : (a))
	#endif

	void print_rusage();

	template<typename T>
	inline void palign(T& ptr, int len) {
		ptr = (T)((unsigned long)ptr + (len-1) & ~(len-1));
	}

#ifndef bswap64
	// byte swap: the builtin compiles to a single bswap instruction and
	// can be evaluated at compile time
	constexpr uint64_t
	bswap64(uint64_t data) noexcept
	{
		return __builtin_bswap64(data);
	}
#endif

	constexpr void
	cbswap64(uint64_t& data) noexcept
	{
		data = bswap64(data);
 	}
 
	uint64_t getrandom();
	String getrandomAlNum(size_t length);
	String getrandomAlpha(size_t length);

	class Base {
	private:
		volatile int refcount;
	public:
		void log(int priority, const String& str) const noexcept;
		void log(int priority, const char *str) const noexcept;
		void log(const String& str) const noexcept;
		void log(const char *str) const noexcept;
		Base() noexcept { refcount = 0; };
		Base(const Base&) noexcept { refcount = 0; };
		Base(Base&&) noexcept { refcount = 0; };
		Base& operator=(const Base&) noexcept { return *this; };
		Base& operator=(Base&&) noexcept { return *this; };
		virtual ~Base() noexcept;
		// inline: called for every a_refptr copy
		// the compiler builtins replace FreeBSD's machine/atomic.h with the same
		// semantics (atomic_add_int has no barrier, the last delref must see all writes)
		void addref() noexcept {
			__atomic_fetch_add(&refcount, 1, __ATOMIC_RELAXED);
		}
		void delref() noexcept {
			if (__atomic_fetch_sub(&refcount, 1, __ATOMIC_ACQ_REL) == 1) {
				delete this;
			}
		}
		int getref() const noexcept
		{
			return refcount;
		}
		virtual String tinfo() const;
	};

}

#include "mstring.h"

namespace bwct
{

	class Error : public std::exception {
	public:
		String msg;
		Error(const char* text, [[maybe_unused]] bool log = true) {
			msg = text;
#ifdef BWCT_DEBUG
			if (log) {
				syslog(LOG_INFO, "Error thrown: %s", text);
			}
#endif
		}
		Error(const String& text = "", [[maybe_unused]] bool log = true) {
			msg = text;
#ifdef BWCT_DEBUG
			if (log) {
				syslog(LOG_INFO, "Error thrown: %s", text.c_str());
			}
#endif
		}
		Error(const Error& rh) {
			msg = rh.msg;
		}
		Error(Error&& rh) noexcept {
			msg = std::move(rh.msg);
		}
		Error& operator= (const Error& rh) {
			msg = rh.msg;
			return *this;
		}
		Error& operator= (Error&& rh) noexcept {
			msg = std::move(rh.msg);
			return *this;
		}
		~Error() throw() {
		}
		virtual const char* what () const throw() {
			return msg.c_str();
		}
	};

#ifdef BWCT_DEBUG
	#define abort_assert(test)						\
	do { if (!(test)) {								\
		syslog (LOG_EMERG,						\
		    "assertion (%s) failed: %s@%d in %s",			\
		    #test, __FILE__, __LINE__, __func__);			\
		abort();							\
	} } while (0)
#else
	#define abort_assert(test)	do { (void)sizeof((test) ? 1 : 0); } while (0)
#endif

#ifdef BWCT_DEBUG
#ifdef ASSERT_CORE
	#define cassert(test)							\
	do { if (!(test)) {								\
		syslog (LOG_EMERG,						\
		    "assertion (%s) failed: %s@%d in %s",			\
		    #test, __FILE__, __LINE__, __func__);			\
		abort();							\
	} } while (0)
	#define cassertm(test, msg)						\
	do { if (!(test)) {								\
		syslog (LOG_EMERG,						\
		    "assertion (%s) [%s] failed: %s@%d in %s",			\
		    #test, msg, __FILE__, __LINE__, __func__);			\
		abort();							\
	} } while (0)
#else
	#define cassert(test)							\
	do { if (!(test)) {								\
		String inf = tinfo();						\
		syslog (LOG_EMERG,						\
		    "assertion (%s) failed: %s@%d in %s for %s",		\
		    #test, __FILE__, __LINE__, __func__, inf.c_str());		\
		String err = String ("assertion (") + #test			\
		    + ") failed " + __FILE__ + "@" + __LINE__			\
		    + " in " + __func__ + inf;					\
		throw Error(err);						\
	} } while (0)
	#define cassertm(test, msg)						\
	do { if (!(test)) {								\
		String inf = tinfo();						\
		syslog (LOG_EMERG,						\
		    "assertion (%s) [%s] failed: %s@%d in %s for %s",		\
		    #test, msg, __FILE__, __LINE__, __func__, inf.c_str());	\
		String err = String ("assertion (") + #test			\
		    + ") failed " + __FILE__ + "@" + __LINE__			\
		    + " in " + __func__ + inf;					\
		throw Error(err);						\
	} } while (0)
#endif /* ASSERT_CORE */
#endif /* BWCT_DEBUG */

	#define xassert(test)							\
	do { if (!(test)) {								\
		syslog (LOG_EMERG,						\
		    "assertion (%s) failed: %s@%d in %s",			\
		    #test, __FILE__, __LINE__, __func__);			\
		String err = String ("assertion (") + #test			\
		    + ") failed " + __FILE__ + "@" + __LINE__			\
		    + " in " + __func__;					\
		throw Error(err);						\
	} } while (0)

	template <class T>
	class a_ptr : public Base {
	protected:
		T& operator[](int i) noexcept;
	private:
		T* ptr;
	public:
		a_ptr() noexcept {
			ptr = NULL;
		}
		a_ptr(const a_ptr& rh) = delete;
		a_ptr(a_ptr&& rh) noexcept {
			ptr = rh.ptr;
			rh.ptr = NULL;
		}
		a_ptr(T* nptr) noexcept {
			abort_assert(nptr != NULL);
			ptr = nptr;
		}
		a_ptr& operator=(const a_ptr& rh) = delete;
		a_ptr& operator=(a_ptr&& rh) noexcept {
			if (this != &rh) {
				delete ptr;
				ptr = rh.ptr;
				rh.ptr = NULL;
			}
			return *this;
		}
		bool isinit() const noexcept {
			return (ptr != NULL);
		}
		const T* operator->() const noexcept {
			abort_assert(isinit());
			return ptr;
		}
		T* operator->() noexcept {
			abort_assert(isinit());
			return ptr;
		}
		~a_ptr() noexcept {
			delete ptr;
			ptr = NULL;
		}
		T* get() noexcept {
			abort_assert(isinit());
			return ptr;
		}
		const T* get() const noexcept {
			abort_assert(isinit());
			return ptr;
		}
		void del() noexcept {
			delete ptr;
			ptr = NULL;
		}
		T* operator=(T* nptr) noexcept {
			abort_assert(nptr != NULL);
			delete ptr;
			ptr = nptr;
			return ptr;
		}
	};

	template <class T>
	class aa_ptr : public Base {
	protected:
		T& operator[](int i) noexcept;
	private:
		T* ptr;
	public:
		aa_ptr() noexcept {
			ptr = NULL;
		}
		aa_ptr(const aa_ptr& src) = delete;
		aa_ptr(aa_ptr&& src) noexcept {
			ptr = src.ptr;
			src.ptr = NULL;
		}
		aa_ptr(T* nptr) noexcept {
			abort_assert(nptr != NULL);
			ptr = nptr;
		}
		aa_ptr& operator=(const aa_ptr& src) = delete;
		aa_ptr& operator=(aa_ptr&& src) noexcept {
			if (this != &src) {
				delete[] ptr;
				ptr = src.ptr;
				src.ptr = NULL;
			}
			return *this;
		}
		bool isinit() const noexcept {
			return (ptr != NULL);
		}
		const T* operator->() const noexcept {
			abort_assert(isinit());
			return ptr;
		}
		T* operator->() noexcept {
			abort_assert(isinit());
			return ptr;
		}
		~aa_ptr() noexcept {
			delete[] ptr;
			ptr = NULL;
		}
		T* get() noexcept {
			abort_assert(isinit());
			return ptr;
		}
		const T* get() const noexcept {
			abort_assert(isinit());
			return ptr;
		}
		void del() noexcept {
			delete[] ptr;
			ptr = NULL;
		}
		T* operator=(T* nptr) noexcept {
			abort_assert(nptr != NULL);
			delete[] ptr;
			ptr = nptr;
			return ptr;
		}
	};

	template <class T>
	class a_refptr : public Base {
	private:
		T* ptr;
	public:
		a_refptr(const a_refptr &src) noexcept : Base () {
			ptr = src.ptr;
			if (ptr != NULL) {
				ptr->addref();
			}
		}
		a_refptr(a_refptr &&src) noexcept : Base () {
			ptr = src.ptr;
			src.ptr = NULL;
		}
		a_refptr(T* nptr) noexcept {
			abort_assert(nptr != NULL);
			ptr = nptr;
			ptr->addref();
		}
		a_refptr() noexcept {
			ptr = NULL;
		}
		~a_refptr() noexcept {
			if (ptr != NULL) {
				ptr->delref();
				ptr = NULL;
			}
		}
		const a_refptr& operator=(const a_refptr &src) noexcept {
			// addref first: src may be *this or hold the last reference
			T* tmp = ptr;
			ptr = src.ptr;
			if (ptr != NULL) {
				ptr->addref();
			}
			if (tmp != NULL) {
				tmp->delref();
			}
			return *this;
		}
		const a_refptr& operator=(a_refptr &&src) noexcept {
			std::swap(ptr, src.ptr);
			return *this;
		}
		int isinit() const noexcept {
			return (ptr != NULL);
		}
	private:
		// create the object on first use, atomically: several threads may
		// call the const accessors on the same object concurrently
		T* lazy_get() const {
			T** pp = const_cast<T**>(&ptr);
			T* cur = __atomic_load_n(pp, __ATOMIC_ACQUIRE);
			if (cur == NULL) {
				T* nobj = new T;
				nobj->addref();
				T* expected = NULL;
				if (__atomic_compare_exchange_n(pp, &expected, nobj, false,
				    __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
					cur = nobj;
				} else {
					// another thread was faster
					nobj->delref();
					cur = expected;
				}
			}
			return cur;
		}
	public:
		const T* operator->() const {
			return lazy_get();
		}
		T* operator->() {
			return lazy_get();
		}
		// not noexcept: creating the object may throw std::bad_alloc
		T* get() {
			return lazy_get();
		}
		T& geto() {
			return *lazy_get();
		}
		const T* get() const {
			return lazy_get();
		}
		T* operator=(T* nptr) noexcept {
			abort_assert(nptr != NULL);
			T* tmp = ptr;
			ptr = nptr;
			ptr->addref();
			if (tmp != NULL) {
				tmp->delref();
			}
			return ptr;
		}
		void del() noexcept {
			if (ptr != NULL) {
				ptr->delref();
			}
			ptr = NULL;
		}
	};

	uint64_t gettimesec(void);
	String sgethostname();
	String tohex(char *data, int size);

#ifdef HAVE_OPENSSL
	class MD5_Hash {
	public:
		unsigned char buf[MD5_DIGEST_LENGTH];
	};

	MD5_Hash getMD5(void* data, size_t length);
	MD5_Hash getMD5(const String& data);
	String get_strhash(MD5_Hash hash);
	String get_base64hash(MD5_Hash hash);

	class SHA1_Hash {
	public:
		unsigned char buf[SHA_DIGEST_LENGTH];
	};

	SHA1_Hash getSHA1(void* data, size_t length);
	SHA1_Hash getSHA1(const String& data);
	String get_strhash(SHA1_Hash hash);
	String get_base64hash(SHA1_Hash hash);
	String get_strhmac256(const String& key, const String& data);
#endif

	String base64_encode(void* data, size_t length); // MIME (RFC 2045), RFC 3548 and RFC 4648 compliant

	// hex digit to value, 0 for other characters
	constexpr uint8_t
	nibbletobin(char rh) noexcept
	{
		if (rh >= '0' && rh <= '9') {
			return (rh - '0');
		}
		if (rh >= 'a' && rh <= 'f') {
			return (rh - 'a' + 10);
		}
		if (rh >= 'A' && rh <= 'F') {
			return (rh - 'A' + 10);
		}
		return 0;
	}
	static_assert(nibbletobin('7') == 7 && nibbletobin('b') == 11 && nibbletobin('F') == 15 &&
	    nibbletobin('x') == 0, "nibbletobin");

	// value (0-15) to lower case hex digit
	constexpr char
	bintonibble(uint8_t rh) noexcept
	{
		return "0123456789abcdef"[rh & 0x0f];
	}

	// table for crc_hash()/crc_lowhash(): the CRC-32 table (reflected polynomial 0xedb88320),
	// generated at compile time
	// before, each call built the 1 KiB table as a local array on the stack
	// (a constexpr function can not have a static variable in C++17), which
	// cost every runtime hash, e.g. each AArray/JSON key lookup
	struct crc_table_t {
		uint32_t v[256];
	};

	constexpr crc_table_t
	make_crc_table() noexcept
	{
		crc_table_t t{};
		for (uint32_t n = 0; n < 256; n++) {
			uint32_t c = n;
			for (int k = 0; k < 8; k++) {
				c = (c & 1) ? (0xedb88320U ^ (c >> 1)) : (c >> 1);
			}
			t.v[n] = c;
		}
		return t;
	}

	inline constexpr crc_table_t crc_table = make_crc_table();
	// same values as the former literal table
	static_assert(crc_table.v[1] == 0x77073096 && crc_table.v[255] == 0x2d02ef8d &&
	    crc_table.v[128] == 0xedb88320, "crc table mismatch");

	// crc_hash by Bob Jenkins, (c) 2006, Public Domain
	constexpr uint32_t crc_hash(const char *key, uint32_t len) noexcept
	{
		uint32_t hash = len;
		for (uint32_t i = 0; i < len; ++i) {
			hash = (hash >> 8) ^ crc_table.v[(hash & 0xff) ^ (uint8_t)key[i]];
		}
		return hash;
	}

	constexpr uint32_t crc_lowhash(const char *key, uint32_t len) noexcept
	{
		uint32_t hash = len;
		for (uint32_t i = 0; i < len; ++i) {
			uint8_t k = (uint8_t)key[i];
			if (k >= 'A' && k <= 'Z') {
				k = k - 'A' + 'a';
			}
			hash = (hash >> 8) ^ crc_table.v[(hash & 0xff) ^ k];
		}
		return hash;
	}

	constexpr uint32_t cstrhash (const char* key) {
		uint32_t len = 0;
		for (; key[len] != '\0'; ++len); // neither strlen() nor std::strlen() are constexpr.
		return crc_hash(key, len);
	}

	constexpr uint32_t lowcstrhash (const char* key) {
		uint32_t len = 0;
		for (; key[len] != '\0'; ++len); // neither strlen() nor std::strlen() are constexpr.
		return crc_lowhash(key, len);
	}

	double getload();

	void call_external(Array<String>& args, bool dontwait = false, String* stdin = NULL, String* stdout = NULL, String* stderr = NULL);

	String get_strerror(int num);

	String pw_crypt(const String& pw);
	bool pw_crypt_compare(const String& pw, const String& hash);

	String XML_ESC(const String& lh, bool text = false);
}

#endif /* !_TOOL */
