/*
 * Copyright (c) 2001-2014 Bernd Walter Computer Technology
 * Copyright (c) 2008-2014 FIZON GmbH
 * All rights reserved.
 *
 */

#ifndef _AARRAY
#define _AARRAY

#include "tool.h"
#include <iterator>
#include <tuple>
#include <utility>

namespace bwct
{

	template <class T, class K = String, size_t buckets = 4>
	class AArray {
		static_assert(buckets > 0 && buckets <= 65536 && (buckets & (buckets - 1)) == 0,
		    "unsupported buckets, must be a power of 2 up to 65536");
	public:
		// the key is const like in std::unordered_map: changed through an
		// iterator the element would be in the wrong bucket
		using value_type = std::pair<const K, T>;
	private:
		class Elem {
		public:
			value_type data;
			Elem* next;

			// the key can not be assigned later, data is constructed in place
			template <typename... Args>
			Elem(Args&&... args) : data(std::forward<Args>(args)...), next(NULL) {
			}
			~Elem() noexcept {
				Elem* current = next;
				Elem* next_node;

				while (current != NULL) {
					next_node = current->next;
					current->next = NULL;
					delete current;
					current = next_node;
				}
				next = NULL;
			}
		};
		Elem* elems[buckets];
		static constexpr int getbucket(uint32_t h) noexcept;
		// the element with key, NULL if there is none; bucket is set always
		Elem* findelem(const K& key, int& bucket) const noexcept;
		// the link to the element with key, or the empty link at the end of
		// its bucket, where a new element goes (keeps the iteration order)
		Elem** findslot(const K& key, int& bucket) noexcept;
		// unlinks and deletes e from bucket b, no hashing or key compare
		void erase_elem(Elem* e, size_t b) noexcept;
		template <class TP>
		Array<std::pair<const K*, TP*>> getpairs_impl(bool sorted) const;

	public:

		template <bool IsConst>
		struct Iterator {
			using iterator_category = std::forward_iterator_tag;
			using value_type        = typename AArray<T, K, buckets>::value_type;
			using difference_type   = std::ptrdiff_t;
			using reference         = typename std::conditional_t<IsConst, const value_type&, value_type&>;
			using pointer           = typename std::conditional_t<IsConst, const value_type*, value_type*>;

		private:
			AArray<T, K, buckets>* a;
			Elem* e;
			size_t b;

			friend class AArray<T, K, buckets>;
		public:
			// a default constructed iterator is singular, it may only be assigned
			Iterator() noexcept : a(NULL), e(NULL), b(0) {}
			Iterator(const Iterator&) = default;
			Iterator& operator=(const Iterator&) = default;

			template<bool WasConst, class = std::enable_if_t<IsConst && !WasConst>>
			Iterator(const Iterator<WasConst>& rhs) {
				a = rhs.a;
				e = rhs.e;
				b = rhs.b;
			}

			Iterator(const AArray<T, K, buckets>* ref, const Elem* elem, size_t bucket) {
				a = const_cast<AArray<T, K, buckets>*>(ref);
				e = const_cast<Elem*>(elem);
				b = bucket;
			}

			template<bool WasConst, class = std::enable_if_t<IsConst && !WasConst>>
			Iterator& operator=(const Iterator<WasConst>& rhs) {
				a = rhs.a;
				e = rhs.e;
				b = rhs.b;
				return (*this);
			}

			pointer operator->() const {
				return &(e->data);
			}

			reference operator*() const {
				return (e->data);
			}

			Iterator& operator++() {
				e = e->next;
				while (e == NULL) {
					b++;
					if (b >= buckets) {
						e = NULL;
						break;
					}
					e = a->elems[b];
				}
				return *this;
			}

			Iterator operator++(int) {
				Iterator tmp = *this;
				++(*this);
				return tmp;
			}

			friend bool operator== (const Iterator& lh, const Iterator& rh) {
				return lh.e == rh.e;
			}

			friend bool operator!= (const Iterator& lh, const Iterator& rh) {
				return lh.e != rh.e;
			}

		};

