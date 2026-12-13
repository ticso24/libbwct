/*
 * Copyright (c) 2001,02,03,08 Bernd Walter Computer Technology
 * Copyright (c) 2008 FIZON GmbH
 * All rights reserved.
 *
 */

#include <sys/types.h>
#include <unistd.h>
#include <sys/time.h>
#include <sys/resource.h>

#include "bwct.h"

namespace bwct
{


	void
	print_rusage()
	{
		struct rusage ru;
		int res = getrusage(RUSAGE_SELF, &ru);
		if (res < 0) {
			throw Error(S + "getrusage failed " + get_strerror(errno));
		}
		String msg;
		msg += S + "ru_maxrss: " + (ru.ru_maxrss / 1024) + " ";
		msg += S + "ru_ixrss: " + (ru.ru_ixrss / 1024) + " ";
		msg += S + "ru_idrss: " + (ru.ru_idrss / 1024) + " ";
		msg += S + "ru_isrss: " + (ru.ru_isrss / 1024) + " ";

		syslog(LOG_DEBUG, "%s", msg.c_str());
	}

	Base::~Base() noexcept
	{

		abort_assert(refcount == 0);
		refcount = -10;
	//	log("destroy");
	}

	void
	Base::log(int priority, const String& str) const noexcept
	{
		syslog(priority, "%s %s", str.c_str(), tinfo().c_str());
	}

	void
	Base::log(int priority, const char *str) const noexcept
	{
		syslog(priority, "%s %s", str, tinfo().c_str());
	}

	void
	Base::log(const String& str) const noexcept
	{
		log(LOG_DEBUG, str);
	}

	void
	Base::log(const char *str) const noexcept
	{
		log(LOG_DEBUG, str);
	}

	String
	Base::tinfo() const
	{
		String ret;
		ret << "(" << typeid(*this).name() << "@" << this << ")";
		return ret;
	}

	String
	tohex(char *data, int size)
	{
		String ret;
		for (int i = 0; i < size; i++) {
			int nibble;
			nibble = (data[i] & 0xf0) >> 4;
			ret.push_back(bintonibble(nibble));
			nibble = data[i] & 0x0f;
			ret.push_back(bintonibble(nibble));
		}
		return ret;
	}

#ifdef HAVE_OPENSSL
#if OPENSSL_VERSION_NUMBER >= 0x30000000L
	// one-shot digest with the EVP API, the MD5_*/SHA1_* functions
	// are deprecated since OpenSSL 3.0
	static void
	digest(const EVP_MD* md, const void* data, size_t length, unsigned char* out)
	{
		if (EVP_Digest(data, length, out, NULL, md, NULL) != 1) {
			// e.g. MD5 in an OpenSSL FIPS configuration
			throw Error(S + "EVP_Digest failed: " + ERR_error_string(ERR_get_error(), NULL));
		}
	}
#endif

	MD5_Hash
	getMD5(void* data, size_t length)
	{
		class MD5_Hash hash;
#if OPENSSL_VERSION_NUMBER >= 0x30000000L
		digest(EVP_md5(), data, length, hash.buf);
#else
		MD5_CTX context;
		MD5_Init(&context);
		MD5_Update(&context, data, length);
		MD5_Final(hash.buf, &context);
#endif
		return hash;
	}

	MD5_Hash
	getMD5(const String& data)
	{
		class MD5_Hash hash;
#if OPENSSL_VERSION_NUMBER >= 0x30000000L
		digest(EVP_md5(), data.c_str(), data.length(), hash.buf);
#else
		MD5_CTX context;
		MD5_Init(&context);
		MD5_Update(&context, data.c_str(), data.length());
		MD5_Final(hash.buf, &context);
#endif
		return hash;
	}

	String
	get_strhash(MD5_Hash hash)
	{
		String ret;
		for (int i = 0; i < MD5_DIGEST_LENGTH; i++) {
			char nibble;
			nibble = hash.buf[i] >> 4;
			ret.push_back(bintonibble(nibble));
			nibble = hash.buf[i] & 0x0f;
			ret.push_back(bintonibble(nibble));
		}
		return ret;
	}

