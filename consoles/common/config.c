#include "config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static char *trim(char *text)
{
	text += strspn(text, " \t");
	size_t len = strlen(text);
	while (len && strchr(" \t\r\n", text[len - 1])) text[--len] = 0;
	return text;
}

static bool copy(char *to, size_t size, const char *value)
{
	size_t len = strlen(value);
	if (!len || len >= size) return false;
	memcpy(to, value, len + 1);
	return true;
}

static bool set(struct config *config, const char *name, const char *value)
{
	struct url url;
	if (!strcasecmp(name, "server")) return copy(config->server, sizeof(config->server), value) && url_parse(value, &url);
	if (!strcasecmp(name, "key")) return !strpbrk(value, " \t") && copy(config->key, sizeof(config->key), value);
	if (!strcasecmp(name, "save")) return copy(config->save, sizeof(config->save), value);
	if (!strcasecmp(name, "region"))
		return (!strcmp(value, "USA") || !strcmp(value, "EUR")) && copy(config->region, sizeof(config->region), value);
	if (!strcasecmp(name, "language"))
		return (!strcmp(value, "auto") || !strcmp(value, "en") || !strcmp(value, "es")) &&
		       copy(config->language, sizeof(config->language), value);
	bool *option = !strcasecmp(name, "open_game") ? &config->open_game : !strcasecmp(name, "music") ? &config->music : NULL;
	if (option) {
		*option = !strcasecmp(value, "yes");
		return *option || !strcasecmp(value, "no");
	}
	return false;
}

int config_read(const char *path, struct config *config)
{
	memset(config, 0, sizeof(*config));
	strcpy(config->language, "auto");
	strcpy(config->region, "USA");
	config->open_game = config->music = true;
	FILE *file = fopen(path, "rb");
	if (!file) return -1;
	char buffer[512];
	int number = 0, wrong = 0;
	while (!wrong && fgets(buffer, sizeof(buffer), file)) {
		number++;
		if (strlen(buffer) == sizeof(buffer) - 1) wrong = number; /* a cut line would hide a wrong key */
		char *line = buffer;
		if (number == 1 && !strncmp(line, "\xEF\xBB\xBF", 3)) line += 3; /* Windows Notepad */
		for (char *c = line; *c; c++)
			if ((*c == ';' || *c == '#') && (c == line || c[-1] == ' ' || c[-1] == '\t')) {
				*c = 0;
				break;
			}
		line = trim(line);
		if (!*line) continue;
		char *equals = strchr(line, '=');
		if (!equals) {
			wrong = number;
			break;
		}
		*equals = 0;
		if (!set(config, trim(line), trim(equals + 1))) wrong = number;
	}
	fclose(file);
	return wrong ? wrong : *config->server && *config->key ? 0 : -1;
}

bool url_parse(const char *text, struct url *url)
{
	memset(url, 0, sizeof(*url));
	if (!strncasecmp(text, "https://", 8)) {
		url->tls = true;
		text += 8;
	} else if (!strncasecmp(text, "http://", 7))
		text += 7;
	else
		return false;
	size_t len = strcspn(text, ":/");
	if (!len || len >= sizeof(url->host)) return false;
	for (size_t i = 0; i < len; i++)
		if (!strchr("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-", text[i])) return false;
	memcpy(url->host, text, len);
	text += len;
	url->port = url->tls ? 443 : 80;
	if (*text == ':') {
		char *end;
		long port = strtol(text + 1, &end, 10);
		if (end == text + 1 || port < 1 || port > 65535) return false;
		url->port = port;
		text = end;
	}
	if (*text && strcmp(text, "/")) return false;
	unsigned long part[4];
	const char *c = url->host;
	for (int i = 0; i < 4; i++) {
		char *end;
		part[i] = strtoul(c, &end, 10);
		if (end == c || part[i] > 255 || *end != (i < 3 ? '.' : 0)) return url->tls; /* a name */
		c = end + 1;
	}
	url->ip = part[0] << 24 | part[1] << 16 | part[2] << 8 | part[3];
	return url->tls || part[0] == 10 || part[0] == 127 || (part[0] == 192 && part[1] == 168) ||
	       (part[0] == 172 && part[1] >= 16 && part[1] < 32);
}
