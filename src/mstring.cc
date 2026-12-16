/*
 * Copyright (c) 2001,02,03,08,09,10 Bernd Walter Computer Technology
 * Copyright (c) 2008,09,10 FIZON GmbH
 * All rights reserved.
 *
 */

#include "bwct.h"

namespace bwct
{

	void
	String::free_data() noexcept
	{
		if (buflen > directsize) {
			free(hdata);
		}
		hdata = NULL;
		buflen = directsize;
		ln = 0;
		sdata[0] = '\0';
	}

	void
	String::rebufsize(size_t len)
	{
		if (len <= buflen) {
			return;
		}

		size_t nlen = len;

		if (nlen > buflen) {
			// growing: next power of 2 (amortized O(1) appends), the
			// additional doubling wasted up to 3/4 of the buffer
			if (nlen >= 1024) {
				// grow by at least 1/2, a fixed step of 1 KB made appending
				// to a large String quadratic (a realloc may copy every time)
				if (buflen > directsize) {
					size_t grow = buflen + buflen / 2;
					if (grow > nlen && grow > buflen) {
						nlen = grow;
					}
				}
				nlen = (nlen + 1023) & ~(size_t)1023;
			} else {
				nlen = 16;
				while(len > nlen) {
					nlen <<= 1;
				}
			}
			abort_assert(nlen >= len);
			char* tmp;
			if (buflen <= directsize) {
				tmp = (char*)malloc(nlen);
				if (tmp == NULL) {
					throw std::bad_alloc();
				}
				memcpy(tmp, sdata, directsize);
			} else {
				tmp = (char*)realloc(hdata, nlen);
				if (tmp == NULL) {
					throw std::bad_alloc();
				}
			}
			hdata = tmp;
			buflen = nlen;
		}
	}

	void
	String::bufsize(size_t len)
	{
		size_t nlen = len;

		free_data();
		if (len <= directsize) {
			return;
		}
		// a new buffer (construction, assignment, copy) gets the needed
		// size, rounded to the allocator granularity, growing happens
		// in rebufsize()
		if (nlen >= 1024) {
			nlen = (nlen + 1023) & ~(size_t)1023;
		} else {
			nlen = (nlen + 15) & ~(size_t)15;
		}
		abort_assert(nlen >= len);
		hdata = (char*)malloc(nlen);
		if (hdata == NULL) {
			throw std::bad_alloc();
		}
		buflen = nlen;
	}

	String::String() noexcept
	{
		buflen = directsize;
		sdata[0] = '\0';
		ln = 0;
	}

	String::String(const char* rhs)
	{
		hdata = NULL;
		buflen = directsize;
		if (rhs == NULL) {
			log ("rhs == NULL");
			rhs = "(null)";
		}
		size_t rhslen = strlen(rhs);
		bufsize(rhslen + 1);
		strcpy(get_data(), rhs);
		ln = rhslen;
	}

	String::String(const String &rhs)
	{
		hdata = NULL;
		buflen = directsize;
		bufsize(rhs.ln + 1);
		memcpy(get_data(), rhs.get_data(), rhs.ln + 1);
		ln = rhs.ln;
	}

	String::String(String &&rhs) noexcept
	{
		// take over storage (inline bytes or heap pointer) from rhs
		memcpy(sdata, rhs.sdata, directsize);
		buflen = rhs.buflen;
		ln = rhs.ln;
		// leave rhs as a valid empty string
		rhs.hdata = NULL;
		rhs.sdata[0] = '\0';
		rhs.buflen = directsize;
		rhs.ln = 0;
	}

	String::String(bool rhs) noexcept
	{
		hdata = NULL;
		buflen = directsize;
		// no if/else as workaround for CLANG in case of uninitialized rhs
		if (rhs) {
			sdata[0] = '1';
		} else {
			sdata[0] = '0';
		}
		sdata[1] = '\0';
		ln = 1;
	}

	String::String(char rhs)
	{
		hdata = NULL;
		buflen = directsize;
		bufsize(5); // -128 + \0
		sprintf(get_data(), "%lld", LL(rhs));
		ln = strlen(get_data());
	}

	String::String(short rhs)
	{
		hdata = NULL;
		buflen = directsize;
		bufsize(7); // -32768 + \0
		sprintf(get_data(), "%lld", LL(rhs));
		ln = strlen(get_data());
	}

	String::String(int rhs)
	{
		hdata = NULL;
		buflen = directsize;
		bufsize(32);
		sprintf(get_data(), "%lld", LL(rhs));
		ln = strlen(get_data());
	}

	String::String(long rhs)
	{
		hdata = NULL;
		buflen = directsize;
		bufsize(32);
		sprintf(get_data(), "%lld", LL(rhs));
		ln = strlen(get_data());
	}

	String::String(long long rhs)
	{
		hdata = NULL;
		buflen = directsize;
		bufsize(32);
		sprintf(get_data(), "%lld", LL(rhs));
		ln = strlen(get_data());
	}

	String::String(unsigned char rhs)
	{
		hdata = NULL;
		buflen = directsize;
		bufsize(4); // 255 + \0
		sprintf(get_data(), "%lld", LL(rhs));
		ln = strlen(get_data());
	}

	String::String(unsigned short rhs)
	{
		hdata = NULL;
		buflen = directsize;
		bufsize(6); // 65535 + \0
		sprintf(get_data(), "%lld", LL(rhs));
		ln = strlen(get_data());
	}

	String::String(unsigned int rhs)
	{
		hdata = NULL;
		buflen = directsize;
		bufsize(32);
		sprintf(get_data(), "%lld", LL(rhs));
		ln = strlen(get_data());
	}

	String::String(unsigned long rhs)
	{
		hdata = NULL;
		buflen = directsize;
		bufsize(32);
		sprintf(get_data(), "%llu", (unsigned long long)rhs);
		ln = strlen(get_data());
	}

	String::String(unsigned long long rhs)
	{
		hdata = NULL;
		buflen = directsize;
		bufsize(32);
		sprintf(get_data(), "%llu", (unsigned long long)rhs);
		ln = strlen(get_data());
	}

	// shortest representation that reads back as the same double,
	// "%.100G" printed the exact binary value (0.1 -> 0.1000000000000000055511...)
	static void
	format_double(char* buf, size_t len, double val)
	{
		for (int prec = 15; prec <= 17; prec++) {
			snprintf(buf, len, "%.*G", prec, val);
			if (prec == 17 || std::isnan(val) || strtod(buf, NULL) == val) {
				return;
			}
		}
	}

	String::String(double rhs)
	{
		hdata = NULL;
		buflen = directsize;
		bufsize(32);
		format_double(get_data(), 32, rhs);
		ln = strlen(get_data());
	}

	String::String(const void *rhs)
	{
		hdata = NULL;
		buflen = directsize;
		bufsize(32);
		sprintf(get_data(), "%p", rhs);
		ln = strlen(get_data());
	}

	String::String(File rhs) : String()
	{
		// delegating constructor: the destructor runs if we throw below
		// read from the current position up to EOF, the size is only a hint
		Stat st(rhs);
		size_t chunk = (st.s.size > 0) ? st.s.size : 8192;
		for (;;) {
			rebufsize(ln + chunk + 1);
			ssize_t len = rhs.read(get_data() + ln, chunk);
			if (len < 0) {
				TError("failed to read file");
			}
			ln += len;
			get_data()[ln] = '\0';
			if ((size_t)len < chunk) {
				break;
			}
			chunk = 65536;
		}
	}

	String::String(const JSON& rhs)
	{
		hdata = NULL;
		ln = 0;
		buflen = directsize;
		*this = rhs.get_str();
	}

