/*
 * Copyright (c) 2001,02,08 Bernd Walter Computer Technology
 * Copyright (c) 2008 FIZON GmbH
 * All rights reserved.
 *
 */

#include "bwct.h"

namespace bwct
{

	ssize_t
	File::read(void *vptr, size_t n) {
		cassert(opened());
		flush();
		ssize_t nread = readn(vptr, n);
		//syslog(LOG_INFO, "%s read = %lld", tinfo().c_str(), LL(nread));
		return nread;
	}

	ssize_t
	File::write(const char *data) {
		String str(data);
		return write(str);
	}

	ssize_t
	File::write(const String& data) {
		ssize_t ret;

		ret = write(data.c_str(), data.length());
		return ret;
	}

	String
	File::readline(size_t maxlength, bool noeoferr) {
		String ret;
		char buf[2];
		ssize_t res;
		size_t pos;

		buf[1] = '\0';
		for (pos = 0; pos < maxlength; pos++) {
			res = read(buf, 1);
			if (noeoferr && res == 0 && pos > 0)
				return ret;
			if (res != 1)
				throw Error(String("read error"));
			if (buf[0] == '\0') {
				throw Error(String("input data contains zero byte"));
			}
			if (buf[0] == '\n') {
				return ret;
			}
			if (buf[0] != '\r') {
				ret += buf;
			}
		}
		throw Error(String("line too long"));
		/* not reached */
		return ret;
	}

	ssize_t
	File::write(const void *vptr, size_t n) {
		cassert(opened());
		ssize_t nwriten = writen(vptr, n);
		//syslog(LOG_INFO, "%s write = %lld", tinfo().c_str(), LL(nwriten));
		return nwriten;
	}

	ssize_t
	File::readn(void *vptr, size_t n) {
		char *ptr = (char*)vptr;
		size_t nleft = n;
		while (nleft > 0) {
			if (rbufsize > 0) {
				// we have something in the readbuffer
				size_t copybytes = (rbufsize < nleft) ? rbufsize : nleft;
				bcopy(rbufpos, ptr, copybytes);
				ptr += copybytes;
				nleft -= copybytes;
				rbufsize -= copybytes;
				rbufpos += copybytes;
			}
			if (nleft > 0) {
				// request is still not satisfied
				ssize_t nread;
				if (nleft < sizeof(readbuf)) {
					// remaining request is smaller than buffersize, so try to fill the buffer in one go
					if ((nread = microread(readbuf, sizeof(readbuf))) < 0) {
						if (errno != EAGAIN && errno != EINTR) {
							// report what has been read so far (errno stays set),
							// -1 only if nothing was read, like writen()
							return (nleft < n) ? (ssize_t)(n - nleft) : nread;
						}
						waitread();
					} else {
						if (nread == 0) {
							goto exit;
						}
						rbufsize = nread;
						rbufpos = readbuf;
					}
				} else {
					// remaining request is bigger than buffer, so directly read into caller memory
					if ((nread = microread(ptr, nleft)) < 0) {
						if (errno != EAGAIN && errno != EINTR) {
							// report what has been read so far (errno stays set),
							// -1 only if nothing was read, like writen()
							return (nleft < n) ? (ssize_t)(n - nleft) : nread;
						}
						waitread();
					} else {
						if (nread == 0) {
							goto exit;
						}
						nleft -= nread;
						ptr += nread;
					}
				}
			}
		}
	exit:
		return (n - nleft);
	}

	ssize_t
	File::writen(const void *vptr, size_t n) {
		char *ptr = (char*)vptr;
		size_t nleft = n;
		while (nleft > 0) {
			ssize_t nwritten;
			if ((nwritten = microwrite(ptr, nleft)) < 0) {
				if (errno != EAGAIN && errno != EINTR) {
					// report what has been written so far (errno stays set),
					// -1 only if nothing was written
					return (nleft < n) ? (ssize_t)(n - nleft) : nwritten;
				}
				waitwrite();
			} else if (nwritten == 0) {
				// no progress, would loop forever: return a short count
				break;
			} else {
				nleft -= nwritten;
				ptr += nwritten;
			}
		}
		return (n - nleft);
	}

	void
	File::ncox() {
		// XXX throw
		cassert(fd >= 0);
		int val = fcntl(fd, F_GETFD, 0);
		cassert(val >= 0);
		int res = fcntl(fd, F_SETFD, val & ~FD_CLOEXEC);
		cassert(res >= 0);
	}

	void
	File::cox() {
		// XXX throw
		cassert(fd >= 0);
		int val = fcntl(fd, F_GETFD, 0);
		cassert(val >= 0);
		int res = fcntl(fd, F_SETFD, val | FD_CLOEXEC);
		cassert(res >= 0);
	}