	String
	get_base64hash(MD5_Hash hash)
	{
		return base64_encode(hash.buf, MD5_DIGEST_LENGTH);
	}

	SHA1_Hash
	getSHA1(void* data, size_t length)
	{
		class SHA1_Hash hash;
#if OPENSSL_VERSION_NUMBER >= 0x30000000L
		digest(EVP_sha1(), data, length, hash.buf);
#else
		SHA_CTX context;
		SHA1_Init(&context);
		SHA1_Update(&context, data, length);
		SHA1_Final(hash.buf, &context);
#endif
		return hash;
	}

	SHA1_Hash
	getSHA1(const String& data)
	{
		class SHA1_Hash hash;
#if OPENSSL_VERSION_NUMBER >= 0x30000000L
		digest(EVP_sha1(), data.c_str(), data.length(), hash.buf);
#else
		SHA_CTX context;
		SHA1_Init(&context);
		SHA1_Update(&context, data.c_str(), data.length());
		SHA1_Final(hash.buf, &context);
#endif
		return hash;
	}

	String
	get_base64hash(SHA1_Hash hash)
	{
		return base64_encode(hash.buf, SHA_DIGEST_LENGTH);
	}

	String
	get_strhash(SHA1_Hash hash)
	{
		String ret;
		for (int i = 0; i < SHA_DIGEST_LENGTH; i++) {
			char nibble;
			nibble = hash.buf[i] >> 4;
			ret.push_back(bintonibble(nibble));
			nibble = hash.buf[i] & 0x0f;
			ret.push_back(bintonibble(nibble));
		}
		return ret;
	}

#if OPENSSL_VERSION_NUMBER >= 0x30000000L
	String
	get_strhmac256(const String& key, const String& data)
	{
		// the one-shot HMAC() exists in all OpenSSL versions and LibreSSL,
		// the HMAC_CTX functions are deprecated since OpenSSL 3.0
		unsigned char res[EVP_MAX_MD_SIZE];
		unsigned int len = 0;
		if (HMAC(EVP_sha256(), key.c_str(), key.length(), (const unsigned char*)data.c_str(),
		    data.length(), res, &len) == NULL) {
			throw Error(S + "HMAC failed: " + ERR_error_string(ERR_get_error(), NULL));
		}
		String ret;
		for (unsigned int h = 0; h != len; h++) {
			String hex;
			hex.printf("%02x", (unsigned int)res[h]);
			ret += hex;
		}
		return ret;
	}
#elif OPENSSL_VERSION_NUMBER < 0x10100000L
	String
	get_strhmac256(const String& key, const String& data)
	{
		String ret;

		unsigned char* res;
		unsigned int len = EVP_MAX_MD_SIZE;
		res = (unsigned char*)malloc(sizeof(char) * len);

		HMAC_CTX ctx;
		HMAC_CTX_init(&ctx);

		HMAC_Init_ex(&ctx, key.c_str(), key.length(), EVP_sha256(), NULL);
		HMAC_Update(&ctx, (unsigned char*)data.c_str(), data.length());
		HMAC_Final(&ctx, res, &len);
		HMAC_CTX_cleanup(&ctx);

		for (unsigned int h = 0; h != len; h++) {
			String hex;
			hex.printf("%02x", (unsigned int)res[h]);
			ret += hex;
		}
		free(res);

		return ret;
	}
#else
	String
	get_strhmac256(const String& key, const String& data)
	{
		String ret;

		unsigned char* res;
		unsigned int len = EVP_MAX_MD_SIZE;
		res = (unsigned char*)malloc(sizeof(char) * len);

		HMAC_CTX *ctx;
		ctx = HMAC_CTX_new();

		HMAC_Init_ex(ctx, key.c_str(), key.length(), EVP_sha256(), NULL);
		HMAC_Update(ctx, (unsigned char*)data.c_str(), data.length());
		HMAC_Final(ctx, res, &len);
		HMAC_CTX_free(ctx);

		for (unsigned int h = 0; h != len; h++) {
			String hex;
			hex.printf("%02x", (unsigned int)res[h]);
			ret += hex;
		}
		free(res);

		return ret;
	}
#endif
#endif /* HAVE_OPENSSL */

