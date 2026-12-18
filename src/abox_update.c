/*Archimedes' Box - signed game database updates. See abox_update.h.*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "abox.h"
#include "abox_net.h"
#include "abox_update.h"
#include "thirdparty/cjson/cJSON.h"
#include "thirdparty/monocypher/monocypher-ed25519.h"

/*Public keys whose signatures are trusted. To rotate, add the new key here,
  release, start signing with it, then remove the old one.*/
static const uint8_t trusted_keys[][32] = {
	{0xe3,0xcb,0xa1,0x0b,0x37,0x1e,0x0d,0x84,0x54,0x97,0x29,0x77,0x85,0x6b,0xa3,0x28,
	 0x07,0x63,0x71,0xe9,0x75,0x1f,0x23,0xae,0x59,0xd5,0x43,0x0e,0x2f,0xfb,0xae,0xb3},
};

int abox_gamedb_verify(const uint8_t *data, size_t size, const uint8_t *sig, size_t sig_size)
{
	size_t k;
	if (!data || !sig || sig_size != 64)
		return -1;
	for (k = 0; k < sizeof(trusted_keys) / sizeof(trusted_keys[0]); k++)
		if (crypto_ed25519_check(sig, trusted_keys[k], data, size) == 0)
			return 0;
	return -1;
}

long abox_gamedb_release_of(const uint8_t *data, size_t size)
{
	cJSON *root;
	const cJSON *rel, *games;
	char *text;
	long r = 0;

	if (!data || !size || size > ABOX_GAMEDB_MAX_SIZE || !(text = malloc(size + 1)))
		return 0;
	memcpy(text, data, size);
	text[size] = 0;
	root = cJSON_Parse(text);
	free(text);
	if (!root)
		return 0;
	rel = cJSON_GetObjectItemCaseSensitive(root, "release");
	games = cJSON_GetObjectItemCaseSensitive(root, "games");
	if (cJSON_IsNumber(rel) && cJSON_IsArray(games) && rel->valuedouble >= 1 && rel->valuedouble < 1e9)
		r = (long)rel->valuedouble;
	cJSON_Delete(root);
	return r;
}

static int read_file(const char *path, uint8_t **data, size_t *size, size_t max)
{
	FILE *f = fopen(path, "rb");
	long len;
	*data = NULL;
	if (!f)
		return -1;
	if (fseek(f, 0, SEEK_END) || (len = ftell(f)) < 0 || (size_t)len > max || fseek(f, 0, SEEK_SET) ||
	    !(*data = malloc((size_t)len + 1)) || fread(*data, 1, (size_t)len, f) != (size_t)len)
	{
		free(*data);
		*data = NULL;
		fclose(f);
		return -1;
	}
	fclose(f);
	*size = (size_t)len;
	return 0;
}

static int write_file(const char *path, const uint8_t *data, size_t size)
{
	char tmp[ABOX_PATH_MAX];
	FILE *f;
	if (snprintf(tmp, sizeof(tmp), "%s.new", path) >= (int)sizeof(tmp))
		return -1;
	f = fopen(tmp, "wb");
	if (!f)
		return -1;
	if (fwrite(data, 1, size, f) != size)
	{
		fclose(f);
		remove(tmp);
		return -1;
	}
	if (fclose(f))
	{
		remove(tmp);
		return -1;
	}
	remove(path);
	return rename(tmp, path);
}

static void cache_path(char *out, size_t size, const char *name)
{
	char rel[64];
	if (snprintf(rel, sizeof(rel), "gamedb-cache%c%s", ABOX_SEP, name) >= (int)sizeof(rel))
		rel[0] = 0;
	abox_user_path(out, size, rel);
}

/*path + ".sig"; "" if it doesn't fit*/
static void sig_of(const char *path, char *out, size_t size)
{
	if (snprintf(out, size, "%s.sig", path) >= (int)size)
		out[0] = 0;
}

/*Release of a cached copy, or 0 if it's missing or its signature doesn't check*/
static long cached_release(const char *name)
{
	char path[ABOX_PATH_MAX], sig_path[ABOX_PATH_MAX];
	uint8_t *data = NULL, *sig = NULL;
	size_t size = 0, sig_size = 0;
	long r = 0;

	cache_path(path, sizeof(path), name);
	sig_of(path, sig_path, sizeof(sig_path));
	if (!read_file(path, &data, &size, ABOX_GAMEDB_MAX_SIZE) && !read_file(sig_path, &sig, &sig_size, 64) &&
	    !abox_gamedb_verify(data, size, sig, sig_size))
		r = abox_gamedb_release_of(data, size);
	free(data);
	free(sig);
	return r;
}

