/*
 * Copyright (c) 2001,02,03,04,08 Bernd Walter Computer Technology
 * Copyright (c) 2008 FIZON GmbH
 * All rights reserved.
 *
 */

#ifndef _ARRAY
#define _ARRAY

#include "tool.h"
#include <iterator>
#include <utility>

namespace bwct
{

	template <class T>
	class Array {
	private:
		size_t num_elem;
		// j is the highest index we need, -1: room for 0 elements;
		// derived classes use reserve(count), setsize(i) is reserve(i + 1)
		void setsize(const ssize_t j);
	protected:
		T **elements;
	public:
		template <bool IsConst>
		struct Iterator {
			using iterator_category = std::random_access_iterator_tag;
			using value_type        = T;
			using reference         = typename std::conditional_t<IsConst, const value_type&, value_type&>;
			using pointer           = typename std::conditional_t<IsConst, const value_type*, value_type*>;
			using difference_type   = std::ptrdiff_t;

			friend class Array<T>;

		private:
			T** pos;

			// a NULL slot (see exists()) has no element to refer to
			static T* checked(T* p) {
				if (p == NULL) {
					throw Error("Array::iterator: element is NULL, see exists() and existing()");
				}
				return p;
			}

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

			Iterator(T** rpos) {
				pos = rpos;
			}

			pointer operator->() const {
				return checked(*pos);
			}