	String::String(const std::wstring& rhs)
	{
		hdata = NULL;
		buflen = directsize;
		ln = 0;

		auto& ret = *this;

		for (auto pos: rhs) {
			if (pos == 0) {
				// like String(const char*), the text ends at a NUL
				break;
			}
			if (pos <= 0x7f) {
				ret.push_back(pos);
			} else if (pos <= 0x07ff) {
				ret.push_back(0xc0 | ((pos >> 6) & 0x1f));
				ret.push_back(0x80 | ((pos >> 0) & 0x3f));
			} else if (pos <= 0xffff) {
				ret.push_back(0xe0 | ((pos >> 12) & 0x0f));
				ret.push_back(0x80 | ((pos >> 6) & 0x3f));
				ret.push_back(0x80 | ((pos >> 0) & 0x3f));
			} else if (pos <= 0x1fffff) {
				ret.push_back(0xf0 | ((pos >> 18) & 0x07));
				ret.push_back(0x80 | ((pos >> 12) & 0x3f));
				ret.push_back(0x80 | ((pos >> 6) & 0x3f));
				ret.push_back(0x80 | ((pos >> 0) & 0x3f));
			} else if (pos <= 0x3ffffff) {
				ret.push_back(0xf8 | ((pos >> 24) & 0x03));
				ret.push_back(0x80 | ((pos >> 18) & 0x3f));
				ret.push_back(0x80 | ((pos >> 12) & 0x3f));
				ret.push_back(0x80 | ((pos >> 6) & 0x3f));
				ret.push_back(0x80 | ((pos >> 0) & 0x3f));
			} else if (pos <= 0x7fffffff) {
				ret.push_back(0xfc | ((pos >> 30) & 0x01));
				ret.push_back(0x80 | ((pos >> 24) & 0x3f));
				ret.push_back(0x80 | ((pos >> 18) & 0x3f));
				ret.push_back(0x80 | ((pos >> 12) & 0x3f));
				ret.push_back(0x80 | ((pos >> 6) & 0x3f));
				ret.push_back(0x80 | ((pos >> 0) & 0x3f));
			}
		}
	}

	String::String(const Array<String>& rhs)
	{
		hdata = NULL;
		buflen = directsize;

		size_t rhssize = 0;
		for (int i = 0; i <= rhs.max; i++) {
			if(rhs.exists(i)) {
				rhssize += rhs[i].ln;
			}
		}
		bufsize(rhssize + 1);
		char *d = get_data();
		d[0] = '\0';
		size_t size = 0;
		for (int i = 0; i <= rhs.max; i++) {
			if(rhs.exists(i)) {
				memcpy(d + size, rhs[i].get_data(), rhs[i].ln + 1);
				size += rhs[i].ln;
			}
		}
		ln = size;
	}

	const String&
	String::operator= (const Array<String>& rhs)
	{
		size_t rhssize = 0;
		for (int i = 0; i <= rhs.max; i++) {
			if(rhs.exists(i)) {
				rhssize += rhs[i].ln;
			}
		}
		if (rhssize == 0) {
			free_data();
			return *this;
		}
		bufsize(rhssize + 1);
		char* d = get_data();
		d[0] = '\0';
		size_t size = 0;
		for (int i = 0; i <= rhs.max; i++) {
			if(rhs.exists(i)) {
				memcpy(d + size, rhs[i].get_data(), rhs[i].ln + 1);
				size += rhs[i].ln;
			}
		}
		ln = size;
		return *this;
	}

	const String&
	String::operator= (const String &rhs)
	{
		if (this == &rhs) {
			return *this;
		}
		free_data();
		if (rhs.ln == 0) {
			return *this;
		}
		bufsize(rhs.ln + 1);
		memcpy(get_data(), rhs.get_data(), rhs.ln + 1);
		ln = rhs.ln;
		return *this;
	}

	const String&
	String::operator= (String &&rhs) noexcept
	{
		if (this == &rhs) {
			return *this;
		}
		if (rhs.buflen <= directsize) {
			// rhs keeps its text inline: copy it, our buffer is freed
			// (deciding by rhs.ln allocated for a heap String of 8 characters)
			free_data();
			memcpy(sdata, rhs.sdata, directsize);
			ln = rhs.ln;
		} else {
			// take over the heap buffer, rhs frees ours
			std::swap(hdata, rhs.hdata);
			std::swap(ln, rhs.ln);
			std::swap(buflen, rhs.buflen);
		}
		return *this;
	}

	const String&
	String::operator= (char *rhs)
	{
		*this = (const char*) rhs;
		return *this;
	}

	const String&
	String::operator= (const char *rhs)
	{
		if (rhs == NULL) {
			log ("rhs == NULL");
			rhs = "(null)";
		}
		size_t rhslen = strlen(rhs);
		bufsize(rhslen + 1);
		strcpy(get_data(), rhs);
		ln = rhslen;
		return *this;
	}

	const String&
	String::operator= (bool rhs)
	{
		bufsize(directsize);
		// no if/else as workaround for CLANG in case of uninitialized rhs
		if (rhs) {
			sdata[0] = '1';
		} else {
			sdata[0] = '0';
		}
		sdata[1] = '\0';
		ln = 1;
		return *this;
	}

	const String&
	String::operator= (unsigned int rhs)
	{
		bufsize(32);
		sprintf(get_data(), "%lld", LL(rhs));
		ln = strlen(get_data());
		return *this;
	}

	const String&
	String::operator= (unsigned long rhs)
	{
		bufsize(32);
		sprintf(get_data(), "%llu", (unsigned long long)rhs);
		ln = strlen(get_data());
		return *this;
	}

	const String&
	String::operator= (unsigned long long rhs)
	{
		bufsize(32);
		sprintf(get_data(), "%llu", (unsigned long long)rhs);
		ln = strlen(get_data());
		return *this;
	}

	const String&
	String::operator= (double rhs)
	{
		bufsize(32);
		format_double(get_data(), 32, rhs);
		ln = strlen(get_data());
		return *this;
	}

	const String&
	String::operator= (const void *rhs)
	{
		bufsize(32);
		sprintf(get_data(), "%p", rhs);
		ln = strlen(get_data());
		return *this;
	}

	const String&
	String::operator= (File rhs)
	{
		String tmp(rhs);
		*this = std::move(tmp);
		return *this;
	}

	const String&
	String::operator= (const JSON& rhs)
	{
		*this = rhs.get_str();
		return *this;
	}

	const String&
	String::operator= (const std::wstring& rhs)
	{
		String tmp(rhs);
		*this = std::move(tmp);
		return *this;
	}

	const String&
	String::operator=(const std::string& rhs) {
		// stop at an embedded NUL like add_memory(), copying it made
		// length() disagree with strlen(c_str())
		free_data();
		add_memory(rhs.data(), rhs.size());
		return *this;
	}

	String::String(const char* rhs, size_t len)
	{
		hdata = NULL;
		buflen = directsize;
		ln = 0;
		sdata[0] = '\0';
		add_memory(rhs, len);
	}

	String::String(const std::string& rhs) : String(rhs.data(), rhs.size())
	{
	}

	String::String(std::string_view rhs) : String(rhs.data(), rhs.size())
	{
	}

	char&
	String::front()
	{
		if (ln == 0) {
			throw Error("String::front on empty String");
		}
		return get_data()[0];
	}

	const char&
	String::front() const
	{
		if (ln == 0) {
			throw Error("String::front on empty String");
		}
		return get_data()[0];
	}

	char&
	String::back()
	{
		if (ln == 0) {
			throw Error("String::back on empty String");
		}
		return get_data()[ln - 1];
	}

	const char&
	String::back() const
	{
		if (ln == 0) {
			throw Error("String::back on empty String");
		}
		return get_data()[ln - 1];
	}

	void
	String::reserve(size_t len)
	{
		rebufsize(len + 1);
	}

	size_t
	String::find(const String& str, size_t pos) const noexcept
	{
		if (pos > ln || str.ln > ln - pos) {
			return npos;
		}
		// no embedded NUL bytes, strstr() is fine
		const char* p = strstr(get_data() + pos, str.get_data());
		return (p == NULL) ? npos : (size_t)(p - get_data());
	}

	size_t
	String::find(char c, size_t pos) const noexcept
	{
		if (pos >= ln) {
			return npos;
		}
		const char* p = (const char*)memchr(get_data() + pos, c, ln - pos);
		return (p == NULL) ? npos : (size_t)(p - get_data());
	}

	size_t
	String::rfind(const String& str, size_t pos) const noexcept
	{
		if (str.ln > ln) {
			return npos;
		}
		size_t i = std::min(pos, ln - str.ln);
		const char* d = get_data();
		for (;;) {
			if (memcmp(d + i, str.get_data(), str.ln) == 0) {
				return i;
			}
			if (i == 0) {
				return npos;
			}
			i--;
		}
	}

	size_t
	String::rfind(char c, size_t pos) const noexcept
	{
		if (ln == 0) {
			return npos;
		}
		const char* d = get_data();
		for (size_t i = std::min(pos, ln - 1) + 1; i > 0; i--) {
			if (d[i - 1] == c) {
				return i - 1;
			}
		}
		return npos;
	}

	String
	String::substr(size_t pos, size_t count) const
	{
		if (pos > ln) {
			throw Error(S + "String::substr: pos " + pos + " beyond size " + ln);
		}
		return String(get_data() + pos, std::min(count, ln - pos));
	}

	String&
	String::append(const String& str)
	{
		*this += str;
		return *this;
	}

