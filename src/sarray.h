/*
 * Copyright (c) 2001,02,03,04,08 Bernd Walter Computer Technology
 * Copyright (c) 2008 FIZON GmbH
 * All rights reserved.
 *
 */

#ifndef _SARRAY
#define _SARRAY

#include "tool.h"

namespace bwct
{

	/*
	 * simplified array for scalar and other trivial data types
	 * (e.g. struct iovec): elements are moved with memmove()/realloc()
	 * and new elements are zero filled, so T must be trivially copyable
	 * and all bits 0 must be a valid value
	 */
	template <class T>
	class SArray : public Base {
		static_assert(std::is_trivially_copyable<T>::value &&
		    std::is_trivially_default_constructible<T>::value,
		    "type must be trivially copyable and trivially default constructible");
	private:
		size_t num_elem;
		T *elements;
		void setsize(const ssize_t j);
		// scalars with (), so emplace_back(int) still works for SArray<char>,
		// aggregates like struct iovec with {}
		template <typename... Args>
		static T make(Args&&... args) {
			if constexpr (std::is_constructible<T, Args&&...>::value) {
				return T(std::forward<Args>(args)...);
			} else {
				return T{std::forward<Args>(args)...};
			}
		}

	public:
		template <bool IsConst>
		struct Iterator {
		public:
			using iterator_category = std::random_access_iterator_tag;
			using value_type        = T;
			using reference         = typename std::conditional_t<IsConst, const value_type&, value_type&>;
			using pointer           = typename std::conditional_t<IsConst, const value_type*, value_type*>;
			using difference_type   = std::ptrdiff_t;
#if __cplusplus >= 202002L
			// the elements are contiguous: std::span, std::ranges::contiguous_range
			using iterator_concept  = std::contiguous_iterator_tag;
#endif

			friend class SArray<T>;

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
		// the types the standard library expects from a container
		// (std::back_inserter, std::priority_queue, ...)
		using value_type      = T;
		using size_type       = size_t;
		using difference_type = std::ptrdiff_t;
		using reference       = T&;
		using const_reference = const T&;
		using pointer         = T*;
		using const_pointer   = const T*;

		iterator begin() {
			return iterator(elements);
		}
		iterator end() {
			return iterator(elements + (max + 1));
		}
		const_iterator begin() const {
			return const_iterator(elements);
		}
		const_iterator end() const {
			return const_iterator(elements + (max + 1));
		}
		const_iterator cbegin() const {
			return const_iterator(elements);
		}
		const_iterator cend() const {
			return const_iterator(elements + (max + 1));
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
		SArray() noexcept;
		SArray(const SArray &src);
		SArray(SArray &&src) noexcept;
		SArray(std::initializer_list<T> ilist);
		template <class InputIt, class = typename std::iterator_traits<InputIt>::iterator_category>
		SArray(InputIt first, InputIt last);
		~SArray() noexcept;
		void erase(const size_type i) noexcept;
		iterator erase(iterator pos);
		iterator erase(const_iterator pos);
		iterator erase(iterator first, iterator last);
		iterator erase(const_iterator first, const_iterator last);
		void insert(const size_type i);
		iterator insert(const_iterator pos, const T& value);
		iterator insert(const_iterator pos, size_type count, const T& value);
		template<class InputIt>
		iterator insert(const_iterator pos, InputIt first, InputIt last);
		iterator insert(const_iterator pos, std::initializer_list<T> ilist);
		SArray& operator= (const SArray &src);
		SArray& operator= (SArray &&src) noexcept;
		SArray<T>& operator=(std::initializer_list<T> ilist);
		SArray<T>& operator<<(T rh);
		SArray<T>& operator<<(const SArray<T>& rh);
		// at() and the const operator[] throw for an index >= size(),
		// the non-const operator[] grows the array up to the index
		T& at(const size_type i);
		const T& at(const size_type i) const;
		T& operator[](const size_type i);
		const T& operator[](const size_type i) const;
		[[deprecated("returns size() - 1, use size()")]] ptrdiff_t getsize() noexcept;
		[[deprecated("use back()")]] T& getlast();
		// -1 if not found
		[[nodiscard]] ptrdiff_t indexof(T value) noexcept;
		void clear() noexcept;
		void pop_back() noexcept;
		void pop_front() noexcept;
		void push_back(T i);
		template <typename... Args>
		T& emplace_back(Args&&... args);
		template <typename... Args>
		iterator emplace(const_iterator pos, Args&&... args);
		void push_front(T i);

		size_type size() const noexcept {
			return (size_type)(max + 1);
		}
		[[nodiscard]] bool empty() const noexcept {
			return max < 0;
		}
		// throw on an empty array
		T& front();
		const T& front() const;
		T& back();
		const T& back() const;
		// the elements are contiguous, NULL for an array that never had any
		T* data() noexcept {
			return elements;
		}
		const T* data() const noexcept {
			return elements;
		}
		// room for n elements without reallocation, size() is not changed
		void reserve(size_type n);
		size_type capacity() const noexcept {
			return num_elem;
		}
		// max stays a valid ptrdiff_t and the byte size can't overflow
		size_type max_size() const noexcept {
			return PTRDIFF_MAX / sizeof(T);
		}
		// new elements are 0 (T()) or value
		void resize(size_type n, T value = T());
		// exchanges the content, no element is copied
		void swap(SArray& other) noexcept;
		friend void swap(SArray& a, SArray& b) noexcept {
			a.swap(b);
		}
		bool operator==(const SArray& rhs) const noexcept;
		bool operator!=(const SArray& rhs) const noexcept {
			return !(*this == rhs);
		}
	};