static long shipped_release(const char *program_dir, char *path, size_t size)
{
	uint8_t *data;
	size_t len;
	long r = 0;
	if (snprintf(path, size, "%sgamedb%carchimedes-games.json", program_dir, ABOX_SEP) >= (int)size)
		path[0] = 0;
	if (!read_file(path, &data, &len, ABOX_GAMEDB_MAX_SIZE))
	{
		r = abox_gamedb_release_of(data, len);
		free(data);
	}
	return r;
}

long abox_gamedb_pick(const char *program_dir, char *path, size_t size)
{
	long best = shipped_release(program_dir, path, size), r;
	if ((r = cached_release("archimedes-games.json")) > best)
	{
		cache_path(path, size, "archimedes-games.json");
		best = r;
	}
	else if ((r = cached_release("previous.json")) > best)
	{
		cache_path(path, size, "previous.json");
		best = r;
	}
	return best;
}

static int checked_recently(void)
{
	char path[ABOX_PATH_MAX];
	FILE *f;
	long long when = 0;
	cache_path(path, sizeof(path), "last-check");
	f = fopen(path, "rt");
	if (!f)
		return 0;
	if (fscanf(f, "%lld", &when) != 1)
		when = 0;
	fclose(f);
	/*every launch, but not again within five minutes (front ends start the
	  program once per game)*/
	return when > 0 && (long long)time(NULL) - when < 5 * 60 && (long long)time(NULL) >= when;
}

static void note_checked(void)
{
	char path[ABOX_PATH_MAX];
	FILE *f;
	cache_path(path, sizeof(path), "last-check");
	f = fopen(path, "wt");
	if (f)
	{
		fprintf(f, "%lld\n", (long long)time(NULL));
		fclose(f);
	}
}

int abox_gamedb_update_with(const char *program_dir, int force, abox_fetch_fn fetch)
{
	char dir[ABOX_PATH_MAX], cur[ABOX_PATH_MAX], prev[ABOX_PATH_MAX], path[ABOX_PATH_MAX];
	uint8_t *data = NULL, *sig = NULL, *old = NULL;
	size_t size = 0, sig_size = 0, old_size = 0;
	long have, release;
	int result = -1;

	if (!force && checked_recently())
		return 0;
	abox_user_path(dir, sizeof(dir), "gamedb-cache");
	if (abox_mkdir_p(dir))
		return -1;
	note_checked();
	have = abox_gamedb_pick(program_dir, path, sizeof(path));
	/*The 64-byte signature first: the same one as last time means the same
	  database, so the 7MB file isn't downloaded again*/
	if (fetch(ABOX_GAMEDB_URL ".sig", &sig, &sig_size, 64))
		goto done;
	{
		uint8_t *last = NULL;
		size_t last_size = 0;
		char last_path[ABOX_PATH_MAX];
		cache_path(last_path, sizeof(last_path), "last-seen.sig");
		if (!force && !read_file(last_path, &last, &last_size, 64) && last_size == sig_size && !memcmp(last, sig, sig_size))
		{
			free(last);
			result = 0;
			goto done;
		}
		free(last);
	}
	if (fetch(ABOX_GAMEDB_URL, &data, &size, ABOX_GAMEDB_MAX_SIZE))
		goto done;
	if (abox_gamedb_verify(data, size, sig, sig_size))
		goto done; /*not signed by us: ignore it*/
	release = abox_gamedb_release_of(data, size);
	{
		char last_path[ABOX_PATH_MAX];
		cache_path(last_path, sizeof(last_path), "last-seen.sig");
		write_file(last_path, sig, sig_size); /*checked: no need to fetch it again*/
	}
	if (release <= have)
	{
		result = 0; /*nothing newer (also refuses an older file being replayed)*/
		goto done;
	}
	cache_path(cur, sizeof(cur), "archimedes-games.json");
	cache_path(prev, sizeof(prev), "previous.json");
	/*Keep the copy we have now as the previous one*/
	if (cached_release("archimedes-games.json") > 0)
	{
		uint8_t *old_sig = NULL;
		size_t old_sig_size = 0;
		char a[ABOX_PATH_MAX], b[ABOX_PATH_MAX];
		sig_of(cur, a, sizeof(a));
		sig_of(prev, b, sizeof(b));
		if (!read_file(cur, &old, &old_size, ABOX_GAMEDB_MAX_SIZE) && !read_file(a, &old_sig, &old_sig_size, 64))
		{
			write_file(prev, old, old_size);
			write_file(b, old_sig, old_sig_size);
		}
		free(old_sig);
	}
	sig_of(cur, path, sizeof(path));
	/*Write the signature last-but-one so a half-written pair never verifies*/
	if (write_file(cur, data, size) || write_file(path, sig, sig_size))
		goto done;
	result = cached_release("archimedes-games.json") == release ? 1 : -1;
done:
	free(data);
	free(sig);
	free(old);
	return result;
}

