// Pass-through renderer plugin for Divine Divinity 1.0.0.62 (milestone 1).
//
// Installed in place of one slash<n>.dll, next to the renamed original (slash_original.dll). All four plugins share
// the same interface. Every call reaches the original renderer unchanged. In between, calls from div.exe to CSpriteContainer are counted, and the image pointers they
// carry are looked up in the game's image manager to learn which of them map back to a bank and index.
//
// Output, next to the DLL: trace_summary.txt, trace_images.csv, trace_frame_<n>.csv

#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace {

// Fixed addresses in div.exe 1.0.0.62; the image has no relocations.
constexpr uintptr_t kExeBegin = 0x400000, kExeEnd = 0x755000;
constexpr uintptr_t kGetImage = 0x4e9850;       // only used as a version check
constexpr uintptr_t kComposeEntry = 0x4e97e0;   // builds an image from layers, stdcall(entry)
constexpr uintptr_t kMergeImages = 0x559340;    // merges two images, cdecl, third argument: image **out
constexpr uintptr_t kImageManager = 0x658bd8;
constexpr uintptr_t kScreenWidth = 0x64d9b8, kScreenHeight = 0x64d9bc;

constexpr int kSlots = 0x118 / 4;
constexpr int kBanks = 16;
constexpr int kSummaryInterval = 200;   // frames
constexpr int kFrameDumpInterval = 600; // frames
constexpr int kMaxFrameDumps = 40;

using GetInfoFn = void *(__cdecl *)(int);
using StartFrameFn = int(__cdecl *)(int);
using EndFrameFn = int(__cdecl *)();

HMODULE g_self, g_original;
GetInfoFn g_getInfo;
StartFrameFn g_startFrame;
EndFrameFn g_endFrame;

struct ImageRef {
    int bank = -1, index = -1;
    bool composed = false;
};

struct SlotStats {
    uint64_t calls = 0, fromBank = 0, composed = 0, merged = 0, unknown = 0, none = 0;
    std::map<int, uint64_t> perBank;
    std::map<uint32_t, uint64_t> unknownCallers;
};

struct ImageUse {
    uint64_t draws = 0;
    int width = 0, height = 0;
    bool composed = false;
};

SlotStats g_stats[kSlots];
std::map<std::pair<int, int>, ImageUse> g_images;
std::unordered_map<uint32_t, ImageRef> g_byPointer;
std::unordered_map<uint32_t, int> g_unknownSince; // pointer -> frame of the last failed scan
std::unordered_map<uint32_t, uint32_t> g_composedEntries; // entry -> image it was given; entries get reused
std::unordered_set<uint32_t> g_merged;
uint64_t g_scans = 0;
int g_frame = 0, g_dumps = 0;
FILE *g_dump = nullptr;
bool g_supported = false;

uint32_t *g_vtable = nullptr;         // our copy, first slot
uint32_t g_originalVtable = 0;

std::string outputPath(const char *name) {
    char path[MAX_PATH];
    GetModuleFileNameA(g_self, path, MAX_PATH);
    std::string s(path);
    return s.substr(0, s.find_last_of('\\') + 1) + name;
}

// --- image manager lookup ---------------------------------------------------------------------------------------

uint32_t read(uint32_t address) { return *reinterpret_cast<uint32_t *>(address); }

// Number of entries of a bank and the entry at an index, mirroring the lookup in 0x4e9850.
uint32_t bankCount(uint32_t manager, int bank) {
    uint32_t cache = read(read(manager + 0x14) + bank * 4);
    return cache ? read(cache + 4) : read(read(manager + 4) + bank * 4);
}

uint32_t bankEntry(uint32_t manager, int bank, uint32_t index) {
    uint32_t cache = read(read(manager + 0x14) + bank * 4);
    if (cache) return read(read(cache) + read(cache + 8) * index + 0xc);
    return read(read(read(manager) + bank * 4) + index * 4);
}

