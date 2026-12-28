#include "tls.h"

#include <mbedtls/ctr_drbg.h>
#include <mbedtls/platform_util.h>
#include <mbedtls/sha512.h>
#include <mbedtls/ssl.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <time.h>

#include "ca_pem.h"

#ifdef HW_RVL
#include <gccore.h>
#include <ogc/es.h>
#include <ogc/lwp_watchdog.h>
#endif

const char *tls_extra_ca;

struct tls {
	mbedtls_ssl_context ssl;
	mbedtls_ssl_config config;
	mbedtls_x509_crt authorities;
	mbedtls_ctr_drbg_context random;
	struct tls_socket socket;
};

static char seed_secret[128];

/* The Wii has no documented source of random numbers for homebrew. The key is 256 random bits made by the server that
   nobody else knows; the clock and the counter keep two connections from starting alike, and the console's own
   signature adds more when the system provides it. */
static int gather(void *unused, unsigned char *out, size_t len)
{
	(void)unused;
	static uint32_t counter;
	while (len) {
		struct {
			char secret[128];
			uint64_t ticks, date;
			uint32_t console, counter;
			uint8_t signature[60];
		} in;
		memset(&in, 0, sizeof(in));
		memcpy(in.secret, seed_secret, sizeof(in.secret));
		in.date = time(NULL);
		in.counter = counter++;
#ifdef HW_RVL
		static u8 data[64] ATTRIBUTE_ALIGN(64), signature[64] ATTRIBUTE_ALIGN(32), certificate[0x180] ATTRIBUTE_ALIGN(32);
		in.ticks = gettime();
		ES_GetDeviceID((u32 *)&in.console);
		memcpy(data, &in.ticks, sizeof(in.ticks));
		if (ES_Sign(data, sizeof(data), signature, (signed_blob *)certificate) >= 0) memcpy(in.signature, signature, 60);
#else
		in.ticks = clock();
#endif
		unsigned char hash[64];
		if (mbedtls_sha512((unsigned char *)&in, sizeof(in), hash, 0)) return -1;
		size_t part = len < sizeof(hash) ? len : sizeof(hash);
		memcpy(out, hash, part);
		out += part;
		len -= part;
		mbedtls_platform_zeroize(&in, sizeof(in));
		mbedtls_platform_zeroize(hash, sizeof(hash));
	}
	return 0;
}

/* mbedTLS asks for this one by name. */
int mbedtls_hardware_poll(void *unused, unsigned char *out, size_t len, size_t *written)
{
	*written = len;
	return gather(unused, out, len);
}

static int translate(int result)
{
	if (result >= 0) return result;
	if (result == MBEDTLS_ERR_SSL_WANT_READ || result == MBEDTLS_ERR_SSL_WANT_WRITE) return TLS_AGAIN;
	if (result == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY || result == MBEDTLS_ERR_SSL_CONN_EOF) return 0;
	return result == MBEDTLS_ERR_X509_CERT_VERIFY_FAILED ? TLS_UNTRUSTED : TLS_FAILED;
}

static int bio_send(void *user, const unsigned char *data, size_t len)
{
	struct tls *tls = user;
	int result = tls->socket.send(tls->socket.user, data, len);
	return result == TLS_AGAIN ? MBEDTLS_ERR_SSL_WANT_WRITE : result;
}

static int bio_recv(void *user, unsigned char *data, size_t len)
{
	struct tls *tls = user;
	int result = tls->socket.recv(tls->socket.user, data, len);
	return result == TLS_AGAIN ? MBEDTLS_ERR_SSL_WANT_READ : result;
}

static void add_file(mbedtls_x509_crt *authorities, const char *path)
{
	FILE *file = path ? fopen(path, "rb") : NULL;
	if (!file) return;
	static unsigned char pem[16384];
	size_t len = fread(pem, 1, sizeof(pem) - 1, file);
	fclose(file);
	pem[len] = 0;
	mbedtls_x509_crt_parse(authorities, pem, len + 1);
}

struct tls *tls_open(const char *host, const char *secret, const struct tls_socket *socket)
{
	struct tls *tls = calloc(1, sizeof(*tls));
	if (!tls) return NULL;
	tls->socket = *socket;
	snprintf(seed_secret, sizeof(seed_secret), "%s", secret);
	mbedtls_ssl_init(&tls->ssl);
	mbedtls_ssl_config_init(&tls->config);
	mbedtls_x509_crt_init(&tls->authorities);
	mbedtls_ctr_drbg_init(&tls->random);
	add_file(&tls->authorities, tls_extra_ca);
	if (*secret && !mbedtls_ctr_drbg_seed(&tls->random, gather, NULL, NULL, 0) &&
	    !mbedtls_x509_crt_parse(&tls->authorities, ca_pem, ca_pem_size) &&
	    !mbedtls_ssl_config_defaults(&tls->config, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT)) {
		/* Expiry is not checked: many Wii clocks are wrong. The issuer and the name are. */
		mbedtls_ssl_conf_authmode(&tls->config, MBEDTLS_SSL_VERIFY_REQUIRED);
		mbedtls_ssl_conf_ca_chain(&tls->config, &tls->authorities, NULL);
		mbedtls_ssl_conf_rng(&tls->config, mbedtls_ctr_drbg_random, &tls->random);
		mbedtls_ssl_set_bio(&tls->ssl, tls, bio_send, bio_recv, NULL);
		if (!mbedtls_ssl_setup(&tls->ssl, &tls->config) && !mbedtls_ssl_set_hostname(&tls->ssl, host)) return tls;
	}
	tls_close(tls);
	return NULL;
}

int tls_handshake(struct tls *tls)
{
	return translate(mbedtls_ssl_handshake(&tls->ssl));
}

int tls_send(struct tls *tls, const uint8_t *data, size_t len)
{
	return translate(mbedtls_ssl_write(&tls->ssl, data, len));
}

int tls_recv(struct tls *tls, uint8_t *data, size_t len)
{
	return translate(mbedtls_ssl_read(&tls->ssl, data, len));
}

void tls_close(struct tls *tls)
{
	if (!tls) return;
	mbedtls_ssl_close_notify(&tls->ssl);
	mbedtls_ssl_free(&tls->ssl);
	mbedtls_ssl_config_free(&tls->config);
	mbedtls_x509_crt_free(&tls->authorities);
	mbedtls_ctr_drbg_free(&tls->random);
	free(tls);
}