	uint64_t
	gettimesec(void)
	{
		struct timespec tp;
		clock_gettime(CLOCK_REALTIME_FAST, &tp);
		return LL(tp.tv_sec);
	}

	String
	sgethostname()
	{
		char tmp[MAXHOSTNAMELEN + 1];
		if (gethostname(tmp, MAXHOSTNAMELEN + 1) < 0)
			throw Error("gethostname failed:");
		String hostname(tmp);
		return hostname;
	}

	// RFC 4648 alphabet, a lookup instead of a switch over 64 cases
	static constexpr char base64_alphabet[] =
	    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	static_assert(sizeof(base64_alphabet) == 65, "base64 alphabet");

	static char
	getbase64(uint8_t index)
	{
		if (index >= 64) {
			throw Error(S + "invalid base64 index" + index);
		}
		return base64_alphabet[index];
	}

	String
	base64_encode(void* data, size_t length)
	{
		String ret;
		char* ldata = (char*)data;
		char outbuf[] = "====";
		uint8_t input[3];
		int linelen = 0;
		for (size_t i = 0; i < length;) {
			if (i < length) {
				input[0] = ldata[i++];
				if (i >= length) {
					outbuf[0] = getbase64(input[0] >> 2);
					outbuf[1] = getbase64((input[0] & 0x3) << 4);
					outbuf[2] = '=';
					outbuf[3] = '=';
				}
			}
			if (i < length) {
				input[1] = ldata[i++];
				if (i >= length) {
					outbuf[0] = getbase64(input[0] >> 2);
					outbuf[1] = getbase64(((input[0] & 0x3) << 4) | input[1] >> 4);
					outbuf[2] = getbase64((input[1] & 0xf) << 2);
					outbuf[3] = '=';
				}
			}
			if (i < length) {
				input[2] = ldata[i++];
				outbuf[0] = getbase64(input[0] >> 2);
				outbuf[1] = getbase64(((input[0] & 0x3) << 4) | input[1] >> 4);
				outbuf[2] = getbase64(((input[1] & 0xf) << 2) | input[2] >> 6);
				outbuf[3] = getbase64(input[2] & 0x3f);
			}
			if ((linelen += 4) > 60) {
				linelen = 4;
				ret += "\n";
			}
			ret += outbuf;
			strcpy(outbuf, "====");
		}
		return ret;
	}

	double
	getload()
	{
		const int e = 1;
		double avenrun[e];

		if (getloadavg(avenrun, e) == -1) {
			throw Error(S + "no load average information available");
		}
		return  avenrun[0];
	}

