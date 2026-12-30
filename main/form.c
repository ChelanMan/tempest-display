#include "form.h"
#include <ctype.h>
#include <string.h>

static int hex(char c) { return c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; }
bool form_get(const char *b, const char *key, char *out, size_t n)
{
    size_t k = strlen(key), i = 0;
    out[0] = 0;
    for (const char *p = b; p && *p; p = strchr(p, '&') ? strchr(p, '&') + 1 : NULL) {
        if (strncmp(p, key, k) || p[k] != '=') continue;
        for (p += k + 1; *p && *p != '&'; p++) {
            char c = *p == '+' ? ' ' : *p;
            if (*p == '%') {
                int a = hex(p[1]), d = a < 0 ? -1 : hex(p[2]);
                if (d < 0) { out[0] = 0; return false; }
                c = a * 16 + d;
                p += 2;
            }
            if (!c || i + 1 >= n) { out[0] = 0; return false; }
            out[i++] = c;
        }
        out[i] = 0;
        return true;
    }
    return false;
}
void form_trim(char *s)
{
    size_t a = 0, n = strlen(s);
    while (n && isspace((unsigned char)s[n - 1])) n--;
    while (a < n && isspace((unsigned char)s[a])) a++;
    memmove(s, s + a, n - a);
    s[n - a] = 0;
}
bool form_token_ok(const char *s)
{
    for (; *s; s++) if (!isalnum((unsigned char)*s) && *s != '-' && *s != '_') return false;
    return true;
}
size_t form_html(const char *in, char *out, size_t n)
{
    size_t o = 0;
    for (; *in; in++) {
        const char *r = *in == '&' ? "&amp;" : *in == '<' ? "&lt;" : *in == '>' ? "&gt;" : *in == '"' ? "&quot;" : *in == '\'' ? "&#39;" : NULL;
        size_t l = r ? strlen(r) : 1;
        if (o + l + 1 > n) break;
        if (r) memcpy(out + o, r, l); else out[o] = *in;
        o += l;
    }
    out[o] = 0;
    return o;
}