		using iterator = Iterator<false>;
		using const_iterator = Iterator<true>;
		// the types the standard library expects, like std::unordered_map;
		// size_type is int like size()
		using key_type        = K;
		using mapped_type     = T;
		using size_type       = int;
		using difference_type = std::ptrdiff_t;
		using reference       = value_type&;
		using const_reference = const value_type&;
		using pointer         = value_type*;
		using const_pointer   = const value_type*;

		iterator begin() {
			Elem* elem;
			size_t bucket;
			for (bucket = 0; bucket < buckets; ++bucket) {
				elem = elems[bucket];
				if (elem != NULL) {
					break;
				}
			}
			return iterator(this, elem, bucket);
		}

		iterator end() {
			return iterator(this, NULL, buckets);
		}

		const_iterator cbegin() const {
			Elem* elem;
			size_t bucket;
			for (bucket = 0; bucket < buckets; ++bucket) {
				elem = elems[bucket];
				if (elem != NULL) {
					break;
				}
			}
			return const_iterator(this, elem, bucket);
		}

		const_iterator cend() const {
			return const_iterator(this, NULL, buckets);
		}

		const_iterator begin() const {
			return cbegin();
		}

		const_iterator end() const {
			return cend();
		}

		AArray() noexcept;
		AArray(AArray<T, K, buckets>&& src) noexcept;
		AArray(const AArray<T, K, buckets>& src);
		AArray(std::initializer_list<std::pair<K, T>> ilist);
		~AArray() noexcept;
		void clear() noexcept;
		int erase(const K& key) noexcept;
		iterator erase(iterator pos);
		iterator erase(const_iterator pos);
		iterator erase(iterator first, iterator last);
		iterator erase(const_iterator first, const_iterator last);
		[[nodiscard]] bool empty() const noexcept;
		T& at(const K& key);
		const T& at(const K& key) const;
		T& operator[](const K& key);
		const T& operator[](const K& key) const;
		const AArray<T, K, buckets>& operator=(const AArray<T, K, buckets>& rhs);
		const AArray<T, K, buckets>& operator=(AArray<T, K, buckets>&& rhs) noexcept;
		const AArray<T, K, buckets>& operator=(std::initializer_list<std::pair<K, T>> ilist);
		[[deprecated("use contains()")]] [[nodiscard]] bool exists(const K& key) const noexcept;
		[[nodiscard]] bool contains(const K& key) const noexcept;
		// 1 or 0, like std::unordered_map
		[[nodiscard]] size_type count(const K& key) const noexcept;
		iterator find(const K& key) noexcept;
		const_iterator find(const K& key) const noexcept;
		T* getexistingptr(const K& key) noexcept;
		Array<K> getkeys(bool sorted = false) const;
		Array<K> getfiltkeys(bool (*func) (const T&), bool sorted = false) const;
		// pointers to the elements, invalidated like iterators
		Array<std::pair<const K*, T*>> getpairs(bool sorted = false);
		Array<std::pair<const K*, const T*>> getpairs(bool sorted = false) const;
		// like std::unordered_map: an existing value is kept, second is false
		template <typename... Args>
		[[nodiscard]] std::pair<iterator, bool> emplace(Args&&... args);
		template <typename... Args>
		std::pair<iterator, bool> try_emplace(const K& key, Args&&... args);
		template <typename... Args>
		std::pair<iterator, bool> try_emplace(K&& key, Args&&... args);
		// sets the value also for an existing key, second is true if inserted
		template <class M>
		std::pair<iterator, bool> insert_or_assign(const K& key, M&& obj);
		template <class M>
		std::pair<iterator, bool> insert_or_assign(K&& key, M&& obj);
		void swap(AArray& other) noexcept;
		friend void swap(AArray& a, AArray& b) noexcept {
			a.swap(b);
		}
		// same keys with equal values
		bool operator==(const AArray& rhs) const;
		bool operator!=(const AArray& rhs) const {
			return !(*this == rhs);
		}
		String tinfo() const;
		// counts the elements, there is no stored size
		int size() const noexcept {
			int ret = 0;
			for (size_t i = 0; i < buckets; i++) {
				for (Elem* e = elems[i]; e != NULL; e = e->next) {
					++ret;
				}
			}
			return ret;
		}
		size_type max_size() const noexcept {
			return INT_MAX;
		}
		// elements are key/value pairs, like std::unordered_map: an existing
		// value is kept, second is false then (see insert_or_assign())
		[[nodiscard]] std::pair<iterator, bool> insert(const value_type& value);
		[[nodiscard]] std::pair<iterator, bool> insert(value_type&& value);
		// the hint is not needed, the iterator points to the new or existing element
		[[nodiscard]] iterator insert(const_iterator hint, const value_type& value);
		[[nodiscard]] iterator insert(const_iterator hint, value_type&& value);
		template<class InputIt>
		void insert(InputIt first, InputIt last);
		void insert(std::initializer_list<value_type> ilist);
		// not in std::unordered_map, these still overwrite existing values
		template<class InputIt>
		[[deprecated("use insert(first, last), it keeps existing values")]]
		iterator insert(const_iterator pos, InputIt first, InputIt last);
		[[deprecated("use insert(ilist), it keeps existing values")]]
		iterator insert(const_iterator pos, std::initializer_list<value_type> ilist);
	};

