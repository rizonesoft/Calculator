/* Small string helpers; the engine uses no C library. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

size_t txt_len(const char *s);
bool txt_eq(const char *a, const char *b);
/* Copy and append never overrun cap and always end with a zero. */
void txt_set(char *dst, size_t cap, const char *src);
void txt_cat(char *dst, size_t cap, const char *src);
void txt_cat_char(char *dst, size_t cap, char c);
/* Writes a decimal integer; returns the length. */
size_t txt_from_u64(char *dst, size_t cap, uint64_t value);
