extern void *memcpy(void *, const void *, unsigned);
extern void *memset(void *, int, unsigned);
void __aeabi_memcpy(void *dst, const void *src, unsigned n) { memcpy(dst, src, n); }
void __aeabi_memclr(void *dst, unsigned n) { memset(dst, 0, n); }
