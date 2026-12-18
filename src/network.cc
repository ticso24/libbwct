/*
 * Copyright (c) 2001,02,03,04,08,18 Bernd Walter Computer Technology
 * Copyright (c) 2008 FIZON GmbH
 * All rights reserved.
 *
 */

#include "bwct.h"

#if defined(__linux__)
#include <sys/sendfile.h>
#endif

namespace bwct
{

	SArray<int> fdescs_to_close;

	Network::Net::Net()
	{
		timeout = INFTIM;
		canon = 0;
		delayed_peerretrieve = false;
	}

	Network::Net::Net(int nfd)
	{
		// note: unlike File(int) this takes over nfd, it is not duplicated
		fd = nfd;
		cassert(opened());
		timeout = INFTIM;
		canon = 0;
		delayed_peerretrieve = true;
	}

	Network::Net::~Net()
	{
	}

	void
	Network::Net::post_init_peer()
	{
		if (delayed_peerretrieve) {
			Mutex::Guard mtx(delay_mtx);
			if (delayed_peerretrieve) {
				retrievepeername();
				delayed_peerretrieve = false;
			}
		}
	}

	String
	Network::Net::getpeername()
	{
		post_init_peer();
		return peername;
	}

	String
	Network::Net::getpeeraddr()
	{
		post_init_peer();
		return peeraddr;
	}

	void
	Network::Net::connect_tcp4(const String& name, const String& port)
	{
		connect_tcp(name, port, AF_INET);
	}

	void
	Network::Net::connect_tcp6(const String& name, const String& port)
	{
		connect_tcp(name, port, AF_INET6);
	}

	ssize_t
	Network::Net::read(void *vptr, size_t n)
	{
		return File::read(vptr, n);
	}

	ssize_t
	Network::Net::write(const void *vptr, size_t n)
	{
		return File::write(vptr, n);
	}

	ssize_t
	Network::Net::write(const char *data)
	{
		return File::write(data);
	}

	ssize_t
	Network::Net::write(const String& data)
	{
		return File::write(data);
	}

	void
	Network::Net::settimeout(int nval)
	{
		timeout = nval;
	}

	void
	Network::Net::nonblocking(bool flag)
	{
		int val;
		val = fcntl(fd, F_GETFL, 0);
		if (flag) {
			fcntl(fd, F_SETFL, val | O_NONBLOCK);
		} else {
			fcntl(fd, F_SETFL, val & ~O_NONBLOCK);
		}
	}

