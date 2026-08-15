#include "core/util/panic.h"

#include <cstdio>
#include <cstdlib>

namespace pump {

void panic(const char* what) noexcept {
    // stderr only — core still owns no files and no devices.
    std::fputs("FATAL: ", stderr);
    std::fputs(what != nullptr ? what : "(no detail)", stderr);
    std::fputc('\n', stderr);
    std::abort();
}

} // namespace pump
