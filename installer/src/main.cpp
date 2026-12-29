// Window and command line of the setup.
#include "install.h"

#include <windows.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <wrl/client.h>

#include <cstdio>
#include <iterator>

using Microsoft::WRL::ComPtr;
namespace fs = std::filesystem;

namespace {

enum Control { kGame = 100, kGameBrowse, kTarget, kTargetBrowse, kPacks, kPacksBrowse, kShortcut, kInstall, kState, kMore, kCopy, kRemove, kQuests, kRepairs };
constexpr int kWidth = 600, kSmall = 290, kLarge = 470;
HWND g_window;
HFONT g_font, g_large;

UINT g_dpi = 96;     // of the monitor where the window was opened; it keeps this size on others

int scaled(int value) { return MulDiv(value, g_dpi, 96); }

HWND add(const wchar_t *kind, const wchar_t *text, DWORD style, int x, int y, int width, int height, int id = 0, HFONT font = nullptr) {
    const HWND control = CreateWindowExW(!wcscmp(kind, L"EDIT") ? WS_EX_CLIENTEDGE : 0, kind, text, WS_CHILD | WS_VISIBLE | style, scaled(x), scaled(y), scaled(width),
                                         scaled(height), g_window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font ? font : g_font), TRUE);
    return control;
}

fs::path field(int id) {
    wchar_t text[1024];
    GetDlgItemTextW(g_window, id, text, 1024);
    std::wstring path = text;
    while (!path.empty() && (path.back() == L' ' || path.back() == L'"')) path.pop_back();
    path.erase(0, path.find_first_not_of(L" \""));
    return path;
}

bool checked(int id) { return IsDlgButtonChecked(g_window, id) == BST_CHECKED; }

Request request() {
    const bool copy = checked(kCopy);
    return {field(kGame), field(copy ? kTarget : kGame), field(kPacks), copy, checked(kQuests), checked(kRepairs), copy && checked(kShortcut)};
}

void resize(int height) {
    constexpr DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT r{0, 0, scaled(kWidth), scaled(height)};
    AdjustWindowRectExForDpi(&r, style, FALSE, 0, g_dpi);
    SetWindowPos(g_window, nullptr, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER);
}

// The options below the buttons. Hidden ones must not be reached with the keyboard.
void showOptions(bool shown) {
    for (HWND child = GetWindow(g_window, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
        RECT r;
        GetWindowRect(child, &r);
        MapWindowPoints(nullptr, g_window, reinterpret_cast<POINT *>(&r), 2);
        if (r.top >= scaled(kSmall)) ShowWindow(child, shown ? SW_SHOW : SW_HIDE);
    }
    SetDlgItemTextW(g_window, kMore, shown ? tr(L"Fewer options", L"Weniger Optionen") : tr(L"More options", L"Mehr Optionen"));
    resize(shown ? kLarge : kSmall);
}


bool g_questsChosen = false;      // by the player, in this window
bool g_repairs = true;            // the last choice, also while the mark is off because the fixes are

// The choice of the last time, when another folder is shown.
void recallQuests() {
    static fs::path shown;
    static bool first = true;
    const fs::path folder = request().target;
    if (!first && folder == shown) return;
    first = false;
    shown = folder;
    if (g_questsChosen) return;
    const bool quests = !isOurs(folder) || wantsQuests(folder);
    g_repairs = !isOurs(folder) || wantsRepairs(folder);
    CheckDlgButton(g_window, kQuests, quests ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(g_window, kRepairs, quests && g_repairs ? BST_CHECKED : BST_UNCHECKED);
}

void showState() {
    recallQuests();
    const Request r = request();
    const std::wstring wrong = problem(r);
    const wchar_t *good = isOurs(r.target) ? tr(L"Already installed. Update brings the version of this setup. Settings and saved games stay.",
                                                L"Schon installiert. Aktualisieren bringt die Version dieses Setups. Einstellungen und Spielstände bleiben.")
                          : checked(kCopy) ? tr(L"Ready. Copying needs about 2.5 GB. The installed game is not changed.",
                                                L"Bereit. Die Kopie braucht etwa 2,5 GB. Das installierte Spiel wird nicht verändert.")
                                           : tr(L"Ready. Your saved games stay, and Remove puts the game back as it was.",
                                                L"Bereit. Deine Spielstände bleiben, und mit Entfernen wird das Spiel wieder wie vorher.");
    SetDlgItemTextW(g_window, kState, wrong.empty() ? good : wrong.c_str());
    EnableWindow(GetDlgItem(g_window, kInstall), wrong.empty());
    ShowWindow(GetDlgItem(g_window, kRemove), isInstalled(field(kGame)) ? SW_SHOW : SW_HIDE);
    // Quests changed by a mod or missing stay as they are.
    const fs::path source = isOurs(r.target) ? r.target : r.game;
    const bool quests = source.empty() || checkGame(source) != GameState::kGood || knownQuests(source);
    EnableWindow(GetDlgItem(g_window, kQuests), quests);
    EnableWindow(GetDlgItem(g_window, kRepairs), quests && checked(kQuests));
    for (const int id : {kTarget, kTargetBrowse, kShortcut}) EnableWindow(GetDlgItem(g_window, id), checked(kCopy));
    SetDlgItemTextW(g_window, kInstall, isOurs(r.target) ? tr(L"Update", L"Aktualisieren") : tr(L"Install", L"Installieren"));
}

void browse(int id) {
    ComPtr<IFileOpenDialog> dialog;
    ComPtr<IShellItem> item;
    wchar_t *path = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&dialog)))) return;
    dialog->SetOptions(FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
    if (dialog->Show(g_window) != S_OK || FAILED(dialog->GetResult(&item)) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) return;
    SetDlgItemTextW(g_window, id, path);
    CoTaskMemFree(path);
}

