/*
 * Copyright (c) 2002,08 Bernd Walter Computer Technology
 * Copyright (c) 2008 FIZON GmbH
 * All rights reserved.
 *
 * $URL: https://seewolf.fizon.de/svn/projects/matthies/Henry/Server/trunk/contrib/libfizonbase/compress.cc $
 * $Date: 2017-05-29 16:44:02 +0200 (Mon, 29 May 2017) $
 * $Author: ticso $
 * $Rev: 32572 $
 */

#include "bwct.h"

namespace bwct
{

	Cmpfile::Cmpfile()
	{
		comp = 0;
		iscomp = 0;
	}

	int64_t
	Cmpfile::lseek(int64_t offset, int whence)
	{
		throw Error("unavailable");
		/* NOT REACHED */
		return 0;
	}

	int
	Cmpfile::ioctl(unsigned long request, void *argp)
	{
		throw Error("unavailable");
		/* NOT REACHED */
		return 0;
	}

	ssize_t
	Cmpfile::readv(SArray<struct iovec>& data)
	{
		if (comp && iscomp)
			throw Error("compressread compressed file");
		if (!comp && !iscomp)
			throw Error("decompressread uncompressed file");
		ssize_t nread = 0;
		for (int i = 0; i <= data.max; i++) {
			ssize_t res = readn(data[i].iov_base, data[i].iov_len);
			nread += res;
			if (res != (ssize_t)data[i].iov_len)
				return nread;
			}
		return nread;
	}

	ssize_t
	Cmpfile::writev(SArray<struct iovec>& data)
	{
		ssize_t nwritten = 0;
		for (int i = 0; i <= data.max; i++) {
			ssize_t res = writen(data[i].iov_base, data[i].iov_len);
			nwritten += res;
			if (res != (ssize_t)data[i].iov_len)
				return nwritten;
			}
		return nwritten;
	}

	static constexpr size_t CMPBUFSIZE = 65536;

	/*
	 * Modes (see the checks in microread()/microwrite()):
	 *   read  path: comp && !iscomp  read plain file, deliver compressed data
	 *               !comp && iscomp  read compressed file, deliver plain data
	 *   write path: comp && iscomp   compress data, write compressed file
	 *               !comp && !iscomp decompress data, write plain file
	 */

#ifdef HAVE_LIBZ
	Zfile::Zfile()
	{
	}

	Zfile::~Zfile()
	{
		// NOTE: no implicit flush here, a compressing writer must call close()
		zend();
	}

	void
	Zfile::zend() noexcept
	{
		if (zinit) {
			if (comp) {
				deflateEnd(&zs);
			} else {
				inflateEnd(&zs);
			}
			zinit = false;
		}
	}

	void
	Zfile::zfinish()
	{
		// flush the remaining compressed data of a compressing writer
		zs.next_in = NULL;
		zs.avail_in = 0;
		int err;
		do {
			zs.next_out = (Bytef*)outbuf.get();
			zs.avail_out = CMPBUFSIZE;
			err = deflate(&zs, Z_FINISH);
			if (err != Z_OK && err != Z_STREAM_END && err != Z_BUF_ERROR)
				throw Error("Compress error");
			char *ptr = outbuf.get();
			size_t nleft = CMPBUFSIZE - zs.avail_out;
			while (nleft > 0) {
				ssize_t nwritten;
				if ((nwritten = File::microwrite(ptr, nleft)) < 0) {
					if (errno != EAGAIN && errno != EINTR)
						throw Error("zflush failed");
					nwritten = 0;
					File::waitwrite();
				}
				nleft -= nwritten;
				ptr += nwritten;
			}
		} while (err != Z_STREAM_END);
		streamend = true;
	}

	void
	Zfile::close()
	{
		if (opened() && zinit && comp && iscomp && !streamend) {
			try {
				zfinish();
			} catch (...) {
				zend();
				File::close();
				throw;
			}
		}
		zend();
		if (opened()) {
			File::close();
		}
	}

