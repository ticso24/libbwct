// Threadpool: jobs, start() and stop(), parallel loops

#include "check.h"

#include <chrono>
#include <future>
#include <memory>
#include <mutex>
#include <numeric>
#include <set>
#include <thread>
#include <type_traits>
#include <vector>

using namespace bwct;

static_assert(!std::is_copy_constructible_v<Threadpool> && !std::is_move_constructible_v<Threadpool>);
static_assert(!std::is_copy_assignable_v<Thread> && !std::is_move_assignable_v<Thread>);

static void
sleep_ms(int ms)
{
	std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

static void
test_loops(Threadpool& tp)
{
	for (size_t n : {0, 1, 2, 3, 7, 64, 1000, 100003}) {
		for (size_t chunks : {0, 1, 3, 1000000}) {
			std::vector<int64_t> v(n, -1);
			std::vector<std::atomic<int>> hit(n);
			tp.parallel_for(n, [&](size_t i) {
				v[i] = (int64_t)i * 3;
				hit[i]++;
			}, chunks);
			bool ok = true;
			for (size_t i = 0; i < n; i++) {
				ok = ok && v[i] == (int64_t)i * 3 && hit[i] == 1;
			}
			CHECK(ok);
			const int64_t sum = tp.parallel_reduce_n(n, (int64_t)5, std::plus<>(), [](size_t i) {
				return (int64_t)i;
			}, chunks);
			CHECK(sum == 5 + (int64_t)(n * (n > 0 ? n - 1 : 0) / 2));
		}
	}
}

static void
test_containers(Threadpool& tp)
{
	Array<String> a;
	for (int i = 0; i < 5000; i++) {
		a.push_back(S + i);
	}
	tp.parallel_for_each(a.begin(), a.end(), [](String& s) { s += "!"; });
	tp.parallel_for_each(a, [](String& s) { s += "?"; }, 7);
	bool ok = true;
	for (int i = 0; i < 5000; i++) {
		ok = ok && a[i] == S + i + "!?";
	}
	CHECK(ok);

	const Array<String>& ca = a;
	size_t expected = 0;
	for (const auto& s : ca) {
		expected += s.length();
	}
	CHECK(tp.parallel_transform_reduce(ca.begin(), ca.end(), (size_t)0, std::plus<>(), [](const String& s) {
		return s.length();
	}) == expected);

	SArray<int64_t> sa;
	for (int64_t i = 1; i <= 100000; i++) {
		sa.push_back(i);
	}
	CHECK(tp.parallel_reduce(sa.begin(), sa.end(), (int64_t)0) == 100000LL * 100001 / 2);
	CHECK(tp.parallel_reduce(sa.begin() + 10, sa.begin() + 20, (int64_t)0) == 155);
	CHECK(tp.parallel_reduce(sa.begin(), sa.begin(), (int64_t)42) == 42);

	// not commutative: the order is kept
	Array<String> parts;
	String text(">");
	for (int i = 0; i < 300; i++) {
		parts.push_back(S + (char)('a' + i % 26));
		text += parts[i];
	}
	CHECK(tp.parallel_reduce(parts.begin(), parts.end(), String(">"), [](String x, const String& y) {
		return x + y;
	}, 17) == text);

	AArray<String> aa;
	for (int i = 0; i < 3000; i++) {
		aa[S + "k" + i] = S + i;
	}
	tp.parallel_for_each(aa, [](auto& kv) { kv.second += "x"; });
	CHECK(aa["k17"] == "17x" && aa["k2999"] == "2999x");

	// NULL slots: existing() skips them, else they throw
	Array<String> holes;
	holes[10] = "a";
	holes[500] = "b";
	holes[999] = "c";
	auto ex = holes.existing();
	std::atomic<size_t> sum{0};
	tp.parallel_for_each(ex.begin(), ex.end(), [&](auto p) {
		sum += p.first;
		p.second += "1";
	});
	CHECK(sum == 10 + 500 + 999 && holes[500] == "b1");
	CHECK(throws([&] { tp.parallel_for_each(holes.begin(), holes.end(), [](String&) {}); }));
}

static void
test_exceptions(Threadpool& tp)
{
	CHECK(throws([&] {
		tp.parallel_for(10000, [](size_t i) {
			if (i == 777) {
				throw Error("test");
			}
		});
	}));
	CHECK(throws<std::runtime_error>([&] {
		(void)tp.parallel_reduce_n(1000, 0, std::plus<>(), [](size_t i) -> int {
			if (i == 999) {
				throw std::runtime_error("test");
			}
			return 1;
		});
	}));
	auto f = tp.AddJob([]() -> int { throw Error("test"); });
	CHECK(throws([&] { (void)f.get(); }));
}

static void
test_nested(Threadpool& tp)
{
	std::atomic<int64_t> nested{0};
	tp.parallel_for(50, [&](size_t) {
		tp.parallel_for(200, [&](size_t j) { nested += (int64_t)j; });
	});
	CHECK(nested == 50 * 199 * 200 / 2);

	// all workers busy with jobs, which use loops of the same pool
	std::vector<std::future<int64_t>> f;
	for (int j = 0; j < 30; j++) {
		f.push_back(tp.AddJob([&tp, j]() {
			return tp.parallel_reduce_n(1000, (int64_t)j, std::plus<>(), [](size_t i) { return (int64_t)i; });
		}));
	}
	bool ok = true;
	for (int j = 0; j < 30; j++) {
		ok = f[j].get() == j + 999 * 1000 / 2 && ok;
	}
	CHECK(ok);
}

static void
test_start_stop()
{
	Threadpool tp;
	const auto self = std::this_thread::get_id();
	auto inline_job = [self] { return std::this_thread::get_id() == self; };

	// without threads the caller does the jobs
	CHECK(!tp.started() && tp.get_num() == 0);
	CHECK(tp.AddJob(inline_job).get());
	CHECK(tp.AddJob([](int a, int b) { return a + b; }, 2, 3).get() == 5);

	for (int r = 0; r < 5; r++) {
		tp.start(3);
		CHECK(tp.started() && tp.get_num() == 3);
		CHECK(!tp.AddJob(inline_job).get());
		CHECK(throws([&] { tp.start(2); }));
		// a job can not stop its own pool
		CHECK(tp.AddJob([&tp] { return throws([&] { tp.stop(); }); }).get());
		tp.stop();
		CHECK(!tp.started() && tp.get_num() == 0);
		CHECK(tp.AddJob(inline_job).get());
	}

	// stop() and start() while other threads add jobs: no job is lost
	std::atomic<int> done{0};
	std::atomic<bool> go{true};
	std::mutex mtx;
	std::vector<std::future<void>> futures;
	std::vector<std::thread> producers;
	tp.start(3);
	for (int t = 0; t < 4; t++) {
		producers.emplace_back([&] {
			while (go) {
				auto f = tp.AddJob([&done] {
					done++;
					std::this_thread::sleep_for(std::chrono::microseconds(50));
				});
				std::lock_guard<std::mutex> lock(mtx);
				futures.push_back(std::move(f));
			}
		});
	}
	for (int r = 0; r < 10; r++) {
		sleep_ms(5);
		tp.stop();
		sleep_ms(1);
		tp.start(3);
	}
	go = false;
	for (auto& t : producers) {
		t.join();
	}
	for (auto& f : futures) {
		f.get();
	}
	CHECK(done == (int)futures.size());
}

// many waiting jobs, they run in the order they were added
static void
test_queue()
{
	const int num = 100000;
	Threadpool tp(1);
	std::atomic<bool> go{false};
	auto busy = tp.AddJob([&go] {
		while (!go) {
			sleep_ms(1);
		}
	});
	std::vector<int> order;
	std::vector<std::future<void>> futures;
	for (int i = 0; i < num; i++) {
		futures.push_back(tp.AddJob([&order, i] { order.push_back(i); }));
	}
	go = true;
	busy.get();
	for (auto& f : futures) {
		f.get();
	}
	bool ok = order.size() == (size_t)num;
	for (int i = 0; ok && i < num; i++) {
		ok = order[i] == i;
	}
	CHECK(ok);
}

// uses the pool in the destructor
class LastJob {
private:
	Threadpool& tp;
	std::atomic<int>& count;
public:
	LastJob(Threadpool& ntp, std::atomic<int>& ncount) : tp(ntp), count(ncount) {}
	LastJob(const LastJob&) = delete;
	LastJob& operator=(const LastJob&) = delete;
	~LastJob()
	{
		(void)tp.AddJob([&c = count] { c++; });
	}
};

static void
test_job_destructor()
{
	std::atomic<int> count{0};
	Threadpool tp(2);
	for (int i = 0; i < 20; i++) {
		(void)tp.AddJob([last = std::make_shared<LastJob>(tp, count)] {});
	}
	for (int i = 0; i < 500 && count < 20; i++) {
		sleep_ms(10);
	}
	CHECK(count == 20);
	tp.stop();
	CHECK(count == 20);
}

int
main()
{
	for (int workers : {0, 1, 8}) {
		Threadpool tp(workers);
		test_loops(tp);
		test_containers(tp);
		test_exceptions(tp);
		test_nested(tp);
	}
	test_start_stop();
	test_queue();
	test_job_destructor();
	return summary("threadpool");
}
