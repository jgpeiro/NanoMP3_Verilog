#include "lib.h"
#include "hal/hw.h"
#include "hal/uart.h"

void *memcpy(void *d, const void *s, size_t n)
{
    uint8_t *dp = d; const uint8_t *sp = s;
    if ((((uintptr_t)dp | (uintptr_t)sp) & 3) == 0) {
        while (n >= 4) { *(uint32_t *)dp = *(const uint32_t *)sp; dp += 4; sp += 4; n -= 4; }
    }
    while (n--) *dp++ = *sp++;
    return d;
}
void *memmove(void *d, const void *s, size_t n)
{
    uint8_t *dp = d; const uint8_t *sp = s;
    if (dp <= sp || dp >= sp + n) return memcpy(d, s, n);
    while (n--) dp[n] = sp[n];
    return d;
}
void *memset(void *d, int c, size_t n) { uint8_t *p = d; while (n--) *p++ = (uint8_t)c; return d; }
int memcmp(const void *a, const void *b, size_t n)
{
    const uint8_t *x = a, *y = b;
    for (; n; n--, x++, y++) if (*x != *y) return *x - *y;
    return 0;
}
size_t strlen(const char *s) { size_t n = 0; while (s[n]) n++; return n; }
int strcmp(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return (uint8_t)*a - (uint8_t)*b; }
int strncmp(const char *a, const char *b, size_t n)
{
    for (; n; n--, a++, b++) { if (*a != *b || !*a) return (uint8_t)*a - (uint8_t)*b; }
    return 0;
}
static int lc(int c) { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }
int strcasecmp(const char *a, const char *b)
{
    while (*a && lc(*a) == lc(*b)) { a++; b++; }
    return lc((uint8_t)*a) - lc((uint8_t)*b);
}
char *strcpy(char *d, const char *s) { char *r = d; while ((*d++ = *s++)) continue; return r; }
char *strncpy(char *d, const char *s, size_t n)
{
    size_t i = 0;
    for (; i + 1 < n && s[i]; i++) d[i] = s[i];
    if (n) d[i] = 0;
    return d;
}
char *strchr(const char *s, int c) { for (; *s; s++) if (*s == c) return (char *)s; return c ? 0 : (char *)s; }
char *strrchr(const char *s, int c) { const char *r = 0; for (; *s; s++) if (*s == c) r = s; return (char *)r; }

long strtol_simple(const char *s, const char **end)
{
    long v = 0; int neg = 0, base = 10;
    while (*s == ' ') s++;
    if (*s == '-') { neg = 1; s++; } else if (*s == '+') s++;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) { base = 16; s += 2; }
    for (;; s++) {
        int d;
        if (*s >= '0' && *s <= '9') d = *s - '0';
        else if (base == 16 && lc(*s) >= 'a' && lc(*s) <= 'f') d = lc(*s) - 'a' + 10;
        else break;
        v = v * base + d;
    }
    if (end) *end = s;
    return neg ? -v : v;
}