	template <class T, class K, size_t buckets>
	AArray<T, K, buckets>::AArray() noexcept
	{
		bzero(elems, sizeof(void*) * buckets);
	}

	template <class T, class K, size_t buckets>
	AArray<T, K, buckets>::~AArray() noexcept
	{
		clear();
	}

	template <class T, class K, size_t buckets>
	AArray<T, K, buckets>::AArray(AArray<T, K, buckets>&& src) noexcept
	{
		for (size_t i = 0; i < buckets; i++) {
			elems[i] = src.elems[i];
			src.elems[i] = NULL;
		}
	}

	template <class T, class K, size_t buckets>
	AArray<T, K, buckets>::AArray(const AArray<T, K, buckets>& src)
	{
		try {
			bzero(elems, sizeof(Elem*) * buckets);
			for (size_t i = 0; i < buckets; i++) {
				if (src.elems[i] != NULL) {
					elems[i] = new Elem(src.elems[i]->data);
					Elem** ep = &elems[i];
					Elem* se = src.elems[i]->next;
					while (se != NULL) {
						(*ep)->next = new Elem(se->data);
						ep = &(*ep)->next;
						se = se->next;
					}
				}
			}
		} catch(...) {
			clear();
			throw;
		}
	}

	template <class T, class K, size_t buckets>
	AArray<T, K, buckets>::AArray(std::initializer_list<std::pair<K, T>> ilist)
	{
		try {
			bzero(elems, sizeof(void*) * buckets);
			for (auto& x: ilist) {
				auto h = std::hash<K>{}(x.first);
				int bucket = getbucket(h);

				Elem* e = elems[bucket];
				if (e == NULL) {
					e = new Elem(x);
					elems[bucket] = e;
				} else {
					while (e != NULL) {
						if (e->data.first == x.first) {
							break;
						}
						if (e->next == NULL) {
							e->next = new Elem(x);
							break;
						}
						e = e->next;
					}
				}
			}
		} catch(...) {
			clear();
			throw;
		}
	}

	template <class T, class K, size_t buckets>
	const AArray<T, K, buckets>&
	AArray<T, K, buckets>::operator=(AArray<T, K, buckets>&& rhs) noexcept
	{
		if (this == &rhs) {
			return *this;
		}
		// take over rhs first: rhs may be owned by one of our elements
		// (a = std::move(a["x"].get_object())), clear() would destroy it
		AArray<T, K, buckets> tmp(std::move(rhs));
		for (size_t i = 0; i < buckets; i++) {
			std::swap(elems[i], tmp.elems[i]);
		}

		return *this;
	}

	template <class T, class K, size_t buckets>
	const AArray<T, K, buckets>&
	AArray<T, K, buckets>::operator=(const AArray<T, K, buckets>& rhs)
	{
		if (this == &rhs) {
			return *this;
		}
		// copy first, so we stay intact if an allocation throws
		AArray<T, K, buckets> tmp(rhs);
		for (size_t i = 0; i < buckets; i++) {
			std::swap(elems[i], tmp.elems[i]);
		}
		return *this;
	}