	void
	Zfile::cmpinit(int comp, int iscomp)
	{
		zend();
		inbuf.reset(new char[CMPBUFSIZE]);
		outbuf.reset(new char[CMPBUFSIZE]);
		bzero(&zs, sizeof(zs));
		zs.zalloc = NULL;
		zs.zfree = NULL;
		zs.opaque = NULL;
		zs.next_in = NULL;
		zs.avail_in = 0;
		outptr = outbuf.get();
		zs.next_out = (Bytef*)outbuf.get();
		zs.avail_out = CMPBUFSIZE;
		streamend = false;
		inputeof = false;
		this->comp = comp;
		this->iscomp = iscomp;
		int err;
		if (comp) {
			err = deflateInit(&zs, Z_DEFAULT_COMPRESSION);
			if (err != Z_OK)
				throw Error("deflateInit error");
		} else {
			err = inflateInit(&zs);
			if (err != Z_OK)
				throw Error("inflateInit error");
		}
		zinit = true;
	}

	ssize_t
	Zfile::microread(void *vptr, size_t n)
	{
		if (comp && iscomp)
			throw Error("compressread compressed file");
		if (!comp && !iscomp)
			throw Error("decompressread uncompressed file");
		for (;;) {
			// deliver pending output first
			if (outptr < (char*)zs.next_out) {
				size_t len = MIN(n, (size_t)((char*)zs.next_out - outptr));
				bcopy(outptr, vptr, len);
				outptr += len;
				return len;
			}
			if (streamend) {
				return 0;
			}
			// all output consumed, reuse the buffer
			outptr = outbuf.get();
			zs.next_out = (Bytef*)outbuf.get();
			zs.avail_out = CMPBUFSIZE;
			if (zs.avail_in == 0 && !inputeof) {
				ssize_t res = File::microread(inbuf.get(), CMPBUFSIZE);
				if (res < 0) {
					if (errno != EAGAIN && errno != EINTR)
						return res;
					File::waitread();
					continue;
				}
				if (res == 0) {
					inputeof = true;
				} else {
					zs.next_in = (Bytef*)inbuf.get();
					zs.avail_in = res;
				}
			}
			int err;
			if (comp) {
				err = deflate(&zs, inputeof ? Z_FINISH : Z_NO_FLUSH);
				if (err == Z_STREAM_END) {
					streamend = true;
				} else if (err != Z_OK && err != Z_BUF_ERROR) {
					throw Error("deflate error");
				}
			} else {
				err = inflate(&zs, Z_NO_FLUSH);
				if (err == Z_STREAM_END) {
					streamend = true;
				} else if (err != Z_OK && err != Z_BUF_ERROR) {
					throw Error("inflate error");
				}
				if (!streamend && inputeof && zs.avail_in == 0 &&
				    (char*)zs.next_out == outbuf.get()) {
					throw Error("unexpected end of compressed data");
				}
			}
		}
		/* NOT REACHED */
		return -1;
	}

	ssize_t
	Zfile::microwrite(const void *vptr, size_t n)
	{
		if (comp && !iscomp)
			throw Error("compresswrite uncompressed file");
		if (!comp && iscomp)
			throw Error("decompresswrite compressed file");
		const char *in = (const char*)vptr;
		size_t done = 0;
		while (done < n && !streamend) {
			// z_stream counters are uInt, so feed big buffers in chunks
			uInt chunk = (uInt)MIN(n - done, (size_t)1024 * 1024 * 1024);
			zs.next_in = (Bytef*)(in + done);
			zs.avail_in = chunk;
			do {
				outptr = outbuf.get();
				zs.next_out = (Bytef*)outbuf.get();
				zs.avail_out = CMPBUFSIZE;
				int err;
				if (comp) {
					err = deflate(&zs, Z_NO_FLUSH);
					if (err != Z_OK && err != Z_BUF_ERROR)
						throw Error("deflate error");
				} else {
					err = inflate(&zs, Z_NO_FLUSH);
					if (err == Z_STREAM_END) {
						streamend = true;
					} else if (err != Z_OK && err != Z_BUF_ERROR) {
						throw Error("inflate error");
					}
				}
				char *ptr = outbuf.get();
				size_t nleft = CMPBUFSIZE - zs.avail_out;
				while (nleft > 0) {
					ssize_t nwritten;
					if ((nwritten = File::microwrite(ptr, nleft)) < 0) {
						if (errno != EAGAIN && errno != EINTR)
							return(nwritten);
						nwritten = 0;
						File::waitwrite();
					}
					nleft -= nwritten;
					ptr += nwritten;
				}
			} while (zs.avail_out == 0 && !streamend);
			done += chunk - zs.avail_in;
		}
		// data after the end of a compressed stream is ignored
		return n;
	}

