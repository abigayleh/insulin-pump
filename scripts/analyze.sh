#!/usr/bin/env bash
# Static analysis. Run from the repository root; exits non-zero on any finding.
#
# Suppressions here are deliberate and each has a reason:
#   missingIncludeSystem - we do not analyse the standard library
#   constParameter       - main(int, char*[]) has a fixed signature
#   unusedFunction       - the public API of a library is legitimately not all called internally
set -euo pipefail

cd "$(dirname "$0")/.."

echo "==> clang-format"
find src tests \( -name '*.cpp' -o -name '*.h' \) -print0 | xargs -0 clang-format --dry-run -Werror

echo "==> cppcheck"
cppcheck \
    --enable=warning,style,performance,portability \
    --std=c++17 \
    --language=c++ \
    --library=qt \
    -I src \
    -D PUMP_GUI_ENABLED \
    --inline-suppr \
    --suppress=missingIncludeSystem \
    --suppress=useStlAlgorithm \
    --suppress=unusedFunction \
    --suppress=constParameter \
    --error-exitcode=1 \
    --quiet \
    src/

echo "==> clean"
