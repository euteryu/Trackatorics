#pragma once
// Portable fatal-error guard for programming errors in shared core code.
//
// Desktop builds compile with exceptions enabled and keep the historical
// throwing behaviour (unit tests assert on the exception types). The NDS
// build compiles with -fno-exceptions, where `throw` doesn't compile at
// all — there we print and abort instead. Dispatch is driven purely by the
// compiler's __EXCEPTIONS macro, so no build-system defines are needed.

#include <cstdio>
#include <cstdlib>

#if defined(__EXCEPTIONS)
#include <stdexcept>
#define LINIE2_PANIC(ExType, msg) throw ExType(msg)
#else
#define LINIE2_PANIC(ExType, msg)                                  \
    do {                                                           \
        std::fprintf(stderr, "panic (%s): %s\n", #ExType, (msg));  \
        std::abort();                                              \
    } while (0)
#endif