	void
	Zfile::mywaitread()
	{
		if (outptr < (char*)zs.next_out) {
			return;
		}
		File::mywaitread();
	}

	void
	Zfile::mywaitwrite()
	{
		File::mywaitwrite();
	}

#endif

#ifdef HAVE_LIBBZ2
	BZ2file::BZ2file()
	{
	}

	BZ2file::~BZ2file()
	{
		// NOTE: no implicit flush here, a compressing writer must call close()
		zend();
	}

	void
	BZ2file::zend() noexcept
	{
		if (zinit) {
			if (comp) {
				BZ2_bzCompressEnd(&zs);
			} else {
				BZ2_bzDecompressEnd(&zs);
			}
			zinit = false;
		}
	}

	void
	BZ2file::zfinish()
	{
		// flush the remaining compressed data of a compressing writer
		zs.next_in = NULL;
		zs.avail_in = 0;
		int err;
		do {
			zs.next_out = outbuf.get();
			zs.avail_out = CMPBUFSIZE;
			err = BZ2_bzCompress(&zs, BZ_FINISH);
			if (err != BZ_FINISH_OK && err != BZ_STREAM_END)
				throw Error("Compress error");
			char *ptr = outbuf.get();
			size_t nleft = CMPBUFSIZE - zs.avail_out;
			while (nleft > 0) {
				ssize_t nwritten;
				if ((nwritten = File::microwrite(ptr, nleft)) < 0) {
					if (errno != EAGAIN && errno != EINTR)
						throw Error("bzflush failed");
					nwritten = 0;
					File::waitwrite();
				}
				nleft -= nwritten;
				ptr += nwritten;
			}
		} while (err != BZ_STREAM_END);
		streamend = true;
	}

	void
	BZ2file::close()
	{
		if (opened() && zinit && comp && iscomp && !streamend) {
			try {
				zfinish();
			} catch (...) {
				zend();
				File::close();
				throw;
			}
		}
		zend();
		if (opened()) {
			File::close();
		}
	}

	void
	BZ2file::cmpinit(int comp, int iscomp)
	{
		zend();
		inbuf.reset(new char[CMPBUFSIZE]);
		outbuf.reset(new char[CMPBUFSIZE]);
		bzero(&zs, sizeof(zs));
		zs.bzalloc = NULL;
		zs.bzfree = NULL;
		zs.opaque = NULL;
		zs.next_in = NULL;
		zs.avail_in = 0;
		outptr = outbuf.get();
		zs.next_out = outbuf.get();
		zs.avail_out = CMPBUFSIZE;
		streamend = false;
		inputeof = false;
		this->comp = comp;
		this->iscomp = iscomp;
		int err;
		if (comp) {
			err = BZ2_bzCompressInit(&zs, 6, 0, 0);
			if (err != BZ_OK)
				throw Error("BZ2_bzCompressInit error");
		} else {
			err = BZ2_bzDecompressInit(&zs, 0, 0);
			if (err != BZ_OK)
				throw Error("BZ2_bzDecompressInit error");
		}
		zinit = true;
	}

