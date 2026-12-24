// CSSL: handshake, ALPN and verification of the server certificate

#include "check.h"

#include <csignal>
#include <netinet/in.h>
#include <sys/socket.h>
#include <thread>

using namespace bwct;

#ifdef HAVE_OPENSSL

#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/rsa.h>
#include <openssl/ssl.h>
#include <openssl/x509v3.h>

// self signed certificate for localhost, made for this run only
class TestCert {
private:
	EVP_PKEY* key = NULL;
	X509* cert = NULL;
public:
	TestCert()
	{
		EVP_PKEY_CTX* ctx = EVP_PKEY_CTX_new_id(EVP_PKEY_RSA, NULL);
		if (ctx == NULL || EVP_PKEY_keygen_init(ctx) <= 0 ||
		    EVP_PKEY_CTX_set_rsa_keygen_bits(ctx, 2048) <= 0 || EVP_PKEY_keygen(ctx, &key) <= 0) {
			throw Error("can not create a key");
		}
		EVP_PKEY_CTX_free(ctx);

		cert = X509_new();
		X509_set_version(cert, 2);
		ASN1_INTEGER_set(X509_get_serialNumber(cert), 1);
		X509_gmtime_adj(X509_getm_notBefore(cert), -3600);
		X509_gmtime_adj(X509_getm_notAfter(cert), 3600);
		X509_set_pubkey(cert, key);
		X509_NAME* name = X509_NAME_new();
		X509_NAME_add_entry_by_txt(name, "CN", MBSTRING_ASC, (const unsigned char*)"localhost", -1, -1, 0);
		X509_set_subject_name(cert, name);
		X509_set_issuer_name(cert, name);
		X509_NAME_free(name);
		X509_EXTENSION* ext = X509V3_EXT_conf_nid(NULL, NULL, NID_subject_alt_name, "DNS:localhost");
		X509_add_ext(cert, ext, -1);
		X509_EXTENSION_free(ext);
		if (X509_sign(cert, key, EVP_sha256()) == 0) {
			throw Error("can not sign the certificate");
		}
	}
	TestCert(const TestCert&) = delete;
	TestCert& operator=(const TestCert&) = delete;
	~TestCert()
	{
		X509_free(cert);
		EVP_PKEY_free(key);
	}
	void
	write(const String& path, bool withkey) const
	{
		FILE* f = fopen(path.c_str(), "w");
		if (f == NULL) {
			throw Error(S + "can not write " + path);
		}
		if (withkey) {
			PEM_write_PrivateKey(f, key, NULL, NULL, 0, NULL, NULL);
		}
		PEM_write_X509(f, cert);
		fclose(f);
	}
	// file name for a directory of trusted certificates
	String
	hashname() const
	{
		char buf[32];
		snprintf(buf, sizeof(buf), "%08lx.0", X509_NAME_hash(X509_get_subject_name(cert)));
		return buf;
	}
};

// one connection from an OpenSSL client, returns the protocol the server selected
static String
handshake(CSSL::Context& ctx, const char* protos)
{
	int sv[2];
	if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv) != 0) {
		return "socketpair failed";
	}
	String selected;
	std::thread server([&] {
		try {
			CSSL::Network n(sv[0], &ctx);
			selected = n.ALPN_selected;
			n.write("ok");
		} catch (const std::exception& e) {
			selected = S + "server: " + e.what();
		}
	});
	SSL_CTX* cctx = SSL_CTX_new(TLS_client_method());
	SSL* ssl = SSL_new(cctx);
	SSL_set_fd(ssl, sv[1]);
	if (*protos != '\0') {
		SSL_set_alpn_protos(ssl, (const unsigned char*)protos, strlen(protos));
	}
	char buf[8] = "";
	const bool ok = SSL_connect(ssl) == 1 && SSL_read(ssl, buf, 2) == 2;
	server.join();
	SSL_free(ssl);
	SSL_CTX_free(cctx);
	close(sv[1]);
	return (ok && String(buf) == "ok") ? selected : S + "handshake failed " + selected;
}

static void
test_alpn(const String& pem)
{
	const char* both = "\x02h2\x08http/1.1";
	const char* http = "\x08http/1.1";
	{
		CSSL::Context ctx(pem, "/nonexistent", "", Array<String>{"h2", "http/1.1"});
		CHECK(handshake(ctx, both) == "h2");
		CHECK(handshake(ctx, http) == "http/1.1");
		CHECK(handshake(ctx, "") == "");
	}
	{
		CSSL::Context ctx(pem, "/nonexistent", "", Array<String>{"http/1.1"});
		CHECK(handshake(ctx, both) == "http/1.1");
	}
	{
		CSSL::Context ctx(pem, "/nonexistent", "");
		CHECK(handshake(ctx, both) == "");
	}
}

// one connection of a CSSL::Network client over TCP
static bool
client(CSSL::Context& sctx, CSSL::Context& cctx, const String& host, bool verify)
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
		return false;
	}
	std::thread server([&] {
		try {
			CSSL::Network n(accept(lfd, NULL, NULL), &sctx);
			n.write("hello\n");
		} catch (const std::exception&) {
			// the client did not accept the certificate
		}
	});
	bool ok = false;
	try {
		CSSL::Network n(&cctx);
		n.verify_peer = verify;
		n.connect_tcp(host, S + ntohs(addr.sin_port), AF_INET);
		ok = n.readline() == "hello";
	} catch (const Error&) {
	}
	server.join();
	close(lfd);
	return ok;
}

static void
test_verify(const TestCert& cert, const String& pem)
{
	TempDir trusted;
	const String certfile = trusted.file(cert.hashname().c_str());
	cert.write(certfile, false);
	const String certdir = certfile.substr(0, certfile.length() - strlen("/xxxxxxxx.0"));

	CSSL::Context server(pem, "/nonexistent");
	CSSL::Context unknown(pem, "/nonexistent");
	CSSL::Context known(pem, certdir);
	CHECK(client(server, known, "localhost", true));
	// the certificate is for localhost only
	CHECK(!client(server, known, "127.0.0.1", true));
	CHECK(!client(server, unknown, "localhost", true));
	CHECK(client(server, unknown, "localhost", false));
}

int
main()
{
	signal(SIGPIPE, SIG_IGN);
	CSSL::init();
	TempDir tmp;
	const TestCert cert;
	const String pem = tmp.file("both.pem");
	cert.write(pem, true);
	test_alpn(pem);
	test_verify(cert, pem);
	return summary("ssl");
}

#else

int
main()
{
	printf("built without OpenSSL\n");
	return 77;	// skipped
}

#endif