int abox_gamedb_update(const char *program_dir, int force)
{
	if (!abox_net_available())
		return -1;
	return abox_gamedb_update_with(program_dir, force, abox_http_get);
}

/* ------------------------------------------------------- program updates */

volatile long abox_program_update_found = 0;

static long build_number_of(const uint8_t *data, size_t size)
{
	char text[64];
	size_t n = size < sizeof(text) - 1 ? size : sizeof(text) - 1;
	long v;
	if (!data || !n)
		return 0;
	memcpy(text, data, n);
	text[n] = 0;
	if (sscanf(text, "%ld", &v) != 1 || v <= 0)
		return 0;
	return v;
}

long abox_program_build(const char *program_dir)
{
	char path[ABOX_PATH_MAX];
	uint8_t *data = NULL;
	size_t size = 0;
	long v;
	if (snprintf(path, sizeof(path), "%s%cbuild.txt", program_dir, ABOX_SEP) >= (int)sizeof(path))
		return 0;
	if (read_file(path, &data, &size, 256))
		return 0;
	v = build_number_of(data, size);
	free(data);
	return v;
}

int abox_program_nightly(const char *program_dir)
{
	char path[ABOX_PATH_MAX];
	uint8_t *data = NULL;
	size_t size = 0;
	int nightly = 0;
	if (snprintf(path, sizeof(path), "%s%cbuild.txt", program_dir, ABOX_SEP) >= (int)sizeof(path))
		return 0;
	if (read_file(path, &data, &size, 256))
		return 0;
	{
		char text[257];
		memcpy(text, data, size);
		text[size] = 0;
		nightly = strstr(text, "nightly") != NULL;
	}
	free(data);
	return nightly;
}

const char *abox_program_page_url(const char *program_dir)
{
	return abox_program_nightly(program_dir) ? ABOX_NIGHTLY_PAGE_URL : ABOX_PROGRAM_PAGE_URL;
}

static long seen_build(void)
{
	char path[ABOX_PATH_MAX];
	uint8_t *data = NULL;
	size_t size = 0;
	long v;
	cache_path(path, sizeof(path), "program-update-seen");
	if (read_file(path, &data, &size, 256))
		return 0;
	v = build_number_of(data, size);
	free(data);
	return v;
}

void abox_program_update_seen(long build)
{
	char path[ABOX_PATH_MAX], text[32], dir[ABOX_PATH_MAX];
	abox_user_path(dir, sizeof(dir), "gamedb-cache");
	abox_mkdir_p(dir);
	cache_path(path, sizeof(path), "program-update-seen");
	snprintf(text, sizeof(text), "%ld\n", build);
	write_file(path, (const uint8_t *)text, strlen(text));
}

long abox_program_update_check_with(const char *program_dir, abox_fetch_fn fetch)
{
	long mine = abox_program_build(program_dir), latest;
	uint8_t *data = NULL;
	size_t size = 0;
	if (mine <= 0)
		return 0; /*built at home: nothing to compare with*/
	if (fetch(abox_program_nightly(program_dir) ? ABOX_NIGHTLY_BUILD_URL : ABOX_PROGRAM_BUILD_URL, &data, &size, 256))
		return 0;
	latest = build_number_of(data, size);
	free(data);
	if (latest <= mine || latest <= seen_build())
		return 0;
	return latest;
}

long abox_program_update_check(const char *program_dir)
{
	if (!abox_net_available())
		return 0;
	return abox_program_update_check_with(program_dir, abox_http_get);
}
