/*Archimedes' Box - minimal HTTPS client. See abox_net.h for what is sent.*/
#include <stdlib.h>
#include <string.h>
#include "abox_net.h"

#define ABOX_USER_AGENT "ArchimedesBox"
#define ABOX_NET_TIMEOUT_MS 20000

static int https_only(const char *url)
{
	return url && !strncmp(url, "https://", 8) && strlen(url) < 1024;
}

#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>

int abox_net_available(void) { return 1; }

static int request(const char *url, const char *body, uint8_t **data, size_t *size, size_t max)
{
	wchar_t wurl[1024], host[256], path[1024];
	URL_COMPONENTS uc;
	HINTERNET s = NULL, c = NULL, r = NULL;
	DWORD status = 0, len = sizeof(status), flags;
	int result = -1;
	uint8_t *buf = NULL;
	size_t have = 0;

	if (!https_only(url) || !MultiByteToWideChar(CP_UTF8, 0, url, -1, wurl, 1024))
		return -1;
	memset(&uc, 0, sizeof(uc));
	uc.dwStructSize = sizeof(uc);
	uc.lpszHostName = host;
	uc.dwHostNameLength = 256;
	uc.lpszUrlPath = path;
	uc.dwUrlPathLength = 1024;
	if (!WinHttpCrackUrl(wurl, 0, 0, &uc) || uc.nScheme != INTERNET_SCHEME_HTTPS)
		return -1;
	s = WinHttpOpen(L"" ABOX_USER_AGENT, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
			WINHTTP_NO_PROXY_BYPASS, 0);
	if (!s)
		s = WinHttpOpen(L"" ABOX_USER_AGENT, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME,
				WINHTTP_NO_PROXY_BYPASS, 0);
	if (!s)
		goto done;
	WinHttpSetTimeouts(s, ABOX_NET_TIMEOUT_MS, ABOX_NET_TIMEOUT_MS, ABOX_NET_TIMEOUT_MS, ABOX_NET_TIMEOUT_MS);
	c = WinHttpConnect(s, host, uc.nPort, 0);
	if (!c)
		goto done;
	r = WinHttpOpenRequest(c, body ? L"POST" : L"GET", path, NULL, WINHTTP_NO_REFERER,
			       WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
	if (!r)
		goto done;
	/*No cookies; never send Windows credentials; never fall back to plain http*/
	flags = WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION;
	WinHttpSetOption(r, WINHTTP_OPTION_DISABLE_FEATURE, &flags, sizeof(flags));
	flags = WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
	WinHttpSetOption(r, WINHTTP_OPTION_REDIRECT_POLICY, &flags, sizeof(flags));
	if (!WinHttpSendRequest(r, body ? L"Content-Type: application/json\r\n" : WINHTTP_NO_ADDITIONAL_HEADERS,
				body ? (DWORD)-1L : 0, (LPVOID)body, body ? (DWORD)strlen(body) : 0,
				body ? (DWORD)strlen(body) : 0, 0) ||
	    !WinHttpReceiveResponse(r, NULL) ||
	    !WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, NULL, &status, &len, NULL))
		goto done;
	if (body)
	{
		result = (int)status;
		goto done;
	}
	if (status != 200)
		goto done;
	for (;;)
	{
		DWORD avail = 0, got = 0;
		uint8_t *nb;
		if (!WinHttpQueryDataAvailable(r, &avail))
			goto done;
		if (!avail)
			break;
		if (have + avail > max)
			goto done;
		nb = realloc(buf, have + avail + 1);
		if (!nb)
			goto done;
		buf = nb;
		if (!WinHttpReadData(r, buf + have, avail, &got))
			goto done;
		have += got;
	}
	*data = buf ? buf : malloc(1);
	*size = have;
	buf = NULL;
	result = 0;
done:
	free(buf);
	if (r) WinHttpCloseHandle(r);
	if (c) WinHttpCloseHandle(c);
	if (s) WinHttpCloseHandle(s);
	return result;
}

#elif defined(HAVE_LIBCURL)
#include <curl/curl.h>

typedef struct { uint8_t *buf; size_t have, max; } sink_t;

static size_t on_data(char *p, size_t sz, size_t n, void *user)
{
	sink_t *k = user;
	size_t add = sz * n;
	uint8_t *nb;
	if (k->have + add > k->max)
		return 0;
	nb = realloc(k->buf, k->have + add + 1);
	if (!nb)
		return 0;
	k->buf = nb;
	memcpy(k->buf + k->have, p, add);
	k->have += add;
	return add;
}

static size_t ignore(char *p, size_t sz, size_t n, void *user) { (void)p; (void)user; return sz * n; }

int abox_net_available(void) { return 1; }

static int request(const char *url, const char *body, uint8_t **data, size_t *size, size_t max)
{
	CURL *h;
	struct curl_slist *hdr = NULL;
	sink_t k = { NULL, 0, max };
	long status = 0;
	int result = -1;

	if (!https_only(url) || !(h = curl_easy_init()))
		return -1;
	curl_easy_setopt(h, CURLOPT_URL, url);
	curl_easy_setopt(h, CURLOPT_USERAGENT, ABOX_USER_AGENT);
	curl_easy_setopt(h, CURLOPT_PROTOCOLS_STR, "https");
	curl_easy_setopt(h, CURLOPT_REDIR_PROTOCOLS_STR, "https");
	curl_easy_setopt(h, CURLOPT_FOLLOWLOCATION, 1L);
	curl_easy_setopt(h, CURLOPT_MAXREDIRS, 5L);
	curl_easy_setopt(h, CURLOPT_TIMEOUT_MS, (long)ABOX_NET_TIMEOUT_MS * 2);
	curl_easy_setopt(h, CURLOPT_NOSIGNAL, 1L);
	if (body)
	{
		hdr = curl_slist_append(hdr, "Content-Type: application/json");
		curl_easy_setopt(h, CURLOPT_HTTPHEADER, hdr);
		curl_easy_setopt(h, CURLOPT_POSTFIELDS, body);
		curl_easy_setopt(h, CURLOPT_WRITEFUNCTION, ignore);
	}
	else
	{
		curl_easy_setopt(h, CURLOPT_WRITEFUNCTION, on_data);
		curl_easy_setopt(h, CURLOPT_WRITEDATA, &k);
	}
	if (curl_easy_perform(h) == CURLE_OK && curl_easy_getinfo(h, CURLINFO_RESPONSE_CODE, &status) == CURLE_OK)
	{
		if (body)
			result = (int)status;
		else if (status == 200)
		{
			*data = k.buf ? k.buf : malloc(1);
			*size = k.have;
			k.buf = NULL;
			result = 0;
		}
	}
	free(k.buf);
	curl_slist_free_all(hdr);
	curl_easy_cleanup(h);
	return result;
}

#else
int abox_net_available(void) { return 0; }
static int request(const char *url, const char *body, uint8_t **data, size_t *size, size_t max)
{
	(void)https_only(url); (void)body; (void)data; (void)size; (void)max;
	return -1;
}
#endif

int abox_http_get(const char *url, uint8_t **data, size_t *size, size_t max)
{
	*data = NULL;
	*size = 0;
	return request(url, NULL, data, size, max);
}

int abox_http_post_json(const char *url, const char *json)
{
	return json ? request(url, json, NULL, NULL, 0) : -1;
}