			reference operator*() const {
				return *checked(*pos);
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
				return *checked(pos[i]);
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

		// range over the existing elements only, NULL slots are skipped;
		// gives (index, element) pairs:
		//	for (auto [i, val] : array.existing()) ...
		template <bool IsConst>
		class Existing {
		public:
			using reference = typename std::conditional_t<IsConst, const T&, T&>;
			using value_type = std::pair<size_t, reference>;

			class Iterator {
			private:
				T* const* elements;
				ptrdiff_t pos;
				ptrdiff_t last;

				void skip() noexcept {
					while (pos <= last && elements[pos] == NULL) {
						pos++;
					}
				}

			public:
				using iterator_category = std::forward_iterator_tag;
				using value_type        = typename Existing::value_type;
				using reference         = value_type;
				using pointer           = void;
				using difference_type   = std::ptrdiff_t;

				Iterator() noexcept : elements(NULL), pos(0), last(-1) {}
				Iterator(T* const* relements, ptrdiff_t rpos, ptrdiff_t rlast) noexcept
				    : elements(relements), pos(rpos), last(rlast) {
					skip();
				}

				value_type operator*() const {
					return value_type((size_t)pos, *elements[pos]);
				}

				Iterator& operator++() noexcept {
					pos++;
					skip();
					return *this;
				}

				Iterator operator++(int) noexcept {
					Iterator tmp = *this;
					++(*this);
					return tmp;
				}

				friend bool operator== (const Iterator& a, const Iterator& b) noexcept {
					return a.pos == b.pos;
				}

				friend bool operator!= (const Iterator& a, const Iterator& b) noexcept {
					return a.pos != b.pos;
				}
			};

		private:
			using ArrayPtr = typename std::conditional_t<IsConst, const Array<T>*, Array<T>*>;
			ArrayPtr arr;

		public:
			explicit Existing(ArrayPtr rarr) noexcept : arr(rarr) {}

			Iterator begin() const noexcept {
				return Iterator(arr->elements, 0, arr->max);
			}
			Iterator end() const noexcept {
				return Iterator(arr->elements, arr->max + 1, arr->max);
			}
		};

		Existing<false> existing() noexcept {
			return Existing<false>(this);
		}
		Existing<true> existing() const noexcept {
			return Existing<true>(this);
		}
		// the types the standard library expects from a container
		// (std::back_inserter, std::stack, std::queue, ...)
		using value_type      = T;
		using size_type       = size_t;
		using difference_type = std::ptrdiff_t;
		using reference       = T&;
		using const_reference = const T&;
		using pointer         = T*;
		using const_pointer   = const T*;

		auto begin() {
			return iterator(elements);
		}
		auto end() {
			return iterator(&elements[max + 1]);
		}
		auto begin() const {
			return const_iterator(elements);
		}
		auto end() const {
			return const_iterator(&elements[max + 1]);
		}
		auto cbegin() const {
			return const_iterator(elements);
		}
		auto cend() const {
			return const_iterator(&elements[max + 1]);
		}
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
		// index of the last element, -1 for an empty array: signed for the
		// existing code (max < 0, i <= max), new code should use size()/empty()
		ptrdiff_t max;
		Array() noexcept;
		Array(const Array &src);
		Array(Array &&src) noexcept;
		Array(std::initializer_list<T> ilist);
		template <class InputIt, class = typename std::iterator_traits<InputIt>::iterator_category>
		Array(InputIt first, InputIt last);
		~Array() noexcept;
		void clear() noexcept;
		void erase(const size_type i) noexcept;
		iterator erase(iterator pos);
		iterator erase(const_iterator pos);
		iterator erase(iterator first, iterator last);
		iterator erase(const_iterator first, const_iterator last);
		void insert(const size_type i);
		iterator insert(const_iterator pos, const T& value);
		iterator insert(const_iterator pos, T&& value );
		iterator insert(const_iterator pos, size_type count, const T& value);
		template<class InputIt>
		iterator insert(const_iterator pos, InputIt first, InputIt last);
		iterator insert(const_iterator pos, std::initializer_list<T> ilist);
		void clear(const size_type i);
		T* cutptr(const size_type i);
		void pasteptr(const size_type i, T* ptr);
		bool operator==(const Array &lh) const noexcept;
		bool operator!=(const Array &lh) const noexcept;
		Array<T>& operator=(const Array &lh);
		Array<T>& operator=(Array &&lh) noexcept;
		Array<T>& operator=(std::initializer_list<T> ilist);
		// at() and the const operator[] throw for an index >= size(),
		// the non-const operator[] grows the array up to the index
		T& at(const size_type i);
		const T& at(const size_type i) const;
		T& operator[](const size_type i);
		const T& operator[](const size_type i) const;
		void push_back(const T &rh);
		void push_back(T &&rh);
		template <typename... Args>
		T& emplace_back(Args&&... args);
		template <typename... Args>
		iterator emplace(const_iterator pos, Args&&... args);
		void push_front(const T &rh);
		void push_front(T &&rh);
		template <typename... Args>
		void emplace_front(Args&&... args);
		void pop_front();
		void pop_back();
		// return the array, like SArray and String do, so appends can be chained
		Array<T>& operator<<(const T &rh);
		Array<T>& operator<<(T &&rh);
		Array<T>& operator<<(const Array<T> &rh);
		Array<T>& operator<<(Array<T> &&rh);
		[[nodiscard]] bool exists(const size_type i) const noexcept;
		[[deprecated("returns size() - 1, use size()")]] ptrdiff_t getsize() noexcept;
		[[deprecated("use back()")]] T& getlast();
		T merge(const T& separator);
		size_type size() const noexcept {
			return (size_type)(max + 1);
		}
		[[nodiscard]] bool empty() const noexcept {
			return max < 0;
		}
		// throw on an empty array, a NULL slot is created like operator[] does
		T& front();
		const T& front() const;
		T& back();
		const T& back() const;
		// room for n elements without reallocation, size() is not changed
		void reserve(size_type n);
		size_type capacity() const noexcept {
			return num_elem;
		}
		// max stays a valid ptrdiff_t and the byte size can't overflow
		size_type max_size() const noexcept {
			return PTRDIFF_MAX / sizeof(T*);
		}
		// new elements are default constructed or copies of value
		void resize(size_type n);
		void resize(size_type n, const T& value);
		// exchanges the content, no element is copied
		void swap(Array& other) noexcept;
		friend void swap(Array& a, Array& b) noexcept {
			a.swap(b);
		}
		// not noexcept: operator< and the allocations may throw
		void sort();
		void sort(int (*func) (const T**, const T**));
		void shuffle();
		// -1 if not found
		[[nodiscard]] ptrdiff_t indexof(T &value) const noexcept;
		String tinfo() const;
	};

	template <class T>
	Array<T>::Array() noexcept {
		static_assert(!std::is_scalar<T>::value, "type must not be scalar");

		max = -1;
		num_elem = 0;
		elements = NULL;
	}

