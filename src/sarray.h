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
		int num_elem;
		T *elements;
		void setsize(const int i);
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
		// (std::back_inserter, std::priority_queue, ...); size_type is
		// int like size() and the index operators
		using value_type      = T;
		using size_type       = int;
		using difference_type = std::ptrdiff_t;
		using reference       = T&;
		using const_reference = const T&;
		using pointer         = T*;
		using const_pointer   = const T*;

		iterator begin() {
			return iterator(elements);
		}
		iterator end() {
			return iterator(elements + max + 1);
		}
		const_iterator begin() const {
			return const_iterator(elements);
		}
		const_iterator end() const {
			return const_iterator(elements + max + 1);
		}
		const_iterator cbegin() const {
			return const_iterator(elements);
		}
		const_iterator cend() const {
			return const_iterator(elements + max + 1);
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

		int max;
		SArray() noexcept;
		SArray(const SArray &src);
		SArray(SArray &&src) noexcept;
		SArray(std::initializer_list<T> ilist);
		template <class InputIt, class = typename std::iterator_traits<InputIt>::iterator_category>
		SArray(InputIt first, InputIt last);
		~SArray() noexcept;
		void erase(const int i) noexcept;
		iterator erase(iterator pos);
		iterator erase(const_iterator pos);
		iterator erase(iterator first, iterator last);
		iterator erase(const_iterator first, const_iterator last);
		void insert(const int i);
		iterator insert(const_iterator pos, const T& value);
		iterator insert(const_iterator pos, int count, const T& value);
		template<class InputIt>
		iterator insert(const_iterator pos, InputIt first, InputIt last);
		iterator insert(const_iterator pos, std::initializer_list<T> ilist);
		const SArray& operator= (const SArray &src);
		const SArray& operator= (SArray &&src) noexcept;
		const SArray<T>& operator=(std::initializer_list<T> ilist);
		SArray<T>& operator<<(T rh);
		SArray<T>& operator<<(const SArray<T>& rh);
		T& at(const int i);
		const T& at(const int i) const;
		T& operator[](const int i);
		const T& operator[](const int i) const;
		[[deprecated("returns size() - 1, use size()")]] int getsize() noexcept;
		[[deprecated("use back()")]] T& getlast();
		[[nodiscard]] int indexof(T value) noexcept;
		void clear() noexcept;
		void pop_back() noexcept;
		void pop_front() noexcept;
		void push_back(T i);
		template <typename... Args>
		T& emplace_back(Args&&... args);
		template <typename... Args>
		iterator emplace(const_iterator pos, Args&&... args);
		void push_front(T i);

		int size() const {
			return max + 1;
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
		void reserve(int n);
		int capacity() const noexcept {
			return num_elem;
		}
		size_type max_size() const noexcept {
			return INT_MAX;
		}
		// new elements are 0 (T()) or value
		void resize(int n, T value = T());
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
	const SArray<T>&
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
	const SArray<T>&
	SArray<T>::operator= (SArray &&src) noexcept {

		// take over src first, our old content is released with tmp
		SArray<T> tmp(std::move(src));
		std::swap(elements, tmp.elements);
		std::swap(max, tmp.max);
		std::swap(num_elem, tmp.num_elem);
		return *this;
	}

	template <class T>
	const SArray<T>& SArray<T>::operator=(std::initializer_list<T> ilist)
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
	SArray<T>::erase(const int i) noexcept {

		abort_assert(i <= max);
		abort_assert(i >= 0);
		// abort_assert is gone in release builds
		if (i < 0 || i > max) {
			return;
		}
		if (i != max)
			memmove(&elements[i], &elements[i + 1], sizeof(T) * (max - i));
		max--;
	}

	template <class T>
	typename SArray<T>::iterator
	SArray<T>::erase(iterator pos)
	{
		int i = pos.pos - elements;
		erase(i);
		return iterator(&elements[i]);
	}

	template <class T>
	typename SArray<T>::iterator
	SArray<T>::erase(const_iterator pos)
	{
		int i = pos.pos - elements;
		erase(i);
		return iterator(&elements[i]);
	}

	template <class T>
	typename SArray<T>::iterator
	SArray<T>::erase(iterator first, iterator last)
	{
		int i = first.pos - elements;
		int j = last.pos - elements;
		const int num = j - i;
		if (j <= max)
			memmove(&elements[i], &elements[i + num], sizeof(T) * (max - j + 1));
		max -= num;
		return iterator(&elements[i]);
	}

	template <class T>
	typename SArray<T>::iterator
	SArray<T>::erase(const_iterator first, const_iterator last)
	{
		int i = first.pos - elements;
		int j = last.pos - elements;
		const int num = j - i;
		if (j <= max)
			memmove(&elements[i], &elements[i + num], sizeof(T) * (max - j + 1));
		max -= num;
		return iterator(&elements[i]);
	}

	template <class T>
	void
	SArray<T>::setsize(const int i) {
		if (i >= num_elem) {
			int new_num = num_elem;
			if (i >= 1024) {
				// grow geometrically, linear growth is O(n^2) for many push_back()
				new_num = i + i / 2;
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
		setsize(max + 1);
		if (max >= 0) {
			memmove(&elements[1], &elements[0], sizeof(T) * (max + 1));
		}
		max++;
		elements[0] = i;
	}

	template <class T>
	void
	SArray<T>::push_back(T i) {
		setsize(max + 1);
		elements[++max] = i;
	}

	template <class T>
	template <typename... Args>
	T&
	SArray<T>::emplace_back(Args&&... args) {
		// construct first, args may refer to one of our elements
		T value = make(std::forward<Args>(args)...);
		setsize(max + 1);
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
	SArray<T>::insert(const int i) {
		cassert(i >= 0);
		if (i - 1 > max)
			return;
		setsize(max + 1);
		if (i <= max) {
			memmove(&elements[i + 1], &elements[i], sizeof(T) * (max - i + 1));
			max++;
			elements[i] = T();
		}
	}

	template <class T>
	typename SArray<T>::iterator
	SArray<T>::insert(const_iterator pos, const T& value)
	{
		int i = pos.pos - elements;
		setsize(max + 1);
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
	SArray<T>::insert(const_iterator pos, int count, const T& value)
	{
		int i = pos.pos - elements;
		if (count <= 0) {
			return iterator(&elements[i]);
		}
		setsize(std::max(max, i - 1) + count);
		if (i <= max) {
			memmove(&elements[i + count], &elements[i], sizeof(T) * (max - i + 1));
			max += count;
		} else {
			// insert at end()
			max = i + count - 1;
		}
		for (int x = 0; x < count; ++x) {
			elements[i + x] = value;
		}
		return iterator(&elements[i]);
	}

	template <class T>
	template<class InputIt>
	typename SArray<T>::iterator
	SArray<T>::insert(const_iterator pos, InputIt first, InputIt last)
	{
		int i = pos.pos - elements;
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
		int i = pos.pos - elements;
		for (auto x = ilist.begin(); x != ilist.end(); ++x) {
			pos = insert(pos, T(*x));
			++pos;
		}
		return iterator(&elements[i]);
	}

	template <class T>
	const T&
	SArray<T>::at(int i) const {
		// cassert is gone in release builds, check for real
		if (i < 0 || i > max) {
			throw Error(S + "SArray::at: index " + i + " out of range");
		}
		return elements[i];
	};

	template <class T>
	T&
	SArray<T>::at(int i) {
		// at() never grows the array, use operator[] for that
		if (i < 0 || i > max) {
			throw Error(S + "SArray::at: index " + i + " out of range");
		}
		return elements[i];
	};

	template <class T>
	const T&
	SArray<T>::operator[](int i) const {
		// cassert is gone in release builds, check for real
		if (i < 0 || i > max) {
			throw Error(S + "SArray::operator[]: index " + i + " out of range");
		}
		return elements[i];
	};

	template <class T>
	T&
	SArray<T>::operator[](int i) {
		if (i < 0) {
			throw Error(S + "SArray::operator[]: negative index " + i);
		}
		if (i > max) {
			setsize(i);
			// clear()/pop_back()/erase() keep the old values in the buffer,
			// the new elements must be 0 as for a fresh array
			bzero((char*)&elements[max + 1], sizeof(T) * (i - max));
			max = i;
		}
		return elements[i];
	};

	template <class T>
	SArray<T>&
	SArray<T>::operator<<(T rh) {
		(*this)[max + 1] = rh;
		return *this;
	}

	template <class T>
	SArray<T>&
	SArray<T>::operator<<(const SArray<T>& rh) {
		// rh may be *this, so take the count before we start appending
		const int num = rh.max + 1;
		setsize(max + num);
		for (int i = 0; i < num; i++) {
			elements[max + 1] = rh.elements[i];
			max++;
		}
		return *this;
	}

	template <class T>
	int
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
	SArray<T>::reserve(int n) {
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
	SArray<T>::resize(int n, T value) {
		if (n < 0) {
			throw Error(S + "SArray::resize: negative size " + n);
		}
		if (n > max + 1) {
			setsize(n - 1);
			// clear()/pop_back() keep old values in the buffer
			for (int i = max + 1; i < n; i++) {
				elements[i] = value;
			}
		}
		max = n - 1;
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
		for (int i = 0; i <= max; i++) {
			if (!(elements[i] == rhs.elements[i])) {
				return false;
			}
		}
		return true;
	}

	template <class T>
	int
	SArray<T>::indexof(T value) noexcept {
		for (int i = 0; i <= max; i++) {
			if (elements[i] == value)
				return i;
		}
		return -1;
	}

}

#endif /* !_SARRAY */
