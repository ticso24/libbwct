// File, compressed files, sockets and external commands

#include "check.h"

#include <netinet/in.h>
#include <sys/socket.h>
#include <vector>

using namespace bwct;

static_assert(std::is_nothrow_move_constructible_v<File>);

static File
openfile(const String& path)
{
	File f(path);
	return f;
}

static void
test_file(TempDir& tmp)
{
	const String path = tmp.file("lines.txt");
	{
		File w(path, O_WRONLY | O_CREAT | O_TRUNC);
		w.write("line1\nline2\nline3\n");
	}
	Stat st(path);
	CHECK(st.is_reg() && st.s.size == 18);

	// buffered data moves together with the descriptor
	File a = openfile(path);
	CHECK(a.opened() && a.readline() == "line1");
	const int fd = a.fd;
	File b(std::move(a));
	CHECK(!a.opened() && b.fd == fd);
	CHECK(b.readline() == "line2");
	File c(path);
	c = std::move(b);
	CHECK(!b.opened() && c.fd == fd);
	CHECK(c.readline() == "line3");

	std::vector<File> files;
	for (int i = 0; i < 20; i++) {
		files.push_back(File(path));
	}
	for (auto& f : files) {
		CHECK(f.opened() && f.readline() == "line1");
	}

	CHECK(throws([&] { File missing(path + ".missing"); }));
}

template <class C>
void
test_compress(const String& path)
{
	String data;
	for (int i = 0; i < 20000; i++) {
		data += S + "line " + i + "\n";
	}
	{
		C f;
		f.open(path, O_WRONLY | O_CREAT | O_TRUNC);
		f.cmpinit(1, 1);
		f.write(data);
		f.close();
	}
	Stat st(path);
	CHECK(st.s.size > 0 && st.s.size < data.length());

	C f;
	f.open(path);
	f.cmpinit(0, 1);
	String back;
	char buf[4096];
	ssize_t n;
	while ((n = f.read(buf, sizeof(buf))) > 0) {
		back += String(buf, n);
	}
	CHECK(back == data);
}

static void
test_connect()
{
	const int lfd = socket(AF_INET, SOCK_STREAM, 0);
	struct sockaddr_in addr;
	memset(&addr, 0, sizeof(addr));
	addr.sin_family = AF_INET;
	addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	socklen_t len = sizeof(addr);
	if (lfd < 0 || bind(lfd, (struct sockaddr*)&addr, sizeof(addr)) != 0 ||
	    listen(lfd, 5) != 0 || getsockname(lfd, (struct sockaddr*)&addr, &len) != 0) {
		perror("listen");
		CHECK(false);
		return;
	}
	const String port = S + ntohs(addr.sin_port);
	{
		Network::Net n;
		n.connect_tcp("127.0.0.1", port);
		CHECK(n.opened());
		const int cfd = accept(lfd, NULL, NULL);
		CHECK(cfd >= 0);
		File peer(cfd);
		peer.write("hello\n");
		CHECK(n.readline() == "hello");
	}
	close(lfd);
	Network::Net n;
	CHECK(throws([&] { n.connect_tcp("127.0.0.1", port); }));
}

static void
test_external()
{
	String out;
	String err;
	Array<String> echo{"/bin/sh", "-c", "echo out; echo err >&2"};
	call_external(echo, false, NULL, &out, &err);
	CHECK(out == "out\n" && err == "err\n");
	Array<String> bad{"/bin/sh", "-c", "exit 3"};
	CHECK(throws([&] { call_external(bad); }));
}

int
main()
{
	TempDir tmp;
	test_file(tmp);
#ifdef HAVE_LIBZ
	test_compress<Zfile>(tmp.file("data.gz"));
#endif
#ifdef HAVE_LIBBZ2
	test_compress<BZ2file>(tmp.file("data.bz2"));
#endif
	test_connect();
	test_external();
	return summary("file");
}
