// Reading the phone's setup form. Pure text handling, tested on a computer.
#pragma once
#include <stdbool.h>
#include <stddef.h>
bool form_get(const char *body, const char *key, char *out, size_t n); // decoded value; false if missing or too long
void form_trim(char *s);
bool form_token_ok(const char *s);                                     // letters, digits, - and _ only
size_t form_html(const char *in, char *out, size_t n);                 // makes a network name safe to show on a page