	String
	File::tinfo() const {
		String ret;
		ret << "(" << typeid(*this).name() << "@" << this <<
		    ", fd=" << fd << ", file=" << filename << ")";
		return ret;
	}

	ssize_t
	File::microread(void *vptr, size_t n) {
		return ::read(fd, vptr, n);
	}

	ssize_t
	File::microwrite(const void *vptr, size_t n) {
		return ::write(fd, vptr, n);
	}

	int
	File::opened() const {
		return (fd >= 0);
	}

	File::File() {
		rbufpos = NULL;
		rbufsize = 0;
		fd = -1;
	}

	File::File(const File& file) : Base() {
		rbufpos = NULL;
		rbufsize = 0;
		fd = (file.fd >= 0) ? dup(file.fd) : -1;
		filename = file.filename;
	}

	File&
	File::operator=(const File& file) {
		// same semantics as the copy constructor: we get our own descriptor
		if (this == &file) {
			return *this;
		}
		int nfd = -1;
		if (file.fd >= 0) {
			nfd = dup(file.fd);
			if (nfd < 0) {
				throw Error(S + "dup failed: " + get_strerror(errno));
			}
		}
		if (opened()) {
			close();
		}
		fd = nfd;
		filename = file.filename;
		rbufpos = NULL;
		rbufsize = 0;
		return *this;
	}

	File::File(File&& file) noexcept : Base() {
		fd = file.fd;
		file.fd = -1;
		filename = std::move(file.filename);
		rbufsize = file.rbufsize;
		rbufpos = (rbufsize > 0) ? readbuf : NULL;
		if (rbufsize > 0) {
			memcpy(readbuf, file.rbufpos, rbufsize);
		}
		file.rbufpos = NULL;
		file.rbufsize = 0;
	}

	File&
	File::operator=(File&& file) {
		if (this == &file) {
			return *this;
		}
		if (opened()) {
			close();
		}
		fd = file.fd;
		file.fd = -1;
		filename = std::move(file.filename);
		rbufsize = file.rbufsize;
		rbufpos = (rbufsize > 0) ? readbuf : NULL;
		if (rbufsize > 0) {
			memcpy(readbuf, file.rbufpos, rbufsize);
		}
		file.rbufpos = NULL;
		file.rbufsize = 0;
		return *this;
	}

	File::File(const String& path, int flags) {
		rbufpos = NULL;
		rbufsize = 0;
		fd = -1;
		open(path, flags);
	}

	File::File(int nfd) {
		rbufpos = NULL;
		rbufsize = 0;
		fd = dup(nfd);
	}

	File::~File() {
		if (opened()) {
			close();
		}
	}

	void
	File::close() {
		cassert(opened());
		::close (fd);
		fd = -1;
	}

	int
	File::flush () {
		return 0;
	}

	void
	File::open(const String& path, int flags, int mode) {
		// do not leak a previously opened descriptor
		if (opened()) {
			close();
		}
		rbufpos = NULL;
		rbufsize = 0;
		if (flags & O_CREAT) {
			fd = ::open(path.c_str(), flags, mode);
		} else {
			fd = ::open(path.c_str(), flags);
		}
		if (fd >= 0)
			filename = path;
		else {
			throw Error(path + ": " + get_strerror(errno));
		}
	}

	int64_t
	File::lseek(int64_t offset, int whence) {
		// the kernel offset is ahead of the caller by our buffered read data
		const int64_t koffset = (whence == SEEK_CUR) ? offset - (int64_t)rbufsize : offset;
		const int64_t res = ::lseek(fd, koffset, whence);
		if (res >= 0) {
			// buffered data is stale after a seek
			rbufsize = 0;
			rbufpos = NULL;
		}
		return res;
	}

	String
	File::getpeername() {
		return filename;
	}

	String
	File::getpeeraddr() {
		String tmp;
		return tmp;
	}

	int
	File::ioctl(unsigned long request, void *argp) {
		return ::ioctl(fd, request, (char*)argp);
	}

	void
	File::waitread() {
		if (rbufsize > 0) {
			return;
		}
		mywaitread();
	}

	void
	File::waitwrite() {
		mywaitwrite();
	}

	void
	File::mywaitread() {
		return;
	}

	void
	File::mywaitwrite() {
		return;
	}

	void *
	File::mmap(size_t len, off_t offset, int prot) {
		// TODO: autoexpand
		void *ret;
		ret = ::mmap(NULL, len, prot, MAP_SHARED, fd, offset);
		if (ret == MAP_FAILED) {
			throw Error(S + "mmap: " + get_strerror(errno));
		}
		return ret;
	}

	int
	File::munmap(void *addr, size_t len) {
		int res;
		res = ::munmap(addr, len);
		if (res < 0) {
			throw Error(S + "munmap: " + get_strerror(errno));
		}
		return res;
	}