	template <class T>
	Array<T>::Array(const Array &src)
	{
		static_assert(!std::is_scalar<T>::value, "type must not be scalar");

		max = -1;
		num_elem = 0;
		elements = NULL;
		try {
			*this = src;
		} catch (...) {
			clear();
			throw;
		}
	}

	template <class T>
	Array<T>::Array(Array &&src) noexcept
	{
		static_assert(!std::is_scalar<T>::value, "type must not be scalar");

		max = src.max;
		src.max = -1;
		num_elem = src.num_elem;
		src.num_elem = 0;
		elements = src.elements;
		src.elements = NULL;
	}

	template <class T>
	Array<T>::Array(std::initializer_list<T> ilist)
	{
		max = -1;
		num_elem = 0;
		elements = NULL;
		for (auto& x: ilist) {
			(*this).emplace_back(x);
		}
	}

	template <class T>
	template <class InputIt, class>
	Array<T>::Array(InputIt first, InputIt last)
	{
		max = -1;
		num_elem = 0;
		elements = NULL;
		try {
			for (; first != last; ++first) {
				emplace_back(*first);
			}
		} catch (...) {
			clear();
			throw;
		}
	}

	template <class T>
	Array<T>::~Array() noexcept {
		clear();
	}

	template <class T>
	void Array<T>::clear() noexcept {
		for (ptrdiff_t i = 0; i <= max; i++) {
			delete elements[i];
			elements[i] = NULL;
		}
		free (elements);
		elements = NULL;
		num_elem = 0;
		max = -1;
	}

	template <class T>
	void
	Array<T>::clear(const size_type i) {
		if (i >= size())
			return;
		delete elements[i];
		elements[i] = NULL;
	}

	template <class T>
	void
	Array<T>::insert(const size_type i) {
		if (i > size())
			return;
		setsize(size());
		if (i < size()) {
			memmove(&elements[i + 1], &elements[i], sizeof(T*) * (size() - i));
			max++;
			elements[i] = NULL;
		}
	}

	template <class T>
	typename Array<T>::iterator
	Array<T>::insert(const_iterator pos, const T& value)
	{
		ptrdiff_t i = pos.pos - elements;
		setsize(size());
		if (i <= max) {
			memmove(&elements[i + 1], &elements[i], sizeof(T*) * (max - i + 1));
			max++;
			elements[i] = NULL;
		} else {
			// insert at end()
			max = i;
		}
		elements[i] = new T(value);
		return iterator(&elements[i]);
	}

	template <class T>
	typename Array<T>::iterator
	Array<T>::insert(const_iterator pos, T&& value )
	{
		ptrdiff_t i = pos.pos - elements;
		setsize(size());
		if (i <= max) {
			memmove(&elements[i + 1], &elements[i], sizeof(T*) * (max - i + 1));
			max++;
			elements[i] = NULL;
		} else {
			// insert at end()
			max = i;
		}
		elements[i] = new T(std::move(value));
		return iterator(&elements[i]);
	}

	template <class T>
	typename Array<T>::iterator
	Array<T>::insert(const_iterator pos, size_type count, const T& value)
	{
		ptrdiff_t i = pos.pos - elements;
		if (count == 0) {
			return iterator(&elements[i]);
		}
		if (count > max_size() - size()) {
			throw Error(S + "Array::insert: invalid count " + (ptrdiff_t)count);
		}
		const ptrdiff_t n = (ptrdiff_t)count;
		setsize((size_t)(std::max(max, i - 1) + n));
		if (i <= max) {
			memmove(&elements[i + n], &elements[i], sizeof(T*) * (max - i + 1));
			for (ptrdiff_t x = 0; x < n; ++x) {
				elements[i + x] = NULL;
			}
			max += n;
		} else {
			// insert at end()
			max = i + n - 1;
		}
		for (ptrdiff_t x = 0; x < n; ++x) {
			elements[i + x] = new T(value);
		}
		return iterator(&elements[i]);
	}

	template <class T>
	template<class InputIt>
	typename Array<T>::iterator
	Array<T>::insert(const_iterator pos, InputIt first, InputIt last)
	{
		ptrdiff_t i = pos.pos - elements;
		for (auto x = first; x != last; ++x) {
			pos = insert(pos, *x);
			++pos;
		}
		return iterator(&elements[i]);
	}

