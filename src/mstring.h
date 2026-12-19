/*
 * Copyright (c) 2001,02,03,04,08,09,10 Bernd Walter Computer Technology
 * Copyright (c) 2008,09,10 FIZON GmbH
 * All rights reserved.
 *
 */

#ifndef _STRING
#define _STRING

#define S String()
#define M_STR(str) #str
#define MSTR(str) M_STR(str)

#include <codecvt>
#include <string>
#include <string_view>

namespace bwct
{

	class JSON;

	class String {
	private:
		static constexpr size_t directsize = (sizeof(char*));
		size_t ln;
		size_t buflen;
		union {
			char *hdata;
			char sdata[directsize];
		};
		void rebufsize(size_t len);
		void bufsize(size_t len);
		// small and hot functions are defined here, so the compiler can inline them
		char* get_data() noexcept {
			return (buflen <= directsize) ? sdata : hdata;
		}
		const char* get_data() const noexcept {
			return (buflen <= directsize) ? sdata : hdata;
		}
		void free_data() noexcept;
		static size_t utf8_decode(const char* da, size_t ln, uint32_t* out) noexcept;
		static int compare_mem(const char* a, size_t alen, const char* b, size_t blen) noexcept;
	public:
		template <bool IsConst>
		struct Iterator {
		public:
			using iterator_category = std::random_access_iterator_tag;
			using value_type        = char;
			using reference         = typename std::conditional_t<IsConst, const value_type&, value_type&>;
			using pointer           = typename std::conditional_t<IsConst, const value_type*, value_type*>;
			using difference_type   = std::ptrdiff_t;

			friend class String;

		private:
			pointer pos;

		public:
			// a default constructed iterator is singular, it may only be assigned
			Iterator() noexcept : pos(NULL) {}
			Iterator(const Iterator&) = default;
			Iterator& operator=(const Iterator&) = default;

			template<bool WasConst, class = std::enable_if_t<IsConst && !WasConst>>
			Iterator(const Iterator<WasConst>& rhs) : pos(rhs.pos) {}

			template<bool WasConst, class = std::enable_if_t<IsConst && !WasConst>>
			Iterator& operator=(const Iterator<WasConst>& rhs) {
				pos = rhs.pos;
				return (*this);
			}

			Iterator(pointer rpos) {
				pos = rpos;
			}

			pointer operator->() const {
				return pos;
			}

			reference operator*() const {
				return *pos;
			}

			Iterator& operator--() {
				--pos;
				return *this;
			}

			Iterator operator--(int) {
				Iterator tmp = *this;
				--(*this);
				return tmp;
			}

			Iterator& operator++() {
				++pos;
				return *this;
			}

			Iterator operator++(int) {
				Iterator tmp = *this;
				++(*this);
				return tmp;
			}

			Iterator& operator+=(difference_type a) {
				pos += a;
				return *this;
			}

			Iterator& operator-=(difference_type a) {
				pos -= a;
				return *this;
			}

			reference operator[](difference_type i) const {
				return pos[i];
			}

			friend Iterator operator+(Iterator a, difference_type b) {
				a += b;
				return a;
			}

			friend Iterator operator+(difference_type b, Iterator a) {
				a += b;
				return a;
			}

			friend Iterator operator-(Iterator a, difference_type b) {
				a -= b;
				return a;
			}

			friend difference_type operator-(const Iterator& a, const Iterator& b) {
				return a.pos - b.pos;
			}

			friend bool operator< (const Iterator& a, const Iterator& b) {
				return a.pos < b.pos;
			}

			friend bool operator> (const Iterator& a, const Iterator& b) {
				return a.pos > b.pos;
			}

			friend bool operator<= (const Iterator& a, const Iterator& b) {
				return a.pos <= b.pos;
			}

			friend bool operator>= (const Iterator& a, const Iterator& b) {
				return a.pos >= b.pos;
			}

			friend bool operator== (const Iterator& a, const Iterator& b) {
				return a.pos == b.pos;
			}

			friend bool operator!= (const Iterator& a, const Iterator& b) {
				return a.pos != b.pos;
			}
		};

		using iterator = Iterator<false>;
		using const_iterator = Iterator<true>;
		// the types and constants of std::string
		using value_type      = char;
		using size_type       = size_t;
		using difference_type = std::ptrdiff_t;
		using reference       = char&;
		using const_reference = const char&;
		using pointer         = char*;
		using const_pointer   = const char*;
		static constexpr size_t npos = (size_t)-1;