	String&
	String::append(const char* str, size_t len)
	{
		add_memory(str, len);
		return *this;
	}

	String&
	String::append(size_t count, char c)
	{
		if (count > 0 && c == '\0') {
			throw Error("append: NUL character not allowed");
		}
		rebufsize(ln + count + 1);
		char* d = get_data();
		memset(d + ln, c, count);
		ln += count;
		d[ln] = '\0';
		return *this;
	}

	String&
	String::insert(size_t pos, const String& str)
	{
		if (pos > ln) {
			throw Error(S + "String::insert: pos " + pos + " beyond size " + ln);
		}
		if (&str == this) {
			// would read from the buffer while it is moved
			String tmp(str);
			return insert(pos, tmp);
		}
		rebufsize(ln + str.ln + 1);
		char* d = get_data();
		memmove(d + pos + str.ln, d + pos, ln - pos + 1);
		memcpy(d + pos, str.get_data(), str.ln);
		ln += str.ln;
		return *this;
	}

	bool
	String::starts_with(const String& str) const noexcept
	{
		return (str.ln <= ln && memcmp(get_data(), str.get_data(), str.ln) == 0);
	}

	bool
	String::starts_with(const char* str) const noexcept
	{
		size_t len = strlen(str);
		return (len <= ln && memcmp(get_data(), str, len) == 0);
	}

	bool
	String::starts_with(char c) const noexcept
	{
		return (ln > 0 && get_data()[0] == c);
	}

	bool
	String::ends_with(const String& str) const noexcept
	{
		return (str.ln <= ln && memcmp(get_data() + ln - str.ln, str.get_data(), str.ln) == 0);
	}

	bool
	String::ends_with(const char* str) const noexcept
	{
		size_t len = strlen(str);
		return (len <= ln && memcmp(get_data() + ln - len, str, len) == 0);
	}

	bool
	String::ends_with(char c) const noexcept
	{
		return (ln > 0 && get_data()[ln - 1] == c);
	}

	int
	String::compare_mem(const char* a, size_t alen, const char* b, size_t blen) noexcept
	{
		int res = memcmp(a, b, std::min(alen, blen));
		if (res != 0) {
			return res;
		}
		return (alen < blen) ? -1 : (alen > blen) ? 1 : 0;
	}

	// the compare() variants work in place, no temporary String
	int
	String::compare(const String& str) const noexcept
	{
		return compare_mem(get_data(), ln, str.get_data(), str.ln);
	}

	int
	String::compare(const char* str) const noexcept
	{
		return compare_mem(get_data(), ln, str, strlen(str));
	}

	int
	String::compare(size_t pos, size_t count, const String& str) const
	{
		if (pos > ln) {
			throw Error(S + "String::compare: pos " + pos + " beyond size " + ln);
		}
		return compare_mem(get_data() + pos, std::min(count, ln - pos), str.get_data(), str.ln);
	}

	int
	String::compare(size_t pos, size_t count, const char* str) const
	{
		if (pos > ln) {
			throw Error(S + "String::compare: pos " + pos + " beyond size " + ln);
		}
		return compare_mem(get_data() + pos, std::min(count, ln - pos), str, strlen(str));
	}

	int
	String::compare(size_t pos, size_t count, const String& str,
	    size_t pos2, size_t count2) const
	{
		if (pos > ln || pos2 > str.ln) {
			throw Error(S + "String::compare: pos beyond size");
		}
		return compare_mem(get_data() + pos, std::min(count, ln - pos),
		    str.get_data() + pos2, std::min(count2, str.ln - pos2));
	}

	void
	String::swap(String& other) noexcept
	{
		// the union holds the heap pointer or the inline text, both move as bytes
		char tmp[directsize];
		memcpy(tmp, sdata, directsize);
		memcpy(sdata, other.sdata, directsize);
		memcpy(other.sdata, tmp, directsize);
		std::swap(ln, other.ln);
		std::swap(buflen, other.buflen);
	}

	bool
	String::operator< (const String &rhs) const noexcept {
		// compare unsigned like strcmp(), char signedness differs between platforms
		const unsigned char* d = (const unsigned char*)get_data();
		const unsigned char* d2 = (const unsigned char*)rhs.get_data();
		for (uint64_t i = 0; i <= ln && i <= rhs.ln; i++) {
			if (d[i] > d2[i]) {
				return false;
			} else if (d[i] < d2[i]) {
				return true;
			}
		}
		return false;
	}

	bool
	String::operator> (const String &rhs) const noexcept {
		// compare unsigned like strcmp(), char signedness differs between platforms
		const unsigned char* d = (const unsigned char*)get_data();
		const unsigned char* d2 = (const unsigned char*)rhs.get_data();
		for (uint64_t i = 0; i <= ln && i <= rhs.ln; i++) {
			if (d[i] > d2[i]) {
				return true;
			} else if (d[i] < d2[i]) {
				return false;
			}
		}
		return false;
	}

	bool
	String::operator<= (const String &rhs) const noexcept {
		return !(*this > rhs);
	}

	bool
	String::operator>= (const String &rhs) const noexcept {
		return !(*this < rhs);
	}

	const String&
	String::join (const Array<String>& rhs, const String &bind)
	{
		size_t rhssize = 0;
		for (int i = 0; i <= rhs.max; i++) {
			if(rhs.exists(i)) {
				rhssize += rhs[i].ln;
			}
		}
		if (rhs.max < 0) {
			free_data();
			return *this;
		}
		bufsize(rhssize + bind.ln * rhs.max + 1);
		char* d = get_data();
		d[0] = '\0';
		size_t size = 0;
		for (int i = 0; i <= rhs.max; i++) {
			if(rhs.exists(i)) {
				memcpy(d + size, rhs[i].get_data(), rhs[i].ln + 1);
				size += rhs[i].ln;
				if (i < rhs.max) {
					memcpy(d + size, bind.get_data(), bind.ln + 1);
					size += bind.ln;
				}
			}
		}
		ln = size;
		return *this;
	}

	void
	String::push_back(char c)
	{
		if (c == 0x00) {
			// would terminate the C string, length() and c_str() would disagree
			throw Error("push_back: NUL character not allowed");
		}
		rebufsize(ln + 2);
		auto p = get_data();
		p[ln] = c;
		p[ln + 1] = '\0';
		++ln;
	}

	void
	String::push_front(char c)
	{
		rebufsize(ln + 2);
		auto p = get_data();
		memmove(p + 1, p, ln + 1);
		*p = c;
		ln++;
	}

	void
	String::pop_front()
	{
		if (ln > 0) {
			auto p = get_data();
			memmove(p, p + 1, ln);
			--ln;
		}
	}

	void
	String::pop_back()
	{
		if (ln > 0) {
			--ln;
			get_data()[ln] = '\0';
		}
	}

	size_t
	String::u_length() const
	{
		// count only, a const object must not be modified (thread safety)
		return utf8_decode(get_data(), ln, NULL);
	}

	// decodes UTF-8 into out (if not NULL) and returns the number of code points
	// up to the first decoded 0, with the rules of utf8_seq(): an invalid byte
	// gives u_replacement (it was skipped before and could also swallow the
	// following character)
	size_t
	String::utf8_decode(const char* da, size_t ln, uint32_t* out) noexcept
	{
		size_t pos = 0;
		const char* end = da + ln;
		for (const char* p = da; p < end; ) {
			uint32_t c;
			p += utf8_seq(p, end, &c);
			if (out != NULL) {
				out[pos] = c;
			} else if (c == 0) {
				break;
			}
			pos++;
		}
		return pos;
	}

	bool
	String::is_valid_utf8() const noexcept
	{
		const char* p = c_str();
		const char* end = p + length();
		while (p < end) {
			if ((uint8_t)*p < 0x80) {
				p++;
				continue;
			}
			// utf8_seq() gives a length of 1 only for ASCII or an invalid byte
			size_t n = utf8_seq(p, end, NULL);
			if (n == 1) {
				return false;
			}
			p += n;
		}
		return true;
	}