	template <class T>
	typename Array<T>::iterator
	Array<T>::insert(const_iterator pos, std::initializer_list<T> ilist)
	{
		ptrdiff_t i = pos.pos - elements;
		for (auto x = ilist.begin(); x != ilist.end(); ++x) {
			pos = insert(pos, T(*x));
			++pos;
		}
		return iterator(&elements[i]);
	}

	template <class T>
	void
	Array<T>::sort()
	{
		if (max < 1) {
			return;
		}
		auto helper = [] (const T** a, const T** b) {
			int ret = 0;
			// NULL slots (see exists()) sort first
			if (*a == NULL || *b == NULL) {
				return (*a == *b) ? 0 : ((*a == NULL) ? -1 : +1);
			}
			if (**a < **b) {
				ret = -1;
			} else if (**a > **b) {
				ret = +1;
			}
			return ret;
		};
		sort(helper);
	}

	template <class T>
	void
	Array<T>::sort(int (*func) (const T**, const T**))
	{
		if (max < 1) {
			return;
		}
		// std::sort instead of qsort: no function pointer cast and exceptions are allowed
		std::sort(elements, elements + max + 1, [func] (T* a, T* b) {
			const T* ca = a;
			const T* cb = b;
			return func(&ca, &cb) < 0;
		});
	}

	template <class T>
	void
	Array<T>::shuffle()
	{
		Array<T> tmp = std::move(*this);
		clear();
		while(tmp.max >= 0) {
			int64_t i = getrandom() % (tmp.max + 1);
			(*this)[max + 1] = std::move(tmp[i]);
			tmp.erase(i);
		}
	}

	template <class T>
	void
	Array<T>::erase(const size_type i) noexcept {
		abort_assert(i < size());
		// abort_assert is gone in release builds
		if (i >= size()) {
			return;
		}
		delete elements[i];
		if (i + 1 != size())
			memmove(&elements[i], &elements[i + 1], sizeof(T*) * (size() - 1 - i));
		elements[max] = NULL;
		max--;
	}

	template <class T>
	typename Array<T>::iterator
	Array<T>::erase(iterator pos)
	{
		ptrdiff_t i = pos.pos - elements;
		erase(i);
		return iterator(&elements[i]);
	}

	template <class T>
	typename Array<T>::iterator
	Array<T>::erase(const_iterator pos)
	{
		ptrdiff_t i = pos.pos - elements;
		erase(i);
		return iterator(&elements[i]);
	}

	template <class T>
	typename Array<T>::iterator
	Array<T>::erase(iterator first, iterator last)
	{
		ptrdiff_t i = first.pos - elements;
		ptrdiff_t j = last.pos - elements;
		const ptrdiff_t num = j - i;
		for (ptrdiff_t x = i; x < j; ++x) {
			delete elements[x];
		}
		if (j <= max)
			memmove(&elements[i], &elements[i + num], sizeof(T*) * (max - j + 1));
		// clear the now unused slots, they still hold pointers to moved or deleted objects
		for (ptrdiff_t x = max - num + 1; x <= max; ++x) {
			elements[x] = NULL;
		}
		max -= num;
		return iterator(&elements[i]);
	}

	template <class T>
	typename Array<T>::iterator
	Array<T>::erase(const_iterator first, const_iterator last)
	{
		ptrdiff_t i = first.pos - elements;
		ptrdiff_t j = last.pos - elements;
		const ptrdiff_t num = j - i;
		for (ptrdiff_t x = i; x < j; ++x) {
			delete elements[x];
		}
		if (j <= max)
			memmove(&elements[i], &elements[i + num], sizeof(T*) * (max - j + 1));
		// clear the now unused slots, they still hold pointers to moved or deleted objects
		for (ptrdiff_t x = max - num + 1; x <= max; ++x) {
			elements[x] = NULL;
		}
		max -= num;
		return iterator(&elements[i]);
	}