		iterator begin() {
			return iterator(get_data());
		}
		// end() points to the terminating NUL, it is not part of the content
		iterator end() {
			return iterator(get_data() + ln);
		}
		const_iterator begin() const {
			return const_iterator(get_data());
		}
		const_iterator end() const {
			return const_iterator(get_data() + ln);
		}
		const_iterator cbegin() const {
			return const_iterator(get_data());
		}
		const_iterator cend() const {
			return const_iterator(get_data() + ln);
		}
		// std::reverse_iterator dereferences the element before its base,
		// so the reverse range is [end(), begin()) and never points before the buffer
		auto rbegin() {
			return std::make_reverse_iterator(end());
		}
		auto rend() {
			return std::make_reverse_iterator(begin());
		}
		auto rbegin() const {
			return std::make_reverse_iterator(cend());
		}
		auto rend() const {
			return std::make_reverse_iterator(cbegin());
		}
		auto crbegin() const {
			return std::make_reverse_iterator(cend());
		}
		auto crend() const {
			return std::make_reverse_iterator(cbegin());
		}

		// UTF-8 (RFC 3629): code point for invalid or truncated sequences,
		// overlong forms, surrogates and values above 0x10ffff
		static constexpr uint32_t u_replacement = 0xfffd;

		// decodes the UTF-8 sequence at p (p < end), stores the code point in
		// *out (if not NULL) and returns the length in bytes; an invalid byte
		// counts as a sequence of 1 byte with u_replacement
		static size_t utf8_seq(const char* p, const char* end, uint32_t* out) noexcept {
			const uint8_t b0 = (uint8_t)p[0];
			uint32_t c = 0;
			size_t n = 0;
			uint32_t min = 0;
			if (b0 < 0x80) {
				if (out != NULL) {
					*out = b0;
				}
				return 1;
			} else if (b0 < 0xc2) {
				// continuation byte or overlong 2 byte form
				n = 0;
			} else if (b0 < 0xe0) {
				c = b0 & 0x1f;
				n = 1;
				min = 0x80;
			} else if (b0 < 0xf0) {
				c = b0 & 0x0f;
				n = 2;
				min = 0x800;
			} else if (b0 < 0xf5) {
				c = b0 & 0x07;
				n = 3;
				min = 0x10000;
			} else {
				n = 0;
			}
			if (n > 0 && (size_t)(end - p) > n) {
				size_t i;
				for (i = 1; i <= n; i++) {
					const uint8_t b = (uint8_t)p[i];
					if ((b & 0xc0) != 0x80) {
						break;
					}
					c = (c << 6) | (b & 0x3f);
				}
				if (i > n && c >= min && c <= 0x10ffff && (c < 0xd800 || c > 0xdfff)) {
					if (out != NULL) {
						*out = c;
					}
					return n + 1;
				}
			}
			if (out != NULL) {
				*out = u_replacement;
			}
			return 1;
		}

		// iterates over the code points of the UTF-8 content, read only
		// bidirectional, like the byte iterators it is invalidated by any change
		// of the String, invalid bytes give u_replacement (see utf8_seq())
		class u_iterator {
		public:
			using iterator_category = std::bidirectional_iterator_tag;
			using value_type = uint32_t;
			using difference_type = std::ptrdiff_t;
			using pointer = void;
			// the code point is decoded on access, there is no element to reference
			using reference = uint32_t;
		private:
			const char* first;
			const char* last;
			const char* pos;
		public:
			u_iterator() noexcept : first(NULL), last(NULL), pos(NULL) {}
			u_iterator(const char* nfirst, const char* nlast, const char* ncur) noexcept
			    : first(nfirst), last(nlast), pos(ncur) {}
			uint32_t operator*() const noexcept {
				uint32_t c;
				utf8_seq(pos, last, &c);
				return c;
			}
			u_iterator& operator++() noexcept {
				pos += utf8_seq(pos, last, NULL);
				return *this;
			}
			u_iterator operator++(int) noexcept {
				u_iterator tmp = *this;
				++(*this);
				return tmp;
			}
			u_iterator& operator--() noexcept {
				// back over up to 3 continuation bytes to the lead byte, it starts
				// the previous code point only if its sequence ends exactly here,
				// otherwise the byte before is a code point of its own (invalid)
				const char* s = pos - 1;
				for (int k = 0; k < 3 && s > first && ((uint8_t)*s & 0xc0) == 0x80; k++) {
					s--;
				}
				if (s + utf8_seq(s, last, NULL) == pos) {
					pos = s;
				} else {
					pos--;
				}
				return *this;
			}
			u_iterator operator--(int) noexcept {
				u_iterator tmp = *this;
				--(*this);
				return tmp;
			}
			// byte offset of the current code point in the String
			size_t offset() const noexcept {
				return pos - first;
			}
			// length in bytes of the current code point
			size_t size() const noexcept {
				return utf8_seq(pos, last, NULL);
			}
			friend bool operator==(const u_iterator& a, const u_iterator& b) noexcept {
				return (a.pos == b.pos);
			}
			friend bool operator!=(const u_iterator& a, const u_iterator& b) noexcept {
				return (a.pos != b.pos);
			}
		};