	template <class T, class K, size_t buckets>
	const AArray<T, K, buckets>&
	AArray<T, K, buckets>::operator=(std::initializer_list<std::pair<K, T>> ilist)
	{
		// replace the whole content, like the other assignments do
		AArray<T, K, buckets> tmp(ilist);
		for (size_t i = 0; i < buckets; i++) {
			std::swap(elems[i], tmp.elems[i]);
		}
		return *this;
	}

	template <class T, class K, size_t buckets>
	void
	AArray<T, K, buckets>::clear() noexcept
	{
		for (size_t i = 0; i < buckets; i++) {
			delete elems[i];
			elems[i] = NULL;
		}
	}

	template <class T, class K, size_t buckets>
	bool
	AArray<T, K, buckets>::empty() const noexcept
	{
		for (size_t i = 0; i < buckets; i++) {
			if (elems[i] != NULL) {
				return false;
			}
		}
		return true;
	}

	template <class T, class K, size_t buckets>
	constexpr int
	AArray<T, K, buckets>::getbucket(uint32_t h) noexcept
	{
		// buckets is a power of 2 (static_assert in the class), so the mask
		// is a compile time constant and the switch is not needed
		// buckets == 1 gives mask 0, i.e. always bucket 0 as before
		constexpr uint32_t mask = buckets - 1;
		return h & mask;
	}

	template <class T, class K, size_t buckets>
	Array<K>
	AArray<T, K, buckets>::getfiltkeys(bool (*func) (const T&), bool sorted) const
	{
		Array<K> ret;
		for (size_t i = 0; i < buckets; i++) {
			Elem* e = elems[i];
			while (e != NULL) {
				if (func(e->data.second)) {
					ret.emplace_back(e->data.first);
				}
				e = e->next;
			}
		}

		if (sorted) {
			ret.sort();
		}

		return ret;
	}

	template <class T, class K, size_t buckets>
	Array<K>
	AArray<T, K, buckets>::getkeys(bool sorted) const
	{
		Array<K> ret;
		for (size_t i = 0; i < buckets; i++) {
			Elem* e = elems[i];
			while (e != NULL) {
				ret.emplace_back(e->data.first);
				e = e->next;
			}
		}

		if (sorted) {
			ret.sort();
		}

		return ret;
	}

	template <class T, class K, size_t buckets>
	template <class TP>
	Array<std::pair<const K*, TP*>>
	AArray<T, K, buckets>::getpairs_impl(bool sorted) const
	{
		// TP is T only for the non const getpairs(), the const_cast does
		// not hand out more than that caller already has
		Array<std::pair<const K*, TP*>> ret;
		for (size_t i = 0; i < buckets; i++) {
			Elem* e = elems[i];
			while (e != NULL) {
				ret.emplace_back(&(e->data.first), const_cast<TP*>(&(e->data.second)));
				e = e->next;
			}
		}

		if (sorted) {
			auto helper = [] (const std::pair<const K*, TP*>** a, const std::pair<const K*, TP*>** b) {
				int cmp = 0;
				if (*(**a).first < *(**b).first) {
					cmp = -1;
				} else if (*(**a).first > *(**b).first) {
					cmp = +1;
				}
				return cmp;
			};
			ret.sort(helper);
		}

		return ret;
	}

	template <class T, class K, size_t buckets>
	Array<std::pair<const K*, T*>>
	AArray<T, K, buckets>::getpairs(bool sorted)
	{
		return getpairs_impl<T>(sorted);
	}

	template <class T, class K, size_t buckets>
	Array<std::pair<const K*, const T*>>
	AArray<T, K, buckets>::getpairs(bool sorted) const
	{
		return getpairs_impl<const T>(sorted);
	}

	template <class T, class K, size_t buckets>
	void
	AArray<T, K, buckets>::erase_elem(Elem* e, size_t b) noexcept
	{
		Elem** ep = &elems[b];
		while (*ep != e) {
			ep = &(*ep)->next;
		}
		*ep = e->next;
		e->next = NULL;
		delete e;
	}