	void
	Network::Net::nodelay(int flag)
	{
		int val;

		cassert(fd >= 0);
		val = flag;
		setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &val, sizeof(val));
	}

	void
	Network::Net::connect_UDS (const String& path)
	{
		if (path.length() > (SUNPATHLEN - 1)) {
			throw Error(String("connecting ") + path + " too long");
		}
		// do not leak a previous connection
		if (opened()) {
			close();
		}
		fd = socket(AF_UNIX, SOCK_STREAM, 0);
		if (fd < 0) {
			throw Error(String("connecting ") + path + " failed to get socket: " + get_strerror(errno));
		}
		int val;
		val = SOCKSBUF;
		setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &val, sizeof(val));
		val = SOCKSBUF;
		setsockopt(fd, SOL_SOCKET, SO_SNDBUF, &val, sizeof(val));
		struct sockaddr_un addr;
		bzero(&addr, sizeof(addr));
		addr.sun_family = AF_UNIX;
		strcpy(addr.sun_path, path.c_str());
		if (connect(fd, (struct sockaddr*)&addr, sizeof(addr)) != 0) {
			::close (fd);
			fd = -1;
			throw Error(String("connecting ") + path + " failed");
		}
		nonblocking(1);
		peername = sgethostname();
	}

	void
	Network::Net::connect_tcp(const Array<String>& names, const String& port, int ms_timeout, int family)
	{
		bool connected = false;
		// reason of the last failed attempt for the error message,
		// errno is overwritten by close() and does not carry SO_ERROR
		int lasterr = ENOTCONN;

		// do not leak a previous connection
		if (opened()) {
			close();
		}

		for (const String& name : names) {
			if (connected) {
				break;
			}
			struct addrinfo *info;
			struct addrinfo *infosave;
			struct addrinfo hints;
			const char *cname;
			const char *cport;
			int res;
			int val;

			cname = (name.length() == 0) ? NULL : name.c_str();
			cport = (port.length() == 0) ? NULL : port.c_str();
			bzero(&hints, sizeof(hints));
			hints.ai_flags = AI_CANONNAME;
			hints.ai_socktype = SOCK_STREAM;
			hints.ai_family = family;
			res = getaddrinfo(cname, cport, &hints, &info);
			infosave = info;
			if (res != 0) {
				syslog(LOG_NOTICE, "getaddrinfo failed for %s: %s", name.c_str(), gai_strerror(res));
				lasterr = EHOSTUNREACH;
			} else {
				do {
					fd = socket(info->ai_family, info->ai_socktype, info->ai_protocol);
					if (!opened()) {
						freeaddrinfo(infosave);
						throw Error("failed to get socket");
					}
					val = SOCKSBUF;
					setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &val, sizeof(val));
					val = SOCKSBUF;
					setsockopt(fd, SOL_SOCKET, SO_SNDBUF, &val, sizeof(val));
					nonblocking(1);
					res = connect(fd, info->ai_addr, info->ai_addrlen);
					if (res == 0) {
						// we have a connection
						connected = true;
						break;
					} else if (errno == EINPROGRESS) {
						// we have to wait for connection
						struct pollfd pfd;
						int res;

						bzero(&pfd, sizeof(pfd));
						pfd.fd = fd;
						pfd.events = POLLOUT; // POLLOUT for connected, POLLOUT and POLLIN for failed
						do {
							// XXX in case of interrupted system calls we wait full
							// time again, but it's not likely to happen
							res = poll(&pfd, 1, ms_timeout);
						} while (res == -1 && errno == EINTR);
						if (res == 1) {
							// test if we have a connection or an error
							int errval;
							socklen_t size = sizeof(errval);
							int res = getsockopt(fd, SOL_SOCKET, SO_ERROR, &errval, &size);
							if (res == 0 && errval == 0) {
								connected = true;
							} else {
								lasterr = (res == 0) ? errval : errno;
								close();
							}
						} else {
							// we have a timeout or other connection problem
							// close socket and try next resource
							lasterr = (res == 0) ? ETIMEDOUT : errno;
							close();
						}
					} else {
						// likely a local connection refused
						lasterr = errno;
						close();
					}
				} while (!connected && (info = info->ai_next) != NULL);
				if (connected) {
					// numeric address of the peer we are connected to,
					// as retrievepeername() gives it for accepted connections
					char ip[NI_MAXHOST];
					if (getnameinfo(info->ai_addr, info->ai_addrlen, ip, sizeof(ip),
					    NULL, 0, NI_NUMERICHOST) == 0) {
						peeraddr = ip;
					} else {
						peeraddr = "";
					}
					if (info->ai_canonname != NULL) {
						peername = info->ai_canonname;
					} else {
						peername = name;
					}
					peerport = port;
				}
				freeaddrinfo(infosave);
			}
		}
		if (!connected) {
			throw Error(String("connecting [") + S.join(names, ", ") + "]:" +
			    port + " failed: " + get_strerror(lasterr));
		}
	}

	void
	Network::Net::connect_tcp(const String& name, const String& port, int family)
	{
		// non-blocking connect with the timeout of this connection
		// (settimeout(), INFTIM by default as before), a blocking connect()
		// could hang for minutes
		// call our own implementation, not a virtual override
		Array<String> names;
		names[0] = name;
		Network::Net::connect_tcp(names, port, timeout, family);
	}

	int
	Network::Net::retrievepeername()
	{
		struct addrinfo *addrn;
		struct addrinfo *addr0;
		struct addrinfo hints;
		int res;
		std::unique_ptr<char[]> port(new char[NI_MAXHOST]);
		std::unique_ptr<char[]> ip(new char[NI_MAXHOST]);
		std::unique_ptr<char[]> name(new char[NI_MAXHOST]);
		int ret;
		socklen_t addrlen;

		cassert(opened());

		addr0 = NULL;
		ret = 0;
		strcpy(port.get(), "unresolved");
		strcpy(ip.get(), "unresolved");
		strcpy(name.get(), "unresolved");

		std::unique_ptr<char[]> addrdt(new char[SOCK_MAXADDRLEN]);
		struct sockaddr *addr = (struct sockaddr*)addrdt.get();
		addrlen = SOCK_MAXADDRLEN;
		res = ::getsockname(fd, addr, &addrlen);
		if (res < 0) {
			goto failed;
		}

		if (addr->sa_family == AF_UNIX) {
			peerport = "";
			peeraddr = "";
			peername = sgethostname();
			return 0;
		}

		res = ::getpeername(fd, addr, &addrlen);
		if (res < 0) {
			goto failed;
		}

		/* get the reversemapping and portname for the client */
		res = getnameinfo(addr, addrlen, name.get(), NI_MAXHOST, NULL, 0, 0);
		if (res != 0) {
			name.get()[0] = '\0';
		}
		res = getnameinfo(addr, addrlen, ip.get(), NI_MAXHOST, port.get(),
		    NI_MAXHOST, NI_NUMERICHOST | NI_NUMERICSERV);
		if (res != 0) {
			ip.get()[0] = '\0';
			port.get()[0] = '\0';
		}

		/* now check the results with the forwardmapping */
		bzero(&hints, sizeof(hints));
		hints.ai_family = addr->sa_family;
		res = getaddrinfo(name.get(), NULL, &hints, &addr0);
		if (res) { /* we failed to forward map */
			strncpy (name.get(), ip.get(), NI_MAXHOST);
			goto failed;
		}
		/*
		 * now check if the original IP is in the set returned by the
		 * forward check
		 */
		for (addrn = addr0; addrn; addrn = addrn->ai_next) {
			if (addrn->ai_family == AF_INET) {
				res = memcmp(
				    &((struct sockaddr_in*)addrn->ai_addr)->sin_addr,
				    &((struct sockaddr_in*)addr)->sin_addr,
				    sizeof(struct in_addr));
				if (res == 0) {
					goto ok;
				}
			} else if (addrn->ai_family == AF_INET6) {
				res = memcmp(
				    &((struct sockaddr_in6*)addrn->ai_addr)->sin6_addr,
				    &((struct sockaddr_in6*)addr)->sin6_addr,
				    sizeof(struct in6_addr));
				if (res == 0) {
					goto ok;
				}
			}
		}
		/* reversemapping isn't backed by forward mapping */
	failed:
		ret = -1;
	ok:
		if (addr0 != NULL) {
			freeaddrinfo(addr0);
		}
		peername = name.get();
		peeraddr = ip.get();
		peerport = port.get();
		return ret;
	}

	// copies infd from offset to EOF with pread()/write()
	// used on systems without a known sendfile() and when the kernel refuses
	// sendfile() for these descriptors (e.g. infd is not a regular file)
	// returns the new offset
	static off_t
	sendfile_fallback(Network::Net& out, int infd, off_t offset)
	{
		constexpr size_t bufsize = 64 * 1024;
		std::unique_ptr<char[]> buf(new char[bufsize]);
		bool seekable = true;
		for (;;) {
			ssize_t len;
			if (seekable) {
				// pread(): the file position of infd stays untouched, as with sendfile()
				len = ::pread(infd, buf.get(), bufsize, offset);
				if (len < 0 && errno == ESPIPE) {
					// pipe or socket: read the stream from where it is
					seekable = false;
					continue;
				}
			} else {
				len = ::read(infd, buf.get(), bufsize);
			}
			if (len < 0) {
				if (errno == EINTR) {
					continue;
				}
				throw Error(String("sendfile: read failed: ") + get_strerror(errno));
			}
			if (len == 0) {
				break;
			}
			if (out.write(buf.get(), len) != len) {
				throw Error(String("sendfile: write failed: ") + get_strerror(errno));
			}
			offset += len;
		}
		return offset;
	}

	// sends infile from its start up to EOF and returns the number of bytes sent
	// the file position of infile is neither used nor changed
	// the system calls differ: FreeBSD/DragonFly and macOS send up to EOF in one
	// call, Linux needs a count and is called in a loop, all other systems
	// use sendfile_fallback()
	ssize_t
	Network::Net::sendfile(File &infile)
	{
		off_t offset = 0;
		bool fallback = false;
		int res = 0;
		int safeerrno = 0;

		nonblocking(0);
		try {
#if defined(__FreeBSD__) || defined(__DragonFly__)
			// int sendfile(int fd, int s, off_t offset, size_t nbytes,
			//     struct sf_hdtr *hdtr, off_t *sbytes, int flags);
			// nbytes 0: up to EOF, sbytes is valid on errors too
			do {
				off_t sbytes = 0;
				res = ::sendfile(infile.fd, fd, offset, 0, NULL, &sbytes, 0);
				offset += sbytes;
				if (res < 0 && errno == EAGAIN) {
					waitwrite();
				}
			} while (res < 0 && (errno == EAGAIN || errno == EINTR));
#elif defined(__APPLE__)
			// int sendfile(int fd, int s, off_t offset, off_t *len,
			//     struct sf_hdtr *hdtr, int flags);
			// *len 0: up to EOF, returns the bytes sent in *len (on errors too)
			do {
				off_t len = 0;
				res = ::sendfile(infile.fd, fd, offset, &len, NULL, 0);
				offset += len;
				if (res < 0 && errno == EAGAIN) {
					waitwrite();
				}
			} while (res < 0 && (errno == EAGAIN || errno == EINTR));
#elif defined(__linux__)
			// ssize_t sendfile(int out_fd, int in_fd, off_t *offset, size_t count);
			// advances offset, sends at most 0x7ffff000 bytes per call, 0 at EOF
			for (;;) {
				ssize_t sent = ::sendfile(fd, infile.fd, &offset, 0x7ffff000);
				if (sent > 0) {
					continue;
				}
				if (sent == 0) {
					res = 0;
					break;
				}
				if (errno == EINTR) {
					continue;
				}
				if (errno == EAGAIN) {
					waitwrite();
					continue;
				}
				res = -1;
				break;
			}
#else
			// no known sendfile() on this system
			fallback = true;
#endif
			if (res < 0) {
				safeerrno = errno;
				// sendfile() does not support these descriptors (e.g. infile is
				// a pipe or the connection is not a socket): copy the rest by hand
				if (safeerrno == EINVAL || safeerrno == ENOSYS || safeerrno == EOPNOTSUPP ||
				    safeerrno == ENOTSOCK || safeerrno == ESPIPE) {
					fallback = true;
					res = 0;
				}
			}
			if (fallback) {
				offset = sendfile_fallback(*this, infile.fd, offset);
			}
		} catch (...) {
			nonblocking(1);
			throw;
		}
		nonblocking(1);
		if (res < 0) {
			throw Error(String("sendfile: ") + get_strerror(safeerrno));
		}
		return (ssize_t)offset;
	}

	void
	Network::Net::mywaitread()
	{
		struct pollfd pfd;
		int res;

		bzero(&pfd, sizeof(pfd));
		pfd.fd = fd;
		pfd.events = POLLIN;
		do {
			res = poll(&pfd, 1, timeout);
		} while ((res == -1) && (errno == EAGAIN || errno == EINTR));
		if (res == -1) {
			throw Error(S + "read " + get_strerror(errno));
		}
		if (res == 0) {
			throw Error("read timeout", false);
		}
		// POLLHUP is set together with POLLIN if the peer sent data and closed,
		// the data is still readable and must not be dropped,
		// the following read() then reports EOF
		if ((pfd.revents & POLLHUP) && !(pfd.revents & POLLIN)) {
			throw Error("socket disconnected");
		}
		if (pfd.revents & POLLERR) {
			throw Error("poll error");
		}
		if (pfd.revents & POLLNVAL) {
			throw Error("poll invalid descriptor");
		}
		return;
	}

	void
	Network::Net::mywaitwrite()
	{
		struct pollfd pfd;
		int res;

		bzero(&pfd, sizeof(pfd));
		pfd.fd = fd;
		pfd.events = POLLOUT;
		do {
			res = poll(&pfd, 1, timeout);
		} while ((res == -1) && (errno == EAGAIN || errno == EINTR));
		if (res == -1) {
			throw Error(S + "write " + get_strerror(errno));
		}
		if (res == 0) {
			throw Error("write timeout");
		}
		if (pfd.revents & POLLHUP) {
			throw Error("socket disconnected");
		}
		if (pfd.revents & POLLERR) {
			throw Error("poll error");
		}
		if (pfd.revents & POLLNVAL) {
			throw Error("poll invalid descriptor");
		}
		return;
	}

	String
	Network::Net::tinfo() const
	{
		String ret;
		ret << "(" << typeid(*this).name() << "@" << this <<
		    ", fd=" << fd << ", peer=" << peeraddr << ")";
		return ret;
	}

	Network::Listen::Listen() {
	}

	Network::Listen::~Listen()
	{
		for (int lfd : lfds) {
			for (int j = 0; j <= fdescs_to_close.max; j++) {
				if (fdescs_to_close[j] == lfd) {
					fdescs_to_close.erase(j);
					j--;
				}
			}
			close(lfd);
		}
	}

	int
	Network::Listen::add_tcpv4(const String& name, const String& port, int queuelen)
	{
		return add_tcp(name, port, queuelen, AF_INET);
	}

	int
	Network::Listen::add_tcpv6(const String& name, const String& port, int queuelen)
	{
		return add_tcp(name, port, queuelen, AF_INET6);
	}

	void
	Network::Listen::loop()
	{
		// TODO: use kevent
		// note: fork() in a multithreaded process only duplicates the calling thread,
		// newtask()/newcon() in the child must not depend on locks held by other threads
		cassert (lfds.max >= 0);
		// our own children, reaped by pid: waitpid(-1) would steal children of
		// other code in this process (e.g. call_external())
		SArray<pid_t> children;
		for (;;) {
			for (int i = children.max; i >= 0; i--) {
				if (waitpid(children[i], NULL, WNOHANG) != 0) {
					// exited (or no longer our child)
					children.erase(i);
				}
			}
			std::unique_ptr<struct pollfd[]> pfd(new struct pollfd[lfds.max + 1]);
			int res;
			for (int i = 0; i <= lfds.max; i++) {
				bzero(&pfd[i], sizeof(struct pollfd));
				pfd[i].fd = lfds[i];
				pfd[i].events = POLLIN;
			}
			do {
				// wake up regularly to reap children
				res = poll(pfd.get(), lfds.max + 1, (children.max >= 0) ? 1000 : INFTIM);
			} while ((res == -1) && (errno == EAGAIN || errno == EINTR));
			if (res == -1) {
				throw Error(S + "select " + get_strerror(errno));
			}
			for (int i = 0; i <= lfds.max; i++) {
				if (pfd[i].revents) {
					int clientfd = accept(lfds[i], NULL, NULL);
					if (clientfd < 0) {
						if (errno == EINTR || errno == EAGAIN || errno == ECONNABORTED) {
							continue;
						}
						// e.g. EMFILE/ENFILE/ENOBUFS: the connection stays pending,
						// slow down instead of spinning at 100% CPU
						syslog(LOG_ERR, "accept failed: %s", strerror(errno));
						usleep(100000);
					} else {
						pid_t child = fork();
						if (child == 0) {
							try {
								/// close listen FDs
								for (int fd : fdescs_to_close) {
									close(fd);
								}
								/// process request
								FTask *newthread = newtask();
								newthread->setfile(newcon(clientfd));
								newthread->threadstart();
							} catch (std::exception& e) {
								syslog(LOG_INFO, "exception: %s", e.what());
								exit(1);
							} catch (...) {
								syslog(LOG_INFO, "unknown exception");
								exit(1);
							}
							exit(0);
						}
						close (clientfd);
						if (child != -1) {
							children << child;
						} else {
							syslog(LOG_ERR, "fork failed: %s", strerror(errno));
						}
					}
				}
			}
		}
	}

	void
	Network::Listen::addfd(int nfd)
	{
		lfds << nfd;
		fdescs_to_close << nfd;
	}

	int
	Network::Listen::add_UDS(const String& path, int flags, int queuelen)
	{
		struct sockaddr_un aun;
		int lfd;
		int val;

		if (path.length() > (SUNPATHLEN - 1)) {
			throw Error(S + "listen for " + path + " failed: path too long");
		}
		cassert(path != "");
		unlink(path.c_str());
		bzero(&aun, sizeof(aun));
		aun.sun_family = AF_UNIX;
		strcpy(aun.sun_path, path.c_str());
		lfd = socket(AF_UNIX, SOCK_STREAM, 0);
		if (lfd < 0) {
			throw Error(S + "socket for " + path + " failed: " + get_strerror(errno));
		}
		val = SOCKSBUF;
		setsockopt(lfd, SOL_SOCKET, SO_RCVBUF, &val, sizeof(val));
		val = SOCKSBUF;
		setsockopt(lfd, SOL_SOCKET, SO_SNDBUF, &val, sizeof(val));
		// bind() and listen() only once: a second bind() on a bound socket fails with EINVAL
		if (bind(lfd, (struct sockaddr*)&aun, sizeof(aun)) != 0) {
			int e = errno;
			::close(lfd);
			throw Error(S + "bind for " + path + " failed: " + get_strerror(e));
		}
		if (listen(lfd, queuelen) != 0) {
			int e = errno;
			::close(lfd);
			throw Error(S + "listen for " + path + " failed: " + get_strerror(e));
		}
		val = fcntl(lfd, F_GETFL, 0);
		fcntl(lfd, F_SETFL, val | O_NONBLOCK);
		chmod(path.c_str(), flags);
		addfd(lfd);
		return 0;
	}

	int
	Network::Listen::add_tcp(const String& name, const String& port, int queuelen, int family)
	{
		struct addrinfo *info;
		struct addrinfo *infosave;
		struct addrinfo hints;
		int res;
		int lfd;
		int val;
		const char *cname;
		const char *cport;

		bzero(&hints, sizeof(hints));
		hints.ai_flags = AI_PASSIVE;
		hints.ai_socktype = SOCK_STREAM;
		hints.ai_family = family;
		cname = (name.length() == 0) ? NULL : name.c_str();
		cport = (port.length() == 0) ? NULL : port.c_str();
		res = getaddrinfo(cname, cport, &hints, &info);
		if (res) {
			syslog(LOG_EMERG, "getaddrinfo failed: %s", gai_strerror(res));
			throw Error(S + "getaddrinfo for " + name + " " + port + " failed: " + gai_strerror(res));
		}
		infosave = info;
		// do not leak the addrinfo list or the current socket on errors
		auto fail = [&](const String& what) {
			int err = errno;
			::close(lfd);
			freeaddrinfo(infosave);
			throw Error(S + what + " for " + name + " " + port + " failed: " + get_strerror(err));
		};
		int bound = 0;
		int skipped_err = 0;
		do {
			lfd = socket(info->ai_family, info->ai_socktype, info->ai_protocol);
			if (lfd < 0) {
				int err = errno;
				// an address family the host does not support (e.g. no IPv6 in
				// a jail) is skipped, as long as another one can be used
				if (err == EAFNOSUPPORT || err == EPROTONOSUPPORT) {
					skipped_err = err;
					continue;
				}
				freeaddrinfo(infosave);
				throw Error(S + "socket for " + name + " " + port + " failed: " + get_strerror(err));
			}
			cox(lfd);
			val = 1;
			setsockopt(lfd, SOL_SOCKET, SO_REUSEADDR, &val,
			    sizeof(val));
			if (info->ai_family == AF_INET6) {
				// we bind every family separately, without V6ONLY the IPv6 socket
				// also takes the IPv4 port on systems defaulting to
				// bindv6only=0 (Linux) and the IPv4 bind fails with EADDRINUSE
				val = 1;
				setsockopt(lfd, IPPROTO_IPV6, IPV6_V6ONLY, &val,
				    sizeof(val));
			}
			val = SOCKSBUF;
			setsockopt(lfd, SOL_SOCKET, SO_RCVBUF, &val,
			    sizeof(val));
			val = SOCKSBUF;
			setsockopt(lfd, SOL_SOCKET, SO_SNDBUF, &val,
			sizeof(val));
			if (bind(lfd, info->ai_addr, info->ai_addrlen) != 0) {
				fail("bind");
			}
			if (listen(lfd, queuelen) != 0) {
				fail("listen");
			}
			val = fcntl(lfd, F_GETFL, 0);
			fcntl(lfd, F_SETFL, val | O_NONBLOCK);
			addfd(lfd);
			bound++;
		} while ((info = info->ai_next) != NULL);
		freeaddrinfo(infosave);
		if (bound == 0) {
			throw Error(S + "socket for " + name + " " + port + " failed: " + get_strerror(skipped_err));
		}
		return 0;
	}

	void
	Network::Listen::ncox(int fd)
	{
		cassert(fd >= 0);
		int val = fcntl(fd, F_GETFD, 0);
		cassert(val >= 0);
		int res = fcntl(fd, F_SETFD, val & ~FD_CLOEXEC);
		cassert(res >= 0);
	}

	void
	Network::Listen::cox(int fd)
	{
		cassert(fd >= 0);
		int val = fcntl(fd, F_GETFD, 0);
		cassert(val >= 0);
		int res = fcntl(fd, F_SETFD, val | FD_CLOEXEC);
		cassert(res >= 0);
	}

	Network::Net *
	Network::Listen::newcon(int clientfd)
	{
		return new Net(clientfd);
	}

}

