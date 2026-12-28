#include "net.h"

#include <curl/curl.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ca_pem.h"

#define EXTRA_CA 16384

struct config config;
char save[256];
static struct url url;
static u32 *soc;
static char *authorities; /* the built-in ones and those in ca.pem, for servers with a private one */
bool (*net_cancelled)(void);

static int progress(void *user, curl_off_t a, curl_off_t b, curl_off_t c, curl_off_t d)
{
	return net_cancelled && net_cancelled();
}

static size_t append(char *data, size_t one, size_t len, void *user)
{
	struct sync_reply *reply = user;
	if (reply->raw_len + len > 256 * 1024) return 0;
	uint8_t *grown = realloc(reply->raw, reply->raw_len + len);
	if (!grown) return 0;
	reply->raw = grown;
	memcpy(grown + reply->raw_len, data, len);
	reply->raw_len += len;
	return len;
}

static enum text explain(CURLcode code)
{
	switch (code) {
	case CURLE_COULDNT_RESOLVE_HOST: return T_NO_NAME;
	case CURLE_PEER_FAILED_VERIFICATION: return T_UNTRUSTED;
	case CURLE_PARTIAL_FILE:
	case CURLE_RECV_ERROR: return T_CUT;
	default: return T_NO_ANSWER;
	}
}

bool net_send(const void *body, size_t len, const char *base, struct sync_reply *reply, enum text *error)
{
	char address[200], authorization[160], version[96];
	*error = T_NETWORK;
	CURL *curl = curl_easy_init();
	if (!curl) return false;
	snprintf(address, sizeof(address), "%s://%s:%d/sync/v1/save", url.tls ? "https" : "http", url.host, url.port);
	snprintf(authorization, sizeof(authorization), "Authorization: Bearer %s", config.key);
	snprintf(version, sizeof(version), "X-Dusksync-Base: %s", base);
	struct curl_slist *headers = curl_slist_append(NULL, authorization);
	headers = curl_slist_append(headers, *base ? version : "X-Dusksync-Base;");
	headers = curl_slist_append(headers, "Expect:");
	headers = curl_slist_append(headers, "Content-Type: application/octet-stream");
	struct curl_blob ca = {authorities, strlen(authorities), CURL_BLOB_NOCOPY};
	curl_easy_setopt(curl, CURLOPT_URL, address);
	curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, url.tls ? "https" : "http");
	curl_easy_setopt(curl, CURLOPT_HTTP_VERSION, (long)CURL_HTTP_VERSION_1_1);
	curl_easy_setopt(curl, CURLOPT_CAINFO_BLOB, &ca);
	curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
	curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body ? body : "");
	curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, (long)len);
	curl_easy_setopt(curl, CURLOPT_HEADER, 1L);
	curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, append);
	curl_easy_setopt(curl, CURLOPT_WRITEDATA, reply);
	curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 15L);
	curl_easy_setopt(curl, CURLOPT_TIMEOUT, 45L);
	curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
	curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, progress);
	CURLcode result = curl_easy_perform(curl);
	*error = explain(result);
	curl_slist_free_all(headers);
	curl_easy_cleanup(curl);
	return result == CURLE_OK;
}

int net_settings(void)
{
	int line = config_read(FOLDER "/config.ini", &config);
	if (line) return line;
	url_parse(config.server, &url);
	bool europe = !strcmp(config.region, "EUR");
	if (*config.save) strcpy(save, config.save);
	else snprintf(save, sizeof(save), "sdmc:/3ds/zeldatp/%s/Card A/01-GZ2%c-gczelda2.gci", config.region, europe ? 'P' : 'E');
	return 0;
}

bool net_start(size_t soc_size)
{
	if (!(authorities = calloc(1, ca_pem_size + EXTRA_CA + 1))) return false;
	memcpy(authorities, ca_pem, ca_pem_size);
	FILE *file = fopen(FOLDER "/ca.pem", "rb");
	if (file) {
		fread(authorities + ca_pem_size, 1, EXTRA_CA, file);
		fclose(file);
	}
	if (!(soc = memalign(0x1000, soc_size)) || R_FAILED(socInit(soc, soc_size)) ||
	    R_FAILED(sslcInit(0))) /* mbedTLS takes its random numbers from sslc */
		return false;
	return curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK;
}

void net_stop(void)
{
	curl_global_cleanup();
	sslcExit();
	socExit();
	free(soc);
	free(authorities);
}