void create() {
    g_dpi = GetDpiForWindow(g_window);
    NONCLIENTMETRICSW metrics{sizeof metrics};
    SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof metrics, &metrics, 0, g_dpi);
    g_font = CreateFontIndirectW(&metrics.lfMessageFont);
    metrics.lfMessageFont.lfHeight = metrics.lfMessageFont.lfHeight * 3 / 2;
    g_large = CreateFontIndirectW(&metrics.lfMessageFont);

    add(L"STATIC", L"Divine Divinity HD", 0, 20, 16, 560, 28, 0, g_large);
    add(L"STATIC", tr(L"An unofficial renderer. You need the game from GOG, version 1.0.0.62.", L"Ein inoffizieller Renderer. Du brauchst das Spiel von GOG, Version 1.0.0.62."), 0, 20, 48, 560, 20);
    const struct { int id, y; const wchar_t *label; } rows[] = {
        {kGame, 82, tr(L"Installed game", L"Installiertes Spiel")},
        {kTarget, 320, tr(L"Folder for the copy", L"Ordner für die Kopie")},
        {kPacks, 406, tr(L"Folder with the HD packs, if you have created them", L"Ordner mit den HD-Paketen, falls du sie erstellt hast")}};
    for (const auto &row : rows) {
        add(L"STATIC", row.label, 0, 20, row.y, 560, 18);
        add(L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, 20, row.y + 20, 450, 24, row.id);
        add(L"BUTTON", tr(L"Browse…", L"Wählen…"), WS_TABSTOP, 480, row.y + 19, 100, 26, row.id + 1);
    }
    add(L"STATIC", L"", 0, 20, 140, 560, 40, kState);
    add(L"BUTTON", tr(L"Quest fixes of the last official patch, which is missing at GOG", L"Questkorrekturen des letzten offiziellen Patches, der bei GOG fehlt"),
        WS_TABSTOP | BS_AUTOCHECKBOX, 20, 182, 560, 22, kQuests);
    add(L"BUTTON", tr(L"Also our own repairs of 20 quest errors that patch left in", L"Dazu eigene Reparaturen von 20 Questfehlern, die der Patch übrig ließ"),
        WS_TABSTOP | BS_AUTOCHECKBOX, 38, 204, 542, 22, kRepairs);
    add(L"BUTTON", L"", WS_TABSTOP, 20, 240, 140, 32, kMore);
    add(L"BUTTON", tr(L"Remove", L"Entfernen"), WS_TABSTOP, 290, 240, 140, 32, kRemove);
    add(L"BUTTON", L"", WS_TABSTOP | BS_DEFPUSHBUTTON, 440, 240, 140, 32, kInstall);
    add(L"BUTTON", tr(L"Leave the installed game as it is and use a copy", L"Installiertes Spiel nicht ändern, sondern eine Kopie nehmen"), WS_TABSTOP | BS_AUTOCHECKBOX, 20, 292, 560, 22,
        kCopy);
    add(L"BUTTON", tr(L"Shortcut to the copy on the desktop", L"Verknüpfung zur Kopie auf dem Desktop"), WS_TABSTOP | BS_AUTOCHECKBOX, 20, 372, 560, 22, kShortcut);
    CheckDlgButton(g_window, kShortcut, BST_CHECKED);
    SetDlgItemTextW(g_window, kGame, findGame().c_str());
    SetDlgItemTextW(g_window, kTarget, usualTarget().c_str());
    // Who has a copy from an earlier version goes on with it.
    const bool copy = isOurs(usualTarget());
    CheckDlgButton(g_window, kCopy, copy ? BST_CHECKED : BST_UNCHECKED);
    showOptions(copy);
    showState();
}

void run() {
    const Request r = request();
    EnableWindow(g_window, FALSE);
    const std::wstring wrong = install(r);
    EnableWindow(g_window, TRUE);
    SetForegroundWindow(g_window);
    showState();
    if (!wrong.empty()) {
        MessageBoxW(g_window, wrong.c_str(), L"Divine Divinity HD", MB_ICONWARNING);
        return;
    }
    const wchar_t *done = tr(L"Done. In the game, Ctrl+Z opens the settings.\n\nStart the game now?", L"Fertig. Im Spiel öffnet Strg+Z die Einstellungen.\n\nSpiel jetzt starten?");
    if (MessageBoxW(g_window, done, L"Divine Divinity HD", MB_YESNO | MB_ICONINFORMATION) != IDYES) return;
    ShellExecuteW(g_window, L"open", (r.target / L"div.exe").c_str(), nullptr, r.target.c_str(), SW_SHOWNORMAL);
    DestroyWindow(g_window);
}