	ssize_t
	BZ2file::microread(void *vptr, size_t n)
	{
		if (comp && iscomp)
			throw Error("compressread compressed file");
		if (!comp && !iscomp)
			throw Error("decompressread uncompressed file");
		for (;;) {
			// deliver pending output first
			if (outptr < zs.next_out) {
				size_t len = MIN(n, (size_t)(zs.next_out - outptr));
				bcopy(outptr, vptr, len);
				outptr += len;
				return len;
			}
			if (streamend) {
				return 0;
			}
			// all output consumed, reuse the buffer
			outptr = outbuf.get();
			zs.next_out = outbuf.get();
			zs.avail_out = CMPBUFSIZE;
			if (zs.avail_in == 0 && !inputeof) {
				ssize_t res = File::microread(inbuf.get(), CMPBUFSIZE);
				if (res < 0) {
					if (errno != EAGAIN && errno != EINTR)
						return res;
					File::waitread();
					continue;
				}
				if (res == 0) {
					inputeof = true;
				} else {
					zs.next_in = inbuf.get();
					zs.avail_in = res;
				}
			}
			int err;
			if (comp) {
				err = BZ2_bzCompress(&zs, inputeof ? BZ_FINISH : BZ_RUN);
				if (err == BZ_STREAM_END) {
					streamend = true;
				} else if (err != BZ_RUN_OK && err != BZ_FINISH_OK) {
					throw Error("Compress error");
				}
			} else {
				err = BZ2_bzDecompress(&zs);
				if (err == BZ_STREAM_END) {
					streamend = true;
				} else if (err != BZ_OK) {
					throw Error("Decompress error");
				}
				if (!streamend && inputeof && zs.avail_in == 0 &&
				    zs.next_out == outbuf.get()) {
					throw Error("unexpected end of compressed data");
				}
			}
		}
		/* NOT REACHED */
		return -1;
	}

	ssize_t
	BZ2file::microwrite(const void *vptr, size_t n)
	{
		if (comp && !iscomp)
			throw Error("compresswrite uncompressed file");
		if (!comp && iscomp)
			throw Error("decompresswrite compressed file");
		const char *in = (const char*)vptr;
		size_t done = 0;
		while (done < n && !streamend) {
			// bz_stream counters are unsigned int, so feed big buffers in chunks
			unsigned int chunk = (unsigned int)MIN(n - done, (size_t)1024 * 1024 * 1024);
			zs.next_in = (char*)(in + done);
			zs.avail_in = chunk;
			do {
				outptr = outbuf.get();
				zs.next_out = outbuf.get();
				zs.avail_out = CMPBUFSIZE;
				int err;
				if (comp) {
					err = BZ2_bzCompress(&zs, BZ_RUN);
					if (err != BZ_RUN_OK)
						throw Error("BZ2_bzCompress error");
				} else {
					err = BZ2_bzDecompress(&zs);
					if (err == BZ_STREAM_END) {
						streamend = true;
					} else if (err != BZ_OK) {
						throw Error("BZ2_bzDecompress error");
					}
				}
				char *ptr = outbuf.get();
				size_t nleft = CMPBUFSIZE - zs.avail_out;
				while (nleft > 0) {
					ssize_t nwritten;
					if ((nwritten = File::microwrite(ptr, nleft)) < 0) {
						if (errno != EAGAIN && errno != EINTR)
							return(nwritten);
						nwritten = 0;
						File::waitwrite();
					}
					nleft -= nwritten;
					ptr += nwritten;
				}
			} while ((zs.avail_out == 0 || zs.avail_in > 0) && !streamend);
			done += chunk - zs.avail_in;
		}
		// data after the end of a compressed stream is ignored
		return n;
	}

	void
	BZ2file::mywaitread()
	{
		if (outptr < zs.next_out)
			return;
		File::mywaitread();
	}

	void
	BZ2file::mywaitwrite()
	{
		File::mywaitwrite();
	}

#endif
}