	template <class T, class K, size_t buckets>
	int
	AArray<T, K, buckets>::erase(const K& key) noexcept
	{
		auto h = std::hash<K>{}(key);
		int bucket = getbucket(h);

		Elem** ep = &elems[bucket];
		while (*ep != NULL) {
			Elem* e = *ep;
			if (e->data.first == key) {
				*ep = e->next;
				e->next = NULL;
				delete e;
				return 1;
			}
			ep = &e->next;
		}
		return 0;
	}

	template <class T, class K, size_t buckets>
	typename AArray<T, K, buckets>::iterator
	AArray<T, K, buckets>::erase(iterator pos)
	{
		// the iterator knows bucket and element: unlink directly, the
		// following element stays valid
		iterator next = pos;
		++next;
		erase_elem(pos.e, pos.b);
		return next;
	}

	template <class T, class K, size_t buckets>
	typename AArray<T, K, buckets>::iterator
	AArray<T, K, buckets>::erase(const_iterator pos)
	{
		return erase(iterator(this, pos.e, pos.b));
	}

	template <class T, class K, size_t buckets>
	typename AArray<T, K, buckets>::iterator
	AArray<T, K, buckets>::erase(iterator first, iterator last)
	{
		// last stays valid, only the elements before it are deleted
		while (first != last) {
			first = erase(first);
		}
		return first;
	}

	template <class T, class K, size_t buckets>
	typename AArray<T, K, buckets>::iterator
	AArray<T, K, buckets>::erase(const_iterator first, const_iterator last)
	{
		return erase(iterator(this, first.e, first.b), iterator(this, last.e, last.b));
	}

	template <class T, class K, size_t buckets>
	typename AArray<T, K, buckets>::Elem*
	AArray<T, K, buckets>::findelem(const K& key, int& bucket) const noexcept
	{
		bucket = getbucket(std::hash<K>{}(key));
		Elem* e = elems[bucket];
		while (e != NULL && !(e->data.first == key)) {
			e = e->next;
		}
		return e;
	}

	template <class T, class K, size_t buckets>
	typename AArray<T, K, buckets>::Elem**
	AArray<T, K, buckets>::findslot(const K& key, int& bucket) noexcept
	{
		bucket = getbucket(std::hash<K>{}(key));
		Elem** ep = &elems[bucket];
		while (*ep != NULL && !((*ep)->data.first == key)) {
			ep = &(*ep)->next;
		}
		return ep;
	}

	template <class T, class K, size_t buckets>
	template <typename... Args>
	std::pair<typename AArray<T, K, buckets>::iterator, bool>
	AArray<T, K, buckets>::emplace(Args&&... args)
	{
		// non const key, so a new element can take it over by move
		std::pair<K, T> tmp(std::forward<Args>(args)...);
		int bucket;
		Elem** ep = findslot(tmp.first, bucket);
		if (*ep != NULL) {
			return std::make_pair(iterator(this, *ep, bucket), false);
		}
		*ep = new Elem(std::move(tmp));
		return std::make_pair(iterator(this, *ep, bucket), true);
	}

	template <class T, class K, size_t buckets>
	template <typename... Args>
	std::pair<typename AArray<T, K, buckets>::iterator, bool>
	AArray<T, K, buckets>::try_emplace(const K& key, Args&&... args)
	{
		int bucket;
		Elem** ep = findslot(key, bucket);
		if (*ep != NULL) {
			return std::make_pair(iterator(this, *ep, bucket), false);
		}
		// the value is only constructed if the key is new
		*ep = new Elem(std::piecewise_construct, std::forward_as_tuple(key),
		    std::forward_as_tuple(std::forward<Args>(args)...));
		return std::make_pair(iterator(this, *ep, bucket), true);
	}