void removeRenderer() {
    const fs::path game = field(kGame);
    const wchar_t *question = tr(L"Put the game back as it was before? Your saved games stay. The settings of the renderer are deleted.",
                                 L"Das Spiel wieder in den Zustand von vorher bringen? Deine Spielstände bleiben. Die Einstellungen des Renderers werden gelöscht.");
    if (MessageBoxW(g_window, question, L"Divine Divinity HD", MB_YESNO | MB_ICONQUESTION) != IDYES) return;
    const std::wstring wrong = removeFrom(game);
    showState();
    MessageBoxW(g_window, wrong.empty() ? tr(L"Removed. The game is as it was before.", L"Entfernt. Das Spiel ist wieder wie vorher.") : wrong.c_str(), L"Divine Divinity HD",
                wrong.empty() ? MB_ICONINFORMATION : MB_ICONWARNING);
}

LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_COMMAND: {
        const int id = LOWORD(wParam);
        if (id == kGameBrowse || id == kTargetBrowse || id == kPacksBrowse) browse(id - 1);
        // Checking reads two files, so not with every key.
        if (HIWORD(wParam) == EN_CHANGE) SetTimer(window, 1, 300, nullptr);
        if (id == kInstall) run();
        if (id == kRemove) removeRenderer();
        if (id == kQuests || id == kRepairs) g_questsChosen = true;
        if (id == kRepairs) g_repairs = checked(kRepairs);
        if (id == kQuests) {
            // The repairs build on the fixes.
            CheckDlgButton(window, kRepairs, checked(kQuests) && g_repairs ? BST_CHECKED : BST_UNCHECKED);
            EnableWindow(GetDlgItem(window, kRepairs), checked(kQuests));
        }
        if (id == kCopy) showState();
        if (id == kMore) showOptions(!IsWindowVisible(GetDlgItem(window, kPacks)));
        return 0;
    }
    case WM_TIMER:
        KillTimer(window, 1);
        showState();
        return 0;
    case WM_CTLCOLORSTATIC: return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

// Without a window, 0 if all went well:
// /into <game> [/packs <folder>] [/quests | /noquests] [/repairs | /norepairs]                            into the installed game
// /from <game> /to <copy> [/packs <folder>] [/quests | /noquests] [/repairs | /norepairs] [/noshortcut]   into a copy
// /remove <game>                                                                                          out of the installed game
int quiet(int count, wchar_t **words) {
    Request r;
    r.quiet = r.shortcut = r.copy = true;
    fs::path removal;
    bool chosen = false, repairsChosen = false;
    for (int i = 1; i < count; ++i) {
        const std::wstring word = words[i];
        const bool more = i + 1 < count;
        if (word == L"/into" && more) {
            r.game = r.target = words[++i];
            r.shortcut = r.copy = false;
        } else if (word == L"/remove" && more) removal = words[++i];
        else if (word == L"/from" && more) r.game = words[++i];
        else if (word == L"/to" && more) r.target = words[++i];
        else if (word == L"/packs" && more) r.packs = words[++i];
        else if (word == L"/noshortcut") r.shortcut = false;
        else if (word == L"/quests" || word == L"/noquests") {
            r.quests = word == L"/quests";
            chosen = true;
        } else if (word == L"/repairs" || word == L"/norepairs") {
            r.repairs = word == L"/repairs";
            repairsChosen = true;
        }
        else return 2;
    }
    if (!chosen && isOurs(r.target)) r.quests = wantsQuests(r.target);
    if (!repairsChosen && isOurs(r.target)) r.repairs = wantsRepairs(r.target);
    const std::wstring wrong = removal.empty() ? install(r) : removeFrom(removal);
    if (wrong.empty()) return 0;
    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
        FILE *out;
        if (!freopen_s(&out, "CONOUT$", "w", stdout)) wprintf(L"%ls\n", wrong.c_str());
    }
    return 1;
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    // The setup usually lies in the folder for downloads. Nothing may be loaded from there.
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 3;
    int count = 0;
    wchar_t **words = CommandLineToArgvW(GetCommandLineW(), &count);
    if (count > 1) return quiet(count, words);

    WNDCLASSW c{};
    c.lpfnWndProc = procedure;
    c.hInstance = instance;
    c.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    c.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
    c.lpszClassName = L"DivineDivinitySetup";
    RegisterClassW(&c);
    constexpr DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    g_window = CreateWindowW(c.lpszClassName, L"Divine Divinity HD", style, CW_USEDEFAULT, CW_USEDEFAULT, 100, 100, nullptr, nullptr, instance, nullptr);
    create();
    ShowWindow(g_window, show);
    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        if (IsDialogMessageW(g_window, &message)) continue;
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return 0;
}
