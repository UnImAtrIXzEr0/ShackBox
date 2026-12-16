/* The screen simulator: taken before every file of ours (-include). The C
 * library's string.h first, then our lib.c's names kept apart from it, as
 * the host tests do with -D (src/Makefile, test): here size_t is 64 bits
 * and lib.h's unsigned is 32, so the C library's declarations must be in
 * before the names change (all of lib.h's, as strchr is a macro in C23). */
#ifndef SIM_PRE_H
#define SIM_PRE_H

#include <string.h>

#define memset  lib_memset
#define memcpy  lib_memcpy
#define memmove lib_memmove
#define memcmp  lib_memcmp
#define strlen  lib_strlen
#define strcmp  lib_strcmp
#define strncmp lib_strncmp
#define strcpy  lib_strcpy
#undef strchr                           /* C23: a macro */
#define strchr  lib_strchr

#include "lib.h"                        /* their declarations, for every file */

#endif
