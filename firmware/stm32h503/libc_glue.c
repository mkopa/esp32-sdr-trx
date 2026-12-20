/*
 * Minimal C runtime hook for the ST startup file, which calls __libc_init_array() before main().
 * No C library is linked (compiler-rt provides memset, division helpers). This runs the
 * constructors in .preinit_array, .init_array, so any static C++-style initialiser would
 * still run. The firmware itself has no static constructors.
 */
#include <stddef.h>

typedef void (*init_fn)(void);

extern init_fn __preinit_array_start[];
extern init_fn __preinit_array_end[];
extern init_fn __init_array_start[];
extern init_fn __init_array_end[];

void __libc_init_array(void)
{
    for (init_fn *f = __preinit_array_start; f < __preinit_array_end; f++) {
        (*f)();
    }
    for (init_fn *f = __init_array_start; f < __init_array_end; f++) {
        (*f)();
    }
}