	String
	File::realpath(const String& path) {
		String ret;
		char resolve_path[PATH_MAX];
		char *res;

		res = ::realpath(path.c_str(), resolve_path);
		if (res == NULL) {
			throw Error(path + ": " + get_strerror(errno));

		}
		ret = res;
		return ret;

	}

	String
	File::abspath(const String& path) {
		return realpath(path); // TODO realpath resolves softlinks as well
	}

	ssize_t
	File::sendfile(File& /* infile */) {
		throw Error("sendfile not implemented in class File");
		return 0;
	}

	FTask::FTask() {
	}

	FTask::~FTask() {
	}

	String
	FTask::tinfo() const {
		String ret;
		ret << "(" << typeid(*this).name() << "@" << this << ", file=" <<
		    (file ? file->tinfo() : "none") + ")";
		return ret;
	}

	void
	FTask::setfile(File *nfile) {
		cassert(nfile != NULL);
		file.reset(nfile);
	}

	Stat::Stat() {
		bzero(&s, sizeof(s));
	}

	Stat::Stat(const String& path) {
		lstat(path);
	}

	Stat::Stat(File &rhs) {
		fstat(rhs.fd);
	}

	Stat::~Stat() {
	}

	void
	Stat::init(const struct stat *sp) {
		s.dev = sp->st_dev;
		s.ino = sp->st_ino;
		s.mode = sp->st_mode;
		s.nlink = sp->st_nlink;
		s.uid = sp->st_uid;
		s.gid = sp->st_gid;
		s.rdev = sp->st_rdev;
#if defined(BSD) || defined(__APPLE__)
		s.atime = sp->st_atimespec.tv_sec;
		s.atimeusec = sp->st_atimespec.tv_nsec / 1000;
		s.ctime = sp->st_ctimespec.tv_sec;
		s.ctimeusec = sp->st_ctimespec.tv_nsec / 1000;
		s.mtime = sp->st_mtimespec.tv_sec;
		s.mtimeusec = sp->st_mtimespec.tv_nsec / 1000;
		s.flags = sp->st_flags;
		s.gen = sp->st_gen;
#else
		// POSIX.1-2008 names, no file flags and generation number
		s.atime = sp->st_atim.tv_sec;
		s.atimeusec = sp->st_atim.tv_nsec / 1000;
		s.ctime = sp->st_ctim.tv_sec;
		s.ctimeusec = sp->st_ctim.tv_nsec / 1000;
		s.mtime = sp->st_mtim.tv_sec;
		s.mtimeusec = sp->st_mtim.tv_nsec / 1000;
		s.flags = 0;
		s.gen = 0;
#endif
		s.size = sp->st_size;
		s.blocks = sp->st_blocks;
		s.blksize = sp->st_blksize;
	}

	int
	Stat::stat(const String& path) {
		int ret;
		struct stat st;
		ret = ::stat(path.c_str(), &st);
		if (ret == 0) {
			init(&st);
		} else {
			bzero(&s, sizeof(s));
		}
		return ret;
	}

	int
	Stat::lstat(const String& path) {
		int ret;
		struct stat st;
		ret = ::lstat(path.c_str(), &st);
		if (ret == 0) {
			init(&st);
		} else {
			bzero(&s, sizeof(s));
		}
		return ret;
	}

	int
	Stat::fstat(int fd) {
		int ret;
		struct stat st;
		ret = ::fstat(fd, &st);
		if (ret == 0) {
			init(&st);
		} else {
			bzero(&s, sizeof(s));
		}
		return ret;
	}

	bool
	Stat::is_link() {
		return S_ISLNK(s.mode);
	}

	bool
	Stat::is_reg() {
		return S_ISREG(s.mode);
	}

	bool
	Stat::is_dir() {
		return S_ISDIR(s.mode);
	}

	Stat&
	Stat::operator=(const struct stat& st) {
		init(&st);
		return (*this);
	}

	Dir::Dir() {
		dir = NULL;
		entry = NULL;
	}

	Dir::~Dir() {
		if (dir != NULL)
			closedir(dir);
	}

	void
	Dir::open(const String& ndir) {
		if (dir != NULL)
			closedir(dir);
		dir = NULL;
		dirname = ndir;
		if (dirname.length() > 0 && dirname[dirname.length() - 1] != '/')
			dirname += "/";
		dir = opendir(dirname.c_str());
		entry = NULL;
	}

	int
	Dir::read() {
		// a real check, opendir() may have failed and cassert is gone in release builds
		if (dir == NULL) {
			throw Error(S + "directory " + dirname + " is not open");
		}
		entry = readdir(dir);
		if (entry != NULL) {
			name = entry->d_name;
			type = entry->d_type;
		}
		return (entry != NULL);
	}

	int
	Dir::opened() {
		return (dir != NULL);
	}

}