	template <class T>
	SArray<T>::SArray () noexcept
	{
		max = -1;
		num_elem = 0;
		elements = NULL;
	}

	template <class T>
	SArray<T>::SArray (const SArray &src) : Base()
	{
		max = src.max;
		num_elem = src.num_elem;
		elements = NULL;
		if (num_elem > 0) {
			// calloc(0) may legally return NULL, so only allocate for non-empty arrays
			elements = (T *)calloc(num_elem, sizeof(T));
			if (!elements)
				throw std::bad_alloc();
			bcopy(src.elements, elements, num_elem * sizeof(T));
		}
	}

	template <class T>
	SArray<T>::SArray(std::initializer_list<T> ilist)
	{
		max = -1;
		num_elem = 0;
		elements = NULL;
		for (auto& x: ilist) {
			(*this).emplace_back(x);
		}
	}

	template <class T>
	SArray<T>::SArray (SArray &&src) noexcept : Base()
	{
		max = src.max;
		src.max = -1;
		num_elem = src.num_elem;
		src.num_elem = 0;
		elements = src.elements;
		src.elements = NULL;
	}

	template <class T>
	template <class InputIt, class>
	SArray<T>::SArray(InputIt first, InputIt last)
	{
		max = -1;
		num_elem = 0;
		elements = NULL;
		try {
			for (; first != last; ++first) {
				push_back(*first);
			}
		} catch (...) {
			free(elements);
			throw;
		}
	}

	template <class T>
	SArray<T>::~SArray () noexcept
	{
		free (elements);
	}

	template <class T>
	SArray<T>&
	SArray<T>::operator= (const SArray &src)
	{
		if (this == &src) {
			return *this;
		}
		// allocate first, so *this stays intact if allocation fails
		T *nelements = NULL;
		if (src.num_elem > 0) {
			nelements = (T *)calloc(src.num_elem, sizeof(T));
			if (!nelements)
				throw std::bad_alloc();
			bcopy(src.elements, nelements, src.num_elem * sizeof(T));
		}
		free(elements);
		elements = nelements;
		max = src.max;
		num_elem = src.num_elem;
		return *this;
	}

	template <class T>
	SArray<T>&
	SArray<T>::operator= (SArray &&src) noexcept {

		// take over src first, our old content is released with tmp
		SArray<T> tmp(std::move(src));
		std::swap(elements, tmp.elements);
		std::swap(max, tmp.max);
		std::swap(num_elem, tmp.num_elem);
		return *this;
	}

	template <class T>
	SArray<T>& SArray<T>::operator=(std::initializer_list<T> ilist)
	{
		clear();
		for (auto& x: ilist) {
			(*this).emplace_back(x);
		}
		return *this;
	}

	template <class T>
	void
	SArray<T>::pop_front() noexcept {

		abort_assert(max >= 0);
		// abort_assert is gone in release builds, an empty array would
		// give memmove() a negative size
		if (max < 0) {
			return;
		}
		if (0 != max)
			memmove(&elements[0], &elements[1], sizeof(T) * (max));
		max--;
	}

	template <class T>
	void
	SArray<T>::pop_back() noexcept {

		abort_assert(max >= 0);
		// abort_assert is gone in release builds, never go below -1
		if (max >= 0) {
			max--;
		}
	}

	template <class T>
	void
	SArray<T>::erase(const size_type i) noexcept {

		abort_assert(i < size());
		// abort_assert is gone in release builds
		if (i >= size()) {
			return;
		}
		if (i + 1 != size())
			memmove(&elements[i], &elements[i + 1], sizeof(T) * (size() - 1 - i));
		max--;
	}

	template <class T>
	typename SArray<T>::iterator
	SArray<T>::erase(iterator pos)
	{
		size_type i = pos.pos - elements;
		erase(i);
		return iterator(&elements[i]);
	}

