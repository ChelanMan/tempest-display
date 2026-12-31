#include "manifest.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static bool ver(const char *s, long v[3])
{
    for (int i = 0; i < 3; i++) {
        char *e;
        if (!isdigit((unsigned char)*s)) return false;
        v[i] = strtol(s, &e, 10);
        if (e - s > 5 || *e != (i < 2 ? '.' : 0)) return false;
        s = e + 1;
    }
    return true;
}
int version_cmp(const char *a, const char *b)
{
    long x[3], y[3];
    if (!ver(a, x) || !ver(b, y)) return -99;
    for (int i = 0; i < 3; i++) if (x[i] != y[i]) return x[i] < y[i] ? -1 : 1;
    return 0;
}
static int hex(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; }
bool manifest_parse(const char *t, manifest_t *m)
{
    static const char NAME[] = "tempest-display ";
    memset(m, 0, sizeof *m);
    const char *nl = strchr(t, '\n'), *p = t + sizeof NAME - 1, *q;
    if (!nl || strncmp(t, NAME, sizeof NAME - 1)) return false;
    m->line = nl - t;
    q = memchr(p, ' ', nl - p);
    if (!q || q - p >= (int)sizeof m->version) return false;
    memcpy(m->version, p, q - p);
    if (version_cmp(m->version, m->version)) return false;
    char *e;
    if (!isdigit((unsigned char)q[1])) return false;
    unsigned long n = strtoul(q + 1, &e, 10);
    if (*e != ' ' || n < 65536 || n > 6 * 1024 * 1024 || nl - e != 65) return false;
    m->size = n;
    for (int i = 0; i < 32; i++) {
        int a = hex(e[1 + 2 * i]), b = hex(e[2 + 2 * i]);
        if (a < 0 || b < 0) return false;
        m->sha[i] = a * 16 + b;
    }
    m->sig = nl + 1;
    m->sig_len = strcspn(m->sig, "\r\n");
    return m->sig_len >= 64 && m->sig_len <= 128;
}