bool matches(uint32_t pointer, int bank, uint32_t index, uint32_t *entry) {
    __try {
        uint32_t manager = read(kImageManager);
        if (!manager || index >= bankCount(manager, bank)) return false;
        *entry = bankEntry(manager, bank, index);
        return *entry && read(*entry + 8) == pointer;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool scanBank(uint32_t pointer, int bank, uint32_t *index, uint32_t *entry) {
    __try {
        uint32_t manager = read(kImageManager);
        if (!manager) return false;
        uint32_t count = bankCount(manager, bank);
        if (count > 200000) return false;
        for (uint32_t i = 0; i < count; ++i) {
            uint32_t e = bankEntry(manager, bank, i);
            if (e && read(e + 8) == pointer) {
                *index = i;
                *entry = e;
                return true;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return false;
}

bool findImage(uint32_t pointer, ImageRef *ref) {
    uint32_t entry = 0;
    auto known = g_byPointer.find(pointer);
    if (known != g_byPointer.end()) {
        // Memory gets reused, so a remembered pointer has to be confirmed.
        if (matches(pointer, known->second.bank, known->second.index, &entry)) {
            *ref = known->second;
            return true;
        }
        g_byPointer.erase(known);
    }
    auto failed = g_unknownSince.find(pointer);
    if (failed != g_unknownSince.end() && g_frame - failed->second < 100) return false;
    ++g_scans;
    for (int bank = 0; bank < kBanks; ++bank) {
        uint32_t index;
        if (scanBank(pointer, bank, &index, &entry)) {
            ref->bank = bank;
            ref->index = static_cast<int>(index);
            auto composed = g_composedEntries.find(entry);
            ref->composed = composed != g_composedEntries.end() && composed->second == pointer;
            g_byPointer[pointer] = *ref;
            g_unknownSince.erase(pointer);
            return true;
        }
    }
    g_unknownSince[pointer] = g_frame;
    return false;
}

bool readSize(uint32_t pointer, int *width, int *height) {
    __try {
        *width = *reinterpret_cast<int16_t *>(pointer + 8);
        *height = *reinterpret_cast<int16_t *>(pointer + 0xa);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

uint32_t safeRead(uint32_t address) {
    __try {
        return read(address);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

// --- call recording ---------------------------------------------------------------------------------------------

const char *classify(int slot, uint32_t pointer, uint32_t caller, ImageRef *ref) {
    SlotStats &s = g_stats[slot];
    if (pointer < 0x10000 || pointer >= 0xffff0000) {
        ++s.none;
        return "none";
    }
    if (findImage(pointer, ref)) {
        ++s.perBank[ref->bank];
        ImageUse &use = g_images[{ref->bank, ref->index}];
        ++use.draws;
        use.composed = ref->composed;
        readSize(pointer, &use.width, &use.height);
        if (ref->composed) {
            ++s.composed;
            return "composed";
        }
        ++s.fromBank;
        return "bank";
    }
    if (g_merged.count(pointer)) {
        ++s.merged;
        return "merged";
    }
    ++s.unknown;
    ++s.unknownCallers[caller];
    return "unknown";
}

// stack[0] is the return address, the arguments follow.
void __cdecl recordCall(int slot, const uint32_t *stack) {
    uint32_t caller = stack[0];
    if (caller < kExeBegin || caller >= kExeEnd) return; // the plugin calling itself
    ++g_stats[slot].calls;
    if (!g_supported) return;

    uint32_t images[2] = {0, 0};
    int count = 0;
    switch (slot * 4) {
    case 0x1c: images[0] = stack[1]; images[1] = stack[2]; count = 2; break;
    case 0x20: case 0x28: case 0x34: images[0] = stack[1]; count = 1; break;
    case 0x24: images[0] = safeRead(stack[1]); count = 1; break;
    default: return;
    }
    for (int i = 0; i < count; ++i) {
        ImageRef ref;
        const char *kind = classify(slot, images[i], caller, &ref);
        if (!g_dump) continue;
        int width = 0, height = 0;
        if (strcmp(kind, "none") != 0) readSize(images[i], &width, &height);
        fprintf(g_dump, "%x;%x;%s;%d;%d;%d;%d", slot * 4, caller, kind, ref.bank, ref.index, width, height);
        for (int a = 1; a <= 10; ++a) fprintf(g_dump, ";%d", static_cast<int>(stack[a]));
        fputc('\n', g_dump);
    }
}

// --- vtable replacement -----------------------------------------------------------------------------------------

void put32(uint8_t *&p, uint32_t v) { memcpy(p, &v, 4); p += 4; }

void buildVtable(uint32_t original) {
    auto *block = static_cast<uint32_t *>(VirtualAlloc(nullptr, 0x4000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!block) return;
    const auto *source = reinterpret_cast<uint32_t *>(original);
    block[0] = source[-1]; // RTTI locator
    uint32_t *table = block + 1;
    auto *code = reinterpret_cast<uint8_t *>(block) + 0x400;
    for (int slot = 0; slot < kSlots; ++slot) {
        table[slot] = reinterpret_cast<uint32_t>(code);
        *code++ = 0x51;                                                  // push ecx
        *code++ = 0x8D; *code++ = 0x44; *code++ = 0x24; *code++ = 0x04;  // lea eax, [esp+4]
        *code++ = 0x50;                                                  // push eax
        *code++ = 0x68; put32(code, slot);                               // push slot
        *code++ = 0xE8;                                                  // call recordCall
        put32(code, reinterpret_cast<uint32_t>(&recordCall) - reinterpret_cast<uint32_t>(code) - 4);
        *code++ = 0x83; *code++ = 0xC4; *code++ = 0x08;                  // add esp, 8
        *code++ = 0x59;                                                  // pop ecx
        *code++ = 0xE9;                                                  // jmp original
        put32(code, source[slot] - reinterpret_cast<uint32_t>(code) - 4);
    }
    FlushInstructionCache(GetCurrentProcess(), block, 0x4000);
    g_vtable = table;
    g_originalVtable = original;
}

void wrapContainer(void *container) {
    if (!container) return;
    auto *vtable = static_cast<uint32_t *>(container);
    if (g_vtable && *vtable == reinterpret_cast<uint32_t>(g_vtable)) return;
    if (!g_vtable || *vtable != g_originalVtable) buildVtable(*vtable);
    if (g_vtable) *vtable = reinterpret_cast<uint32_t>(g_vtable);
}

// --- hooks in div.exe -------------------------------------------------------------------------------------------

using ComposeFn = void(__stdcall *)(uint32_t entry);
using MergeFn = int(__cdecl *)(uint32_t, uint32_t, uint32_t *, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);
ComposeFn g_compose;
MergeFn g_merge;

void __stdcall onCompose(uint32_t entry) {
    g_compose(entry);
    uint32_t image = safeRead(entry + 8);
    g_composedEntries[entry] = image;
    g_byPointer.erase(image);
    g_unknownSince.erase(image);
}

int __cdecl onMerge(uint32_t a, uint32_t b, uint32_t *out, uint32_t d, uint32_t e, uint32_t f, uint32_t g, uint32_t h) {
    int result = g_merge(a, b, out, d, e, f, g, h);
    g_merged.insert(*out);
    return result;
}

// Redirects a function whose first `length` bytes are whole, position-independent instructions.
void *redirect(uintptr_t address, const uint8_t *expected, int length, void *target) {
    auto *code = reinterpret_cast<uint8_t *>(address);
    if (memcmp(code, expected, length) != 0) return nullptr;
    auto *copy = static_cast<uint8_t *>(VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    DWORD old;
    if (!copy || !VirtualProtect(code, length, PAGE_EXECUTE_READWRITE, &old)) return nullptr;
    memcpy(copy, code, length);
    uint8_t *p = copy + length;
    *p++ = 0xE9;
    put32(p, static_cast<uint32_t>(address) + length - reinterpret_cast<uint32_t>(p) - 4);
    p = code;
    *p++ = 0xE9;
    put32(p, reinterpret_cast<uint32_t>(target) - reinterpret_cast<uint32_t>(p) - 4);
    while (p < code + length) *p++ = 0x90;
    VirtualProtect(code, length, old, &old);
    FlushInstructionCache(GetCurrentProcess(), code, length);
    return copy;
}

bool isSupportedGame() {
    static const uint8_t expected[] = {0x8B, 0x54, 0x24, 0x08, 0x8B, 0x41, 0x14, 0x56};
    __try {
        return memcmp(reinterpret_cast<void *>(kGetImage), expected, sizeof expected) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void installHooks() {
    static const uint8_t compose[] = {0x8B, 0x15, 0x50, 0x8D, 0x65, 0x00};       // mov edx, [0x658d50]
    static const uint8_t merge[] = {0x8B, 0x44, 0x24, 0x10, 0x83, 0xEC, 0x38};   // mov eax, [esp+10h]; sub esp, 38h
    g_compose = reinterpret_cast<ComposeFn>(redirect(kComposeEntry, compose, sizeof compose, &onCompose));
    g_merge = reinterpret_cast<MergeFn>(redirect(kMergeImages, merge, sizeof merge, &onMerge));
}

// --- output -----------------------------------------------------------------------------------------------------

void writeSummary() {
    FILE *f = fopen(outputPath("trace_summary.txt").c_str(), "w");
    if (!f) return;
    fprintf(f, "frames %d  scans %llu  supported %d  hooks compose=%d merge=%d\n", g_frame, g_scans, g_supported,
            g_compose != nullptr, g_merge != nullptr);
    if (g_supported) fprintf(f, "screen %u x %u\n", read(kScreenWidth), read(kScreenHeight));
    for (int slot = 0; slot < kSlots; ++slot) {
        const SlotStats &s = g_stats[slot];
        if (!s.calls) continue;
        fprintf(f, "\nslot +0x%x calls %llu", slot * 4, s.calls);
        if (!(s.fromBank | s.composed | s.merged | s.unknown | s.none)) continue;
        fprintf(f, "  images: bank %llu, composed %llu, merged %llu, unknown %llu, none %llu", s.fromBank, s.composed,
                s.merged, s.unknown, s.none);
        fprintf(f, "\n  banks:");
        for (auto &[bank, n] : s.perBank) fprintf(f, " %d=%llu", bank, n);
        fprintf(f, "\n  unknown, by return address:");
        for (auto &[caller, n] : s.unknownCallers) fprintf(f, " %x=%llu", caller, n);
    }
    fputc('\n', f);
    fclose(f);

    f = fopen(outputPath("trace_images.csv").c_str(), "w");
    if (!f) return;
    fputs("bank;index;width;height;composed;draws\n", f);
    for (auto &[key, use] : g_images)
        fprintf(f, "%d;%d;%d;%d;%d;%llu\n", key.first, key.second, use.width, use.height, use.composed, use.draws);
    fclose(f);
}

void openFrameDump() {
    if (g_dumps >= kMaxFrameDumps) return;
    char name[64];
    snprintf(name, sizeof name, "trace_frame_%d.csv", g_frame);
    g_dump = fopen(outputPath(name).c_str(), "w");
    if (!g_dump) return;
    ++g_dumps;
    fputs("slot;caller;kind;bank;index;width;height;a1;a2;a3;a4;a5;a6;a7;a8;a9;a10\n", g_dump);
}

bool loadOriginal() {
    if (g_original) return true;
    g_original = LoadLibraryA(outputPath("slash_original.dll").c_str());
    if (!g_original) return false;
    g_getInfo = reinterpret_cast<GetInfoFn>(GetProcAddress(g_original, "DllSlashedGetInfo"));
    g_startFrame = reinterpret_cast<StartFrameFn>(GetProcAddress(g_original, "DllSlashedStartFrame"));
    g_endFrame = reinterpret_cast<EndFrameFn>(GetProcAddress(g_original, "DllSlashedEndFrame"));
    g_supported = isSupportedGame();
    if (g_supported) installHooks();
    return g_getInfo && g_startFrame && g_endFrame;
}

} // namespace

// The remaining exports go straight to the original.
#define FORWARD(name) __pragma(comment(linker, "/EXPORT:" name "=slash_original." name))
FORWARD("DllSlashedInit")
FORWARD("DllSlashedShutdown")
FORWARD("DllSlashedInternalApplyConfiguration")
FORWARD("DllSlashedGetIdentification")
FORWARD("DllSlashedGetDate")
FORWARD("DllSlashedGetMajorVersion")
FORWARD("DllSlashedGetMinorVersion")
FORWARD("DllSlashedGetResolutions")
FORWARD("DllSlashedGlowDrawLine")
FORWARD("DllSlashedGlowDrawRect")
FORWARD("DllSlashedGlowDrawSquare")
FORWARD("DllSlashedGlowDrawQuad")

extern "C" void *__cdecl DllSlashedGetInfo(int type) {
    if (!loadOriginal()) return nullptr;
    void *object = g_getInfo(type);
    if (type == 0) wrapContainer(object);
    return object;
}

extern "C" int __cdecl DllSlashedStartFrame(int arg) {
    if (!loadOriginal()) return 0;
    wrapContainer(g_getInfo(0));
    if (g_frame % kFrameDumpInterval == kFrameDumpInterval - 1) openFrameDump();
    return g_startFrame(arg);
}

extern "C" int __cdecl DllSlashedEndFrame() {
    if (!loadOriginal()) return 0;
    if (g_dump) {
        fclose(g_dump);
        g_dump = nullptr;
    }
    if (++g_frame % kSummaryInterval == 0) writeSummary();
    return g_endFrame();
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = instance;
        DisableThreadLibraryCalls(instance);
        // Keep hooks and wrapped vtables valid if the game reloads its renderer.
        HMODULE pinned;
        GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                           reinterpret_cast<LPCSTR>(&recordCall), &pinned);
    }
    return TRUE;
}