		struct u_range {
			u_iterator b;
			u_iterator e;
			u_iterator begin() const noexcept {
				return b;
			}
			u_iterator end() const noexcept {
				return e;
			}
		};

		u_iterator u_begin() const & noexcept {
			return u_iterator(get_data(), get_data() + ln, get_data());
		}
		u_iterator u_end() const & noexcept {
			return u_iterator(get_data(), get_data() + ln, get_data() + ln);
		}
		// for (uint32_t c : str.u_chars()) { ... }
		u_range u_chars() const & noexcept {
			return u_range{u_begin(), u_end()};
		}
		// on a temporary String the iterators would point into freed memory
		// (for (auto c : func().u_chars()) destroys the String before the loop)
		void u_begin() const && = delete;
		void u_end() const && = delete;
		void u_chars() const && = delete;

		String() noexcept;
		String(const char *rhs);
		// these stop at an embedded NUL byte, like add_memory()
		String(const char *rhs, size_t len);
		String(const std::string& rhs);
		String(std::string_view rhs);
		String(const String &rhs);
		String(String &&rhs) noexcept;
		String(char rhs);
		String(short rhs);
		String(int rhs);
		String(long rhs);
		String(long long rhs);
		String(bool rhs) noexcept;
		String(unsigned char rhs);
		String(unsigned short rhs);
		String(unsigned int rhs);
		String(unsigned long rhs);
		String(unsigned long long rhs);
		String(double rhs);
		String(const void *rhs);
		String(File rhs);
		String(const JSON&  rhs);
		String(const std::wstring& rhs);
		String(const Array<String>& rhs);
		void set_size(size_t len) {
			rebufsize(len + 1);
		}
		void add_uint32(uint32_t data);
		void add_memory(const void* data, size_t len);
		const String& operator= (const String &rhs);
		const String& operator= (String &&rhs) noexcept;
		const String& operator= (const Array<String>& rhs);
		const String& operator= (char *rhs);
		const String& operator= (const char *rhs);
		const String& operator= (bool rhs);
		const String& operator= (unsigned int rhs);
		const String& operator= (unsigned long rhs);
		const String& operator= (unsigned long long rhs);
		const String& operator= (double rhs);
		const String& operator= (const void *rhs);
		const String& operator= (File rhs);
		const String& operator= (const JSON& rhs);
		const String& operator= (const std::wstring& rhs);
		const String& operator=(const std::string& rhs);
		template <class T>
		const String& operator=(const T &rhs);
		const String& join (const Array<String>& rhs, const String &bind);
		size_t length() const {
			return ln;
		}
		size_t size() const noexcept {
			return ln;
		}
		// the content, always NUL terminated; a write must not store a NUL
		const char* data() const noexcept {
			return get_data();
		}
		char* data() noexcept {
			return get_data();
		}
		operator std::string_view() const noexcept {
			return std::string_view(get_data(), ln);
		}
		// throw on an empty String
		char& front();
		const char& front() const;
		char& back();
		const char& back() const;
		// room for len characters without reallocation
		void reserve(size_t len);
		size_t capacity() const noexcept {
			return buflen - 1;
		}
		size_t max_size() const noexcept {
			return npos - 1;
		}
		// npos if not found
		[[nodiscard]] size_t find(const String& str, size_t pos = 0) const noexcept;
		[[nodiscard]] size_t find(char c, size_t pos = 0) const noexcept;
		[[nodiscard]] size_t rfind(const String& str, size_t pos = npos) const noexcept;
		[[nodiscard]] size_t rfind(char c, size_t pos = npos) const noexcept;
		// up to count characters from pos, throws if pos > size()
		[[nodiscard]] String substr(size_t pos = 0, size_t count = npos) const;
		String& append(const String& str);
		String& append(const char* str, size_t len);
		String& append(size_t count, char c);
		// throws if pos > size()
		String& insert(size_t pos, const String& str);
		[[nodiscard]] bool starts_with(const String& str) const noexcept;
		[[nodiscard]] bool starts_with(const char* str) const noexcept;
		[[nodiscard]] bool starts_with(char c) const noexcept;
		[[nodiscard]] bool ends_with(const String& str) const noexcept;
		[[nodiscard]] bool ends_with(const char* str) const noexcept;
		[[nodiscard]] bool ends_with(char c) const noexcept;
		// <0, 0, >0 like std::string::compare(), throws if a pos > size()
		[[nodiscard]] int compare(const String& str) const noexcept;
		[[nodiscard]] int compare(const char* str) const noexcept;
		[[nodiscard]] int compare(size_t pos, size_t count, const String& str) const;
		[[nodiscard]] int compare(size_t pos, size_t count, const char* str) const;
		[[nodiscard]] int compare(size_t pos, size_t count, const String& str,
		    size_t pos2, size_t count2) const;
		void swap(String& other) noexcept;
		friend void swap(String& a, String& b) noexcept {
			a.swap(b);
		}
		[[nodiscard]] size_t u_length() const;
		// true if the String is well-formed UTF-8 (RFC 3629): no invalid or
		// truncated sequences, overlong forms, surrogates or values above U+10FFFF
		[[nodiscard]] bool is_valid_utf8() const noexcept;
		const char *c_str() const noexcept {
			return get_data();
		}
		std::wstring w_str() const;
		~String() noexcept {
			if (buflen > directsize) {
				free(hdata);
			}
		}
		// same length, so compare by memcmp(): faster than strcmp() and correct
		// for embedded NUL bytes
		bool operator== (const String &rhs) const noexcept {
			return (ln == rhs.ln && memcmp(get_data(), rhs.get_data(), ln) == 0);
		}
		bool operator== (const char *rhs) const noexcept {
			if (rhs == NULL) {
				log ("rhs == NULL");
				rhs = "(null)";
			}
			return (strcmp(get_data(), rhs) == 0);
		}
		bool operator!= (const String &rhs) const noexcept {
			return !(*this == rhs);
		}
		bool operator!= (const char *rhs) const noexcept {
			return !(*this == rhs);
		}
		template <class T>
		String operator+(const T &rhs) const;
		String operator+(const String &rhs) const;
		String operator+(String &&rhs) const;
		template <class T>
		String& operator<<(const T &rhs);
		bool operator< (const String &rhs) const noexcept;
		bool operator<= (const String &rhs) const noexcept;
		bool operator> (const String &rhs) const noexcept;
		bool operator>= (const String &rhs) const noexcept;
		String& operator+=(const String &rhs);
		String& operator+=(String &&rhs);
		String& operator+=(const Array<String>& rhs);
		String& operator+=(const char *rhs);
		String& operator+=(bool rhs);
		String& operator+=(char rhs);
		String& operator+=(short rhs);
		String& operator+=(int rhs);
		String& operator+=(long rhs);
		String& operator+=(long long rhs);
		String& operator+=(unsigned char rhs);
		String& operator+=(unsigned short rhs);
		String& operator+=(unsigned int rhs);
		String& operator+=(unsigned long rhs);
		String& operator+=(unsigned long long rhs);
		String& operator+=(double rhs);
		String& operator+=(const void *rhs);
		String trim() const;
		String trimstart() const;
		String trimend() const;
		String trimstart(const char value) const;
		String trimend(const char value) const;
		void resize(size_t rhs);
		[[nodiscard]] bool empty() const noexcept {
			return (ln == 0);
		}
		void clear(void) noexcept {
			free_data();
		}
		void lower() noexcept;
		void upper() noexcept;
		[[deprecated("use compare(0, len, s, 0, len) == 0")]]
		[[nodiscard]] bool strncmp(const String &rhs, size_t len) const noexcept;
		[[deprecated("use starts_with()")]]
		[[nodiscard]] bool strncmp(const String &rhs) const noexcept;
		[[deprecated("use starts_with()")]]
		[[nodiscard]] bool strncmp(const char *rhs) const noexcept;
		[[deprecated("use compare(pos, s.size(), s) == 0")]]
		[[nodiscard]] bool strncmp(int64_t frompos, const String &rhs) const;
		bool replacefirst(const String &search, const String &replace);
		[[nodiscard]] bool contains(const String &rhs) const noexcept;
		int replace(const String &search, const String &replace);
		// end is inclusive, -1 is up to the end
		[[deprecated("use substr(begin, end - begin + 1) or substr(begin)")]]
		[[nodiscard]] String cut(size_t begin, ssize_t end = -1) const;
		// like substr(), but pos and count are code points (see u_iterator),
		// throws if pos > u_length(); the bytes are copied unchanged
		[[nodiscard]] String u_substr(size_t pos = 0, size_t count = npos) const;
		// begin and end count code points (see u_iterator), end is inclusive,
		// -1 is up to the end
		[[deprecated("use u_substr(begin, end - begin + 1) or u_substr(begin)")]]
		[[nodiscard]] String u_cut(size_t begin, ssize_t end = -1) const;
		[[nodiscard]] Array<String> split(String delim) const;
		[[nodiscard]] Array<String> split(String delim, int64_t len) const;
		[[nodiscard]] Array<String> strsplit(String delim) const;
		[[nodiscard]] Array<String> CSVsplit() const;
		Array<String> linesplit() const;
		long long getll() const noexcept;
		double getd() const noexcept;
		String re_subst(const String& re);
		[[nodiscard]] bool re_comp(const String& re) const;
		// returns *this, no copy: s.printf(...) is mostly called for the side effect
		const String& printf(const char* format, ...) __attribute__((format(printf, 2, 3)));
		[[nodiscard]] bool is_numeric() noexcept;
		void reverse();
		const char& operator[](const size_t i) const;
		char& operator[](const size_t i);
		const char& at(const size_t i) const;
		char& at(const size_t i);
		const String& convert(const String& from, const String& to, const bool ignore = false);
		bool test_utf() const;
		SArray<uint8_t> hex_to_bytes() const;
		String tinfo() const;
		void log(int priority, const String& str) const noexcept;
		void log(int priority, const char *str) const noexcept;
		void log(const String& str) const noexcept;
		void log(const char *str) const noexcept;
		void push_back(char c);
		void push_front(char c);
		void pop_front();
		void pop_back();
		friend std::ostream& operator<< (std::ostream& out, const String& rh);
		bool isGSMAAlphabet() const;
	};