	void
	call_external(Array<String>& args, bool dontwait, String* stdin, String* stdout, String* stderr)
	{
		// args[0] is the program, without it argv[0] would stay uninitialized
		if (args.max < 0 || args[0].empty()) {
			throw Error("call_external: no program given");
		}
		struct sigaction sa;
		struct sigaction osa;
		sa.sa_handler = SIG_DFL;
		sigemptyset(&sa.sa_mask);
		sa.sa_flags = 0;
		if (sigaction(SIGCHLD, &sa, &osa) != 0) {
			throw Error(S + "sigaction failed " + get_strerror(errno));
		}

		int pipes[4][2] = {{-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}};
		try {

			String path = args[0];

			String x;

			std::unique_ptr<char*[]> argv(new char*[args.max + 2]);
			for (int64_t i = 0; i <= args.max; i++) {
				argv[i] = (char*) args[i].c_str();
				x += args[i] + " ";
				argv[i + 1] = NULL;
			}

			{
				String logstr;
				logstr = S + "exec: " + x;
				syslog(LOG_DEBUG, "%s", logstr.c_str());
			}

			auto lamb_read = [](int fdesc) {
				String child_output;
				constexpr size_t buflen = 64 * 1024;
				char buf[buflen];

				ssize_t res = 0;
				// read from child until EOF
				do {
					res = ::read(fdesc, buf, buflen);
					if (res > 0) {
						child_output.add_memory(buf, res);
					}
				} while (res > 0 || (res < 0 && (errno == EAGAIN || errno == EINTR)));
				close(fdesc);
				return child_output;
			};

			auto lamb_stdin = [](int fdesc, String data) { // intentionally a copy of data
				/// inject data into child process
				// this runs in a detached thread: no exception must leave this function
				// block SIGPIPE for this thread only, so a child that exits early
				// gives us EPIPE instead of killing the whole process
				sigset_t pipeset;
				sigemptyset(&pipeset);
				sigaddset(&pipeset, SIGPIPE);
				pthread_sigmask(SIG_BLOCK, &pipeset, NULL);
				size_t pos = 0;
				while (pos < data.length()) {
					ssize_t res = ::write(fdesc, &data.c_str()[pos], data.length() - pos);
					if (res < 0) {
						if (errno != EAGAIN && errno != EINTR) {
							syslog(LOG_DEBUG, "writing to child failed: %s", strerror(errno));
							break;
						}
					} else {
						pos += res;
					}
				}
				close(fdesc);
			};

			/// create pipes for data transport
			{
				if (stdin != NULL) {
					int res = pipe(pipes[0]);
					if (res != 0) {
						throw Error(S + "creating pipe failed " + get_strerror(errno));
					}
				}

				if (stdout != NULL) {
					int res = pipe(pipes[1]);
					if (res != 0) {
						throw Error(S + "creating pipe failed " + get_strerror(errno));
					}
				}

				if (stderr != NULL) {
					int res = pipe(pipes[2]);
					if (res != 0) {
						throw Error(S + "creating pipe failed " + get_strerror(errno));
					}
				}

				if (stdout == NULL || stderr == NULL) {
					int res = pipe(pipes[3]);
					if (res != 0) {
						throw Error(S + "creating pipe failed " + get_strerror(errno));
					}
				}
			}

			pid_t child = fork();
			if (child == 0) { // are we the child?
				/// we close the parents pipe end
				// stdin: the child reads from [0], all others: the child writes into [1]
				if (pipes[0][1] != -1) {
					close(pipes[0][1]);
				}
				for (int i = 1; i < 4; i++) {
					if (pipes[i][0] != -1) {
						close(pipes[i][0]);
					}
				}

				/// relocate the childs filedescriptors
				{
					if (stdin != NULL) {
						if (dup2(pipes[0][0], STDIN_FILENO) != STDIN_FILENO) {
							_exit(-1);
						}
					}

					if (stdout != NULL) {
						if (dup2(pipes[1][1], STDOUT_FILENO) != STDOUT_FILENO) {
							_exit(-1);
						}
					} else {
						if (dup2(pipes[3][1], STDOUT_FILENO) != STDOUT_FILENO) {
							_exit(-1);
						}
					}

					if (stderr != NULL) {
						if (dup2(pipes[2][1], STDERR_FILENO) != STDERR_FILENO) {
							_exit(-1);
						}
					} else {
						if (dup2(pipes[3][1], STDERR_FILENO) != STDERR_FILENO) {
							_exit(-1);
						}
					}
				}

				closefrom(3);
				execv(path.c_str(), argv.get());

				// if we are still here something with exec went wrong
				_exit(-1);
			} else if (child != -1) { // are we the parent?
				/// we close the childs pipe end
				if (pipes[0][0] != -1) {
					close(pipes[0][0]);
					pipes[0][0] = -1;
				}
				for (int i = 1; i < 4; i++) {
					if (pipes[i][1] != -1) {
						close(pipes[i][1]);
						pipes[i][1] = -1;
					}
				}

				std::shared_future<String> future_log;

				{
					// handle threads
					std::future<String> future_out, future_err;

					// setup threads
					{
						if (stdin != NULL) {
							std::thread thr(lamb_stdin, pipes[0][1], *stdin);
							thr.detach();
							pipes[0][1] = -1;
						}

						if (stdout != NULL) {
							future_out = std::async(std::launch::async, lamb_read, pipes[1][0]);
							pipes[1][0] = -1;
						}

						if (stderr != NULL) {
							future_err = std::async(std::launch::async, lamb_read, pipes[2][0]);
							pipes[2][0] = -1;
						}

						if (stdout == NULL || stderr == NULL) {
							future_log = std::async(std::launch::async, lamb_read, pipes[3][0]);
							pipes[3][0] = -1;
						}
					}

					// wait for thread results
					{
						if (stdout != NULL) {
							*stdout = future_out.get();
						}
						if (stderr != NULL) {
							*stderr = future_err.get();
						}
					}

				}

				auto child_wait = [](pid_t child, bool dontwait, std::shared_future<String> future, bool has_future) {
					// wait for child to complete
					int status = 0;
					pid_t res;
					do {
						res = wait4(child, &status, dontwait ? WNOHANG : 0, NULL);
					} while (res == -1 && (errno == EAGAIN || errno == EINTR));
					if (has_future && res == child) {
						String child_output = future.get();
						if (status != 0) {
							// child returned with an error, log its output
							syslog(LOG_DEBUG, "exec-output: %s", child_output.c_str());
						}
					}
					return std::pair<pid_t, int>(res, status);
				};

				int status;
				pid_t res;
				std::tie(res, status) = child_wait(child, dontwait, future_log, (stdout == NULL || stderr == NULL));
				if (res == -1) {
					throw Error(S + "waiting for child failed " + get_strerror(errno));
				}
				// with WNOHANG and a still running child status is not valid
				if (res != 0 && status != 0) {
					throw Error(S + "child returned status " + status);
				}
				if (res == 0) {
					// process wasn't ready, so run a thread to handle the return value
					std::thread thr(child_wait, child, 0, future_log, (stdout == NULL || stderr == NULL));
					thr.detach();
				}

			} else {
				throw Error(S + "fork failed " + get_strerror(errno));
			}
		} catch (...) {
			sigaction(SIGCHLD, &osa, NULL);
			for (int i = 0; i < 4; i++) {
				if (pipes[i][0] != -1) {
					close(pipes[i][0]);
				}
				if (pipes[i][1] != -1) {
					close(pipes[i][1]);
				}
			}
			throw;
		}
		sigaction(SIGCHLD, &osa, NULL);
	}

