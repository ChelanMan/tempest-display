// The small signed file that announces a release. Pure text handling, tested on a computer.
// Line 1: "tempest-display 0.3.1 2623184 <sha256 of the firmware in hex>"   Line 2: signature of line 1, base64
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef struct { char version[16]; uint32_t size; uint8_t sha[32]; size_t line; const char *sig; size_t sig_len; } manifest_t; // line: length of what was signed
bool manifest_parse(const char *text, manifest_t *m);
int version_cmp(const char *a, const char *b);   // <0, 0, >0 like strcmp, by number; -99 if either isn't x.y.z