	template <class T, class K, size_t buckets>
	template <typename... Args>
	std::pair<typename AArray<T, K, buckets>::iterator, bool>
	AArray<T, K, buckets>::try_emplace(K&& key, Args&&... args)
	{
		int bucket;
		Elem** ep = findslot(key, bucket);
		if (*ep != NULL) {
			return std::make_pair(iterator(this, *ep, bucket), false);
		}
		*ep = new Elem(std::piecewise_construct, std::forward_as_tuple(std::move(key)),
		    std::forward_as_tuple(std::forward<Args>(args)...));
		return std::make_pair(iterator(this, *ep, bucket), true);
	}

	template <class T, class K, size_t buckets>
	template <class M>
	std::pair<typename AArray<T, K, buckets>::iterator, bool>
	AArray<T, K, buckets>::insert_or_assign(const K& key, M&& obj)
	{
		auto res = try_emplace(key, std::forward<M>(obj));
		if (!res.second) {
			res.first->second = std::forward<M>(obj);
		}
		return res;
	}

	template <class T, class K, size_t buckets>
	template <class M>
	std::pair<typename AArray<T, K, buckets>::iterator, bool>
	AArray<T, K, buckets>::insert_or_assign(K&& key, M&& obj)
	{
		auto res = try_emplace(std::move(key), std::forward<M>(obj));
		if (!res.second) {
			res.first->second = std::forward<M>(obj);
		}
		return res;
	}

	template <class T, class K, size_t buckets>
	typename AArray<T, K, buckets>::iterator
	AArray<T, K, buckets>::find(const K& key) noexcept
	{
		int bucket;
		Elem* e = findelem(key, bucket);
		return (e != NULL) ? iterator(this, e, bucket) : end();
	}

	template <class T, class K, size_t buckets>
	typename AArray<T, K, buckets>::const_iterator
	AArray<T, K, buckets>::find(const K& key) const noexcept
	{
		int bucket;
		Elem* e = findelem(key, bucket);
		return (e != NULL) ? const_iterator(this, e, bucket) : cend();
	}

	template <class T, class K, size_t buckets>
	bool
	AArray<T, K, buckets>::contains(const K& key) const noexcept
	{
		int bucket;
		return (findelem(key, bucket) != NULL);
	}

	template <class T, class K, size_t buckets>
	typename AArray<T, K, buckets>::size_type
	AArray<T, K, buckets>::count(const K& key) const noexcept
	{
		return contains(key) ? 1 : 0;
	}

	template <class T, class K, size_t buckets>
	void
	AArray<T, K, buckets>::swap(AArray& other) noexcept
	{
		for (size_t i = 0; i < buckets; i++) {
			std::swap(elems[i], other.elems[i]);
		}
	}

	template <class T, class K, size_t buckets>
	bool
	AArray<T, K, buckets>::operator==(const AArray& rhs) const
	{
		int num = 0;
		for (const auto& x: *this) {
			auto it = rhs.find(x.first);
			if (it == rhs.end() || !(it->second == x.second)) {
				return false;
			}
			num++;
		}
		return (num == rhs.size());
	}

	template <class T, class K, size_t buckets>
	T&
	AArray<T, K, buckets>::at(const K& key)
	{
		auto h = std::hash<K>{}(key);
		int bucket = getbucket(h);

		Elem* e = elems[bucket];
		while (e != NULL) {
			if (e->data.first == key) {
				break;
			}
			e = e->next;
		}
		if (e == NULL) {
			TError(String() + "key " + key + " does not exist");
		}

		return e->data.second;
	}

	template <class T, class K, size_t buckets>
	const T&
	AArray<T, K, buckets>::at(const K& key) const
	{
		auto h = std::hash<K>{}(key);
		int bucket = getbucket(h);

		Elem* e = elems[bucket];
		while (e != NULL) {
			if (e->data.first == key) {
				break;
			}
			e = e->next;
		}
		if (e == NULL) {
			TError(String() + "key " + key + " does not exist");
		}

		return e->data.second;
	}

