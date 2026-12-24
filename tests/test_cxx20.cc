// the library itself is C++17, this checks its use from C++20:
// ranges, views and std::span on the containers

#include "check.h"

#include <algorithm>
#include <concepts>
#include <iterator>
#include <ranges>
#include <span>
#include <vector>

using namespace bwct;

static_assert(std::semiregular<String>);
static_assert(std::movable<JSON> && std::movable<AArray<String>>);
static_assert(std::contiguous_iterator<SArray<int>::iterator>);
static_assert(std::contiguous_iterator<SArray<int>::const_iterator>);
static_assert(std::ranges::contiguous_range<const SArray<int>>);
static_assert(std::ranges::sized_range<SArray<int>>);
static_assert(std::ranges::random_access_range<Array<String>>);
static_assert(std::ranges::sized_range<Array<String>>);
static_assert(std::sortable<Array<String>::iterator>);
static_assert(std::sortable<SArray<int>::iterator>);

static void
test_sarray()
{
	SArray<int> a{4, 2, 3, 1};
	const SArray<int>& ca = a;
	std::span<int> s(a);
	std::span<const int> cs(ca);
	CHECK(s.size() == 4 && s.data() == a.data() && cs.size() == 4);
	s[0] = 9;
	CHECK(a[0] == 9 && s.subspan(1, 2)[1] == 3);
	std::ranges::sort(a);
	CHECK(a[0] == 1 && a[3] == 9);
	auto even = a | std::views::filter([](int x) { return x % 2 == 0; });
	CHECK(std::ranges::distance(even) == 1);
	CHECK(std::to_address(a.begin() + 1) == a.data() + 1);
}

static void
test_array()
{
	Array<String> a{"d", "b", "c", "a"};
	std::ranges::sort(a);
	CHECK(a[0] == "a" && a[3] == "d");
	std::ranges::reverse(a);
	CHECK(a[0] == "d");
	const auto it = std::ranges::find(a, String("b"));
	CHECK(it != a.end() && *it == "b");
	auto r = a | std::views::reverse;
	CHECK(*r.begin() == a.back());

	std::vector<Array<String>> v{a, Array<String>{"x"}};
	std::ranges::sort(v, {}, [](const Array<String>& x) { return x.size(); });
	CHECK(v[0].size() == 1 && v[1].size() == 4);
	std::vector<JSON> vj(3);
	vj[0] = "first";
	std::ranges::rotate(vj, vj.begin() + 1);
	CHECK(vj[2] == "first");
}

int
main()
{
	test_sarray();
	test_array();
	return summary("cxx20");
}