	template <class T>
	void
	Array<T>::setsize(const ssize_t j) {
		// j is the highest index we need, -1: room for 0 elements
		if (j < 0) {
			return;
		}
		const size_t i = j;
		if (i >= num_elem) {
			if (i >= max_size()) {
				throw std::bad_alloc();
			}
			size_t new_num = num_elem;
			if (i >= 1024) {
				// grow geometrically, linear growth is O(n^2) for many push_back()
				new_num = std::min(i + i / 2, max_size());
			} else {
				new_num = (new_num > 0) ? new_num : 8;
				while (i >= new_num) {
					new_num *= 2;
				}
			}
			T **tmp = (T **)realloc(elements, new_num * sizeof(T*));
			if (!tmp)
				throw std::bad_alloc();
			elements = tmp;
			bzero((char*)&elements[num_elem],
			    sizeof(T*) * (new_num - num_elem));
			num_elem = new_num;
		}
	}

	template <class T>
	bool
	Array<T>::operator==(const Array &lh) const noexcept
	{
		if (max != lh.max) {
			return false;
		}
		for (ptrdiff_t i = 0; i <= max; i++) {
			if (elements[i] != NULL && lh.elements[i] != NULL) {
				if (!(*elements[i] == *lh.elements[i])) {
					return false;
				}
			} else if (elements[i] != NULL || lh.elements[i] != NULL) {
				return false;
			}
		}
		return true;
	}

	template <class T>
	bool
	Array<T>::operator!=(const Array &lh) const noexcept
	{
		return !(*this == lh);
	}

	template <class T>
	Array<T>&
	Array<T>::operator=(const Array &lh)
	{
		if (this == &lh) {
			return *this;
		}
		// build the copy first, so we stay intact if an allocation throws
		// NULL slots (see exists()) are copied as NULL slots
		Array<T> tmp;
		if (lh.max >= 0) {
			tmp.setsize((size_t)lh.max);
			for (ptrdiff_t i = 0; i <= lh.max; i++) {
				tmp.max = i;
				if (lh.elements[i] != NULL) {
					tmp.elements[i] = new T(*lh.elements[i]);
				}
			}
		}
		std::swap(num_elem, tmp.num_elem);
		std::swap(max, tmp.max);
		std::swap(elements, tmp.elements);
		return *this;
	}

	template <class T>
	Array<T>&
	Array<T>::operator=(Array &&lh) noexcept
	{
		// take over lh first and release our old content afterwards:
		// lh may be owned by one of our elements (a = std::move(a[0].get_array())),
		// a plain swap would hand our elements to lh, a reference cycle
		Array<T> tmp(std::move(lh));
		std::swap(num_elem, tmp.num_elem);
		std::swap(max, tmp.max);
		std::swap(elements, tmp.elements);
		return *this;
	}

	template <class T>
	Array<T>& Array<T>::operator=(std::initializer_list<T> ilist)
	{
		clear();
		for (auto& x: ilist) {
			(*this).emplace_back(x);
		}
		return *this;
	}

	template <class T>
	T*
	Array<T>::cutptr(const size_type i) {
		// nothing to cut beyond the end
		if (i >= size()) {
			return NULL;
		}
		T *tmp = elements[i];
		elements[i] = NULL;
		return tmp;
	}

	template <class T>
	void
	Array<T>::pasteptr(const size_type i, T* ptr) {
		// also a negative int index, converted to size_t
		if (i >= max_size()) {
			throw Error(S + "Array::pasteptr: index " + (ptrdiff_t)i + " out of range");
		}
		if (i >= size()) {
			// setsize() first: if it throws, max must still be valid
			setsize(i);
			max = (ptrdiff_t)i;
		}
		delete elements[i];
		elements[i] = ptr;
	}

	template <class T>
	const T&
	Array<T>::at(size_type i) const {

		// cassert is gone in release builds, check for real
		if (i >= size()) {
			// signed, a negative int index shows as such
			throw Error(S + "Array::at: index " + (ptrdiff_t)i + " out of range");
		}
		Array<T> *me = const_cast<Array<T>*>(this);
		if (!elements[i]) {
			TError(S + "index " + i + " is NULL");
		}
		return *me->elements[i];
	};

	template <class T>
	T&
	Array<T>::at(size_type i) {
		// at() never grows the array, a slot beyond the end is NULL anyway
		if (i >= size()) {
			throw Error(S + "Array::at: index " + (ptrdiff_t)i + " out of range");
		}
		if (!elements[i]) {
			TError(S + "index " + i + " is NULL");
		}
		return *elements[i];
	};