	template <class T>
	typename SArray<T>::iterator
	SArray<T>::erase(const_iterator pos)
	{
		size_type i = pos.pos - elements;
		erase(i);
		return iterator(&elements[i]);
	}

	template <class T>
	typename SArray<T>::iterator
	SArray<T>::erase(iterator first, iterator last)
	{
		ptrdiff_t i = first.pos - elements;
		ptrdiff_t j = last.pos - elements;
		const ptrdiff_t num = j - i;
		if (j <= max)
			memmove(&elements[i], &elements[i + num], sizeof(T) * (max - j + 1));
		max -= num;
		return iterator(&elements[i]);
	}

	template <class T>
	typename SArray<T>::iterator
	SArray<T>::erase(const_iterator first, const_iterator last)
	{
		ptrdiff_t i = first.pos - elements;
		ptrdiff_t j = last.pos - elements;
		const ptrdiff_t num = j - i;
		if (j <= max)
			memmove(&elements[i], &elements[i + num], sizeof(T) * (max - j + 1));
		max -= num;
		return iterator(&elements[i]);
	}

	template <class T>
	void
	SArray<T>::setsize(const ssize_t j) {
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
			T *tmp = (T *)realloc(elements, new_num * sizeof(T));
			if (!tmp)
				throw std::bad_alloc();
			elements = tmp;
			bzero((char*)&elements[num_elem],
			    sizeof(T) * (new_num - num_elem));
			num_elem = new_num;
		}
	}

	template <class T>
	void
	SArray<T>::push_front(T i) {
		setsize(size());
		if (max >= 0) {
			memmove(&elements[1], &elements[0], sizeof(T) * (max + 1));
		}
		max++;
		elements[0] = i;
	}

	template <class T>
	void
	SArray<T>::push_back(T i) {
		setsize(size());
		elements[++max] = i;
	}

	template <class T>
	template <typename... Args>
	T&
	SArray<T>::emplace_back(Args&&... args) {
		// construct first, args may refer to one of our elements
		T value = make(std::forward<Args>(args)...);
		setsize(size());
		elements[++max] = value;
		return elements[max];
	}

	template <class T>
	template <typename... Args>
	typename SArray<T>::iterator
	SArray<T>::emplace(const_iterator pos, Args&&... args) {
		return insert(pos, make(std::forward<Args>(args)...));
	}

	template <class T>
	void
	SArray<T>::insert(const size_type i) {
		if (i > size())
			return;
		setsize(size());
		if (i < size()) {
			memmove(&elements[i + 1], &elements[i], sizeof(T) * (size() - i));
			max++;
			elements[i] = T();
		}
	}

	template <class T>
	typename SArray<T>::iterator
	SArray<T>::insert(const_iterator pos, const T& value)
	{
		ptrdiff_t i = pos.pos - elements;
		setsize(size());
		if (i <= max) {
			memmove(&elements[i + 1], &elements[i], sizeof(T) * (max - i + 1));
			max++;
		} else {
			// insert at end()
			max = i;
		}
		elements[i] = value;
		return iterator(&elements[i]);
	}

	template <class T>
	typename SArray<T>::iterator
	SArray<T>::insert(const_iterator pos, size_type count, const T& value)
	{
		ptrdiff_t i = pos.pos - elements;
		if (count == 0) {
			return iterator(&elements[i]);
		}
		if (count > max_size() - size()) {
			throw Error(S + "SArray::insert: invalid count " + (ptrdiff_t)count);
		}
		const ptrdiff_t n = (ptrdiff_t)count;
		setsize((size_t)(std::max(max, i - 1) + n));
		if (i <= max) {
			memmove(&elements[i + n], &elements[i], sizeof(T) * (max - i + 1));
			max += n;
		} else {
			// insert at end()
			max = i + n - 1;
		}
		for (ptrdiff_t x = 0; x < n; ++x) {
			elements[i + x] = value;
		}
		return iterator(&elements[i]);
	}

	template <class T>
	template<class InputIt>
	typename SArray<T>::iterator
	SArray<T>::insert(const_iterator pos, InputIt first, InputIt last)
	{
		ptrdiff_t i = pos.pos - elements;
		for (auto x = first; x != last; ++x) {
			pos = insert(pos, *x);
			++pos;
		}
		return iterator(&elements[i]);
	}

	template <class T>
	typename SArray<T>::iterator
	SArray<T>::insert(const_iterator pos, std::initializer_list<T> ilist)
	{
		ptrdiff_t i = pos.pos - elements;
		for (auto x = ilist.begin(); x != ilist.end(); ++x) {
			pos = insert(pos, T(*x));
			++pos;
		}
		return iterator(&elements[i]);
	}

