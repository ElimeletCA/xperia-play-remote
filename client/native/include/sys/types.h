#ifndef XPERIA_LEGACY_SYS_TYPES_H
#define XPERIA_LEGACY_SYS_TYPES_H
/* Only off_t is needed by the API 9 public Android headers used here.
 * ARM EABI on Gingerbread uses a signed 32-bit off_t. */
#include <stddef.h>
typedef long off_t;
#endif