	void
	String::add_uint32(uint32_t data)
	{
		if (data == 0x00) {
			// would terminate the C string
			throw Error("add_uint32: NUL character not allowed");
		}
		if ((data >= 0xd800 && data <= 0xdfff) || data >= 0x110000) {
			// UTF-16 surrogates and values above the RFC3629 limit
			// have no valid UTF-8 encoding
			data = u_replacement;
		}
		if (data < 0x80) {
			push_back(data & 0x7f);
		} else if (data < 0x0800) {
			push_back(0xc0 + ((data >> 6) & 0x1f));
			push_back(0x80 + (((data >> 0) & 0x3f)));
		} else if (data < 0x10000) {
			push_back(0xe0 + ((data >> 12) & 0x0f));
			push_back(0x80 + (((data >> 6) & 0x3f)));
			push_back(0x80 + (((data >> 0) & 0x3f)));
		} else {
			push_back(0xf0 + ((data >> 18) & 0x07));
			push_back(0x80 + (((data >> 12) & 0x3f)));
			push_back(0x80 + (((data >> 6) & 0x3f)));
			push_back(0x80 + (((data >> 0) & 0x3f)));
		}
	}

	std::wstring
	String::w_str() const
	{
		std::wstring ret;

		for (uint32_t c : u_chars()) {
			ret.push_back(c);
		}

		return ret;
	}

	String
	String::operator+(const String &rhs) const {
		String nstr(*this);
		nstr += rhs;
		return nstr;
	}

	String
	String::operator+(String &&rhs) const {
		String nstr(*this);
		nstr += std::move(rhs);
		return nstr;
	}

	void
	String::add_memory(const void* data, size_t len)
	{
		if (len == 0) {
			return;
		}
		// the String is NUL-terminated, so stop at an embedded NUL byte
		const void* nul = memchr(data, '\0', len);
		if (nul != NULL) {
			len = (const char*)nul - (const char*)data;
		}
		rebufsize(ln + len + 1);
		memcpy(this->get_data() + ln, data, len);
		ln += len;
		this->get_data()[ln] = '\0';
	}

	String&
	String::operator+= (const String &rhs)
	{
		if (rhs.ln == 0) {
			return *this;
		}
		rebufsize(ln + rhs.ln + 1);
		memcpy(get_data() + ln, rhs.get_data(), rhs.ln + 1);
		ln += rhs.ln;
		return *this;
	}

	String&
	String::operator+= (String &&rhs)
	{
		if (rhs.ln == 0) {
			return *this;
		}
		if (ln == 0 && buflen == directsize) {
			std::swap(ln, rhs.ln);
			std::swap(hdata, rhs.hdata);
			std::swap(buflen, rhs.buflen);
		} else {
			rebufsize(ln + rhs.ln + 1);
			memcpy(get_data() + ln, rhs.get_data(), rhs.ln + 1);
			ln += rhs.ln;
		}
		return *this;
	}

	String&
	String::operator+= (const Array<String>& rhs)
	{
		String tmp;
		tmp = rhs;
		*this += std::move(tmp);
		return *this;
	}

	String&
	String::operator+= (const char *rhs)
	{
		if (rhs == NULL) {
			log ("rhs == NULL");
			rhs = "(null)";
		}
		size_t rhslen = strlen(rhs);
		rebufsize(ln + rhslen + 1);
		strcpy(get_data() + ln, rhs);
		ln += rhslen;
		return *this;
	}

	String&
	String::operator+=(bool rhs)
	{
		return (*this) += String(rhs);
	}

	String&
	String::operator+=(char rhs)
	{
		return (*this) += String(rhs);
	}

	String&
	String::operator+=(short rhs)
	{
		return (*this) += String(rhs);
	}

	String&
	String::operator+=(int rhs)
	{
		return (*this) += String(rhs);
	}

	String&
	String::operator+=(long rhs)
	{
		return (*this) += String(rhs);
	}

	String&
	String::operator+=(long long rhs)
	{
		return (*this) += String(rhs);
	}

	String&
	String::operator+=(unsigned char rhs)
	{
		return (*this) += String(rhs);
	}

	String&
	String::operator+=(unsigned short rhs)
	{
		return (*this) += String(rhs);
	}

	String&
	String::operator+=(unsigned int rhs)
	{
		return (*this) += String(rhs);
	}

	String&
	String::operator+=(unsigned long rhs)
	{
		return (*this) += String(rhs);
	}

	String&
	String::operator+=(unsigned long long rhs)
	{
		return (*this) += String(rhs);
	}

	String&
	String::operator+=(double rhs)
	{
		return (*this) += String(rhs);
	}

	String&
	String::operator+=(const void *rhs)
	{
		return (*this) += String(rhs);
	}

	void
	String::resize(size_t rhs)
	{
		if (rhs < ln) {
			get_data()[rhs] = '\0';
			ln = rhs;
		}
	}

	const char&
	String::operator[](const size_t i) const
	{
		cassert(i <= ln);
		return get_data()[i];
	};

	char&
	String::operator[](const size_t i)
	{
		cassert(i <= ln);
		return get_data()[i];
	};

	const char&
	String::at(const size_t i) const
	{
		cassert(i <= ln);
		return get_data()[i];
	};

	char&
	String::at(const size_t i)
	{
		cassert(i <= ln);
		return get_data()[i];
	};

	void
	String::lower() noexcept
	{
		for (size_t i = 0; i < ln; i++)
			get_data()[i] = tolower(get_data()[i]);
	}

	void
	String::upper() noexcept
	{
		for (size_t i = 0; i < ln; i++)
			get_data()[i] = toupper(get_data()[i]);
	}

	bool
	String::strncmp(int64_t frompos, const String &rhs) const
	{
		cassert(frompos >= 0);

		if ((size_t)frompos > ln || ln - frompos < rhs.ln) {
			return false;
		}
		return (::strncmp(get_data() + frompos, rhs.get_data(), rhs.ln) == 0);
	}

	bool
	String::strncmp(const String &rhs, size_t len) const noexcept
	{
		return (::strncmp(get_data(), rhs.get_data(), len) == 0);
	}

	bool
	String::strncmp(const String &rhs) const noexcept
	{
		if (ln < rhs.ln) {
			return false;
		}
		return (::strncmp(get_data(), rhs.get_data(), rhs.ln) == 0);
	}

	bool
	String::strncmp(const char *rhs) const noexcept
	{
		return (::strncmp(get_data(), rhs, strlen(rhs)) == 0);
	}

	String
	String::u_cut(size_t begin, ssize_t end) const
	{
		// the same rules as cut(), counted in code points: end is inclusive,
		// end < 0 or end == u_length() means up to the end
		// the bytes are copied unchanged, invalid sequences included
		const char* data = get_data();
		size_t num = 0;
		size_t bbegin = ln;
		size_t bend = ln;
		const bool toend = (end < 0);
		for (u_iterator it = u_begin(); it != u_end(); ++it, ++num) {
			if (num == begin) {
				bbegin = it.offset();
			}
			if (!toend && num == (size_t)end) {
				bend = it.offset() + it.size();
			}
		}
		if (begin > num) {
			throw Error(String("String::u_cut begin beyond size"));
		}
		if (!toend && (size_t)end > num) {
			throw Error(String("String::u_cut end beyond size"));
		}
		if (!toend && end + 1 < (ssize_t)begin) {
			throw Error(String("String::u_cut end before begin"));
		}
		String ret;
		if (bend > bbegin) {
			ret.add_memory(data + bbegin, bend - bbegin);
		}
		return ret;
	}

	String
	String::u_substr(size_t pos, size_t count) const
	{
		// one pass: byte offset of code point pos and of code point pos + count
		size_t num = 0;
		size_t bbegin = npos;
		size_t bend = ln;
		for (u_iterator it = u_begin(); it != u_end(); ++it, ++num) {
			if (num == pos) {
				bbegin = it.offset();
			}
			if (bbegin != npos && num - pos == count) {
				bend = it.offset();
				break;
			}
		}
		if (bbegin == npos) {
			if (pos != num) {
				throw Error(S + "String::u_substr: pos " + pos + " beyond u_length " + num);
			}
			// pos == u_length(): empty, like substr(size())
			bbegin = ln;
		}
		return String(get_data() + bbegin, bend - bbegin);
	}

	String
	String::cut(size_t begin, ssize_t end) const
	{
		String ret;

		if (begin > ln) {
			throw Error(String("String::cut begin beyond size"));
		}
		if (end > (ssize_t)ln) {
			throw Error(String("String::cut end beyond size"));
		}
		ret = get_data() + begin;
		if (end >= 0) {
			// end is inclusive; end == ln was accepted before, treat it as "up to the end"
			if (end >= (ssize_t)ln) {
				end = (ssize_t)ln - 1;
			}
			ssize_t len = end + 1 - (ssize_t)begin;
			if (len < 0) {
				throw Error(String("String::cut end before begin"));
			}
			if ((size_t)len < ret.ln) {
				ret.get_data()[len] = '\0';
				ret.ln = strlen(ret.get_data());
			}
		}
		return ret;
	}

