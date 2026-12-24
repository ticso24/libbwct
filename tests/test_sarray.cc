// SArray: random operations compared with std::vector, limits

#include "check.h"

#include <algorithm>
#include <random>
#include <type_traits>
#include <vector>

using namespace bwct;

static_assert(std::is_same_v<SArray<int>::size_type, size_t>);
static_assert(std::is_same_v<decltype(SArray<int>().size()), size_t>);

static bool
same(const SArray<int>& a, const std::vector<int>& v)
{
	if (a.size() != v.size() || a.max != (ptrdiff_t)v.size() - 1 || a.empty() != v.empty()) {
		return false;
	}
	return std::equal(a.begin(), a.end(), v.begin());
}

// one random operation on both containers
static void
operation(std::mt19937& rng, SArray<int>& a, std::vector<int>& v)
{
	const int val = rng() % 1000;
	const size_t n = v.size();
	const size_t pos = rng() % (n + 1);

	switch (rng() % 16) {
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
		if (n > 0) {
			a.pop_back();
			v.pop_back();
		}
		break;
	case 4:
		if (n > 0) {
			a.pop_front();
			v.erase(v.begin());
		}
		break;
	case 5:
		if (pos < n) {
			a.erase(pos);
			v.erase(v.begin() + pos);
		}
		break;
	case 6: {
		const size_t count = rng() % 5;
		a.insert(a.cbegin() + pos, count, val);
		v.insert(v.begin() + pos, count, val);
		break;
	}
	case 7: {
		const size_t end = pos + rng() % (n - pos + 1);
		a.erase(a.cbegin() + pos, a.cbegin() + end);
		v.erase(v.begin() + pos, v.begin() + end);
		break;
	}
	case 8: {
		const size_t count = rng() % 40;
		a.resize(count, val);
		v.resize(count, val);
		break;
	}
	case 9: {
		// operator[] behind the end grows, new elements are 0
		const size_t i = n + rng() % 5;
		a[i] = val;
		v.resize(i + 1, 0);
		v[i] = val;
		break;
	}
	case 10:
		a.insert(a.cbegin() + pos, val);
		v.insert(v.begin() + pos, val);
		break;
	case 11: {
		SArray<int> b{val, val + 1};
		a << b;
		v.push_back(val);
		v.push_back(val + 1);
		break;
	}
	case 12: {
		// append to itself
		a << a;
		const std::vector<int> copy = v;
		v.insert(v.end(), copy.begin(), copy.end());
		if (v.size() > 2000) {
			a.clear();
			v.clear();
		}
		break;
	}
	case 13:
		// room for one element, behind the end it is ignored
		a.insert(pos);
		if (pos < n) {
			v.insert(v.begin() + pos, 0);
		}
		break;
	case 14:
		a = SArray<int>(v.begin(), v.end());
		break;
	case 15:
		a.reserve(rng() % 100);
		break;
	}
}

static void
test_random()
{
	std::mt19937 rng(42);
	for (int round = 0; round < 300; round++) {
		SArray<int> a;
		std::vector<int> v;
		for (int op = 0; op < 400; op++) {
			operation(rng, a, v);
			const bool ok = same(a, v);
			CHECK(ok);
			if (!ok) {
				return;
			}
			CHECK(a.capacity() >= a.size());
			if (!v.empty()) {
				const size_t i = rng() % v.size();
				const SArray<int>& ca = a;
				const ptrdiff_t idx = a.indexof(v[i]);
				CHECK(a.at(i) == v[i] && ca[i] == v[i]);
				CHECK(idx >= 0 && v[idx] == v[i]);
			}
		}
	}
}

static void
test_limits()
{
	SArray<int> a{1, 2, 3};
	const SArray<int>& ca = a;
	const int neg = -1;

	CHECK(throws([&] { a[neg] = 1; }));
	CHECK(throws([&] { (void)ca[neg]; }));
	CHECK(throws([&] { (void)a.at(neg); }));
	CHECK(throws([&] { (void)a.at(3); }));
	CHECK(throws([&] { (void)ca.at(3); }));
	CHECK(throws<std::exception>([&] { a.resize(neg); }));
	try {
		(void)a.at(neg);
	} catch (const Error& e) {
		CHECK(e.msg == "SArray::at: index -1 out of range");
	}
#ifndef BWCT_DEBUG
	// ignored, an assertion with BWCT_DEBUG
	a.erase((size_t)neg);
#endif
	CHECK(a.size() == 3);
	CHECK(a.indexof(7) == -1);

	// -1 is used for "room for 0 elements"
	a.reserve(neg);
	a.reserve(0);
	CHECK(a.size() == 3);
	CHECK(throws<std::exception>([&] { a.reserve(a.max_size() + 1); }));
	a.reserve(50);
	CHECK(a.capacity() >= 50 && a.size() == 3);

	SArray<int> e;
	CHECK(e.size() == 0 && e.max == -1 && e.empty() && e.begin() == e.end());
	e << e;
	e.resize(0);
	CHECK(e.empty());
	CHECK(throws([&] { (void)e.front(); }));
	SArray<int> copy;
	copy = e;
	CHECK(copy.empty());

	// max is signed, loops with <= max are fine for empty arrays
	int sum = 0;
	for (int64_t i = 0; i <= a.max; i++) {
		sum += a[i];
	}
	for (int i = 0; i <= e.max; i++) {
		sum += 1000;
	}
	CHECK(sum == 6);
}

int
main()
{
	test_random();
	test_limits();
	return summary("sarray");
}