	template <class T, class K, size_t buckets>
	T&
	AArray<T, K, buckets>::operator[](const K& key)
	{
		auto h = std::hash<K>{}(key);
		int bucket = getbucket(h);

		Elem** ep = &elems[bucket];
		while (*ep != NULL) {
			if ((*ep)->data.first == key) {
				return (*ep)->data.second;
			}
			ep = &(*ep)->next;
		}
		*ep = new Elem(std::piecewise_construct, std::forward_as_tuple(key), std::forward_as_tuple());
		return (*ep)->data.second;
	}

	template <class T, class K, size_t buckets>
	const T&
	AArray<T, K, buckets>::operator[](const K& key) const
	{
		auto h = std::hash<K>{}(key);
		int bucket = getbucket(h);

		Elem* e = elems[bucket];
		while (e != NULL) {
			if (e->data.first == key) {
				break;
			}
			e = e->next;
		}
		if (e == NULL) {
			TError(String() + "key " + key + " does not exist");
		}

		return e->data.second;
	}

	template <class T, class K, size_t buckets>
	T*
	AArray<T, K, buckets>::getexistingptr(const K& key) noexcept
	{
		auto h = std::hash<K>{}(key);
		int bucket = getbucket(h);

		Elem* e = elems[bucket];
		while (e != NULL) {
			if (e->data.first == key) {
				break;
			}
			e = e->next;
		}
		if (e == NULL) {
			return NULL;
		}

		return &e->data.second;
	}

	template <class T, class K, size_t buckets>
	bool
	AArray<T, K, buckets>::exists(const K& key) const noexcept
	{
		auto h = std::hash<K>{}(key);
		int bucket = getbucket(h);

		Elem* e = elems[bucket];
		while (e != NULL) {
			if (e->data.first == key) {
				return true;
			}
			e = e->next;
		}

		return false;
	}

	template <class T, class K, size_t buckets>
	String
	AArray<T, K, buckets>::tinfo() const
	{
		String ret;
		ret << "(" << typeid(*this).name() << "@" << this << ")";
		return ret;
	}

	template <class T, class K, size_t buckets>
	std::pair<typename AArray<T, K, buckets>::iterator, bool>
	AArray<T, K, buckets>::insert(const value_type& value)
	{
		return try_emplace(value.first, value.second);
	}

	template <class T, class K, size_t buckets>
	std::pair<typename AArray<T, K, buckets>::iterator, bool>
	AArray<T, K, buckets>::insert(value_type&& value)
	{
		// the key of a value_type is const and gets copied, the value moved
		return try_emplace(value.first, std::move(value.second));
	}

	template <class T, class K, size_t buckets>
	typename AArray<T, K, buckets>::iterator
	AArray<T, K, buckets>::insert(const_iterator /* hint */, const value_type& value)
	{
		return try_emplace(value.first, value.second).first;
	}

	template <class T, class K, size_t buckets>
	typename AArray<T, K, buckets>::iterator
	AArray<T, K, buckets>::insert(const_iterator /* hint */, value_type&& value)
	{
		return try_emplace(value.first, std::move(value.second)).first;
	}

	template <class T, class K, size_t buckets>
	template<class InputIt>
	void
	AArray<T, K, buckets>::insert(InputIt first, InputIt last)
	{
		for (; first != last; ++first) {
			try_emplace(first->first, first->second);
		}
	}

	template <class T, class K, size_t buckets>
	void
	AArray<T, K, buckets>::insert(std::initializer_list<value_type> ilist)
	{
		insert(ilist.begin(), ilist.end());
	}

	template <class T, class K, size_t buckets>
	template<class InputIt>
	typename AArray<T, K, buckets>::iterator
	AArray<T, K, buckets>::insert(const_iterator /* pos */, InputIt first, InputIt last)
	{
		iterator ret = end();
		for (auto i = first; i != last; ++i) {
			ret = insert_or_assign(i->first, i->second).first;
		}
		return ret;
	}

	template <class T, class K, size_t buckets>
	typename AArray<T, K, buckets>::iterator
	AArray<T, K, buckets>::insert(const_iterator /* pos */, std::initializer_list<value_type> ilist)
	{
		iterator ret = end();
		for (auto& x: ilist) {
			ret = insert_or_assign(x.first, x.second).first;
		}
		return ret;
	}

}

#endif /* !_AARRAY */
