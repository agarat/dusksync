/* HTTPS for the Wii, over a non-blocking socket. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { TLS_AGAIN = -1, TLS_FAILED = -2, TLS_UNTRUSTED = -3 };

/* Like send and recv: bytes, 0 if closed, TLS_AGAIN or TLS_FAILED. */
struct tls_socket {
	int (*send)(void *user, const unsigned char *data, size_t len);
	int (*recv)(void *user, unsigned char *data, size_t len);
	void *user;
};

/* Optional PEM with more authorities, for servers with a private one. */
extern const char *tls_extra_ca;

/* secret: what a stranger cannot guess, here the console's key. It feeds the random numbers. */
struct tls *tls_open(const char *host, const char *secret, const struct tls_socket *socket);
int tls_handshake(struct tls *tls); /* 0, or one of the above */
int tls_send(struct tls *tls, const uint8_t *data, size_t len);
int tls_recv(struct tls *tls, uint8_t *data, size_t len);
void tls_close(struct tls *tls);
