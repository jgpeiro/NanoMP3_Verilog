/* Small freestanding C library for the firmware. */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>

void *memcpy(void *d, const void *s, size_t n);
void *memmove(void *d, const void *s, size_t n);
void *memset(void *d, int c, size_t n);
int memcmp(const void *a, const void *b, size_t n);
size_t strlen(const char *s);
int strcmp(const char *a, const char *b);
int strncmp(const char *a, const char *b, size_t n);
char *strcpy(char *d, const char *s);
char *strncpy(char *d, const char *s, size_t n);
char *strchr(const char *s, int c);
char *strrchr(const char *s, int c);
int strcasecmp(const char *a, const char *b);
int vsnprintf(char *buf, size_t n, const char *fmt, va_list ap);
int snprintf(char *buf, size_t n, const char *fmt, ...);
int printf(const char *fmt, ...);
long strtol_simple(const char *s, const char **end);
void *sdram_alloc(uint32_t bytes);
uint32_t muldiv(uint32_t a, uint32_t b, uint32_t c);   /* a * b / c with a 64-bit product */