	// "x" == s, the members only cover s == "x"
	inline bool
	operator==(const char* lhs, const String& rhs) noexcept {
		return (rhs == lhs);
	}

	inline bool
	operator!=(const char* lhs, const String& rhs) noexcept {
		return (rhs != lhs);
	}

	template <class T>
	String&
	String::operator<<(const T &rhs) {
		*this += String(rhs);
		return *this;
	}

	template <class T>
	String
	String::operator+(const T &rhs) const {
		String nstr(*this);
		nstr += rhs;
		return nstr;
	}

	template <class T>
	const String&
	String::operator=(const T& rhs) {
		const char* rstr = rhs.c_str();

		if (rstr == NULL) {
			log ("rstr == NULL");
			rstr = "(null)";
		}
		bufsize(strlen(rstr) + 1);
		strcpy(get_data(), rstr);
		ln = strlen(get_data());
		return *this;
	}

	constexpr uint32_t crc_hash(const char *key, uint32_t len) noexcept;
}

template<>
struct std::hash<bwct::String>
{
	// not constexpr: String has no constexpr interface, so the call could never
	// be evaluated at compile time (an ill-formed constexpr function), the hash
	// itself, bwct::crc_hash(), is constexpr
	std::size_t operator()(const bwct::String& s) const noexcept
	{
		return bwct::crc_hash(s.c_str(), s.length());
	}
};

#endif /* !_STRING */