	Array<String>
	String::CSVsplit() const
	{
		Array<String> ret;
		bool quote = false;
		String tmpres;
		const char *pos;
		int i = 0;

		for (pos = get_data(); *pos != '\0'; pos++) {
			if (*pos == '"') {
				quote = !quote;
			} else {
				if (*pos == ';' && !quote) {
					ret[i++] = std::move(tmpres);
					tmpres = "";
				} else {
					tmpres.rebufsize(tmpres.ln + 2);
					tmpres.get_data()[tmpres.ln] = *pos;
					tmpres.ln++;
					tmpres.get_data()[tmpres.ln] = '\0';
				}
			}
		}
		ret[i++] = std::move(tmpres);

		return ret;
	}

	Array<String>
	String::linesplit() const
	{
		Array<String> ret;

		String buf = *this;
		String tmp;
		bool moredata = false;
		char *pos;
		char *lastpos;
		for (pos = lastpos = buf.get_data(); pos < (buf.get_data() + buf.ln); pos++) {
			if (pos[0] == '\n') {
				pos[0] = '\0';
				if (pos[1] == '\r') {
					pos[1] = '\0';
					pos++;
				}
				tmp = lastpos;
				lastpos = pos + 1;
				ret << tmp;
				moredata = false;
			} else if (pos[0] == '\r') {
				pos[0] = '\0';
				if (pos[1] == '\n') {
					pos[1] = '\0';
					pos++;
				}
				tmp = lastpos;
				lastpos = pos + 1;
				ret << tmp;
				moredata = false;
			} else {
				moredata = true;
			}
		}
		if (moredata) {
			tmp = lastpos;
			ret << lastpos;
		}
		return ret;
	}

	Array<String>
	String::strsplit(String delim) const
	{
		Array<String> ret;
		String tmp;
		char *match;
		char *start = (char*)get_data();
		char *oldstart;
		size_t length;

		if (delim.ln == 0) {
			// an empty delimiter would match everywhere, return the whole string
			ret[0] = *this;
			return ret;
		}
		do {
			match = strstr(start, delim.get_data());
			oldstart = start;
			if (match != NULL) {
				start = &match[delim.ln];
				length = match - oldstart;
			} else {
				length = get_data() + ln - oldstart;
			}
			tmp.bufsize(length + 1);
			for (size_t i = 0; i < length; i++) {
				tmp.get_data()[i] = oldstart[i];
			}
			tmp.get_data()[length] = '\0';
			tmp.ln = length;
			ret[ret.max + 1] = std::move(tmp);
		} while (match != NULL);

		return ret;
	}

	Array<String>
	String::split(String delim) const
	{
		Array<String> ret;
		int i;
		char *res;
		char *tmp;
		String copy(*this);

		i = 0;
		tmp = copy.get_data();
		do {
			res = strsep(&tmp, delim.c_str());
			if (res != NULL) {
				ret[i] = res;
				i++;
			}
		} while (res != NULL);

		return ret;
	}

	Array<String>
	String::split(String delim, int64_t len) const
	{
		Array<String> ret;
		int i;
		char *res;
		char *tmp;
		String copy(*this);

		i = 0;
		tmp = copy.get_data();
		do {
			if (i + 1 == len && tmp != NULL) {
				ret[i] = tmp;
				res = NULL;
			} else {
				res = strsep(&tmp, delim.c_str());
				if (res != NULL) {
					ret[i] = res;
					i++;
				}
			}
		} while (res != NULL);

		return ret;
	}

	bool
	String::contains(const String& rhs) const noexcept
	{
		if (strstr(get_data(), rhs.get_data()) != NULL) {
			return true;
		}
		return false;
	}

	String
	String::trim() const
	{
		String ret;
		ssize_t first = 0;
		ssize_t last = ln - 1;
		char c;

		for (ssize_t i = 0; i < (ssize_t)ln; i++) {
			c = get_data()[i];
			if (c == ' ' || c == '\t' || c == '\v' || c == '\r' || c == '\n') {
				first = i + 1;
			} else {
				break;
			}
		}
		for (ssize_t i = ln - 1; i >= 0; i--) {
			c = get_data()[i];
			if (c == ' ' || c == '\t' || c == '\v' || c == '\r' || c == '\n') {
				last = i - 1;
			} else {
				break;
			}
		}

		if (first > (ssize_t)ln - 1 || last < 0) {
			return ret;
		}

		ret = substr(first, last - first + 1);
		return ret;
	}

	String
	String::trimstart() const
	{
		String ret;
		ssize_t first = 0;
		char c;

		for (ssize_t i = 0; i < (ssize_t)ln; i++) {
			c = get_data()[i];
			if (c == ' ' || c == '\t' || c == '\v' || c == '\r' || c == '\n') {
				first = i + 1;
			} else {
				break;
			}
		}

		if (first > (ssize_t)ln - 1) {
			return ret;
		}

		ret = substr(first);
		return ret;
	}

	String
	String::trimend() const
	{
		String ret;
		ssize_t last = ln - 1;
		char c;

		for (ssize_t i = ln - 1; i >= 0; i--) {
			c = get_data()[i];
			if (c == ' ' || c == '\t' || c == '\v' || c == '\r' || c == '\n') {
				last = i - 1;
			} else {
				break;
			}
		}

		if (last < 0) {
			return ret;
		}

		ret = substr(0, last + 1);
		return ret;
	}
	String
	String::trimstart(const char value) const
	{
		String ret;
		ssize_t first = 0;
		ssize_t last = ln - 1;

		for (ssize_t i = 0; i < (ssize_t)ln; i++) {
			if (get_data()[i] == value) {
				first = i + 1;
			} else {
				break;
			}
		}

		if (first > (ssize_t)ln - 1 || last < 0) {
			return ret;
		}

		ret = substr(first, last - first + 1);
		return ret;
	}

	String
	String::trimend(const char value) const
	{
		String ret;
		ssize_t first = 0;
		ssize_t last = ln - 1;

		for (ssize_t i = ln - 1; i >= 0; i--) {
			if (get_data()[i] == value) {
				last = i - 1;
			} else {
				break;
			}
		}

		if (first > (ssize_t)ln - 1 || last < 0) {
			return ret;
		}

		ret = substr(first, last - first + 1);
		return ret;
	}

	bool
	String::replacefirst(const String &search, const String &replace)
	{
		char *match;
		String tmp;

		if (search.ln == 0) {
			return false;
		}
		match = strstr(get_data(), search.get_data());
		if (match != NULL) {
			*match = '\0';
			tmp = get_data();
			tmp += replace;
			tmp += (match + search.ln);
			*this = std::move(tmp);
			return true;
		}
		return false;
	}

	int
	String::replace(const String &search, const String &replace)
	{
		char *match;
		char *remaining;
		String tmp;
		int matches = 0;

		if (search.ln == 0) {
			return 0;
		}
		match = strstr(get_data(), search.get_data());
		remaining = get_data();
		while (match != NULL) {
			matches++;
			*match = '\0';
			tmp += remaining;
			tmp += replace;
			remaining = match + search.ln;
			match = strstr(remaining, search.get_data());
		}
		if (matches > 0) {
			tmp += remaining;
			*this = std::move(tmp);
		}
		return matches;
	}

	double
	String::getd() const noexcept
	{
		double ret;

		ret = strtod(get_data(), NULL);
		return ret;
	}

	long long
	String::getll() const noexcept
	{
		long long ret;
		char* res;

		ret = strtoll(get_data(), &res, 10);
		if (res == get_data()) {
			//TError(S + "non numeric input data in" + *this);
			log(S + "non numeric input data in " + *this);
		}
		return ret;
	}