#include <resolv.h>

namespace bwct {
	Array<String>
	find_MX(const String& name) {
		Array<String> results;

		// NS_PACKETSZ (512) is too small for EDNS/TCP answers
		std::unique_ptr<unsigned char[]> responsebuf(new unsigned char[NS_MAXMSG]);
		unsigned char* response = responsebuf.get();
		ns_msg handle;
		ns_rr rr;
		int ns_index, len;

		// res_search() uses the global _res and is not thread safe
		struct __res_state rstate;
		bzero(&rstate, sizeof(rstate));
		if (res_ninit(&rstate) != 0) {
			throw Error("res_ninit failed");
		}
		len = res_nsearch(&rstate, name.c_str(), C_IN, T_MX, response, NS_MAXMSG);
		res_nclose(&rstate);
		if (len < 0) {
			throw Error("res_search failed");
		}
		// a truncated answer reports its full length
		if (len > NS_MAXMSG) {
			len = NS_MAXMSG;
		}

		if (ns_initparse(response, len, &handle) < 0) {
			throw Error("ns_init_parse failed");
		}

		len = ns_msg_count(handle, ns_s_an);

		for (ns_index = 0; ns_index < len; ns_index++) {
			if (ns_parserr(&handle, ns_s_an, ns_index, &rr)) {
				continue;
			}
			if (ns_rr_class(rr) == ns_c_in && ns_rr_type(rr) == ns_t_mx) {
				char mxname[MAXDNAME];
				if (dn_expand(ns_msg_base(handle), ns_msg_base(handle) + ns_msg_size(handle),
				    ns_rr_rdata(rr) + NS_INT16SZ, mxname, sizeof(mxname)) < 0) {
					// broken record, mxname is not valid
					continue;
				}
				results[results.max + 1] = mxname;
			}
		}

		return results;
	}

}
