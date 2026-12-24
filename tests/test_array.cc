// Array: random operations compared with std::vector, a slot may be NULL

#include "check.h"

#include <algorithm>
#include <optional>
#include <random>
#include <type_traits>
#include <vector>

using namespace bwct;

using Ref = std::vector<std::optional<String>>;

static_assert(std::is_same_v<Array<String>::size_type, size_t>);
static_assert(std::is_same_v<decltype(Array<String>().size()), size_t>);
static_assert(std::is_same_v<decltype((*Array<String>().existing().begin()).first), size_t>);

static bool
same(const Array<String>& a, const Ref& v)
{
	if (a.size() != v.size() || a.max != (ptrdiff_t)v.size() - 1 || a.empty() != v.empty()) {
		return false;
	}
	size_t count = 0;
	for (size_t i = 0; i < v.size(); i++) {
		if (a.exists(i) != v[i].has_value()) {
			return false;
		}
		if (v[i]) {
			count++;
			if (a.at(i) != *v[i]) {
				return false;
			}
		}
	}
	for (const auto& [i, s] : a.existing()) {
		if (!v[i] || s != *v[i]) {
			return false;
		}
		count--;
	}
	return count == 0;
}

// one random operation on both containers
static void
operation(std::mt19937& rng, Array<String>& a, Ref& v)
{
	const String val = S + (int)(rng() % 50);
	const size_t n = v.size();
	const size_t pos = rng() % (n + 1);

	switch (rng() % 20) {
	case 0:
	case 1:
		a.push_back(val);
		v.push_back(val);
		break;
	case 2:
		a.push_front(val);
		v.insert(v.begin(), val);
		break;
	case 3:
		a.emplace_front(val.c_str());
		v.insert(v.begin(), val);
		break;
	case 4:
		if (n > 0) {
			a.pop_back();
			v.pop_back();
		}
		break;
	case 5:
		a.pop_front();
		if (n > 0) {
			v.erase(v.begin());
		}
		break;
	case 6:
		if (pos < n) {
			a.erase(pos);
			v.erase(v.begin() + pos);
		}
		break;
	case 7: {
		const size_t count = rng() % 4;
		a.insert(a.cbegin() + pos, count, val);
		v.insert(v.begin() + pos, count, val);
		break;
	}
	case 8: {
		const size_t end = pos + rng() % (n - pos + 1);
		a.erase(a.cbegin() + pos, a.cbegin() + end);
		v.erase(v.begin() + pos, v.begin() + end);
		break;
	}
	case 9: {
		const size_t count = rng() % 30;
		if (rng() % 2) {
			a.resize(count, val);
			v.resize(count, val);
		} else {
			a.resize(count);
			v.resize(count, String());
		}
		break;
	}
	case 10: {
		// operator[] behind the end grows, the slots between are NULL
		const size_t i = n + rng() % 4;
		a[i] = val;
		v.resize(i + 1);
		v[i] = val;
		break;
	}
	case 11:
		a.insert(a.cbegin() + pos, val);
		v.insert(v.begin() + pos, val);
		break;
	case 12: {
		Array<String> b{val, "x"};
		a << b;
		v.push_back(val);
		v.push_back(String("x"));
		break;
	}
	case 13: {
		// append to itself
		a << a;
		const Ref copy = v;
		v.insert(v.end(), copy.begin(), copy.end());
		if (v.size() > 1000) {
			a.clear();
			v.clear();
		}
		break;
	}
	case 14:
		// a NULL slot, behind the end it is ignored
		a.insert(pos);
		if (pos < n) {
			v.insert(v.begin() + pos, std::nullopt);
		}
		break;
	case 15:
		if (pos < n) {
			a.clear(pos);
			v[pos].reset();
		}
		break;
	case 16:
		if (pos < n) {
			const size_t to = rng() % (n + 3);
			a.pasteptr(to, a.cutptr(pos));
			const std::optional<String> tmp = v[pos];
			v[pos].reset();
			if (to >= v.size()) {
				v.resize(to + 1);
			}
			v[to] = tmp;
		}
		break;
	case 17: {
		Array<String> b{val};
		a << std::move(b);
		v.push_back(val);
		CHECK(b.empty());
		break;
	}
	case 18: {
		Array<String> b(a);
		CHECK(b == a);
		a = std::move(b);
		break;
	}
	case 19:
		a.emplace(a.cbegin() + pos, val.c_str());
		v.insert(v.begin() + pos, val);
		break;
	}
}

