// AArray: random operations compared with std::map

#include "check.h"

#include <map>
#include <random>

using namespace bwct;

using Ref = std::map<std::string, int>;

struct Value {
	int v = 0;
	bool operator==(const Value& rhs) const { return v == rhs.v; }
};

static std::string
str(const String& s)
{
	return std::string(s.c_str(), s.length());
}

static bool
same(const AArray<Value>& a, const Ref& m)
{
	if ((size_t)a.size() != m.size() || a.empty() != m.empty()) {
		return false;
	}
	size_t count = 0;
	for (const auto& [k, v] : a) {
		const auto it = m.find(str(k));
		if (it == m.end() || it->second != v.v) {
			return false;
		}
		count++;
	}
	if (count != m.size()) {
		return false;
	}
	// sorted keys have the order of std::map
	auto it = m.begin();
	for (const auto& k : a.getkeys(true)) {
		if (str(k) != it->first) {
			return false;
		}
		++it;
	}
	return true;
}

static void
test_random()
{
	std::mt19937 rng(11);
	for (int round = 0; round < 60; round++) {
		AArray<Value> a;
		Ref m;
		for (int op = 0; op < 400; op++) {
			const String key = S + "key" + (int)(rng() % 120);
			const std::string skey = str(key);
			const int val = rng() % 1000;

			switch (rng() % 10) {
			case 0:
			case 1:
			case 2:
				a[key].v = val;
				m[skey] = val;
				break;
			case 3:
				CHECK((size_t)a.erase(key) == m.erase(skey));
				break;
			case 4: {
				// keeps an existing value
				const auto r = a.insert({key, Value{val}});
				CHECK(r.second == m.insert({skey, val}).second);
				CHECK(r.first->second.v == m[skey]);
				break;
			}
			case 5: {
				const auto r = a.insert_or_assign(key, Value{val});
				CHECK(r.second == m.insert_or_assign(skey, val).second);
				break;
			}
			case 6: {
				auto it = a.find(key);
				CHECK((it == a.end()) == (m.count(skey) == 0));
				if (it != a.end()) {
					CHECK(it->second.v == m[skey]);
					a.erase(it);
					m.erase(skey);
				}
				break;
			}
			case 7: {
				AArray<Value> b(a);
				CHECK(b == a);
				a = std::move(b);
				break;
			}
			case 8:
				CHECK(a.contains(key) == (m.count(skey) == 1));
				CHECK((size_t)a.count(key) == m.count(skey));
				CHECK((a.getexistingptr(key) != NULL) == (m.count(skey) == 1));
				break;
			case 9:
				if (rng() % 40 == 0) {
					a.clear();
					m.clear();
				}
				break;
			}
			const bool ok = same(a, m);
			CHECK(ok);
			if (!ok) {
				return;
			}
		}
	}
}

static void
test_erase_loop()
{
	AArray<Value> a;
	for (int i = 0; i < 1000; i++) {
		a[S + i].v = i;
	}
	size_t visited = 0;
	for (auto it = a.begin(); it != a.end();) {
		visited++;
		if (it->second.v % 2 == 0) {
			it = a.erase(it);
		} else {
			++it;
		}
	}
	CHECK(visited == 1000 && a.size() == 500);
	CHECK(!a.contains("10") && a.contains("11"));

	const AArray<Value>& ca = a;
	CHECK(throws([&] { (void)ca.at("nokey"); }));
	CHECK(!ca.contains("nokey"));

	AArray<Value> moved(std::move(a));
	CHECK(moved.size() == 500 && a.empty());
	a["again"].v = 1;
	CHECK(a.size() == 1);
	swap(a, moved);
	CHECK(a.size() == 500 && moved.size() == 1);
}

int
main()
{
	test_random();
	test_erase_loop();
	return summary("aarray");
}
