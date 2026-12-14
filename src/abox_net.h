/*Archimedes' Box - minimal HTTPS client (WinHTTP on Windows, libcurl elsewhere)

  Privacy: requests carry no identifiers. The only header added is a plain
  User-Agent "ArchimedesBox" (no version) and, for posts, the content type.
  No cookies, no stored credentials, HTTPS only.*/
#ifndef ABOX_NET_H
#define ABOX_NET_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*1 if this build can make HTTPS requests*/
int abox_net_available(void);
/*Downloads url (https only) into a malloc'd buffer, refusing more than max
  bytes. Returns 0 on success (HTTP 200).*/
int abox_http_get(const char *url, uint8_t **data, size_t *size, size_t max);
/*Posts a JSON body. Returns the HTTP status, or -1 if no connection.*/
int abox_http_post_json(const char *url, const char *json);

#ifdef __cplusplus
}
#endif

#endif
