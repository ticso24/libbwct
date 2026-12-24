// JSON: parser, numbers, UTF-8, JSON Pointer (RFC 6901), JSONPath (RFC 9535)

#include "check.h"

#include <utility>
#include <vector>

using namespace bwct;

static JSON
parsed(const String& text)
{
	JSON ret;
	ret.parse(text);
	return ret;
}

// the text without white space outside of strings, for comparisons
static String
compact(const JSON& j)
{
	const String text = j.generate(false);
	String ret;
	bool instr = false;
	for (size_t i = 0; i < text.length(); i++) {
		const char c = text[i];
		if (instr && c == '\\') {
			ret.push_back(c);
			ret.push_back(text[++i]);
			continue;
		}
		if (c == '"') {
			instr = !instr;
		}
		if (instr || (c != ' ' && c != '\n' && c != '\t')) {
			ret.push_back(c);
		}
	}
	return ret;
}

static String
compact(const JSON* j)
{
	return (j != NULL) ? compact(*j) : String("(none)");
}

static void
test_parser()
{
	const String text("{\"a\":[1,-2.5,1e3,true,false,null],\"b\":{\"c\":\"x y\\n\"}}");
	const JSON j = parsed(text);
	CHECK(j.is_object() && j["a"].is_array() && j["a"].get_max() == 5);
	CHECK(j["a"][(int64_t)0].get_int64() == 1 && j["a"][1].get_double() == -2.5);
	CHECK(j["a"][2].is_integer() && j["a"][2].get_int64() == 1000);
	CHECK(j["b"]["c"] == "x y\n");
	CHECK(compact(j) == text);
	CHECK(compact(parsed(j.generate(true))) == text);

	for (const char* bad : {"{", "[1,]", "{\"a\":}", "\"abc", "[1 2]", "01", "1.", "nul", "{a:1}", "[\"\\x\"]"}) {
		JSON tmp;
		bool ok = false;
		try {
			ok = tmp.parse(bad);
		} catch (const Error&) {
		}
		CHECK(!ok);
	}

	// limited depth
	String deep;
	for (int i = 0; i < 200; i++) {
		deep += "[";
	}
	for (int i = 0; i < 200; i++) {
		deep += "]";
	}
	JSON tmp;
	CHECK(throws([&] { tmp.parse(deep); }));
	CHECK(!throws([&] { tmp.parse(deep, 300); }));
}

static void
test_values()
{
	JSON j;
	CHECK(j.is_null());
	j = AArray<JSON>();
	j["n"] = (int64_t)5;
	j["s"] = "text";
	j["b"] = true;
	CHECK(j["n"].get_int64() == 5 && j["s"].get_str() == "text" && j["b"].is_boolean());
	CHECK(j.contains("n") && !j.contains("x"));

	JSON copy(j);
	JSON moved(std::move(j));
	CHECK(compact(copy) == compact(moved));
	copy["n"] = (int64_t)6;
	CHECK(moved["n"].get_int64() == 5);

	// index as int64_t
	JSON a;
	a = Array<JSON>();
	a[(int64_t)2] = String("x");
	const JSON& ca = a;
	CHECK(a.get_max() == 2);
	CHECK(throws([&] { (void)ca[(int64_t)-1]; }));
	CHECK(throws([&] { (void)ca[(int64_t)3]; }));
	CHECK(throws([&] { (void)ca[(int64_t)1 << 32]; }));
	CHECK(throws([&] { a[(int64_t)-1] = JSON(); }));
}

static void
test_numbers()
{
	CHECK(JSON::compare_number("10", "1e1") == 0);
	CHECK(JSON::compare_number("10.0", "10") == 0);
	CHECK(JSON::compare_number("-0", "0") == 0);
	CHECK(JSON::compare_number("123456789012345678901234567890", "123456789012345678901234567891") < 0);
	CHECK(JSON::compare_number("-1", "-2") > 0);
	CHECK(throws([] { (void)JSON::compare_number("1", "abc"); }));

	CHECK(parsed("9223372036854775807").get_int64() == INT64_MAX);
	CHECK(parsed("9223372036854775808").get_int64() == INT64_MAX);
	CHECK(parsed("18446744073709551615").get_uint64() == UINT64_MAX);
	CHECK(parsed("-5").get_uint64() == 0);
	CHECK(parsed("2.9").get_int64() == 2 && !parsed("2.9").is_integer());
}

static void
test_utf8()
{
	const char* replacement = "\xef\xbf\xbd";

	// valid sequences are kept, in keys as well
	const String valid("{\"gr\xc3\xb6\xc3\x9f\xe2\x82\xac\xf0\x9f\x98\x80\":\"\xc3\xa4\"}");
	CHECK(compact(parsed(valid)) == valid);

	// invalid bytes in keys become U+FFFD while parsing: two such keys are
	// the same one in the object and in the generated text
	const JSON j = parsed("{\"\xff\":1,\"\xfe\":2}");
	CHECK(j.get_object().size() == 1);
	CHECK(j.contains(replacement));
	const JSON again = parsed(j.generate());
	CHECK(compact(again) == compact(j));

	const JSON cut = parsed("{\"\xe2\x82\":1}");
	for (const auto& [key, value] : cut.get_object()) {
		CHECK(key.length() > 0 && (unsigned char)key[0] == 0xef);
		CHECK(value.get_int64() == 1);
	}

	// surrogates
	CHECK(parsed("\"\\ud83d\\ude00\"") == "\xf0\x9f\x98\x80");
}

