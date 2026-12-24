// String: join and split, move, UTF-8

#include "check.h"

#include <type_traits>
#include <vector>

using namespace bwct;

template <class T>
constexpr bool nothrow_move = std::is_nothrow_move_constructible_v<T> && std::is_nothrow_move_assignable_v<T>;

static_assert(nothrow_move<String>);
static_assert(nothrow_move<JSON>);
static_assert(nothrow_move<Array<String>>);
static_assert(nothrow_move<SArray<int>>);
static_assert(nothrow_move<AArray<String>>);
static_assert(nothrow_move<Error>);

static String
join(const Array<String>& a, const String& bind)
{
	String ret("old content");
	ret.join(a, bind);
	// length and terminator have to fit
	CHECK(ret.length() == strlen(ret.c_str()));
	return ret;
}

static void
test_join()
{
	CHECK(join(Array<String>(), ",") == "");
	CHECK(join(Array<String>{"a"}, ",") == "a");
	CHECK(join(Array<String>{"a", "b", "c"}, ",") == "a,b,c");
	CHECK(join(Array<String>{"a", "b", "c"}, "") == "abc");
	CHECK(join(Array<String>{"a", "b", "c"}, " and ") == "a and b and c");
	// empty elements count
	CHECK(join(Array<String>{"", "", ""}, ",") == ",,");
	CHECK(join(Array<String>{"a", ""}, ",") == "a,");

	// NULL slots do not, wherever they are
	Array<String> holes;
	holes[1] = "a";
	holes[4] = "b";
	CHECK(join(holes, ",") == "a,b");
	holes.pasteptr(6, NULL);
	CHECK(holes.size() == 7 && !holes.exists(6));
	CHECK(join(holes, ",") == "a,b");
	Array<String> none;
	none.pasteptr(3, NULL);
	CHECK(none.size() == 4);
	CHECK(join(none, ",") == "");

	// the result may be the separator or an element
	Array<String> a{"a long text which does not fit into a small buffer", "b"};
	String s("a long separator which does not fit either");
	s.join(a, s);
	CHECK(s == "a long text which does not fit into a small buffera long separator which does not fit eitherb");
	a[0].join(a, ",");
	CHECK(a[0] == "a long text which does not fit into a small buffer,b");
	CHECK(a[1] == "b");
}

static void
test_split()
{
	const String s("a,b,,c");
	CHECK(s.split(",").size() == 4);
	CHECK(join(s.split(","), "/") == "a/b//c");
	CHECK(join(s.split(",", 2), "/") == "a/b,,c");
	CHECK(join(s.strsplit(","), "/") == "a/b//c");
	CHECK(join(String("a--b-c--d").strsplit("--"), "/") == "a/b-c/d");
	CHECK(join(String("a;\"b;c\";d").CSVsplit(), "/") == "a/b;c/d");
	CHECK(join(String("a\nb\r\nc").linesplit(), "/") == "a/b/c");
	// round trip
	CHECK(join(s.split(","), ",") == s);
}

static void
test_move()
{
	String a("some text which is long enough for the heap");
	String b(std::move(a));
	CHECK(b == "some text which is long enough for the heap");
	a = "new";
	CHECK(a == "new");
	a = std::move(b);
	CHECK(a == "some text which is long enough for the heap");
	String x;
	(x = "q") += "r";
	CHECK(x == "qr");
	const String& same = x;
	x = same;
	CHECK(x == "qr");

	std::vector<String> v;
	for (int i = 0; i < 1000; i++) {
		v.push_back(S + "string number " + i);
	}
	CHECK(v[0] == "string number 0" && v[999] == "string number 999");
}

int
main()
{
	test_join();
	test_split();
	test_move();
	return summary("string");
}
