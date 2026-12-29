// Runs a quest logic with the OsirisDLL.dll of the game, without the game. play_story.py starts it and speaks to it, one line for each message,
// with tabs between the values. A value is its type and then a number, or the text after "3". Build and use: scripts/README.md
//
//   play_story.exe <OsirisDLL.dll> <story.000>      absolute paths
//   in   event <function> <value> ...       in   save <file>, start      in   merge <story.000>
//   out  call <function> <value> ...        out  query <function> <value> ...   then waits for: no, yes, or yes <number for the open value>
//   out  done
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <list>
#include <string>
#include <vector>

struct Argument { unsigned char type; union { int number; const char *text; }; Argument *next; };   // 12 bytes, read in the DLL
using Handle = unsigned(__cdecl *)(unsigned char, unsigned short, unsigned short);
using Invoke = bool(__cdecl *)(unsigned, Argument *);
using Error = void(__cdecl *)(const char *);
struct Functions { Handle handle; Invoke call, query; Error error; };

static unsigned __cdecl handle(unsigned char kind, unsigned short group, unsigned short number) {
    return (kind & 15) | 16u * (group | (number & 1023u) << 16);
}

static std::vector<std::string> read() {
    char line[4096];
    if (!fgets(line, sizeof line, stdin)) TerminateProcess(GetCurrentProcess(), 0);     // the DLL takes long to clean up
    std::vector<std::string> found{""};
    for (const char *c = line; *c && *c != '\n' && *c != '\r'; ++c) {
        if (*c == '\t') found.emplace_back();
        else found.back() += *c;
    }
    return found;
}

static void write(const char *what, unsigned function, const Argument *argument) {
    printf("%s\t%u", what, function);
    for (; argument; argument = argument->next) {
        if ((argument->type & 15) == 3) printf("\t3 %s", argument->text ? argument->text : "");
        else printf("\t%d %d", argument->type & 15, argument->number);
    }
    puts("");
}

static bool __cdecl call(unsigned function, Argument *argument) { write("call", function, argument); return true; }

static bool __cdecl query(unsigned function, Argument *argument) {
    write("query", function, argument);
    const auto answer = read();
    if (answer.size() > 1) {
        while (argument->next) argument = argument->next;       // all queries give back the last value only, as far as they are answered here
        argument->number = atoi(answer[1].c_str());
    }
    return answer[0] == "yes";
}

static void __cdecl error(const char *text) { printf("error\t%s\n", text); }

int main(int count, char **args) {
    if (count != 3) { puts("play_story.exe <OsirisDLL.dll> <story.000>, started by play_story.py"); return 2; }
    setvbuf(stdout, nullptr, _IONBF, 0);
    HMODULE dll = LoadLibraryA(args[1]);
    if (!dll) { printf("error\tcannot load %s (%lu)\n", args[1], GetLastError()); return 1; }
    auto get = [&](const char *name) {
        void *found = reinterpret_cast<void *>(GetProcAddress(dll, name));
        if (!found) { printf("error\t%s is missing\n", name); exit(1); }
        return found;
    };
    using One = bool(__thiscall *)(void *, const char *);
    using Two = bool(__thiscall *)(void *, const char *, const char *);
    using None = bool(__thiscall *)(void *);
    void *osiris = get("?Osiris@@3VCOsiris@@A");
    Functions functions{handle, call, query, error};
    reinterpret_cast<void(__thiscall *)(void *, Functions *)>(get("?RegisterDIVFunctions@COsiris@@QAEXPAUTOsirisInitFunction@@@Z"))(osiris, &functions);
    auto load = reinterpret_cast<One>(get("?Load@COsiris@@QAE_NPBD@Z"));
    auto event = reinterpret_cast<bool(__thiscall *)(void *, unsigned, Argument *)>(get("?Event@COsiris@@QAE_NIPAVCOsiArgumentDesc@@@Z"));
    if (!load(osiris, args[2])) puts("error\tcannot read the story");
    for (;;) {
        puts("done");
        const auto line = read();
        if (line[0] == "save") {
            if (!reinterpret_cast<One>(get("?Save@COsiris@@QAE_NPBD@Z"))(osiris, line[1].c_str())) puts("error\tcannot save");
        } else if (line[0] == "start") {
            if (!reinterpret_cast<None>(get("?InitGame@COsiris@@QAE_NXZ"))(osiris)) puts("error\tcannot start");
        } else if (line[0] == "merge") {     // as the game does with a saved game that is older than the installed story
            if (!reinterpret_cast<None>(get("?PrepareMerge@COsiris@@QAE_NXZ"))(osiris) || !load(osiris, line[1].c_str()) ||
                !reinterpret_cast<None>(get("?Merge@COsiris@@QAE_NXZ"))(osiris)) puts("error\tcannot merge");
        } else if (line[0] == "event") {
            std::list<Argument> values;
            for (size_t i = 2; i < line.size(); ++i) {
                Argument value{};
                value.type = static_cast<unsigned char>(atoi(line[i].c_str()));
                const char *rest = line[i].c_str() + line[i].find(' ') + 1;
                if (value.type == 3) value.text = rest;
                else value.number = atoi(rest);
                values.push_back(value);
            }
            for (auto i = values.begin(); i != values.end(); ++i) i->next = std::next(i) == values.end() ? nullptr : &*std::next(i);
            if (!event(osiris, strtoul(line[1].c_str(), nullptr, 10), values.empty() ? nullptr : &values.front())) puts("error\tthe event was refused");
        } else puts("error\tnot known");
    }
}