	String
	String::re_subst(const String& re)
	{
		String ret;
		// the implementation below is unfinished and disabled,
		// silently returning an empty string would hide that from the caller
		throw Error("String::re_subst is not implemented");
#ifdef no_yet
		regex_t rx;
		int res;
		Array<String> splitre;
		const size_t err_bufsize = 1024;
		regmatch_t pmatch;

		splitre = re.split("/");
		cassert(splitre.max == 2);
		cassert(splitre[0] == "s");

		String lh = splitre[1];
		String rh = splitre[2];

		res = regcomp(&rx, lh.c_str(), REG_EXTENDED);
		if (res != 0) {
			std::unique_ptr<char[]> error(new char[err_bufsize]);
			regerror(res, &rx, error.get(), err_bufsize);
			//regfree(&rx);
			throw Error(String(error.get()));
		}
		pmatch.rm_so = 0;
		pmatch.rm_eo = ln;
		res = regexec(&rx, get_data(), 0, &pmatch, 0);
		if (res == REG_NOMATCH) {
			regfree(&rx);
			return (*this);
		}

		if (res != 0) {
			std::unique_ptr<char[]> error(new char[err_bufsize]);
			regerror(res, &rx, error.get(), err_bufsize);
			regfree(&rx);
			throw Error(String(error.get()));
		}

		const char *rp;
		const char *wp;
		VarPattern *pat;
		if (pat->matches[0].rm_so > 0) {
			for (int i = 0; i < pat->matches[0].rm_so; i++) {
				ret.push_back(wp[i]);
			}
		}
		for (rp = rh.c_str(); *rp; rp++) {
			if ((*rp == '\\') && ((rp[1] == '&') || (rp[1] == '\\'))) {
				ret.push_back(rp[i]);
				rp++;

			} else if ((*rp == '&') ||
			    ((*rp == '\\') && isdigit((unsigned char)rp[1]))) {
				int n;
				const char *subbuf;
				int sublen;
				char errstr[3];

				if (*rp == '&') {
					n = 0;
					errstr[0] = '&';
					errstr[1] = '\0';
				} else {
					n = rp[1] - '0';
					errstr[0] = '\\';
					errstr[1] = rp[1];
					errstr[2] = '\0';
					rp++;
				}

				if (n > pat->nsub) {
					regfree(&rx);
					throw Error(S + "No subexpression " + &errstr[0]);

				} else if ((pat->matches[n].rm_so == -1) && (pat->matches[n].rm_eo == -1)) {
					regfree(&rx);
					throw Error(S + "No match for subexpression " + &errstr[0]);

				} else {
					subbuf = wp + pat->matches[n].rm_so;
					sublen = pat->matches[n].rm_eo - pat->matches[n].rm_so;
				}

				if (sublen > 0) {
					for (int i = 0; i < sublen; i++) {
						ret.push_back(subbuf[i]);
					}
				}
			} else {
				ret.push_back(*rp);
			}
		}
		wp += pat->matches[0].rm_eo;
		if (*wp) {
			ret += wp;
		}

		regfree(&rx);

#endif
		return ret;
	}

	bool
	String::re_comp(const String& re) const
	{
		regex_t rx;
		int res;
		regmatch_t pmatch;
		const size_t err_bufsize = 1024;

		//log(S + "compare " + *this + " with " + re);
		res = regcomp(&rx, re.c_str(), REG_EXTENDED);
		if (res != 0) {
			std::unique_ptr<char[]> error(new char[err_bufsize]);
			regerror(res, &rx, error.get(), err_bufsize);
			//regfree(&rx);
			throw Error(String(error.get()));
		}
		pmatch.rm_so = 0;
		pmatch.rm_eo = ln;
		res = regexec(&rx, get_data(), 0, &pmatch, 0);
		if (res != 0 && res != REG_NOMATCH) {
			std::unique_ptr<char[]> error(new char[err_bufsize]);
			regerror(res, &rx, error.get(), err_bufsize);
			regfree(&rx);
			throw Error(String(error.get()));
		}
		regfree(&rx);

		if (res == REG_NOMATCH) {
			return false;
		}
		return true;
	}

	const String&
	String::printf(const char* format, ...)
	{
		va_list ap;
		char *tmp;
		va_start(ap, format);
		int res = vasprintf(&tmp, format, ap);
		va_end(ap);
		if (res < 0) {
			throw std::bad_alloc();
		}
		// free our old buffer only after formatting, the arguments may point into it
		free_data();
		ln = strlen(tmp);
		if ((ln + 1) <= directsize) {
			buflen = directsize;
			strcpy(sdata, tmp);
			free(tmp);
		} else {
			hdata = tmp;
			buflen = ln + 1;
		}
		return *this;
	}

	bool
	String::is_numeric() noexcept
	{
		for (size_t i = 0; i < ln; i++) {
			if (get_data()[i] < '0' || get_data()[i] > '9') {
				return false;
			}
		}
		return true;
	}

	void
	String::reverse()
	{
		String tmp;
		for (int64_t i = ln - 1, j = 0; i >= 0; i--, j++) {
			tmp.push_back(get_data()[i]);
		}
		(*this) = std::move(tmp);
	}

	const String&
	String::convert(const String& from, const String& to, const bool ignore)
	{
		if (ln != 0) {
			const size_t tmpbuflen = ln * 4 + 4;
			std::unique_ptr<char[]> tmpbuf(new char[tmpbuflen]);
			iconv_t ic = iconv_open(ignore ? (to + "//IGNORE").c_str() : to.c_str(), from.c_str());
			if (ic == (iconv_t)-1) {
				TError(S + "iconv_open failed for " + from + " -> " + to + ": " + get_strerror(errno));
			}
			ssize_t res;
			// get_data() handles both storage types (inline and heap)
			char* inbuf = get_data();
			size_t inbuflen = ln;
			char *outbuf = tmpbuf.get();
			size_t outbuflen = tmpbuflen - 1;
			while(inbuflen > 0) {
				// those Linux idiots are so clever to return -1 on error with an unsigned size_t.
				res = (ssize_t)iconv(ic, &inbuf, &inbuflen, &outbuf, &outbuflen);
				if (res < 0) {
					if (errno == E2BIG) {
						iconv_close(ic);
						TError(S + "conversion output buffer too small");
					}
					if (errno == EILSEQ || errno == EINVAL) {
						// input encoding error
						// skip a byte and continue with the rest
						log("iconv conversion error");
						inbuf++;
						inbuflen--;
					} else {
						iconv_close(ic);
						TError(S + "unknown conversion failure");
					}
				}
			}
			// flush the shift state of stateful encodings
			if ((ssize_t)iconv(ic, NULL, NULL, &outbuf, &outbuflen) < 0) {
				iconv_close(ic);
				TError(S + "conversion output buffer too small");
			}
			iconv_close(ic);
			// copy by length, UTF-16/UTF-32 output contains NUL bytes
			const size_t outlen = outbuf - tmpbuf.get();
			bufsize(outlen + 1);
			memcpy(get_data(), tmpbuf.get(), outlen);
			get_data()[outlen] = '\0';
			ln = outlen;
		}
		return *this;
	}

	bool
	String::test_utf() const
	{
		if (ln != 0) {
			for (uint64_t i = 0; i <= ln; i++) {
				int continuation = 0;
				if ((get_data()[i] & 0xe0) == 0xc0) {
					// 2 byte encoding
					continuation = 1;
				} else if ((get_data()[i] & 0xf0) == 0xe0) {
					// 3 byte encoding
					continuation = 2;
				} else if ((get_data()[i] & 0xf8) == 0xf0) {
					// 4 byte encoding
					continuation = 3;
				} else if (get_data()[i] & 0x80) {
					return false;
				}
				for (int j = 0; j < continuation; j++) {
					// test for continuation characters
					i++;
					if (i > ln || ((get_data()[i] & 0xc0) != 0x80)) {
						return false;
					}
				}
			}
		}
		return true;
	}

	SArray<uint8_t>
	String::hex_to_bytes() const
	{
		SArray<uint8_t> ret;

		for (size_t i = 0; (i + 1) < ln; i += 2) {
			const uint8_t b = (nibbletobin(get_data()[i]) << 4) | nibbletobin(get_data()[i + 1]);
			ret << b;
		}

		return ret;
	}

	String
	String::tinfo() const
	{
		String ret;
		ret << "(" << typeid(*this).name() << "@" << this << ")";
		return ret;
	}

	void
	String::log(int priority, const String& str) const noexcept
	{
		syslog(priority, "%s %s", str.c_str(), tinfo().c_str());
	}

	void
	String::log(int priority, const char *str) const noexcept
	{
		syslog(priority, "%s %s", str, tinfo().c_str());
	}

	void
	String::log(const String& str) const noexcept
	{
		log(LOG_DEBUG, str);
	}

	void
	String::log(const char *str) const noexcept
	{
		log(LOG_DEBUG, str);
	}

	std::ostream&
	operator<< (std::ostream& out, const String& rh)
	{
		out.write(rh.get_data(), rh.ln);
		return out;
	}

