#include "http.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef HTTP_TLS
#include "tls.h"
#endif

#ifdef HW_RVL
#include <network.h>
#include <ogc/lwp_watchdog.h>
#include <unistd.h>
#define NONBLOCK 4      /* IOS's O_NONBLOCK */
#define SOCKADDR_LEN 8  /* IOS rejects the usual size */
static uint64_t now_ms(void) { return ticks_to_millisecs(gettime()); }
static void rest(void) { usleep(10000); }
static uint32_t resolve(const char *host)
{
	struct hostent *found = net_gethostbyname(host);
	uint32_t ip = 0;
	if (found && found->h_addrtype == AF_INET && found->h_addr_list[0]) memcpy(&ip, found->h_addr_list[0], 4);
	return ntohl(ip);
}
#else
#include <arpa/inet.h>
#ifdef __linux__
#include <netdb.h>
#endif
#include <sys/socket.h>
#include <unistd.h>
#define NONBLOCK O_NONBLOCK
#define SOCKADDR_LEN sizeof(struct sockaddr_in)
typedef int32_t s32;
#define NET(call) ({ s32 r_ = (call); r_ < 0 ? -errno : r_; })
#define net_socket(a, b, c) NET(socket(a, b, c))
#define net_connect(a, b, c) NET(connect(a, b, c))
#define net_send(a, b, c, d) NET(sendto(a, b, c, (d) | MSG_NOSIGNAL, NULL, 0))
#define net_recv(a, b, c, d) NET(recvfrom(a, b, c, d, NULL, NULL))
#define net_fcntl(a, b, c) NET(fcntl(a, b, c))
#define net_close close
static uint64_t now_ms(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000ull + t.tv_nsec / 1000000;
}
static void rest(void) { nanosleep(&(struct timespec){.tv_nsec = 10000000}, NULL); }
static uint32_t resolve(const char *host)
{
#ifdef __linux__ /* the tests; on the Switch this code only sees addresses */
	struct addrinfo hints = {.ai_family = AF_INET}, *found = NULL;
	if (getaddrinfo(host, NULL, &hints, &found)) return 0;
	uint32_t ip = ntohl(((struct sockaddr_in *)found->ai_addr)->sin_addr.s_addr);
	freeaddrinfo(found);
	return ip;
#else
	(void)host;
	return 0;
#endif
}
#endif

#define CONNECT_MS 8000
#define IDLE_MS 20000
#define CHUNK 2048 /* libogc handles larger ones in parts, and loses data if one of them fails */
#define MAX_REPLY (9u * 1024 * 1024)
enum { AGAIN = -1, FAILED = -2 };

bool (*http_cancelled)(void);

struct link {
	s32 sock;
	struct tls *tls;
};

static bool wait_until(uint64_t deadline)
{
	rest();
	return now_ms() < deadline && !(http_cancelled && http_cancelled());
}

static int outcome(s32 result)
{
	return result >= 0 ? result : result == -EAGAIN || result == -EWOULDBLOCK ? AGAIN : FAILED;
}

static int plain_send(void *user, const unsigned char *data, size_t len)
{
	s32 sock = ((struct link *)user)->sock;
#ifdef HW_RVL
	/* Without blocking, libogc forgets the part already sent when the rest does not fit, and the data would repeat. */
	net_fcntl(sock, F_SETFL, 0);
	s32 sent = net_send(sock, data, len > CHUNK ? CHUNK : len, 0);
	net_fcntl(sock, F_SETFL, NONBLOCK);
	return outcome(sent);
#else
	return outcome(net_send(sock, data, len > CHUNK ? CHUNK : len, 0));
#endif
}

static int plain_recv(void *user, unsigned char *data, size_t len)
{
	return outcome(net_recv(((struct link *)user)->sock, data, len > CHUNK ? CHUNK : len, 0));
}

static int link_send(struct link *link, const uint8_t *data, size_t len)
{
#ifdef HTTP_TLS
	if (link->tls) return tls_send(link->tls, data, len);
#endif
	return plain_send(link, data, len);
}

static int link_recv(struct link *link, uint8_t *data, size_t len)
{
#ifdef HTTP_TLS
	if (link->tls) return tls_recv(link->tls, data, len);
#endif
	return plain_recv(link, data, len);
}

