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

			friend bool operator== (const Iterator& a, const Iterator& b) {
				return a.e == b.e;
			}

			friend bool operator!= (const Iterator& a, const Iterator& b) {
				return a.e != b.e;
			}

		};

		using iterator = Iterator<false>;
		using const_iterator = Iterator<true>;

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
		[[nodiscard]] bool empty() noexcept;
		T& at(const K& key);
		const T& at(const K& key) const;
		T& operator[](const K& key);
		const T& operator[](const K& key) const;
		const AArray<T, K, buckets>& operator=(const AArray<T, K, buckets>& rhs);
		const AArray<T, K, buckets>& operator=(AArray<T, K, buckets>&& rhs) noexcept;
		const AArray<T, K, buckets>& operator=(std::initializer_list<std::pair<K, T>> ilist);
		[[nodiscard]] bool exists(const K& key) const noexcept;
		T* getexistingptr(const K& key) noexcept;
		Array<K> getkeys(bool sorted = false) const;
		Array<K> getfiltkeys(bool (*func) (const T&), bool sorted = false) const;
		// pointers to the elements, invalidated like iterators
		Array<std::pair<const K*, T*>> getpairs(bool sorted = false);
		Array<std::pair<const K*, const T*>> getpairs(bool sorted = false) const;
		template <typename... Args>
		void emplace(Args&&... args);
		String tinfo() const;
		int size() const {
			int ret = 0;
			for (auto& x: (*this)) {
				++ret;
			}
			return ret;
		}
		// elements are key/value pairs, like std::unordered_map
		iterator insert(const value_type& value);
		iterator insert(value_type&& value );
		iterator insert(const_iterator pos, const value_type& value);
		iterator insert(const_iterator pos, value_type&& value );
		template<class InputIt>
		iterator insert(const_iterator pos, InputIt first, InputIt last);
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
	AArray<T, K, buckets>::empty() noexcept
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
				int ret = 0;
				if (*(**a).first < *(**b).first) {
					ret = -1;
				} else if (*(**a).first > *(**b).first) {
					ret = +1;
				}
				return ret;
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
	template <typename... Args>
	void
	AArray<T, K, buckets>::emplace(Args&&... args)
	{
		// non const key, so a new element can take it over by move
		std::pair<K, T> tmp(std::forward<Args>(args)...);
		auto h = std::hash<K>{}(tmp.first);
		int bucket = getbucket(h);

		Elem** ep = &elems[bucket];
		while (*ep != NULL) {
			if ((*ep)->data.first == tmp.first) {
				// existing key: replace the value as before
				(*ep)->data.second = std::move(tmp.second);
				return;
			}
			ep = &(*ep)->next;
		}
		*ep = new Elem(std::move(tmp));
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
	typename AArray<T, K, buckets>::iterator
	AArray<T, K, buckets>::insert(const value_type& value)
	{
		auto h = std::hash<K>{}(value.first);
		int bucket = getbucket(h);

		Elem** ep = &elems[bucket];
		while (*ep != NULL) {
			if ((*ep)->data.first == value.first) {
				(*ep)->data.second = value.second;
				return iterator(this, *ep, bucket);
			}
			ep = &(*ep)->next;
		}
		*ep = new Elem(value);
		return iterator(this, *ep, bucket);
	}

	template <class T, class K, size_t buckets>
	typename AArray<T, K, buckets>::iterator
	AArray<T, K, buckets>::insert(value_type&& value )
	{
		auto h = std::hash<K>{}(value.first);
		int bucket = getbucket(h);

		Elem** ep = &elems[bucket];
		while (*ep != NULL) {
			if ((*ep)->data.first == value.first) {
				(*ep)->data.second = std::move(value.second);
				return iterator(this, *ep, bucket);
			}
			ep = &(*ep)->next;
		}
		// the key of a value_type is const and gets copied, the value moved
		*ep = new Elem(std::move(value));
		return iterator(this, *ep, bucket);
	}

	template <class T, class K, size_t buckets>
	typename AArray<T, K, buckets>::iterator
	AArray<T, K, buckets>::insert(const_iterator pos, const value_type& value)
	{
		return insert(value);
	}

	template <class T, class K, size_t buckets>
	typename AArray<T, K, buckets>::iterator
	AArray<T, K, buckets>::insert(const_iterator pos, value_type&& value )
	{
		return insert(std::move(value));
	}

	template <class T, class K, size_t buckets>
	template<class InputIt>
	typename AArray<T, K, buckets>::iterator
	AArray<T, K, buckets>::insert(const_iterator pos, InputIt first, InputIt last)
	{
		iterator ret = end();
		for(auto i = first; i != last; ++i) {
			ret = insert(*i);
		}
		return ret;
	}

	template <class T, class K, size_t buckets>
	typename AArray<T, K, buckets>::iterator
	AArray<T, K, buckets>::insert(const_iterator pos, std::initializer_list<value_type> ilist)
	{
		iterator ret = end();
		for(auto& x: ilist) {
			ret = insert(x);
		}
		return ret;
	}

}

#endif /* !_AARRAY */
