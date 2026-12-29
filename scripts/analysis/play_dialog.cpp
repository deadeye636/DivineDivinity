// Plays one conversation with the DivDialogSystem.dll of the game, without the game, and prints every way through it.
// It shows what the game would offer with the given switches. Build and use: scripts/README.md
//
// play_dialog.exe <DivDialogSystem.dll> <folder with dialogs.div> <dialogue> [<switch> ...]
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using Event = void(__cdecl *)(int, bool);
static std::vector<int> events;
static void __cdecl onEvent(int number, bool on) { events.push_back(on ? number : -number); }

template <class F> static F get(HMODULE dll, const char *name) {
    auto found = reinterpret_cast<F>(GetProcAddress(dll, name));
    if (!found) { printf("%s is missing\n", name); exit(1); }
    return found;
}

static std::string utf8(const wchar_t *text) {
    char out[8192] = "";
    if (text) WideCharToMultiByte(CP_UTF8, 0, text, -1, out, sizeof out, nullptr, nullptr);
    return out;
}

int main(int count, char **args) {
    if (count < 4) { puts("play_dialog.exe <DivDialogSystem.dll> <folder with dialogs.div> <dialogue> [<switch> ...]"); return 2; }
    SetConsoleOutputCP(CP_UTF8);
    setvbuf(stdout, nullptr, _IONBF, 0);  // so nothing is lost if the DLL crashes
    HMODULE dll = LoadLibraryA(args[1]);
    if (!dll) { printf("cannot load %s (%lu)\n", args[1], GetLastError()); return 1; }
    auto create = get<void *(__thiscall *)(void *)>(dll, "??0CDivDialogSystem@@QAE@XZ");
    auto destroy = get<void(__thiscall *)(void *)>(dll, "??1CDivDialogSystem@@QAE@XZ");
    auto load = get<void(__thiscall *)(void *, char *, Event)>(dll, "?LoadDialogSystem@CDivDialogSystem@@QAEXPADP6AXH_N@Z@Z");
    auto change = get<void(__thiscall *)(void *, int, bool)>(dll, "?EventChanged@CDivDialogSystem@@QAEXH_N@Z");
    auto start = get<bool(__thiscall *)(void *, int)>(dll, "?StartDialog@CDivDialogSystem@@QAE_NH@Z");
    auto answer = get<const wchar_t *(__thiscall *)(void *)>(dll, "?GetAnswerText@CDivDialogSystem@@QAEPB_WXZ");
    auto questions = get<int(__thiscall *)(void *)>(dll, "?GetNumQuestions@CDivDialogSystem@@QAEHXZ");
    auto question = get<const wchar_t *(__thiscall *)(void *, int)>(dll, "?GetQuestion@CDivDialogSystem@@QAEPB_WH@Z");
    auto select = get<void(__thiscall *)(void *, int)>(dll, "?SelectQuestion@CDivDialogSystem@@QAEXH@Z");

    void *dialogs = malloc(65536);  // the real size is not known, only that it is small
    const int dialogue = atoi(args[3]);

    const size_t depth = 5;  // answers in a row, conversations can go round in circles
    // The DLL remembers what has been said, so every way starts with a new instance.
    std::vector<std::vector<int>> open{{}};
    while (!open.empty()) {
        const std::vector<int> way = open.back();
        open.pop_back();
        memset(dialogs, 0, 65536);
        create(dialogs);
        load(dialogs, args[2], onEvent);
        for (int i = 4; i < count; ++i) change(dialogs, atoi(args[i]), true);
        if (!start(dialogs, dialogue)) { puts("the conversation does not start"); return 0; }
        for (int choice : way) {
            if (choice >= questions(dialogs)) { puts("this way is not there a second time"); return 1; }  // the DLL would crash
            events.clear();
            select(dialogs, choice);
        }
        const std::string indent(way.size() * 4, ' ');
        printf("%sNPC: %s", indent.c_str(), utf8(answer(dialogs)).c_str());
        for (int number : events) printf(" [switch %d %s]", abs(number), number > 0 ? "on" : "off");
        puts("");
        const int offered = questions(dialogs);
        for (int i = 0; i < offered; ++i) printf("%s  %d) %s\n", indent.c_str(), i + 1, utf8(question(dialogs, i)).c_str());
        if (way.size() < depth)
            for (int i = offered - 1; i >= 0; --i) { auto next = way; next.push_back(i); open.push_back(next); }
        destroy(dialogs);
    }
}
