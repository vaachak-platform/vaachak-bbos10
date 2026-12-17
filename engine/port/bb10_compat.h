// Forced-included into every engine C++ file when cross-compiling for BB10.
//
// The BB10 NDK's C headers are Dinkumware-style: in C++ they declare some C99
// types and functions inside namespace std only, and GCC 9's libstdc++ (built
// for this target) does not detect several C99/C11 library functions that the
// QNX libc does export (checked with nm on libc.so). This header bridges both
// gaps so the unmodified sticky sources compile.
#pragma once
#ifdef __cplusplus

// Pull in QNX's own <stdlib.h> before libstdc++'s <cstdlib> sees it, so the
// C99 names QNX declares only inside namespace std can be lifted to global
// scope first. _GLIBCXX_INCLUDE_NEXT_C_HEADERS makes libstdc++'s stdlib.h
// wrapper forward straight to the C library header.
#define _GLIBCXX_INCLUDE_NEXT_C_HEADERS
#include <stdlib.h>
#undef _GLIBCXX_INCLUDE_NEXT_C_HEADERS

using std::lldiv_t;
using std::strtold;
extern "C" {
void _Exit(int);
long long llabs(long long);
std::lldiv_t lldiv(long long, long long);
long long strtoll(const char*, char**, int);
unsigned long long strtoull(const char*, char**, int);
long long atoll(const char*);
size_t strnlen(const char*, size_t);
int posix_memalign(void**, size_t, size_t);
}

#include <malloc.h>
#include <string.h>
#include <sys/time.h>
#include <unistd.h>

#include <cstddef>

namespace std {
// C11 aligned_alloc is missing from this libc; posix_memalign is present.
// Memory obtained here is released with free(), as aligned_alloc requires.
inline void* aligned_alloc(size_t alignment, size_t size) {
  void* p = nullptr;
  if (alignment < sizeof(void*)) alignment = sizeof(void*);
  return posix_memalign(&p, alignment, size) == 0 ? p : nullptr;
}
}  // namespace std

// QNX's <unistd.h> declares `unsigned delay(unsigned)`, which makes calls to
// the Arduino shim's `delay(unsigned long)` ambiguous. Rename the Arduino one;
// <unistd.h> is already included above, so its declaration is unaffected.
#define delay vaachak_arduino_delay

#endif  // __cplusplus