	template <class T>
	const T&
	SArray<T>::at(size_type i) const {
		// cassert is gone in release builds, check for real
		if (i >= size()) {
			// signed, a negative int index shows as such
			throw Error(S + "SArray::at: index " + (ptrdiff_t)i + " out of range");
		}
		return elements[i];
	};

	template <class T>
	T&
	SArray<T>::at(size_type i) {
		// at() never grows the array, use operator[] for that
		if (i >= size()) {
			throw Error(S + "SArray::at: index " + (ptrdiff_t)i + " out of range");
		}
		return elements[i];
	};

	template <class T>
	const T&
	SArray<T>::operator[](size_type i) const {
		// cassert is gone in release builds, check for real
		if (i >= size()) {
			throw Error(S + "SArray::operator[]: index " + (ptrdiff_t)i + " out of range");
		}
		return elements[i];
	};

	template <class T>
	T&
	SArray<T>::operator[](size_type i) {
		// also a negative int index, converted to size_t
		if (i >= max_size()) {
			throw Error(S + "SArray::operator[]: index " + (ptrdiff_t)i + " out of range");
		}
		if (i >= size()) {
			setsize(i);
			// clear()/pop_back()/erase() keep the old values in the buffer,
			// the new elements must be 0 as for a fresh array
			bzero((char*)&elements[size()], sizeof(T) * (i + 1 - size()));
			max = (ptrdiff_t)i;
		}
		return elements[i];
	};

	template <class T>
	SArray<T>&
	SArray<T>::operator<<(T rh) {
		(*this)[size()] = rh;
		return *this;
	}

	template <class T>
	SArray<T>&
	SArray<T>::operator<<(const SArray<T>& rh) {
		// rh may be *this, so take the count before we start appending
		const size_type num = rh.size();
		if (num == 0) {
			return *this;
		}
		setsize(size() + num - 1);
		for (size_type i = 0; i < num; i++) {
			elements[max + 1] = rh.elements[i];
			max++;
		}
		return *this;
	}

	template <class T>
	ptrdiff_t
	SArray<T>::getsize() noexcept {
		return max;
	}

	template <class T>
	void
	SArray<T>::clear() noexcept {
		max = -1;
	}

	template <class T>
	T&
	SArray<T>::getlast() {
		return back();
	}

	template <class T>
	T&
	SArray<T>::front() {
		if (max < 0) {
			throw Error("SArray::front on empty array");
		}
		return elements[0];
	}

	template <class T>
	const T&
	SArray<T>::front() const {
		if (max < 0) {
			throw Error("SArray::front on empty array");
		}
		return elements[0];
	}

	template <class T>
	T&
	SArray<T>::back() {
		if (max < 0) {
			throw Error("SArray::back on empty array");
		}
		return elements[max];
	}

	template <class T>
	const T&
	SArray<T>::back() const {
		if (max < 0) {
			throw Error("SArray::back on empty array");
		}
		return elements[max];
	}

	template <class T>
	void
	SArray<T>::reserve(size_type n) {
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
			T *tmp = (T *)realloc(elements, n * sizeof(T));
			if (!tmp)
				throw std::bad_alloc();
			elements = tmp;
			bzero((char*)&elements[num_elem], sizeof(T) * (n - num_elem));
			num_elem = n;
		}
	}

	template <class T>
	void
	SArray<T>::resize(size_type n, T value) {
		// also a negative int size, converted to size_t
		if (n > max_size()) {
			throw Error(S + "SArray::resize: invalid size " + (ptrdiff_t)n);
		}
		if (n > size()) {
			setsize(n - 1);
			// clear()/pop_back() keep old values in the buffer
			for (size_type i = size(); i < n; i++) {
				elements[i] = value;
			}
		}
		max = (ptrdiff_t)n - 1;
	}

	template <class T>
	void
	SArray<T>::swap(SArray& other) noexcept {
		std::swap(num_elem, other.num_elem);
		std::swap(max, other.max);
		std::swap(elements, other.elements);
	}

	template <class T>
	bool
	SArray<T>::operator==(const SArray& rhs) const noexcept {
		if (max != rhs.max) {
			return false;
		}
		// element by element, memcmp would differ for -0.0 and NaN
		for (ptrdiff_t i = 0; i <= max; i++) {
			if (!(elements[i] == rhs.elements[i])) {
				return false;
			}
		}
		return true;
	}

	template <class T>
	ptrdiff_t
	SArray<T>::indexof(T value) noexcept {
		for (ptrdiff_t i = 0; i <= max; i++) {
			if (elements[i] == value)
				return i;
		}
		return -1;
	}

}

#endif /* !_SARRAY */
