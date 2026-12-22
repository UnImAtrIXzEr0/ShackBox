/* One translation unit for mbelib-neo's ambe3600x2400 decoder and encoder, so the
 * tables both include (static const in the _const.h headers) are kept once
 * in the image instead of twice. Built only with VOCODER_BACKEND=neo; see
 * docs/VOCODER_NEO.md. */
#include "../third_party/mbelib-neo/src/ambe/ambe3600x2400.c"
#include "../third_party/mbelib-neo/src/ambe/ambe3600x2400_enc.c"
