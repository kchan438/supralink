/* Clang uses ARM EABI helpers for aligned aggregates. The QNX runtime
 * exposes the underlying C operations. */
extern void *memcpy(void*,const void*,unsigned);
extern void *memset(void*,int,unsigned);
void __aeabi_memcpy4(void *d,const void *s,unsigned n) { memcpy(d,s,n); }
void __aeabi_memcpy8(void *d,const void *s,unsigned n) { memcpy(d,s,n); }
void __aeabi_memclr8(void *d,unsigned n) { memset(d,0,n); }
void __aeabi_memclr4(void *d,unsigned n) { memset(d,0,n); }
