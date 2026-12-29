// Compiles the source of a quest logic with the OsirisDLL.dll of the game, without the game. State and facts come from an older story,
// as when the game loads a saved game with an older one. Build and use: scripts/README.md
//
// build_story.exe <OsirisDLL.dll> <old story.000> <source.div> <new story.000> <log.txt>      all paths absolute
// It leaves story_merge_f.dat and story_merge_g.dat in the current folder.
#include <windows.h>
#include <cstdio>

using Handle = unsigned(__cdecl *)(unsigned char, unsigned short, unsigned short);
using Invoke = bool(__cdecl *)(unsigned, void *);
using Error = void(__cdecl *)(const char *);
struct Functions { Handle handle; Invoke call, query; Error error; };

static unsigned __cdecl handle(unsigned char kind, unsigned short group, unsigned short number) {
    return (kind & 15) | 16u * (group | (number & 1023u) << 16);
}
static bool __cdecl nothing(unsigned, void *) { return false; }
static void __cdecl error(const char *text) { printf("%s\n", text); }

int main(int count, char **args) {
    if (count != 6) { puts("build_story.exe <OsirisDLL.dll> <old story.000> <source.div> <new story.000> <log.txt>"); return 2; }
    setvbuf(stdout, nullptr, _IONBF, 0);
    HMODULE dll = LoadLibraryA(args[1]);
    if (!dll) { printf("cannot load %s (%lu)\n", args[1], GetLastError()); return 1; }
    auto get = [&](const char *name) {
        void *found = reinterpret_cast<void *>(GetProcAddress(dll, name));
        if (!found) { printf("%s is missing\n", name); exit(1); }
        return found;
    };
    using One = bool(__thiscall *)(void *, const char *);
    using Two = bool(__thiscall *)(void *, const char *, const char *);
    using None = bool(__thiscall *)(void *);
    void *osiris = get("?Osiris@@3VCOsiris@@A");
    Functions functions{handle, nothing, nothing, error};
    reinterpret_cast<void(__thiscall *)(void *, Functions *)>(get("?RegisterDIVFunctions@COsiris@@QAEXPAUTOsirisInitFunction@@@Z"))(osiris, &functions);
    auto step = [](const char *name, bool done) { printf("%s: %s\n", name, done ? "ok" : "failed"); return done; };
    const bool done = step("log", reinterpret_cast<Two>(get("?OpenLogFile@COsiris@@QAE_NPBD0@Z"))(osiris, args[5], "w")) &&
                      step("load", reinterpret_cast<One>(get("?Load@COsiris@@QAE_NPBD@Z"))(osiris, args[2])) &&
                      step("prepare", reinterpret_cast<None>(get("?PrepareMerge@COsiris@@QAE_NXZ"))(osiris)) &&
                      step("compile", reinterpret_cast<Two>(get("?Compile@COsiris@@QAE_NPBD0@Z"))(osiris, args[3], "r")) &&
                      step("merge", reinterpret_cast<None>(get("?Merge@COsiris@@QAE_NXZ"))(osiris)) &&
                      step("save", reinterpret_cast<One>(get("?Save@COsiris@@QAE_NPBD@Z"))(osiris, args[4]));
    reinterpret_cast<void(__thiscall *)(void *)>(get("?CloseLogFile@COsiris@@QAEXXZ"))(osiris);
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), done ? 0 : 1);    // the DLL takes long to clean up
}