static void
test_random()
{
	std::mt19937 rng(7);
	for (int round = 0; round < 300; round++) {
		Array<String> a;
		Ref v;
		for (int op = 0; op < 300; op++) {
			operation(rng, a, v);
			const bool ok = same(a, v);
			CHECK(ok);
			if (!ok) {
				return;
			}
			CHECK(a.capacity() >= a.size());
			if (!v.empty()) {
				const Array<String>& ca = a;
				const size_t i = rng() % v.size();
				if (v[i]) {
					const ptrdiff_t idx = a.indexof(*v[i]);
					CHECK(ca[i] == *v[i]);
					CHECK(idx >= 0 && v[idx] && *v[idx] == *v[i]);
				} else {
					CHECK(throws([&] { (void)ca.at(i); }));
				}
			}
		}
	}
}

static void
test_limits()
{
	Array<String> a{"a", "b", "c"};
	const Array<String>& ca = a;
	const int neg = -1;

	CHECK(throws([&] { a[neg] = "x"; }));
	CHECK(throws([&] { (void)ca[neg]; }));
	CHECK(throws([&] { (void)a.at(neg); }));
	CHECK(throws([&] { (void)ca.at(3); }));
	CHECK(throws([&] { a.pasteptr(neg, NULL); }));
	CHECK(throws<std::exception>([&] { a.resize(neg); }));
	try {
		(void)a.at(neg);
	} catch (const Error& e) {
		CHECK(e.msg == "Array::at: index -1 out of range");
	}
	CHECK(!a.exists(neg));
	CHECK(a.cutptr(neg) == NULL);
#ifndef BWCT_DEBUG
	// ignored, an assertion with BWCT_DEBUG
	a.erase((size_t)neg);
	a.clear(neg);
#endif
	CHECK(a.size() == 3);
	String unknown("z");
	CHECK(a.indexof(unknown) == -1);

	// -1 is used for "room for 0 elements"
	a.reserve(neg);
	a.reserve(0);
	CHECK(a.size() == 3);
	CHECK(throws<std::exception>([&] { a.reserve(a.max_size() + 1); }));
	a.reserve(50);
	CHECK(a.capacity() >= 50 && a.size() == 3);

	Array<String> e;
	e << e;
	e << std::move(e);
	CHECK(e.empty() && e.begin() == e.end());
	Array<String> e2;
	e << std::move(e2);
	CHECK(e.empty());

	// max is signed, loops with <= max are fine for empty arrays
	size_t sum = 0;
	for (int64_t i = 0; i <= a.max; i++) {
		sum += a[i].length();
	}
	for (int i = 0; i <= e.max; i++) {
		sum += 1000;
	}
	CHECK(sum == 3);
}

static void
test_sort()
{
	Array<String> a{"c", "a", "d", "b"};
	a.sort();
	CHECK(a.merge(String("")) == "abcd");
	a.shuffle();
	CHECK(a.size() == 4);
	std::sort(a.begin(), a.end());
	CHECK(a.merge(String("-")) == "a-b-c-d");
}

// derived classes may use everything they need without setsize()
class MyArray : public Array<String> {
public:
	void
	prepare(int highest)
	{
		reserve(highest + 1);
	}
};

static void
test_derived()
{
	MyArray m;
	m.prepare(-1);
	CHECK(m.empty());
	m.prepare(99);
	CHECK(m.empty() && m.capacity() >= 100);
	for (int i = 0; i < 100; i++) {
		m.push_back(S + i);
	}
	CHECK(m.size() == 100 && m[99] == "99");
}

int
main()
{
	test_random();
	test_limits();
	test_sort();
	test_derived();
	return summary("array");
}
