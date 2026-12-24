#ifndef _BWCT_TESTS_CHECK
#define _BWCT_TESTS_CHECK

// minimal test helpers: CHECK() counts, summary() is the result of main()

#include "bwct.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <sys/stat.h>
#include <unistd.h>

inline std::atomic<int> checks{0};
inline std::atomic<int> failures{0};

#define CHECK(test)								\
	do {									\
		checks++;							\
		if (!(test)) {							\
			failures++;						\
			printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #test);	\
		}								\
	} while (0)

inline int
summary(const char* name)
{
	printf("%s: checks %d, failures %d\n", name, checks.load(), failures.load());
	fflush(stdout);
	return (failures.load() == 0) ? 0 : 1;
}

// true if f() throws E
template <class E, class F>
bool
throws(F&& f)
{
	try {
		f();
	} catch (const E&) {
		return true;
	}
	return false;
}

template <class F>
bool
throws(F&& f)
{
	return throws<bwct::Error>(std::forward<F>(f));
}

// directory for temporary files, removed with the files made by file()
class TempDir {
private:
	bwct::String dir;
	bwct::Array<bwct::String> files;
public:
	TempDir()
	{
		const char* base = getenv("TMPDIR");
		char path[1024];
		snprintf(path, sizeof(path), "%s/bwcttest.XXXXXX", (base != NULL && *base != '\0') ? base : "/tmp");
		if (mkdtemp(path) == NULL) {
			perror("mkdtemp");
			exit(1);
		}
		dir = path;
	}
	TempDir(const TempDir&) = delete;
	TempDir& operator=(const TempDir&) = delete;
	~TempDir()
	{
		for (const auto& f : files) {
			(void)unlink(f.c_str());
		}
		(void)rmdir(dir.c_str());
	}
	bwct::String
	file(const char* name)
	{
		bwct::String ret = dir + "/" + name;
		files.push_back(ret);
		return ret;
	}
};

#endif /* !_BWCT_TESTS_CHECK */