	bool
	String::isGSMAAlphabet() const
	{
		for (uint32_t c : u_chars()) {
			switch(c) {
				// https://www.unicode.org/Public/MAPPINGS/ETSI/GSM0338.TXT

				//# GSM0338.TXT
				//# Date: 2015-12-02 23:55:00 GMT [KW]
				//# © 2015 Unicode®, Inc.
				//# For terms of use, see http://www.unicode.org/terms_of_use.html
				//#
				//#	Name:             GSM 03.38 to Unicode
				//#	Unicode version:  3.0
				//#	Table version:    2.0
				//#	Table format:     Format A
				//#	Date:             2009 Nov 10 (header updated: 2015 December 02)
				//#	Authors:          Ken Whistler
				//#                         Kent Karlsson
				//#                         Markus Kuhn
				//#
				//#	General notes:
				//#
				//#	This table contains the data the Unicode Consortium has on how
				//#       ETSI GSM 03.38 7-bit default alphabet characters map into Unicode.
				//#	This mapping is based on ETSI TS 100 900 V7.2.0 (1999-07), with
				//#	a correction of 0x09 to *small* c-cedilla, instead of *capital*
				//#	C-cedilla.
				//#
				//#	Format:  Three tab-separated columns
				//#		 Column #1 is the ETSI GSM 03.38 7-bit default alphabet 
				//#                             code (in hex as 0xXX, or 0xXXXX for double-byte
				//#                             sequences)
				//#		 Column #2 is the Unicode scalar value (in hex as 0xXXXX)
				//#		 Column #3 the Unicode name (follows a comment sign, '#')
				//#
				//#	The entries are in ETSI GSM 03.38 7-bit default alphabet code order.
				//#
				//#       Note that ETSI GSM 03.38 also allows for the use of UCS-2 (UTF-16
				//#       restricted to the BMP) in GSM/SMS messages.
				//#
				//#	Note also that there are commented Greek mappings for some 
				//#	capital Latin characters. This follows from the clear intent
				//#	of the ETSI GSM 03.38 to have glyph coverage for the uppercase
				//#	Greek alphabet by reusing Latin letters that have the same 
				//#	form as an uppercase Greek letter. Conversion implementations 
				//#	should be aware of this fact.
				//#
				//#       The ETSI GSM 03.38 specification shows an uppercase C-cedilla
				//#       glyph at 0x09. This may be the result of limited display
				//#       capabilities for handling characters with descenders. However, the
				//#       language coverage intent is clearly for the lowercase c-cedilla, as shown
				//#       in the mapping below. The mapping for uppercase C-cedilla is shown
				//#       in a commented line in the mapping table.
				//#
				//#	The ESC character 0x1B is
				//#	mapped to the no-break space character, unless it is part of a
				//#	valid ESC sequence, to facilitate round-trip compatibility in
				//#	the presence of unknown ESC sequences.
				//#
				//#	case 0x00: is NULL (when followed only by 0x00 up to the
				//#	end of (fixed byte length) message, possibly also up to
				//#	FORM FEED.  But 0x00 is also the code for COMMERCIAL AT
				//#	when some other character (CARRIAGE RETURN if nothing else)
				//#	comes after the 0x00.
				//#
				//#	Version history
				//#	1.0 version: first creation
				//#	1.1 version: fixed problem with the wrong line being a comment,
				//#			added text regarding 0x00's interpretation,
				//#                       added second mapping for C-cedilla,
				//#                       added mapping of 0x1B escape to NBSP for display.
				//#   1.2 version: fixed fallback mapping for 0x03A5.
				//#
				//#   2.0 version: updates to copyright notice and terms of use; no
				//#       changes to character mappings
				//#
				//#	Updated versions of this file may be found in:
				//#		http://www.unicode.org/Public/MAPPINGS/
				//#
				//#	Any comments or problems, contact us at:
				//#       http://www.unicode.org/reporting.html
				//#
				/*0x00*/	case 0x0040:	//#	COMMERCIAL AT
				//#0x00	case 0x0000:	#	NULL (see note above)
				/*0x01*/	case 0x00A3:	//#	POUND SIGN
				/*0x02*/	case 0x0024:	//#	DOLLAR SIGN
				/*0x03*/	case 0x00A5:	//#	YEN SIGN
				/*0x04*/	case 0x00E8:	//#	LATIN SMALL LETTER E WITH GRAVE
				/*0x05*/	case 0x00E9:	//#	LATIN SMALL LETTER E WITH ACUTE
				/*0x06*/	case 0x00F9:	//#	LATIN SMALL LETTER U WITH GRAVE
				/*0x07*/	case 0x00EC:	//#	LATIN SMALL LETTER I WITH GRAVE
				/*0x08*/	case 0x00F2:	//#	LATIN SMALL LETTER O WITH GRAVE
				/*0x09*/	case 0x00E7:	//#	LATIN SMALL LETTER C WITH CEDILLA
				//#0x09	case 0x00C7:	#	LATIN CAPITAL LETTER C WITH CEDILLA (see note above)
				/*0x0A*/	case 0x000A:	//#	LINE FEED
				/*0x0B*/	case 0x00D8:	//#	LATIN CAPITAL LETTER O WITH STROKE
				/*0x0C*/	case 0x00F8:	//#	LATIN SMALL LETTER O WITH STROKE
				/*0x0D*/	case 0x000D:	//#	CARRIAGE RETURN
				/*0x0E*/	case 0x00C5:	//#	LATIN CAPITAL LETTER A WITH RING ABOVE
				/*0x0F*/	case 0x00E5:	//#	LATIN SMALL LETTER A WITH RING ABOVE
				/*0x10*/	case 0x0394:	//#	GREEK CAPITAL LETTER DELTA
				/*0x11*/	case 0x005F:	//#	LOW LINE
				/*0x12*/	case 0x03A6:	//#	GREEK CAPITAL LETTER PHI
				/*0x13*/	case 0x0393:	//#	GREEK CAPITAL LETTER GAMMA
				/*0x14*/	case 0x039B:	//#	GREEK CAPITAL LETTER LAMDA
				/*0x15*/	case 0x03A9:	//#	GREEK CAPITAL LETTER OMEGA
				/*0x16*/	case 0x03A0:	//#	GREEK CAPITAL LETTER PI
				/*0x17*/	case 0x03A8:	//#	GREEK CAPITAL LETTER PSI
				/*0x18*/	case 0x03A3:	//#	GREEK CAPITAL LETTER SIGMA
				/*0x19*/	case 0x0398:	//#	GREEK CAPITAL LETTER THETA
				/*0x1A*/	case 0x039E:	//#	GREEK CAPITAL LETTER XI
				/*0x1B*/	case 0x00A0:	//#	ESCAPE TO EXTENSION TABLE (or displayed as NBSP, see note above)
				/*0x1B0A*/	case 0x000C:	//#	FORM FEED
				/*0x1B14*/	case 0x005E:	//#	CIRCUMFLEX ACCENT
				/*0x1B28*/	case 0x007B:	//#	LEFT CURLY BRACKET
				/*0x1B29*/	case 0x007D:	//#	RIGHT CURLY BRACKET
				/*0x1B2F*/	case 0x005C:	//#	REVERSE SOLIDUS
				/*0x1B3C*/	case 0x005B:	//#	LEFT SQUARE BRACKET
				/*0x1B3D*/	case 0x007E:	//#	TILDE
				/*0x1B3E*/	case 0x005D:	//#	RIGHT SQUARE BRACKET
				/*0x1B40*/	case 0x007C:	//#	VERTICAL LINE
				/*0x1B65*/	case 0x20AC:	//#	EURO SIGN
				/*0x1C*/	case 0x00C6:	//#	LATIN CAPITAL LETTER AE
				/*0x1D*/	case 0x00E6:	//#	LATIN SMALL LETTER AE
				/*0x1E*/	case 0x00DF:	//#	LATIN SMALL LETTER SHARP S (German)
				/*0x1F*/	case 0x00C9:	//#	LATIN CAPITAL LETTER E WITH ACUTE
				/*0x20*/	case 0x0020:	//#	SPACE
				/*0x21*/	case 0x0021:	//#	EXCLAMATION MARK
				/*0x22*/	case 0x0022:	//#	QUOTATION MARK
				/*0x23*/	case 0x0023:	//#	NUMBER SIGN
				/*0x24*/	case 0x00A4:	//#	CURRENCY SIGN
				/*0x25*/	case 0x0025:	//#	PERCENT SIGN
				/*0x26*/	case 0x0026:	//#	AMPERSAND
				/*0x27*/	case 0x0027:	//#	APOSTROPHE
				/*0x28*/	case 0x0028:	//#	LEFT PARENTHESIS
				/*0x29*/	case 0x0029:	//#	RIGHT PARENTHESIS
				/*0x2A*/	case 0x002A:	//#	ASTERISK
				/*0x2B*/	case 0x002B:	//#	PLUS SIGN
				/*0x2C*/	case 0x002C:	//#	COMMA
				/*0x2D*/	case 0x002D:	//#	HYPHEN-MINUS
				/*0x2E*/	case 0x002E:	//#	FULL STOP
				/*0x2F*/	case 0x002F:	//#	SOLIDUS
				/*0x30*/	case 0x0030:	//#	DIGIT ZERO
				/*0x31*/	case 0x0031:	//#	DIGIT ONE
				/*0x32*/	case 0x0032:	//#	DIGIT TWO
				/*0x33*/	case 0x0033:	//#	DIGIT THREE
				/*0x34*/	case 0x0034:	//#	DIGIT FOUR
				/*0x35*/	case 0x0035:	//#	DIGIT FIVE
				/*0x36*/	case 0x0036:	//#	DIGIT SIX
				/*0x37*/	case 0x0037:	//#	DIGIT SEVEN
				/*0x38*/	case 0x0038:	//#	DIGIT EIGHT
				/*0x39*/	case 0x0039:	//#	DIGIT NINE
				/*0x3A*/	case 0x003A:	//#	COLON
				/*0x3B*/	case 0x003B:	//#	SEMICOLON
				/*0x3C*/	case 0x003C:	//#	LESS-THAN SIGN
				/*0x3D*/	case 0x003D:	//#	EQUALS SIGN
				/*0x3E*/	case 0x003E:	//#	GREATER-THAN SIGN
				/*0x3F*/	case 0x003F:	//#	QUESTION MARK
				/*0x40*/	case 0x00A1:	//#	INVERTED EXCLAMATION MARK
				/*0x41*/	case 0x0041:	//#	LATIN CAPITAL LETTER A
				//#0x41	case 0x0391:	#	GREEK CAPITAL LETTER ALPHA
				/*0x42*/	case 0x0042:	//#	LATIN CAPITAL LETTER B
				//#0x42	case 0x0392:	#	GREEK CAPITAL LETTER BETA
				/*0x43*/	case 0x0043:	//#	LATIN CAPITAL LETTER C
				/*0x44*/	case 0x0044:	//#	LATIN CAPITAL LETTER D
				/*0x45*/	case 0x0045:	//#	LATIN CAPITAL LETTER E
				//#0x45	case 0x0395:	#	GREEK CAPITAL LETTER EPSILON
				/*0x46*/	case 0x0046:	//#	LATIN CAPITAL LETTER F
				/*0x47*/	case 0x0047:	//#	LATIN CAPITAL LETTER G
				/*0x48*/	case 0x0048:	//#	LATIN CAPITAL LETTER H
				//#0x48	case 0x0397:	#	GREEK CAPITAL LETTER ETA
				/*0x49*/	case 0x0049:	//#	LATIN CAPITAL LETTER I
				//#0x49	case 0x0399:	#	GREEK CAPITAL LETTER IOTA
				/*0x4A*/	case 0x004A:	//#	LATIN CAPITAL LETTER J
				/*0x4B*/	case 0x004B:	//#	LATIN CAPITAL LETTER K
				//#0x4B	case 0x039A:	#	GREEK CAPITAL LETTER KAPPA
				/*0x4C*/	case 0x004C:	//#	LATIN CAPITAL LETTER L
				/*0x4D*/	case 0x004D:	//#	LATIN CAPITAL LETTER M
				//#0x4D	case 0x039C:	#	GREEK CAPITAL LETTER MU
				/*0x4E*/	case 0x004E:	//#	LATIN CAPITAL LETTER N
				//#0x4E	case 0x039D:	#	GREEK CAPITAL LETTER NU
				/*0x4F*/	case 0x004F:	//#	LATIN CAPITAL LETTER O
				//#0x4F	case 0x039F:	#	GREEK CAPITAL LETTER OMICRON
				/*0x50*/	case 0x0050:	//#	LATIN CAPITAL LETTER P
				//#0x50	case 0x03A1:	#	GREEK CAPITAL LETTER RHO
				/*0x51*/	case 0x0051:	//#	LATIN CAPITAL LETTER Q
				/*0x52*/	case 0x0052:	//#	LATIN CAPITAL LETTER R
				/*0x53*/	case 0x0053:	//#	LATIN CAPITAL LETTER S
				/*0x54*/	case 0x0054:	//#	LATIN CAPITAL LETTER T
				//#0x54	case 0x03A4:	#	GREEK CAPITAL LETTER TAU
				/*0x55*/	case 0x0055:	//#	LATIN CAPITAL LETTER U
				/*0x56*/	case 0x0056:	//#	LATIN CAPITAL LETTER V
				/*0x57*/	case 0x0057:	//#	LATIN CAPITAL LETTER W
				/*0x58*/	case 0x0058:	//#	LATIN CAPITAL LETTER X
				//#0x58	case 0x03A7:	#	GREEK CAPITAL LETTER CHI
				/*0x59*/	case 0x0059:	//#	LATIN CAPITAL LETTER Y
				//#0x59	case 0x03A5:	#	GREEK CAPITAL LETTER UPSILON
				/*0x5A*/	case 0x005A:	//#	LATIN CAPITAL LETTER Z
				//#0x5A	case 0x0396:	#	GREEK CAPITAL LETTER ZETA
				/*0x5B*/	case 0x00C4:	//#	LATIN CAPITAL LETTER A WITH DIAERESIS
				/*0x5C*/	case 0x00D6:	//#	LATIN CAPITAL LETTER O WITH DIAERESIS
				/*0x5D*/	case 0x00D1:	//#	LATIN CAPITAL LETTER N WITH TILDE
				/*0x5E*/	case 0x00DC:	//#	LATIN CAPITAL LETTER U WITH DIAERESIS
				/*0x5F*/	case 0x00A7:	//#	SECTION SIGN
				/*0x60*/	case 0x00BF:	//#	INVERTED QUESTION MARK
				/*0x61*/	case 0x0061:	//#	LATIN SMALL LETTER A
				/*0x62*/	case 0x0062:	//#	LATIN SMALL LETTER B
				/*0x63*/	case 0x0063:	//#	LATIN SMALL LETTER C
				/*0x64*/	case 0x0064:	//#	LATIN SMALL LETTER D
				/*0x65*/	case 0x0065:	//#	LATIN SMALL LETTER E
				/*0x66*/	case 0x0066:	//#	LATIN SMALL LETTER F
				/*0x67*/	case 0x0067:	//#	LATIN SMALL LETTER G
				/*0x68*/	case 0x0068:	//#	LATIN SMALL LETTER H
				/*0x69*/	case 0x0069:	//#	LATIN SMALL LETTER I
				/*0x6A*/	case 0x006A:	//#	LATIN SMALL LETTER J
				/*0x6B*/	case 0x006B:	//#	LATIN SMALL LETTER K
				/*0x6C*/	case 0x006C:	//#	LATIN SMALL LETTER L
				/*0x6D*/	case 0x006D:	//#	LATIN SMALL LETTER M
				/*0x6E*/	case 0x006E:	//#	LATIN SMALL LETTER N
				/*0x6F*/	case 0x006F:	//#	LATIN SMALL LETTER O
				/*0x70*/	case 0x0070:	//#	LATIN SMALL LETTER P
				/*0x71*/	case 0x0071:	//#	LATIN SMALL LETTER Q
				/*0x72*/	case 0x0072:	//#	LATIN SMALL LETTER R
				/*0x73*/	case 0x0073:	//#	LATIN SMALL LETTER S
				/*0x74*/	case 0x0074:	//#	LATIN SMALL LETTER T
				/*0x75*/	case 0x0075:	//#	LATIN SMALL LETTER U
				/*0x76*/	case 0x0076:	//#	LATIN SMALL LETTER V
				/*0x77*/	case 0x0077:	//#	LATIN SMALL LETTER W
				/*0x78*/	case 0x0078:	//#	LATIN SMALL LETTER X
				/*0x79*/	case 0x0079:	//#	LATIN SMALL LETTER Y
				/*0x7A*/	case 0x007A:	//#	LATIN SMALL LETTER Z
				/*0x7B*/	case 0x00E4:	//#	LATIN SMALL LETTER A WITH DIAERESIS
				/*0x7C*/	case 0x00F6:	//#	LATIN SMALL LETTER O WITH DIAERESIS
				/*0x7D*/	case 0x00F1:	//#	LATIN SMALL LETTER N WITH TILDE
				/*0x7E*/	case 0x00FC:	//#	LATIN SMALL LETTER U WITH DIAERESIS
				/*0x7F*/	case 0x00E0:	//#	LATIN SMALL LETTER A WITH GRAVE
					break;

				default:
					return false;
			}
		}
		return true;
	}
}

