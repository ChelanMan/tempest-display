#include "form.h"
#include <stdio.h>
#include <string.h>
static int n, bad;
#define OK(x) do { n++; if (!(x)) { bad++; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
int main(void)
{
    char o[33], s[20];
    const char *b = "ssid=Home+IoT&other=&pass=a%26b%3Dc%25+%2B%C3%A9&token=ab-12&station=";
    OK(form_get(b, "ssid", o, sizeof o) && !strcmp(o, "Home IoT"));
    OK(form_get(b, "pass", o, sizeof o) && !strcmp(o, "a&b=c% +\xC3\xA9"));
    OK(form_get(b, "station", o, sizeof o) && !*o);
    OK(!form_get(b, "tok", o, sizeof o) && !form_get(b, "oken", o, sizeof o));
    OK(!form_get("a=%4", "a", o, sizeof o) && !form_get("a=%zz", "a", o, sizeof o) && !form_get("a=%", "a", o, sizeof o) && !form_get("a=x%00y", "a", o, sizeof o));
    OK(!form_get("a=123456789012345678901234567890123", "a", o, sizeof o) && !*o); // 33 characters: too long
    OK(form_get("a=12345678901234567890123456789012", "a", o, sizeof o) && strlen(o) == 32);
    OK(!form_get("", "a", o, sizeof o) && !form_get("a", "a", o, sizeof o));
    strcpy(s, " \tab c\r\n"); form_trim(s); OK(!strcmp(s, "ab c"));
    strcpy(s, "  "); form_trim(s); OK(!*s);
    OK(form_token_ok("3f2a-b_9") && form_token_ok("") && !form_token_ok("a b") && !form_token_ok("a&station_id=1"));
    form_html("<b>\"T&J's\"", o, sizeof o); OK(!strstr(o, "<b") && !strncmp(o, "&lt;b&gt;&quot;T&amp;J", 21));
    OK(form_html("&&&&&&&&&&&&", o, 12) == 10);
    printf("form: %d checks, %d failed\n", n, bad);
    return bad != 0;
}