static void
test_pointer()
{
	// example of RFC 6901 section 5
	JSON doc = parsed("{\"foo\": [\"bar\", \"baz\"], \"\": 0, \"a/b\": 1, \"c%d\": 2, \"e^f\": 3, \"g|h\": 4, \"i\\\\j\": 5, \"k\\\"l\": 6, \" \": 7, \"m~n\": 8}");
	const JSON& c = doc;
	const struct {
		const char* pointer;
		const char* value;
	} rfc[] = {
		{"/foo", "[\"bar\",\"baz\"]"},
		{"/foo/0", "\"bar\""},
		{"/", "0"},
		{"/a~1b", "1"},
		{"/c%d", "2"},
		{"/e^f", "3"},
		{"/g|h", "4"},
		{"/i\\j", "5"},
		{"/k\"l", "6"},
		{"/ ", "7"},
		{"/m~0n", "8"},
	};
	CHECK(c.pointer("") == &doc);
	for (const auto& t : rfc) {
		CHECK(compact(c.pointer(t.pointer)) == t.value);
	}
	for (const char* p : {"/x", "/foo/2", "/foo/-", "/foo/01", "/foo/a", "/foo/0/x", "/foo/-1", "/foo/99999999999"}) {
		CHECK(c.pointer(p) == NULL);
	}
	for (const char* p : {"foo", "/~", "/a~2", "/~x"}) {
		CHECK(throws([&] { (void)c.pointer(p); }));
	}

	JSON w;
	w.pointer_create("/devices/0/address") = (int64_t)3;
	w.pointer_create("/devices/-/address") = (int64_t)4;
	w.pointer_create("/devices/1/vendor") = "BWCT";
	w.pointer_create("/a~1b/~0") = true;
	CHECK(w.pointer("/devices")->is_array() && w.pointer("/devices")->get_max() == 1);
	CHECK(compact(w.pointer("/devices/0/address")) == "3");
	CHECK(compact(w.pointer("/devices/1/address")) == "4");
	CHECK(compact(w.pointer("/devices/1/vendor")) == "\"BWCT\"");
	CHECK(w.pointer("/devices/0/vendor") == NULL);
	CHECK(compact(w.pointer("/a~1b/~0")) == "true");
	CHECK(throws([&] { w.pointer_create("/devices/x"); }));
	CHECK(throws([&] { w.pointer_create("/devices/0/address/x"); }));
	CHECK(&w.pointer_create("") == &w);

	// slots without a value are null
	JSON s;
	s.pointer_create("/arr/3") = (int64_t)1;
	CHECK(s.pointer("/arr/2") != NULL && s.pointer("/arr/2")->is_null());
	CHECK(compact(std::as_const(s).pointer("/arr")) == "[null,null,null,1]");

	CHECK(JSON::pointer_escape("a/b~c") == "a~1b~0c");
}

static void
test_query()
{
	// parts of the examples of RFC 9535
	const JSON store = parsed("{\"store\":{\"book\":[{\"author\":\"A\",\"price\":1},{\"author\":\"B\",\"price\":2},{\"author\":\"C\",\"price\":3}],\"bicycle\":{\"price\":4}}}");
	const struct {
		const char* path;
		const char* values;
	} tests[] = {
		{"$.store.book[*].author", "\"A\"|\"B\"|\"C\""},
		{"$..author", "\"A\"|\"B\"|\"C\""},
		{"$.store.book[2].price", "3"},
		{"$.store.book[-1].price", "3"},
		{"$.store.book[0,1].price", "1|2"},
		{"$.store.book[:2].price", "1|2"},
		{"$.store.book[::-1].price", "3|2|1"},
		{"$['store']['bicycle']['price']", "4"},
		{"$.store.nokey", ""},
	};
	for (const auto& t : tests) {
		Array<String> found;
		for (const JSON* j : store.query(t.path)) {
			found.push_back(compact(j));
		}
		String values;
		values.join(found, "|");
		CHECK(values == t.values);
	}

	JSON q = parsed("{\"devices\":[{\"address\":1},{\"address\":2},{\"name\":\"x\"}]}");
	for (JSON* j : q.query("$.devices[*].address")) {
		*j = (int64_t)(j->get_int64() + 100);
	}
	std::vector<String> paths;
	const auto r = std::as_const(q).query("$..address", &paths);
	CHECK(r.size() == 2 && compact(r[0]) == "101" && compact(r[1]) == "102");
	CHECK(paths.size() == 2 && paths[0] == "$['devices'][0]['address']");
	CHECK(throws([&] { (void)q.query("$[?@.a]"); }));
	CHECK(throws([&] { (void)q.query("devices"); }));
}

int
main()
{
	test_parser();
	test_values();
	test_numbers();
	test_utf8();
	test_pointer();
	test_query();
	return summary("json");
}
