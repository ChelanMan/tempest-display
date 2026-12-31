#include "dim.h"
#include "manifest.h"
#include <stdio.h>
#include <string.h>
static int n, bad;
#define OK(x) do { n++; if (!(x)) { bad++; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
#define SHA "00112233445566778899aabbccddeeff00112233445566778899aabbccddeeff"
#define SIG "MEUCIQDabcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789+/abcdefghij="
int main(void)
{
    OK(version_cmp("0.3.1", "0.3.0") > 0); OK(version_cmp("0.10.0", "0.9.9") > 0); OK(version_cmp("1.0.0", "1.0.0") == 0); OK(version_cmp("0.2.9", "0.3.0") == -1);
    OK(version_cmp("0.3", "0.3.0") == -99); OK(version_cmp("0.3.1-rc1", "0.3.0") == -99); OK(version_cmp("v0.3.1", "0.3.0") == -99); OK(version_cmp("", "0.3.0") == -99); OK(version_cmp("0.3.1.", "0.3.0") == -99);
    manifest_t m; const char *g = "tempest-display 0.3.1 2623184 " SHA "\n" SIG "\n";
    OK(manifest_parse(g, &m)); OK(!strcmp(m.version, "0.3.1") && m.size == 2623184 && m.sha[0] == 0 && m.sha[1] == 0x11 && m.sha[31] == 0xff);
    OK(m.line == strlen("tempest-display 0.3.1 2623184 " SHA)); OK(m.sig_len == strlen(SIG) && !strncmp(m.sig, SIG, 10));
    const char *no[] = {"", "\n", "tempest-display\n", "<html>\n<body>", "other-thing 0.3.1 2623184 " SHA "\n" SIG, "tempest-display 0.3.1 99999999 " SHA "\n" SIG, "tempest-display 0.3.1 10 " SHA "\n" SIG,
        "tempest-display 0.3.1 -5 " SHA "\n" SIG, "tempest-display 0.3 2623184 " SHA "\n" SIG, "tempest-display 0.3.1 2623184 " SHA "0\n" SIG, "tempest-display 0.3.1 2623184 0011\n" SIG,
        "tempest-display 0.3.1 2623184 " SHA "\n", "tempest-display 0.3.1 2623184 " SHA "\nshort\n", "tempest-display 0.3.1 2623184 " SHA, "tempest-display 111111111111111111111.3.1 2623184 " SHA "\n" SIG,
        "tempest-display 0.3.1  2623184 " SHA "\n" SIG, "tempest-display 0.3.1 2623184 ZZ112233445566778899aabbccddeeff00112233445566778899aabbccddeeff\n" SIG};
    for (unsigned i = 0; i < sizeof no / sizeof *no; i++) { n++; if (manifest_parse(no[i], &m)) { bad++; printf("FAIL accepted: %.60s\n", no[i]); } }

    ui_prefs_t p = UI_PREFS_DEFAULT;
    OK(p.bright == 80 && p.night == 30 && p.dim && p.update);
    OK(dim_target(&p, 0, 0, 0) == 80); OK(dim_target(&p, 1, 0, 0) == 30); OK(dim_target(&p, .5f, 0, 0) == 55 || dim_target(&p, .5f, 0, 0) == 54); OK(dim_target(&p, -1, 0, 0) == 80);
    OK(dim_target(&p, 1, 1, 0) == 80); OK(dim_target(&p, 1, 0, 1) == 80);
    p.night = 95; OK(dim_target(&p, 1, 0, 0) == 80); p.night = 30; p.dim = 0; OK(dim_target(&p, 1, 0, 0) == 80);
    p.dim = 1; p.bright = 20; OK(dim_target(&p, 1, 0, 0) == 20);
    int b = 80, k = 0; while (b != 30 && k < 99) { int c = dim_step(b, 30); OK(c < b); b = c; k++; } OK(b == 30); OK(dim_step(30, 80) == 80);
    printf("updates and dimming: %d checks, %d failed\n", n, bad);
    return bad != 0;
}
