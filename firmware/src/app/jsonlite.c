#include "jsonlite.h"
#include <string.h>

static const char *find_key(const char *json, const char *key)
{
    char pat[64];
    int n = 0;
    pat[n++] = '"';
    for (const char *p = key; *p && n < 60; p++) pat[n++] = *p;
    pat[n++] = '"';
    pat[n++] = ':';
    pat[n] = 0;
    return strstr(json, pat);
}

int json_int(const char *json, const char *key, int *out)
{
    const char *p = find_key(json, key);
    if (!p) return 0;
    p = strchr(p, ':');
    if (!p) return 0;
    p++;
    while (*p == ' ') p++;
    int neg = 0;
    if (*p == '-') { neg = 1; p++; }
    if (*p < '0' || *p > '9') return 0;
    long v = 0;
    while (*p >= '0' && *p <= '9') {
        v = v * 10 + (*p - '0');
        p++;
    }
    if (out) *out = (int)(neg ? -v : v);
    return 1;
}

int json_str(const char *json, const char *key, char *out, int cap)
{
    const char *p = find_key(json, key);
    if (!p) return -1;
    p = strchr(p, ':');
    if (!p) return -1;
    p++;
    while (*p == ' ') p++;
    if (*p != '"') return -1;
    p++;
    int n = 0;
    while (*p && *p != '"' && n < cap - 1) {
        out[n++] = *p++;
    }
    out[n] = 0;
    return n;
}
