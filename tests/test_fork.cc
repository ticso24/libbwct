// Threadpool and fork(): the child has no worker threads, it can start new
// ones, and the parent is not affected
// with AddressSanitizer this needs ASAN_OPTIONS=detect_leaks=0: a child can not
// free the memory of threads, which do not exist there

#include "check.h"

#include <csignal>
#include <future>
#include <memory>
#include <sys/wait.h>
#include <thread>
#include <vector>

using namespace bwct;

static Threadpool gpool;

// runs fn in a child, the result of fn is the exit code (0 = ok)
template <class F>
static int
in_child(F fn)
{
	fflush(stdout);
	const pid_t pid = fork();
	if (pid == 0) {
		int ret = 99;
		try {
			ret = fn();
		} catch (...) {
			ret = 98;
		}
		// not _exit(): the global destructors are part of the test
		exit(ret);
	}
	int status = 0;
	for (int i = 0; i < 2000; i++) {
		if (waitpid(pid, &status, WNOHANG) == pid) {
			return WIFEXITED(status) ? WEXITSTATUS(status) : 200 + WTERMSIG(status);
		}
		usleep(10000);
	}
	// hangs
	kill(pid, SIGKILL);
	(void)waitpid(pid, &status, 0);
	return 300;
}

static bool
child_ok(int ret)
{
	if (ret != 0) {
		printf("child result %d\n", ret);
	}
	return ret == 0;
}

// the child of a started pool: stopped, jobs inline, start() works again
static void
test_restart()
{
	CHECK(child_ok(in_child([] {
		if (gpool.started() || gpool.get_num() != 0) {
			return 1;
		}
		const auto self = std::this_thread::get_id();
		if (!gpool.AddJob([self] { return std::this_thread::get_id() == self; }).get()) {
			return 2;
		}
		std::atomic<long> sum{0};
		gpool.parallel_for(1000, [&](size_t i) { sum += (long)i; });
		if (sum != 499500) {
			return 3;
		}
		gpool.start(3);
		if (!gpool.started() || gpool.get_num() != 3) {
			return 4;
		}
		if (gpool.AddJob([self] { return std::this_thread::get_id() == self; }).get()) {
			return 5;
		}
		if (gpool.parallel_reduce_n(10000, 0L, std::plus<>(), [](size_t i) { return (long)i; }) != 49995000L) {
			return 6;
		}
		return 0;
	})));
}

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

// waiting jobs belong to the parent, the child drops them
static void
test_waiting_jobs()
{
	std::atomic<int> count{0};
	std::atomic<bool> go{false};
	Threadpool tp(1);
	auto busy = tp.AddJob([&go] {
		while (!go) {
			usleep(1000);
		}
		return 1;
	});
	std::vector<std::future<int>> waiting;
	for (int i = 0; i < 5; i++) {
		waiting.push_back(tp.AddJob([i] { return i; }));
	}
	// dropping this one uses the pool of the child
	(void)tp.AddJob([last = std::make_shared<LastJob>(tp, count)] {});

	CHECK(child_ok(in_child([&] {
		for (auto& f : waiting) {
			if (!throws<std::future_error>([&] { (void)f.get(); })) {
				return 1;
			}
		}
		if (count != 1) {
			return 2;
		}
		return (tp.AddJob([] { return 7; }).get() == 7) ? 0 : 3;
	})));
	CHECK(count == 0);
	go = true;
	CHECK(busy.get() == 1);
	for (int i = 0; i < 5; i++) {
		CHECK(waiting[i].get() == i);
	}
	for (int i = 0; i < 500 && count == 0; i++) {
		usleep(10000);
	}
	CHECK(count == 1);
}

static void
test_fork_in_job()
{
	auto f = gpool.AddJob([] {
		return in_child([] {
			return gpool.started() ? 1 : gpool.AddJob([] { return 0; }).get();
		});
	});
	CHECK(child_ok(f.get()));
}

// many forks, while other threads use pools
static void
test_fork_under_load()
{
	std::atomic<bool> stop{false};
	std::atomic<long> done{0};
	std::vector<std::thread> load;
	for (int t = 0; t < 3; t++) {
		load.emplace_back([&] {
			while (!stop) {
				std::vector<std::future<int>> fs;
				for (int i = 0; i < 20; i++) {
					fs.push_back(gpool.AddJob([i] { return i; }));
				}
				for (auto& f : fs) {
					(void)f.get();
				}
				gpool.parallel_for(100, [&](size_t) { done++; });
				Threadpool local(2);
				(void)local.AddJob([] { return 0; }).get();
			}
		});
	}
	int bad = 0;
	for (int i = 0; i < 100; i++) {
		if (!child_ok(in_child([] {
			if (gpool.started()) {
				return 1;
			}
			const long sum = gpool.parallel_reduce_n(100, 0L, std::plus<>(), [](size_t k) { return (long)k; });
			return (sum == 4950) ? 0 : 2;
		}))) {
			bad++;
		}
	}
	stop = true;
	for (auto& t : load) {
		t.join();
	}
	CHECK(bad == 0);
	CHECK(done > 0);
}

int
main()
{
	gpool.start(4);
	CHECK(gpool.AddJob([] { return 1; }).get() == 1);
	test_restart();
	test_waiting_jobs();
	test_fork_in_job();
	test_fork_under_load();

	// the pool of the parent still works
	CHECK(gpool.started() && gpool.get_num() == 4);
	CHECK(gpool.AddJob([] { return 5; }).get() == 5);
	gpool.stop();
	CHECK(!gpool.started());
	CHECK(child_ok(in_child([] { return gpool.started() ? 1 : 0; })));
	return summary("fork");
}