	template <class T>
	const T&
	Array<T>::operator[](size_type i) const {

		// cassert is gone in release builds, check for real
		if (i >= size()) {
			throw Error(S + "Array::operator[]: index " + (ptrdiff_t)i + " out of range and const");
		}
		Array<T> *me = const_cast<Array<T>*>(this);
		if (!elements[i]) {
			TError(S + "index " + i + " is NULL and const");
		}
		return *me->elements[i];
	};

	template <class T>
	T&
	Array<T>::operator[](size_type i) {
		// also a negative int index, converted to size_t
		if (i >= max_size()) {
			throw Error(S + "Array::operator[]: index " + (ptrdiff_t)i + " out of range");
		}
		if (i >= size()) {
			setsize(i);
			max = (ptrdiff_t)i;
		}
		if (!elements[i])
			elements[i] = new T();
		return *elements[i];
	};

	template <class T>
	void
	Array<T>::push_back(const T& rh) {
		setsize(size());
		max++;
		elements[max] = new T(rh);
	}

	template <class T>
	void
	Array<T>::push_back(T&& rh) {
		setsize(size());
		max++;
		elements[max] = new T(std::forward<T>(rh));
	}

	template <class T>
	template <typename... Args>
	T&
	Array<T>::emplace_back(Args&&... args)
	{
		setsize(size());
		max++;
		elements[max] = new T(std::forward<Args>(args)...);
		return *elements[max];
	}

	template <class T>
	template <typename... Args>
	typename Array<T>::iterator
	Array<T>::emplace(const_iterator pos, Args&&... args)
	{
		ptrdiff_t i = pos.pos - elements;
		// construct first: args may refer to an element that gets moved
		T* nelem = new T(std::forward<Args>(args)...);
		try {
			setsize(size());
		} catch (...) {
			delete nelem;
			throw;
		}
		if (i <= max) {
			memmove(&elements[i + 1], &elements[i], sizeof(T*) * (max - i + 1));
			max++;
		} else {
			// insert at end()
			max = i;
		}
		elements[i] = nelem;
		return iterator(&elements[i]);
	}

	template <class T>
	void
	Array<T>::push_front(const T& rh) {
		setsize(size());
		memmove(&elements[1], &elements[0], sizeof(T*) * (max + 1));
		max++;
		elements[0] = new T(rh);
	}

	template <class T>
	void
	Array<T>::push_front(T&& rh) {
		setsize(size());
		memmove(&elements[1], &elements[0], sizeof(T*) * (max + 1));
		max++;
		elements[0] = new T(std::forward<T>(rh));
	}

	template <class T>
	template <typename... Args>
	void
	Array<T>::emplace_front(Args&&... args)
	{
		setsize(size());
		memmove(&elements[1], &elements[0], sizeof(T*) * (max + 1));
		max++;
		elements[0] = new T(std::forward<Args>(args)...);
	}

	template <class T>
	void
	Array<T>::pop_front() {
		if (max < 0) {
			return;
		}
		delete elements[0];
		if (0 != max)
			memmove(&elements[0], &elements[1], sizeof(T*) * (max));
		elements[max] = NULL;
		--max;
	}

	template <class T>
	void
	Array<T>::pop_back() {
		if (max < 0) {
			throw Error("Array::pop_back on empty array");
		}
		delete elements[max];
		elements[max] = NULL;
		max--;
	}

	template <class T>
	Array<T>&
	Array<T>::operator<<(const T& rh) {
		setsize(size());
		elements[max + 1] = new T(rh);
		max++;
		return *this;
	}

	template <class T>
	Array<T>&
	Array<T>::operator<<(T&& rh) {
		setsize(size());
		elements[max + 1] = new T(std::forward<T>(rh));
		max++;
		return *this;
	}

	template <class T>
	Array<T>&
	Array<T>::operator<<(const Array<T>& rh) {
		// rh may be *this, so take the count before we start appending
		const size_type num = rh.size();
		if (num == 0) {
			return *this;
		}
		setsize(size() + num - 1);
		for (size_type i = 0; i < num; i++) {
			max++;
			// NULL slots (see exists()) stay NULL slots
			if (rh.elements[i] != NULL) {
				elements[max] = new T(*rh.elements[i]);
			}
		}
		return *this;
	}