	String
	get_strerror(int num)
	{
		String ret;
		char ebuf[256];

#if defined(__GLIBC__) && defined(_GNU_SOURCE)
		// GNU variant: returns a pointer that may or may not point into ebuf
		const char* res = strerror_r(num, ebuf, sizeof(ebuf));
		if (res != NULL) {
			ret = res;
		} else {
			ret = "invalid errno";
		}
#else
		if (strerror_r(num, ebuf, sizeof(ebuf)) != 0) {
			ret = "invalid errno";
		} else {
			ret = ebuf;
		}
#endif
		return ret;
	}

	uint64_t
	getrandom()
	{
		uint64_t ret;

		// arc4random_buf() is thread safe, needs no file descriptor and can not fail
		// (FreeBSD, glibc >= 2.36), the former lazily opened /dev/random raced between threads
		arc4random_buf(&ret, sizeof(ret));
		return ret;
	}

	String
	getrandomAlNum(size_t length)
	{
		// XXX TODO rewrite without skip values
		String result;
		while (result.length() < length) {
			uint64_t rnd = getrandom() % 123;
			if ((rnd >= '0' && rnd <= '9') ||
			    (rnd >= 'a' && rnd <= 'z') ||
			    (rnd >= 'A' && rnd <= 'Z')) {
				result.push_back((char)rnd);
			}
		}
		return result;
	}

	String
	getrandomAlpha(size_t length)
	{
		// XXX TODO rewrite without skip values
		String result;
		while (result.length() < length) {
			uint64_t rnd = getrandom() % 123;
			if ((rnd >= 'a' && rnd <= 'z') ||
			    (rnd >= 'A' && rnd <= 'Z')) {
				result.push_back((char)rnd);
			}
		}
		return result;
	}