/* printf subset: %d %u %x %X %s %c %%, flags '-' '0', width, 'l' ignored */
int vsnprintf(char *buf, size_t n, const char *f, va_list ap)
{
    size_t o = 0;
#define PUT(ch) do { if (o + 1 < n) buf[o] = (ch); o++; } while (0)
    for (; *f; f++) {
        if (*f != '%') { PUT(*f); continue; }
        f++;
        int left = 0, zero = 0, w = 0;
        if (*f == '-') { left = 1; f++; }
        if (*f == '0') { zero = 1; f++; }
        while (*f >= '0' && *f <= '9') w = w * 10 + (*f++ - '0');
        while (*f == 'l') f++;
        char tmp[12]; const char *s = tmp; int len = 0;
        switch (*f) {
        case 'd': case 'u': case 'x': case 'X': {
            uint32_t v = va_arg(ap, uint32_t); int neg = 0;
            if (*f == 'd' && (int32_t)v < 0) { neg = 1; v = -(int32_t)v; }
            unsigned b = (*f == 'x' || *f == 'X') ? 16 : 10;
            char *p = tmp + sizeof tmp; *--p = 0;
            do { unsigned d = v % b; *--p = d < 10 ? '0' + d : (*f == 'X' ? 'A' : 'a') + d - 10; v /= b; } while (v);
            if (neg) *--p = '-';
            s = p; len = strlen(p);
            if (neg && zero) { PUT('-'); s++; len--; w--; }
            break; }
        case 's': s = va_arg(ap, const char *); if (!s) s = "(null)"; len = strlen(s); zero = 0; break;
        case 'c': tmp[0] = (char)va_arg(ap, int); tmp[1] = 0; len = 1; break;
        case '%': tmp[0] = '%'; tmp[1] = 0; len = 1; break;
        default: tmp[0] = 0; len = 0; break;
        }
        if (!left) for (int i = len; i < w; i++) PUT(zero ? '0' : ' ');
        for (int i = 0; i < len; i++) PUT(s[i]);
        if (left) for (int i = len; i < w; i++) PUT(' ');
    }
    if (n) buf[o < n ? o : n - 1] = 0;
    return (int)o;
#undef PUT
}
int snprintf(char *buf, size_t n, const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt); int r = vsnprintf(buf, n, fmt, ap); va_end(ap); return r;
}
int printf(const char *fmt, ...)
{
    char b[160];
    va_list ap; va_start(ap, fmt); int r = vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    uart_puts(b);
    return r;
}

static uint32_t heap_top = HEAP;
void *sdram_alloc(uint32_t bytes)
{
    void *p = (void *)(uintptr_t)heap_top;
    heap_top += (bytes + 3) & ~3u;
    return p;
}

uint32_t muldiv(uint32_t a, uint32_t b, uint32_t c)
{
    uint64_t p = (uint64_t)a * b;
    uint32_t w[2] = { (uint32_t)(p >> 32), (uint32_t)p }, r = 0, q = 0;
    if (!c) return 0;
    for (int i = 0; i < 64; i++) {          /* restoring division of the 64-bit product */
        uint32_t top = r >> 31;
        r = (r << 1) | (w[i >> 5] >> 31);
        w[i >> 5] <<= 1;
        q <<= 1;
        if (top || r >= c) { r -= c; q |= 1; }
    }
    return q;
}

/* integer division for RV32IC + Zmmul (the CPU has a multiplier but no divider) */
static uint32_t udivmod(uint32_t n, uint32_t d, uint32_t *rem)
{
    uint32_t q = 0, r = 0;
    if (!d) { *rem = n; return ~0u; }
    if (n < d) { *rem = n; return 0; }
    int i = __builtin_clz(d) - __builtin_clz(n);
    d <<= i;
    r = n;
    for (; i >= 0; i--, d >>= 1) {
        q <<= 1;
        if (r >= d) { r -= d; q |= 1; }
    }
    *rem = r;
    return q;
}
uint32_t __udivsi3(uint32_t n, uint32_t d) { uint32_t r; return udivmod(n, d, &r); }
uint32_t __umodsi3(uint32_t n, uint32_t d) { uint32_t r; udivmod(n, d, &r); return r; }
int32_t __divsi3(int32_t n, int32_t d)
{
    uint32_t r, q = udivmod(n < 0 ? -(uint32_t)n : n, d < 0 ? -(uint32_t)d : d, &r);
    return (n < 0) != (d < 0) ? -(int32_t)q : (int32_t)q;
}
int32_t __modsi3(int32_t n, int32_t d)
{
    uint32_t r;
    udivmod(n < 0 ? -(uint32_t)n : n, d < 0 ? -(uint32_t)d : d, &r);
    return n < 0 ? -(int32_t)r : (int32_t)r;
}
