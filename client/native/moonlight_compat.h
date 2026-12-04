#ifndef XPERIA_MOONLIGHT_COMPAT_H
#define XPERIA_MOONLIGHT_COMPAT_H
#include <stddef.h>
#include <stdint.h>
#ifndef SIZE_MAX
#define SIZE_MAX ((size_t)-1)
#endif
#ifdef XPERIA_NANORS
int xperia_posix_memalign(void **output, size_t alignment, size_t size);
#define posix_memalign xperia_posix_memalign
#endif
#endif