	template <class T>
	Array<T>&
	Array<T>::operator<<(Array<T>&& rh) {
		if (&rh == this) {
			// can not steal from ourself
			return (*this) << (const Array<T>&)rh;
		}
		if (!rh.empty()) {
			setsize(size() + rh.size() - 1);
		}
		for (ptrdiff_t i = 0; i <= rh.max; i++) {
			// steal the pointer from the source object
			max++;
			elements[max] = rh.elements[i];
			rh.elements[i] = NULL;
		}
		// rh keeps its size with NULL slots, empty it
		rh.clear();
		return *this;
	}

	template <class T>
	bool
	Array<T>::exists(const size_type i) const noexcept {
		if (i >= size())
			return false;
		return (elements[i] != NULL);
	}

	template <class T>
	ptrdiff_t
	Array<T>::getsize() noexcept {
		return max;
	}

	template <class T>
	T&
	Array<T>::getlast() {
		return back();
	}

	template <class T>
	T&
	Array<T>::front() {
		if (max < 0) {
			throw Error("Array::front on empty array");
		}
		return (*this)[0];
	}

	template <class T>
	const T&
	Array<T>::front() const {
		if (max < 0) {
			throw Error("Array::front on empty array");
		}
		return (*this)[0];
	}

	template <class T>
	T&
	Array<T>::back() {
		if (max < 0) {
			throw Error("Array::back on empty array");
		}
		return (*this)[max];
	}

	template <class T>
	const T&
	Array<T>::back() const {
		if (max < 0) {
			throw Error("Array::back on empty array");
		}
		return (*this)[max];
	}

	template <class T>
	void
	Array<T>::reserve(size_type n) {
		// a negative int (huge as size_type) reserves nothing, as with
		// the former int parameter
		if ((ptrdiff_t)n < 0) {
			return;
		}
		if (n > max_size()) {
			throw std::bad_alloc();
		}
		if (n > num_elem) {
			// exactly n, setsize() would round up
			T **tmp = (T **)realloc(elements, n * sizeof(T*));
			if (!tmp)
				throw std::bad_alloc();
			elements = tmp;
			bzero((char*)&elements[num_elem], sizeof(T*) * (n - num_elem));
			num_elem = n;
		}
	}

	template <class T>
	void
	Array<T>::resize(size_type n) {
		// also a negative int size, converted to size_t
		if (n > max_size()) {
			throw Error(S + "Array::resize: invalid size " + (ptrdiff_t)n);
		}
		while (size() > n) {
			pop_back();
		}
		if (n > size()) {
			setsize(n - 1);
			while (size() < n) {
				// max only counts constructed elements, if new throws
				elements[max + 1] = new T();
				max++;
			}
		}
	}

	template <class T>
	void
	Array<T>::resize(size_type n, const T& value) {
		if (n > max_size()) {
			throw Error(S + "Array::resize: invalid size " + (ptrdiff_t)n);
		}
		while (size() > n) {
			pop_back();
		}
		if (n > size()) {
			// value may be one of our elements: realloc only moves the
			// pointers, the element itself stays where it is
			setsize(n - 1);
			while (size() < n) {
				elements[max + 1] = new T(value);
				max++;
			}
		}
	}

	template <class T>
	void
	Array<T>::swap(Array& other) noexcept {
		std::swap(num_elem, other.num_elem);
		std::swap(max, other.max);
		std::swap(elements, other.elements);
	}

	template <class T>
	T
	Array<T>::merge(const T& separator) {
		T ret;
		bool first = true;

		for (ptrdiff_t i = 0; i <= max; i++) {
			if (first) {
				first = false;
			} else {
				ret += separator;
			}
			ret += (*this)[i];
		}
		return ret;
	}

	template <class T>
	ptrdiff_t
	Array<T>::indexof(T &value) const noexcept {
		for (ptrdiff_t i = 0; i <= max; i++) {
			if (elements[i] != NULL && *elements[i] == value)
				return i;
		}
		return -1;
	}

	template <class T>
	String
	Array<T>::tinfo() const
	{
		String ret;
		ret << "(" << typeid(*this).name() << "@" << this << ")";
		return ret;
	}

	extern template class Array<String>;

}

#endif /* !_ARRAY */
