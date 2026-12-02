// daemon/cfg.c
#include "cfg.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

static char  keys[256][64];
static char  vals[256][256];
static int   nkeys = 0;

static char *trim(char *s)
{
    while (*s && isspace((unsigned char)*s)) s++;
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1])) *--e = 0;
    return s;
}

int cfg_load(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    char line[512];
    while (fgets(line, sizeof(line), f) && nkeys < 256) {
        char *p = strchr(line, '#');
        if (p) *p = 0;
        p = strchr(line, '=');
        if (!p) continue;
        *p = 0;
        char *k = trim(line), *v = trim(p + 1);
        if (!*k) continue;
        snprintf(keys[nkeys], sizeof(keys[0]), "%s", k);
        snprintf(vals[nkeys], sizeof(vals[0]), "%s", v);
        nkeys++;
    }
    fclose(f);
    return 0;
}

static const char *lookup(const char *key)
{
    for (int i = 0; i < nkeys; i++)
        if (strcmp(keys[i], key) == 0) return vals[i];
    return NULL;
}

int cfg_has(const char *key) { return lookup(key) != NULL; }

uint64_t cfg_u64(const char *key, uint64_t def)
{
    const char *v = lookup(key);
    if (!v) return def;
    return strtoull(v, NULL, 0);
}

int64_t cfg_i64(const char *key, int64_t def)
{
    const char *v = lookup(key);
    if (!v) return def;
    return strtoll(v, NULL, 0);
}

const char *cfg_str(const char *key, const char *def)
{
    const char *v = lookup(key);
    return v ? v : def;
}

void cfg_dump(void)
{
    for (int i = 0; i < nkeys; i++)
        fprintf(stderr, "[cfg] %s = %s\n", keys[i], vals[i]);
}