static bool send_all(struct link *link, const uint8_t *data, size_t len)
{
	uint64_t deadline = now_ms() + IDLE_MS;
	while (len) {
		int sent = link_send(link, data, len);
		if (sent > 0) {
			data += sent;
			len -= sent;
			deadline = now_ms() + IDLE_MS;
		} else if (sent == FAILED || !wait_until(deadline))
			return false;
	}
	return true;
}

/* The answer ends when the server closes the connection (HTTP/1.0); Content-Length tells if it is complete. */
static bool receive_all(struct link *link, struct sync_reply *reply)
{
	size_t capacity = 0;
	uint64_t deadline = now_ms() + IDLE_MS;
	for (;;) {
		if (reply->raw_len == capacity) {
			capacity = capacity ? capacity * 2 : 65536;
			uint8_t *grown = capacity <= 2 * MAX_REPLY ? realloc(reply->raw, capacity) : NULL;
			if (!grown) return false;
			reply->raw = grown;
		}
		int got = link_recv(link, reply->raw + reply->raw_len, capacity - reply->raw_len);
		if (got == 0) return true;
		if (got > 0) {
			reply->raw_len += got;
			if (reply->raw_len > MAX_REPLY) return false;
			deadline = now_ms() + IDLE_MS;
		} else if (got == FAILED || !wait_until(deadline))
			return false;
	}
}

static bool secure(struct link *link, const struct url *url, const char *key, enum text *error)
{
#ifdef HTTP_TLS
	struct tls_socket socket = {plain_send, plain_recv, link};
	link->tls = tls_open(url->host, key, &socket);
	if (!link->tls) return *error = T_NETWORK, false;
	uint64_t deadline = now_ms() + IDLE_MS;
	int result;
	while ((result = tls_handshake(link->tls)) == TLS_AGAIN)
		if (!wait_until(deadline)) break;
	if (result) *error = result == TLS_UNTRUSTED ? T_UNTRUSTED : T_NO_ANSWER;
	return result == 0;
#else
	(void)link, (void)url, (void)key;
	*error = T_NETWORK;
	return false;
#endif
}

static bool exchange(struct link *link, const struct url *url, const char *request, const void *body, size_t len, const char *key,
                     struct sync_reply *reply, enum text *error)
{
	if (url->tls && !secure(link, url, key, error)) return false;
	*error = T_CUT;
	/* A server that refuses the save may answer and close before reading all of it. */
	bool sent = send_all(link, (const uint8_t *)request, strlen(request)) && send_all(link, body, len);
	return receive_all(link, reply) && (sent || reply->raw_len);
}

bool http_post(const struct url *url, const char *path, const char *key, const void *body, size_t len, const char *base,
               struct sync_reply *reply, enum text *error)
{
	uint32_t ip = url->ip ? url->ip : resolve(url->host);
	if (!ip) return *error = T_NO_NAME, false;
	char request[640];
	int request_len = snprintf(request, sizeof(request),
		"POST %s HTTP/1.0\r\nHost: %s\r\nAuthorization: Bearer %s\r\nX-Dusksync-Base: %s\r\nContent-Length: %u\r\n\r\n",
		path, url->host, key, base, (unsigned)len);
	struct link link = {.sock = net_socket(AF_INET, SOCK_STREAM, 0)};
	if (request_len >= (int)sizeof(request) || link.sock < 0) {
		if (link.sock >= 0) net_close(link.sock);
		return *error = T_NETWORK, false;
	}
	net_fcntl(link.sock, F_SETFL, NONBLOCK); /* otherwise a server that is off blocks for over a minute */
	struct sockaddr_in to;
	memset(&to, 0, sizeof(to));
#ifdef HW_RVL
	to.sin_len = SOCKADDR_LEN;
#endif
	to.sin_family = AF_INET;
	to.sin_port = htons(url->port);
	to.sin_addr.s_addr = htonl(ip);
	uint64_t deadline = now_ms() + CONNECT_MS;
	s32 connected;
	do connected = net_connect(link.sock, (struct sockaddr *)&to, SOCKADDR_LEN);
	while ((connected == -EINPROGRESS || connected == -EALREADY || connected == -EAGAIN) && wait_until(deadline));

	*error = T_NO_ANSWER;
	bool ok = (connected >= 0 || connected == -EISCONN) && exchange(&link, url, request, body, len, key, reply, error);
#ifdef HTTP_TLS
	tls_close(link.tls);
#endif
	net_close(link.sock);
	return ok;
}
