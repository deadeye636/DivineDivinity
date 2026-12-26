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

enum Control { kGame = 100, kGameBrowse, kTarget, kTargetBrowse, kPacks, kPacksBrowse, kShortcut, kInstall, kState };
HWND g_window;
HFONT g_font, g_large;

int scaled(int value) { return MulDiv(value, GetDpiForWindow(g_window), 96); }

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

Request request() { return {field(kGame), field(kTarget), field(kPacks), IsDlgButtonChecked(g_window, kShortcut) == BST_CHECKED}; }

void showState() {
    const Request r = request();
    const std::wstring wrong = problem(r);
    const wchar_t *good = isOurs(r.target) ? tr(L"The copy in this folder gets the new version. Settings and saved games stay.",
                                                L"Die Kopie in diesem Ordner bekommt die neue Version. Einstellungen und Spielstände bleiben.")
                                           : tr(L"Ready. Copying needs about 2.5 GB. The installed game is not changed.",
                                                L"Bereit. Die Kopie braucht etwa 2,5 GB. Das installierte Spiel wird nicht verändert.");
    SetDlgItemTextW(g_window, kState, wrong.empty() ? good : wrong.c_str());
    EnableWindow(GetDlgItem(g_window, kInstall), wrong.empty());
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
    NONCLIENTMETRICSW metrics{sizeof metrics};
    SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof metrics, &metrics, 0, GetDpiForWindow(g_window));
    g_font = CreateFontIndirectW(&metrics.lfMessageFont);
    metrics.lfMessageFont.lfHeight = metrics.lfMessageFont.lfHeight * 3 / 2;
    g_large = CreateFontIndirectW(&metrics.lfMessageFont);

    add(L"STATIC", L"Divine Divinity HD", 0, 20, 16, 560, 28, 0, g_large);
    add(L"STATIC", tr(L"An unofficial renderer. You need the game from GOG, version 1.0.0.62.", L"Ein inoffizieller Renderer. Du brauchst das Spiel von GOG, Version 1.0.0.62."), 0, 20, 48, 560, 20);
    const struct { int id, y; const wchar_t *label; } rows[] = {
        {kGame, 82, tr(L"Installed game", L"Installiertes Spiel")},
        {kTarget, 138, tr(L"Folder for the copy with the new renderer", L"Ordner für die Kopie mit dem neuen Renderer")},
        {kPacks, 194, tr(L"Folder with the HD packs (optional)", L"Ordner mit den HD-Paketen (freiwillig)")}};
    for (const auto &row : rows) {
        add(L"STATIC", row.label, 0, 20, row.y, 560, 18);
        add(L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, 20, row.y + 20, 450, 24, row.id);
        add(L"BUTTON", tr(L"Browse…", L"Wählen…"), WS_TABSTOP, 480, row.y + 19, 100, 26, row.id + 1);
    }
    add(L"BUTTON", tr(L"Shortcut on the desktop", L"Verknüpfung auf dem Desktop"), WS_TABSTOP | BS_AUTOCHECKBOX, 20, 252, 400, 22, kShortcut);
    CheckDlgButton(g_window, kShortcut, BST_CHECKED);
    add(L"STATIC", L"", 0, 20, 286, 560, 40, kState);
    add(L"BUTTON", L"", WS_TABSTOP | BS_DEFPUSHBUTTON, 440, 336, 140, 32, kInstall);
    SetDlgItemTextW(g_window, kGame, findGame().c_str());
    SetDlgItemTextW(g_window, kTarget, usualTarget().c_str());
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

LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_COMMAND: {
        const int id = LOWORD(wParam);
        if (id == kGameBrowse || id == kTargetBrowse || id == kPacksBrowse) browse(id - 1);
        // Checking reads two files, so not with every key.
        if (HIWORD(wParam) == EN_CHANGE) SetTimer(window, 1, 300, nullptr);
        if (id == kInstall) run();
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

// /from <game> /to <copy> [/packs <folder>] [/noshortcut]: without a window, 0 if all went well
int quiet(int count, wchar_t **words) {
    Request r;
    r.quiet = true;
    for (int i = 1; i < count; ++i) {
        const std::wstring word = words[i];
        const bool more = i + 1 < count;
        if (word == L"/from" && more) r.game = words[++i];
        else if (word == L"/to" && more) r.target = words[++i];
        else if (word == L"/packs" && more) r.packs = words[++i];
        else if (word == L"/noshortcut") r.shortcut = false;
        else return 2;
    }
    const std::wstring wrong = install(r);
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
    RECT r{0, 0, scaled(600), scaled(384)};
    AdjustWindowRectExForDpi(&r, style, FALSE, 0, GetDpiForWindow(g_window));
    SetWindowPos(g_window, nullptr, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER);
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
