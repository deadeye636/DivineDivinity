#include "patch.h"

#include <windows.h>
#include <cstring>

namespace {

constexpr uint8_t kCall = 0xE8, kJump = 0xE9;

bool matches(uint8_t kind, uintptr_t site, uintptr_t expected) {
    __try {
        return *reinterpret_cast<uint8_t *>(site) == kind && site + 5 + *reinterpret_cast<int32_t *>(site + 1) == expected;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool redirect(uint8_t kind, uintptr_t site, uintptr_t expected, void *target) {
    if (!matches(kind, site, expected)) return false;
    auto *code = reinterpret_cast<uint8_t *>(site);
    DWORD old;
    if (!VirtualProtect(code, 5, PAGE_EXECUTE_READWRITE, &old)) return false;
    const auto distance = static_cast<int32_t>(reinterpret_cast<uintptr_t>(target) - site - 5);
    memcpy(code + 1, &distance, 4);
    VirtualProtect(code, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), code, 5);
    return true;
}

} // namespace

bool callMatches(uintptr_t site, uintptr_t expected) { return matches(kCall, site, expected); }
bool redirectCall(uintptr_t site, uintptr_t expected, void *target) { return redirect(kCall, site, expected, target); }
bool jumpMatches(uintptr_t site, uintptr_t expected) { return matches(kJump, site, expected); }
bool redirectJump(uintptr_t site, uintptr_t expected, void *target) { return redirect(kJump, site, expected, target); }

bool replaceStart(uintptr_t function, const uint8_t *expected, int size, void *target) {
    auto *code = reinterpret_cast<uint8_t *>(function);
    DWORD old;
    if (size < 5 || !VirtualProtect(code, size, PAGE_EXECUTE_READWRITE, &old)) return false;
    const bool same = !memcmp(code, expected, size);
    if (same) {
        const auto distance = static_cast<int32_t>(reinterpret_cast<uintptr_t>(target) - function - 5);
        memset(code, 0x90, size);
        code[0] = 0xE9;
        memcpy(code + 1, &distance, 4);
    }
    VirtualProtect(code, size, old, &old);
    FlushInstructionCache(GetCurrentProcess(), code, size);
    return same;
}

bool writeCode(uintptr_t address, const void *bytes, int size) {
    auto *code = reinterpret_cast<void *>(address);
    DWORD old;
    if (!VirtualProtect(code, size, PAGE_EXECUTE_READWRITE, &old)) return false;
    memcpy(code, bytes, size);
    VirtualProtect(code, size, old, &old);
    FlushInstructionCache(GetCurrentProcess(), code, size);
    return true;
}

bool replaceSlot(uintptr_t slot, void *target) {
    DWORD old;
    if (!VirtualProtect(reinterpret_cast<void *>(slot), 4, PAGE_READWRITE, &old)) return false;
    *reinterpret_cast<uintptr_t *>(slot) = reinterpret_cast<uintptr_t>(target);
    VirtualProtect(reinterpret_cast<void *>(slot), 4, old, &old);
    return true;
}