	static Mutex crypt_mtx;
	static constexpr u_int8_t Base64Code[] =
	    "./ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";

	String
	pw_crypt(const String& pw)
	{
		String ret;

		String salt = "$2b$12$"; // select blowfish with cost 12 (range 4-31)
		{
			// generate random base64 data to be used as salt
			for (int i = 0; i < 22; i++) {
				int rnd = getrandom() & 0x3f;
				salt.push_back(Base64Code[rnd]);
			}
		}

		crypt_mtx.lock();
		char* tmphash;
		tmphash = crypt(pw.c_str(), salt.c_str());
		if (tmphash != NULL) {
			ret = tmphash;
		}
		crypt_mtx.unlock();
		xassert(tmphash != NULL);
		return ret;
	}

	bool
	pw_crypt_compare(const String& pw, const String& hash)
	{
		String newhash;
		crypt_mtx.lock();
		char* tmphash;
		tmphash = crypt(pw.c_str(), hash.c_str());
		if (tmphash != NULL) {
			newhash = tmphash;
		}
		crypt_mtx.unlock();
		xassert(tmphash != NULL);
		return (hash == newhash);
	}

	String
	XML_ESC(const String &lh, bool text)
	{
		String ret;
		const char* plh;
		char tmp;

		plh = lh.c_str();
		for (size_t i = 0; i < lh.length(); i++) {
			tmp = plh[i];
			switch (tmp) {
			case ' ':
				if (text) {
					if (plh[i + 1] == ' ' || (i != 0 && plh[i -1] == ' ')) {
						ret += "&nbsp;";
					} else {
						ret += " ";
					}
				} else {
					ret += " ";
				}
				break;
			case '<':
				ret += "&lt;";
				break;
			case '>':
				ret += "&gt;";
				break;
			case 0x01:	// (SOH) Start Of Header - Firefox complains even if it is escaped - sighXXL
			case 0x02:	// just in case some broken browser complains...
			case 0x03:	// just in case some broken browser complains...
			case 0x04:	// just in case some broken browser complains...
			case 0x05:	// ENQ enquiry - some Browser complain even if it is escaped - sighXXL
			case 0x06:	// (ACK) Acknowledge - Firefox complains even if it is escaped - sighXXL
			case 0x07:	// just in case some broken browser complains...
			case 0x08:	// just in case some broken browser complains...
			case 0x0c:	// just in case some broken browser complains...
			case 0x0e:	// just in case some broken browser complains...
			case 0x0f:	// just in case some broken browser complains...
			case 0x09:	// just in case some broken browser complains...
			case 0x10:	// just in case some broken browser complains...
			case 0x11:	// (HT) Horizontal Tab - Firefox complains even if it is escaped - sighXXL
			case 0x12:	// just in case some broken browser complains...
			case 0x13:	// Device Control 3 - all supported browsers complain
			case 0x14:	// just in case some broken browser complains...
			case 0x15:	// just in case some broken browser complains...
			case 0x16:	// just in case some broken browser complains...
			case 0x17:	// just in case some broken browser complains...
			case 0x18:	// just in case some broken browser complains...
			case 0x19:	// just in case some broken browser complains...
			case 0x1a:	// just in case some broken browser complains...
			case 0x1b:	// just in case some broken browser complains...
			case 0x1c:	// just in case some broken browser complains...
			case 0x1d:	// just in case some broken browser complains...
			case 0x1e:	// just in case some broken browser complains...
			case 0x1f:	// just in case some broken browser complains...
			case '\v':	// (VT) vertical tab - Firefox complains if not escaped - sigh
				break;
			case '"':	// double quotes
			case '&':	// ampersant
			case '\'':	// single quotes
			case '\n':	// (NL) newline
			case '\r':	// (CR) carriage return
				ret += "&#";
				ret += (unsigned int) (unsigned char) tmp;
				ret += ";";
				break;
			default:
				ret.push_back(tmp);
				break;
			}
		}
		return ret;
	}

}
