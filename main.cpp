#define UNICODE
#define _UNICODE
#include <windows.h>
#include <commctrl.h>
#include <richedit.h>
#include <algorithm>
#include <atomic>
#include <array>
#include <mutex>
#include <cstdarg>
#include <cstdlib>
#include <random>
#include <string>
#include <thread>
#include <vector>
#include <wininet.h>
#include <shellapi.h>
#include <sstream>
#include <gdiplus.h>
#include <objidl.h>
#include <cstring>
#include "resource.h"
#include "discord_presence.h"

#pragma comment(lib, "gdiplus.lib")

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "wininet.lib")
#pragma comment(lib, "shell32.lib")

static constexpr wchar_t GUIX_VERSION[] = L"1.05";
static constexpr char GUIX_RELEASE_API[] = "https://api.github.com/repos/shaindowfelipe-ship-it/GuiX-Divulgador/releases/latest";

enum { ID_INTERVAL, ID_BURST, ID_REST, ID_START, ID_STOP,
       ID_LOG, ID_STATUS, ID_CLEAR, ID_TAB, ID_MSG_EDIT, ID_MSG_COUNT,
       ID_MSG_SAVE, ID_MSG1, ID_MSG2, ID_MSG3, ID_MSG4, ID_MSG5, ID_MSG6, ID_MSG7, ID_MSG8, ID_MSG9, ID_MSG10, ID_TAB_CUSTOM, ID_COUNTDOWN,
       ID_TAB_SESSION, ID_SESSION_START, ID_SESSION_PAUSE, ID_SESSION_RESET, ID_SESSION_STATUS, ID_SESSION_MINUTES, ID_SESSION_NOW, ID_TAB_CONFIG, ID_THEME_GOLD, ID_THEME_PURPLE };

static constexpr UINT WM_APP_LOG = WM_APP + 1;
static constexpr UINT WM_APP_STATUS = WM_APP + 2;
static constexpr UINT WM_APP_COUNTDOWN = WM_APP + 3;
static constexpr UINT WM_APP_SESSION = WM_APP + 4;
static constexpr UINT WM_APP_ALT = WM_APP + 5;
static constexpr UINT WM_APP_START_BOT = WM_APP + 6;
static constexpr UINT WM_APP_STOP_BOT = WM_APP + 7;

static HWND g_log, g_status, g_interval, g_burst, g_rest, g_main, g_game;
static HWND g_tab, g_messageEdit, g_messageCount, g_countdown, g_sessionStatus, g_sessionMinutes;
static std::vector<HWND> g_panelControls, g_customControls, g_sessionControls, g_configControls;
static int g_buildPage = 0;
static int g_selectedMessage = 0;
static std::mutex g_messageMutex;
static std::atomic<bool> g_run{false};
static std::atomic<int> g_intervalMinutes{1};
static std::atomic<int> g_restMinutes{5};
static std::thread g_th;
static std::thread g_sessionTh;
static std::atomic<bool> g_sessionRun{false};
static std::atomic<bool> g_sessionPaused{false};
static std::atomic<int> g_sessionSeconds{300};
static std::atomic<int> g_sessionIntervalMinutes{5};
static std::atomic<bool> g_sessionChangeRequested{false};
static std::atomic<bool> g_sessionTransition{false};
static std::atomic<bool> g_messageInProgress{false};
static HBRUSH g_darkBrush = nullptr;
static HBRUSH g_editBrush = nullptr;
static HICON g_appIcon = nullptr;
static HICON g_appIconBig = nullptr;
static HICON g_appIconSmall = nullptr;
static int g_visualTheme = 0;
static ULONG_PTR g_gdiplusToken = 0;
static Gdiplus::Image* g_logoImage = nullptr;
static IStream* g_logoStream = nullptr;
static std::wstring g_alertAudioPath;
static GuiXDiscordPresence g_discordPresence;

struct ThemePalette { COLORREF bg, surface, raised, input, text, muted, accent, accentBright, accentSoft, border; };
static ThemePalette Theme() {
    if (g_visualTheme == 1) return { RGB(7,5,13), RGB(16,10,27), RGB(27,16,43), RGB(13,9,22), RGB(244,237,255), RGB(173,151,198), RGB(177,75,255), RGB(225,173,255), RGB(58,24,83), RGB(91,47,125) };
    return { RGB(9,8,5), RGB(22,18,10), RGB(35,27,13), RGB(16,13,8), RGB(250,244,229), RGB(190,174,143), RGB(224,166,43), RGB(255,220,133), RGB(74,51,14), RGB(116,84,27) };
}
static void ApplyThemeBrushes() {
    const auto t = Theme();
    if (g_darkBrush) DeleteObject(g_darkBrush);
    if (g_editBrush) DeleteObject(g_editBrush);
    g_darkBrush = CreateSolidBrush(t.bg);
    g_editBrush = CreateSolidBrush(t.input);
}
static void LoadThemeLogo() {
    if (g_logoImage) { delete g_logoImage; g_logoImage = nullptr; }
    if (g_logoStream) { g_logoStream->Release(); g_logoStream = nullptr; }
    if (!g_gdiplusToken) return;
    const WORD resourceId = (g_visualTheme == 1 ? IDR_LOGO_PURPLE : IDR_LOGO_GOLD);
    HRSRC resource = FindResourceW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(resourceId), L"PNG");
    if (!resource) return;
    HGLOBAL loaded = LoadResource(GetModuleHandleW(nullptr), resource);
    const DWORD size = SizeofResource(GetModuleHandleW(nullptr), resource);
    const void* bytes = loaded ? LockResource(loaded) : nullptr;
    if (!bytes || !size) return;
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, size);
    if (!memory) return;
    void* destination = GlobalLock(memory);
    if (!destination) { GlobalFree(memory); return; }
    std::memcpy(destination, bytes, size);
    GlobalUnlock(memory);
    IStream* stream = nullptr;
    if (FAILED(CreateStreamOnHGlobal(memory, TRUE, &stream))) { GlobalFree(memory); return; }
    Gdiplus::Image* image = Gdiplus::Image::FromStream(stream, FALSE);
    if (image && image->GetLastStatus() == Gdiplus::Ok) {
        g_logoStream = stream;
        g_logoImage = image;
    } else {
        if (image) delete image;
        stream->Release();
    }
}
static int g_animPhase = 0;
static int g_activePage = 0;
static HHOOK g_keyboardHook = nullptr;
static bool g_altDown = false;
static bool g_altUsedWithOtherKey = false;
static bool g_f8Down = false;
static bool g_f9Down = false;

// Detecta ALT sozinho como atalho, mas nunca bloqueia o teclado do Windows.
// ALT+TAB continua funcionando normalmente para o usuário trocar de janela.
static LRESULT CALLBACK LowLevelKeyboardProc(int code, WPARAM wParam, LPARAM lParam) {
    if (code == HC_ACTION) {
        const KBDLLHOOKSTRUCT* key = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lParam);
        if (!(key->flags & LLKHF_INJECTED)) {
            const bool altKey = key->vkCode == VK_MENU || key->vkCode == VK_LMENU || key->vkCode == VK_RMENU;
            const bool keyDown = wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN;
            const bool keyUp = wParam == WM_KEYUP || wParam == WM_SYSKEYUP;
            const bool f8Key = key->vkCode == VK_F8;
            const bool f9Key = key->vkCode == VK_F9;
            if (f8Key && keyDown && !g_f8Down) {
                g_f8Down = true;
                if (g_main && IsWindow(g_main)) PostMessageW(g_main, WM_APP_START_BOT, 0, 0);
            } else if (f8Key && keyUp) {
                g_f8Down = false;
            } else if (f9Key && keyDown && !g_f9Down) {
                g_f9Down = true;
                if (g_main && IsWindow(g_main)) PostMessageW(g_main, WM_APP_STOP_BOT, 0, 0);
            } else if (f9Key && keyUp) {
                g_f9Down = false;
            }

            if (altKey && keyDown) {
                g_altDown = true;
                g_altUsedWithOtherKey = false;
            } else if (g_altDown && !altKey && keyDown) {
                g_altUsedWithOtherKey = true;
            } else if (altKey && keyUp && g_altDown) {
                const bool altAlone = !g_altUsedWithOtherKey;
                g_altDown = false;
                g_altUsedWithOtherKey = false;
                if (altAlone && g_main && IsWindow(g_main))
                    PostMessageW(g_main, WM_APP_ALT, 0, 0);
            }
        }
    }
    return CallNextHookEx(g_keyboardHook, code, wParam, lParam);
}

// Mensagens editáveis, salvas em GuiXDivulgador.ini ao lado do executável.
std::array<std::wstring, 10> MENSAGENS = {
    L"Olá pessoal, Estamos com pacotes promocional ativo! promoção de 15$ (50 milhões) , para mas chame em nosso dc: guixs33",
    L"Pessoal caso tenha interesse chame em nosso discord, loja 100% confiável trabalhamos com transparência, diversos clientes satisfeitos! Estamos on chame no dc; guixs33",
    L"Temos: mods menus, pacotes de upagem, suporte 24 horas, GuiX GTA VENDAS MODS! chame em nosso dc; guixs33",
    L"Nos adicione no discord que iremos te adicionar em nosso servidor focado em GTA V, temos sorteios de pacotes e keys de menu e pacotes! dc; guixs33",
    L"", L"", L"", L"", L"", L""
};

static void Log(const wchar_t* fmt, ...) {
    wchar_t buf[1024];
    va_list ap; va_start(ap, fmt);
    _vsnwprintf_s(buf, _countof(buf), _TRUNCATE, fmt, ap);
    va_end(ap);

    SYSTEMTIME st; GetLocalTime(&st);
    wchar_t line[1200];
    _snwprintf_s(line, _countof(line), _TRUNCATE, L"[%02d:%02d:%02d] %s\r\n",
                 st.wHour, st.wMinute, st.wSecond, buf);

    auto* payload = new std::wstring(line);
    if (!g_main || !PostMessageW(g_main, WM_APP_LOG, 0, (LPARAM)payload))
        delete payload;
}

static void LogSent(const std::wstring& message) {
    SYSTEMTIME st; GetLocalTime(&st);
    wchar_t prefix[64]{};
    _snwprintf_s(prefix, _countof(prefix), _TRUNCATE, L"[%02d:%02d:%02d] ENTER ENVIADO: ",
                 st.wHour, st.wMinute, st.wSecond);
    auto* payload = new std::wstring(prefix + message + L"\r\n");
    if (!g_main || !PostMessageW(g_main, WM_APP_LOG, 1, (LPARAM)payload))
        delete payload;
}

static void Status(const std::wstring& s) {
    auto* payload = new std::wstring(s);
    if (!g_main || !PostMessageW(g_main, WM_APP_STATUS, 0, (LPARAM)payload))
        delete payload;
}

static HWND Mk(const wchar_t* cls, const wchar_t* txt, DWORD style,
               int x, int y, int w, int h, int id, DWORD ex = 0) {
    HWND control = CreateWindowExW(ex, cls, txt, WS_CHILD | WS_VISIBLE | style,
                           x, y, w, h, g_main, (HMENU)(INT_PTR)id, nullptr, nullptr);
    if (control) {
        if (g_buildPage == 0) g_panelControls.push_back(control);
        else if (g_buildPage == 1) g_customControls.push_back(control);
        else if (g_buildPage == 2) g_sessionControls.push_back(control);
        else g_configControls.push_back(control);
    }
    return control;
}

static HWND FindGame() {
    struct Ctx { HWND out; } ctx{ nullptr };
    EnumWindows([](HWND h, LPARAM lp) -> BOOL {
        auto* c = (Ctx*)lp;
        wchar_t cls[64]{};
        GetClassNameW(h, cls, 64);
        if (wcscmp(cls, L"grcWindow") == 0) { c->out = h; return FALSE; }
        return TRUE;
    }, (LPARAM)&ctx);
    if (!ctx.out) {
        EnumWindows([](HWND h, LPARAM lp) -> BOOL {
            auto* c = (Ctx*)lp;
            wchar_t t[128]{};
            GetWindowTextW(h, t, 128);
            if (wcsstr(t, L"Grand Theft Auto V")) { c->out = h; return FALSE; }
            return TRUE;
        }, (LPARAM)&ctx);
    }
    return ctx.out;
}

static bool CanType(HWND* previousForeground = nullptr) {
    if (!g_game || !IsWindow(g_game)) return false;

    // Um jogo minimizado precisa ser restaurado para receber entrada normal.
    if (IsIconic(g_game)) ShowWindow(g_game, SW_RESTORE);
    if (!IsWindowVisible(g_game)) ShowWindow(g_game, SW_SHOW);
    if (IsIconic(g_game) || !IsWindowVisible(g_game)) return false;

    HWND foreground = GetForegroundWindow();
    if (foreground != g_game) {
        if (previousForeground && !*previousForeground && foreground)
            *previousForeground = foreground;

        SetForegroundWindow(g_game);
        Sleep(350);
    }
    return GetForegroundWindow() == g_game;
}

static bool PressVK(WORD vk) {
    // Mantém a tecla pressionada brevemente para o GTA reconhecer a abertura do chat.
    INPUT down{};
    down.type = INPUT_KEYBOARD;
    down.ki.wVk = 0;
    down.ki.wScan = (WORD)MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
    // Setas e teclas de navegação são teclas estendidas no teclado PC.
    const bool extended = (vk == VK_LEFT || vk == VK_RIGHT || vk == VK_UP || vk == VK_DOWN ||
                           vk == VK_HOME || vk == VK_END || vk == VK_PRIOR || vk == VK_NEXT ||
                           vk == VK_INSERT || vk == VK_DELETE);
    down.ki.dwFlags = KEYEVENTF_SCANCODE | (extended ? KEYEVENTF_EXTENDEDKEY : 0);
    if (!down.ki.wScan || SendInput(1, &down, sizeof(INPUT)) != 1) return false;
    Sleep(90);
    INPUT up = down;
    // Preserva KEYEVENTF_EXTENDEDKEY também no key-up das setas e teclas de navegação.
    up.ki.dwFlags = down.ki.dwFlags | KEYEVENTF_KEYUP;
    return SendInput(1, &up, sizeof(INPUT)) == 1;
}

// Não altera o estado global das teclas modificadoras do usuário.
static bool PressEnter() {
    // Mantém Enter pressionado brevemente para o GTA detectar o envio,
    // usando o mesmo padrão de keydown/keyup separado da tecla T.
    INPUT down{};
    down.type = INPUT_KEYBOARD;
    down.ki.wVk = 0;
    down.ki.wScan = (WORD)MapVirtualKeyW(VK_RETURN, MAPVK_VK_TO_VSC);
    down.ki.dwFlags = KEYEVENTF_SCANCODE;
    if (!down.ki.wScan || SendInput(1, &down, sizeof(INPUT)) != 1) return false;
    Sleep(90);
    INPUT up = down;
    up.ki.dwFlags = KEYEVENTF_SCANCODE | KEYEVENTF_KEYUP;
    if (SendInput(1, &up, sizeof(INPUT)) != 1) return false;
    Sleep(180);
    return true;
}

static bool TypeChar(wchar_t ch) {
    // Envio Unicode para preservar acentos; confirma que os dois eventos foram aceitos.
    INPUT in[2]{};
    in[0].type = INPUT_KEYBOARD;
    in[0].ki.wScan = (WORD)ch;
    in[0].ki.dwFlags = KEYEVENTF_UNICODE;
    in[1] = in[0];
    in[1].ki.dwFlags = KEYEVENTF_UNICODE | KEYEVENTF_KEYUP;
    return SendInput(2, in, sizeof(INPUT)) == 2;
}

static std::vector<std::wstring> Split(const std::wstring& s, size_t max) {
    std::vector<std::wstring> out;
    if (max == 0 || s.empty()) return out;

    size_t start = 0;
    while (start < s.size()) {
        size_t end = (std::min)(start + max, s.size());
        if (end < s.size()) {
            // Prefere quebrar no último espaço disponível, sem exceder o limite.
            const size_t space = s.find_last_of(L' ', end - 1);
            if (space != std::wstring::npos && space >= start)
                end = space + 1;

            // Não separa um par substituto UTF-16 entre duas partes.
            if (end < s.size() && end > start &&
                s[end - 1] >= 0xD800 && s[end - 1] <= 0xDBFF &&
                s[end] >= 0xDC00 && s[end] <= 0xDFFF)
                --end;

            if (end == start) end = (std::min)(start + max, s.size());
        }
        out.push_back(s.substr(start, end - start));
        start = end;
    }
    return out;
}

static int IntOf(HWND e, int def) {
    wchar_t b[16]{};
    GetWindowTextW(e, b, 16);
    const int v = _wtoi(b);
    return v >= 0 ? v : def;
}

static std::wstring ConfigPath() {
    wchar_t appData[MAX_PATH]{};
    DWORD length = GetEnvironmentVariableW(L"APPDATA", appData, MAX_PATH);
    if (!length || length >= MAX_PATH) return L"";
    std::wstring directory = appData;
    directory += L"\\GuiXDivulgador";
    if (!CreateDirectoryW(directory.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS)
        return L"";
    const std::wstring target = directory + L"\\GuiXDivulgador.ini";
    // Migra uma única vez o INI antigo que ficava ao lado do executável.
    wchar_t exePath[MAX_PATH]{};
    if (GetModuleFileNameW(nullptr, exePath, MAX_PATH)) {
        std::wstring legacy(exePath);
        const size_t slash = legacy.find_last_of(L"\\/");
        if (slash != std::wstring::npos) legacy.resize(slash + 1);
        legacy += L"GuiXDivulgador.ini";
        if (_wcsicmp(legacy.c_str(), target.c_str()) != 0 &&
            GetFileAttributesW(target.c_str()) == INVALID_FILE_ATTRIBUTES &&
            GetFileAttributesW(legacy.c_str()) != INVALID_FILE_ATTRIBUTES) {
            CopyFileW(legacy.c_str(), target.c_str(), TRUE);
        }
    }
    return target;
}

static void LoadMessages() {
    const wchar_t* defaults[10] = {
        L"Olá pessoal, Estamos com pacotes promocional ativo! promoção de 15$ (50 milhões) , para mas chame em nosso dc: guixs33",
        L"Pessoal caso tenha interesse chame em nosso discord, loja 100% confiável trabalhamos com transparência, diversos clientes satisfeitos! Estamos on chame no dc; guixs33",
        L"Temos: mods menus, pacotes de upagem, suporte 24 horas, GuiX GTA VENDAS MODS! chame em nosso dc; guixs33",
        L"Nos adicione no discord que iremos te adicionar em nosso servidor focado em GTA V, temos sorteios de pacotes e keys de menu e pacotes! dc; guixs33",
        L"", L"", L"", L"", L"", L""
    };
    std::lock_guard<std::mutex> lock(g_messageMutex);
    for (int i = 0; i < 10; ++i) {
        wchar_t key[24]{}, value[8192]{};
        _snwprintf_s(key, _countof(key), _TRUNCATE, L"Mensagem%d", i + 1);
        GetPrivateProfileStringW(L"Mensagens", key, defaults[i], value,
                                 (DWORD)_countof(value), ConfigPath().c_str());
        MENSAGENS[i] = value;
        if (MENSAGENS[i].size() > 200) MENSAGENS[i].resize(200);
    }
}

static void UpdateMessageCount() {
    if (!g_messageEdit || !g_messageCount) return;
    const int count = GetWindowTextLengthW(g_messageEdit);
    wchar_t label[160]{};
    _snwprintf_s(label, _countof(label), _TRUNCATE,
        L"%d / 200 caracteres", count);
    SetWindowTextW(g_messageCount, label);
}

static void LoadEditorMessage(int index) {
    if (index < 0 || index >= 10 || !g_messageEdit) return;
    g_selectedMessage = index;
    std::wstring value;
    {
        std::lock_guard<std::mutex> lock(g_messageMutex);
        value = MENSAGENS[index];
    }
    SetWindowTextW(g_messageEdit, value.c_str());
    UpdateMessageCount();
}

static void SaveEditorMessage() {
    if (!g_messageEdit) return;
    const int length = GetWindowTextLengthW(g_messageEdit);
    std::wstring value((size_t)length + 1, L'\0');
    GetWindowTextW(g_messageEdit, value.data(), length + 1);
    value.resize((size_t)length);
    for (wchar_t& ch : value) {
        if (ch == L'\r' || ch == L'\n') ch = L' ';
    }
    if (value.size() > 200) value.resize(200);
    SetWindowTextW(g_messageEdit, value.c_str());
    UpdateMessageCount();
    wchar_t key[24]{};
    _snwprintf_s(key, _countof(key), _TRUNCATE, L"Mensagem%d", g_selectedMessage + 1);
    const std::wstring path = ConfigPath();
    if (path.empty() || !WritePrivateProfileStringW(L"Mensagens", key, value.c_str(), path.c_str())) {
        const DWORD error = GetLastError();
        Log(L"Erro ao gravar personalização. Codigo Windows: %lu", error);
        MessageBoxW(g_main, (L"Não foi possível salvar sua mensagem.\n\nArquivo: " + path +
            L"\nCódigo do Windows: " + std::to_wstring(error)).c_str(),
            L"GuiX Divulgador - Falha ao salvar", MB_ICONERROR | MB_TOPMOST);
        return;
    }
    WritePrivateProfileStringW(nullptr, nullptr, nullptr, path.c_str());
    wchar_t verify[512]{};
    GetPrivateProfileStringW(L"Mensagens", key, L"\x01", verify, (DWORD)_countof(verify), path.c_str());
    if (std::wstring(verify) != value) {
        Log(L"A gravação foi solicitada, mas a conferência do arquivo falhou.");
        MessageBoxW(g_main, L"O Windows não confirmou a gravação da mensagem. Tente novamente.",
            L"GuiX Divulgador - Falha ao confirmar", MB_ICONERROR | MB_TOPMOST);
        return;
    }
    {
        std::lock_guard<std::mutex> lock(g_messageMutex);
        MENSAGENS[g_selectedMessage] = value;
    }
    Log(L"Mensagem %d personalizada e salva (%d caracteres).", g_selectedMessage + 1, length);
    Status(L"Personalização salva com sucesso");
    MessageBoxW(g_main, L"Mensagem salva com sucesso! Ela continuará disponível quando você abrir o GuiX novamente.",
        L"GuiX Divulgador", MB_ICONINFORMATION | MB_TOPMOST);
}
static void ShowPage(int page) {
    for (HWND h : g_panelControls) ShowWindow(h, page == 0 ? SW_SHOW : SW_HIDE);
    for (HWND h : g_customControls) ShowWindow(h, page == 1 ? SW_SHOW : SW_HIDE);
    for (HWND h : g_sessionControls) ShowWindow(h, page == 2 ? SW_SHOW : SW_HIDE);
    for (HWND h : g_configControls) ShowWindow(h, page == 3 ? SW_SHOW : SW_HIDE);
    if (page == 1) LoadEditorMessage(g_selectedMessage);
}

static bool PrepareAlertAudio() {
    HRSRC resource = FindResourceW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDR_GTA_ALERT), RT_RCDATA);
    if (!resource) return false;
    HGLOBAL loaded = LoadResource(GetModuleHandleW(nullptr), resource);
    const DWORD size = SizeofResource(GetModuleHandleW(nullptr), resource);
    const void* bytes = loaded ? LockResource(loaded) : nullptr;
    if (!bytes || !size) return false;

    wchar_t tempDir[MAX_PATH]{};
    const DWORD tempLength = GetTempPathW(MAX_PATH, tempDir);
    if (!tempLength || tempLength >= MAX_PATH) return false;
    g_alertAudioPath = tempDir;
    g_alertAudioPath += L"GuiXDivulgador_GTA_Intro_";
    g_alertAudioPath += std::to_wstring(GetCurrentProcessId());
    g_alertAudioPath += L".aac";

    HANDLE file = CreateFileW(g_alertAudioPath.c_str(), GENERIC_WRITE, 0, nullptr,
                              CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY, nullptr);
    if (file == INVALID_HANDLE_VALUE) { g_alertAudioPath.clear(); return false; }
    DWORD written = 0;
    const BOOL ok = WriteFile(file, bytes, size, &written, nullptr);
    CloseHandle(file);
    if (!ok || written != size) { DeleteFileW(g_alertAudioPath.c_str()); g_alertAudioPath.clear(); return false; }
    return true;
}

// Reproduz somente o início do tema, em volume baixo, sem abrir uma janela do PowerShell.
static void PlayPreSendAlert() {
    if (g_alertAudioPath.empty()) return;
    std::wstring safePath = g_alertAudioPath;
    size_t quote = 0;
    while ((quote = safePath.find(L"'", quote)) != std::wstring::npos) {
        safePath.replace(quote, 1, L"''");
        quote += 2;
    }
    std::wstring command =
        L"powershell.exe -NoLogo -NoProfile -NonInteractive -WindowStyle Hidden -Command "
        L"\"Add-Type -AssemblyName PresentationCore; $p=New-Object System.Windows.Media.MediaPlayer; "
        L"$p.Volume=0.15; $p.Open([Uri]'" + safePath +
        L"'); for($i=0;$i -lt 40 -and -not $p.NaturalDuration.HasTimeSpan;$i++){Start-Sleep -Milliseconds 50}; "
        L"$p.Play(); Start-Sleep -Milliseconds 2000; $p.Stop(); $p.Close()\"";

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESHOWWINDOW;
    startup.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION process{};
    if (CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE,
                       CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process)) {
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    } else {
        Log(L"Não foi possível iniciar o alerta sonoro. Código: %lu", GetLastError());
    }
}

static void WaitMinutes(int minutes, const wchar_t* label) {
    g_discordPresence.SetState(2);
    const long long totalMs = (long long)minutes * 60LL * 1000LL;
    bool alertPlayed = false;
    for (long long elapsed = 0; elapsed < totalMs && g_run; elapsed += 250) {
        while (g_run && g_sessionTransition) { Status(L"Divulgação pausada durante a troca de sessão"); Sleep(250); }
        if (elapsed == 0) Status(std::wstring(label) + L" " + std::to_wstring(minutes) + L" min...");
        const long long remaining = totalMs - elapsed;
        if (!alertPlayed && !g_sessionTransition && remaining <= 5000 && remaining > 4750) {
            PlayPreSendAlert();
            alertPlayed = true;
            Status(L"Próxima mensagem em instantes...");
        }
        Sleep(250);
    }
}

static void Worker() {
    // Tempo inicial para o usuário voltar ao GTA e pressionar ESC antes do primeiro envio.
    for (int remaining = 10; remaining > 0 && g_run; --remaining) {
        Status(L"Volte ao GTA e pressione ESC");
        PostMessageW(g_main, WM_APP_COUNTDOWN, (WPARAM)remaining, 0);
        if (remaining == 5) PlayPreSendAlert();
        else Beep(880, 120);
        Sleep(880);
    }
    PostMessageW(g_main, WM_APP_COUNTDOWN, 0, 0);

    size_t indiceMensagem = 0;
    while (g_run) {
        // Avança automaticamente por slots vazios até encontrar uma mensagem preenchida.
        size_t procuradas = 0;
        while (procuradas < MENSAGENS.size()) {
            bool preenchida = false;
            { std::lock_guard<std::mutex> lock(g_messageMutex); preenchida = !MENSAGENS[indiceMensagem].empty(); }
            if (preenchida) break;
            indiceMensagem = (indiceMensagem + 1) % MENSAGENS.size();
            ++procuradas;
        }
        if (procuradas == MENSAGENS.size()) {
            Status(L"Nenhuma mensagem preenchida. Configure ao menos um slot para iniciar os envios.");
            Sleep(1000);
            continue;
        }
        while (g_run && g_sessionTransition) { Status(L"Aguardando a nova sessão para continuar a divulgação"); Sleep(300); }
        if (!g_game || !IsWindow(g_game)) {
            g_game = FindGame();
            if (!g_game) { Status(L"Pausado - GTA V fechado"); Sleep(2500); continue; }
        }

        HWND previousForeground = nullptr;
        if (!CanType(&previousForeground)) {
            Status(L"Aguardando o GTA receber foco");
            Sleep(1000);
            continue;
        }

        std::wstring mensagem;
        {
            std::lock_guard<std::mutex> lock(g_messageMutex);
            mensagem = MENSAGENS[indiceMensagem];
        }
        // Cada envio individual respeita o limite confirmado de 140 caracteres.
        const auto partes = Split(mensagem, 140);
        g_messageInProgress = true;
        g_discordPresence.SetState(1);
        if (g_sessionTransition) { g_messageInProgress = false; continue; }
        bool complete = true;
        for (size_t parte = 0; parte < partes.size() && g_run; ++parte) {
            Status(L"Enviando mensagem " + std::to_wstring(indiceMensagem + 1) +
                   L" - parte " + std::to_wstring(parte + 1) + L"/" +
                   std::to_wstring(partes.size()));
            if (!CanType(&previousForeground)) {
                Log(L"Envio interrompido: não foi possível obter o foco do GTA.");
                complete = false;
                break;
            }
            if (!PressVK('T')) {
                Log(L"Falha ao abrir o chat: o Windows não aceitou a entrada de teclado.");
                complete = false;
                break;
            }
            Sleep(500);
            for (wchar_t c : partes[parte]) {
                if (!g_run) { complete = false; break; }
                // Nunca deixa a digitação escapar para outra janela se o usuário usar Alt+Tab.
                if (GetForegroundWindow() != g_game) {
                    Log(L"Foco do GTA perdido durante a digitação; parte interrompida.");
                    complete = false;
                    break;
                }
                if (!TypeChar(c)) {
                    Log(L"Falha na digitação: o Windows não aceitou todos os eventos de teclado.");
                    complete = false;
                    break;
                }
                Sleep(25);
            }
            if (!complete || !g_run) break;
            Sleep(500);
            // Não rouba o foco de outra janela neste ponto: evita pressionar Enter
            // depois que o usuário saiu do GTA com o chat ainda aberto.
            while (g_run && GetForegroundWindow() != g_game) {
                Status(L"Aguardando você voltar ao GTA para enviar com Enter");
                Sleep(250);
            }
            if (!g_run || !PressEnter()) {
                Log(L"Falha ao pressionar Enter; mensagem não confirmada pelo jogo.");
                complete = false;
                break;
            }
            Sleep(700);
        }

        g_messageInProgress = false;
        if (!complete || !g_run) {
            if (g_run) {
                g_run = false;
                Status(L"Falha no envio - bot pausado para evitar pular mensagem");
                Log(L"Bot pausado: a mensagem atual não foi concluída. Corrija o foco e reinicie.");
            }
            break;
        }
        LogSent(mensagem);
        Beep(1320, 110);
        Sleep(45);
        Beep(1760, 140);

        bool existeProxima = false;
        size_t proxima = 0;
        {
            std::lock_guard<std::mutex> lock(g_messageMutex);
            for (size_t i = indiceMensagem + 1; i < MENSAGENS.size(); ++i) {
                if (!MENSAGENS[i].empty()) { existeProxima = true; proxima = i; break; }
            }
        }
        if (existeProxima) {
            indiceMensagem = proxima;
            if (g_run) WaitMinutes(g_intervalMinutes.load(), L"Próxima mensagem em");
        } else {
            indiceMensagem = 0;
            if (g_run) {
                Log(L"Todas as mensagens preenchidas foram enviadas. Aguardando o descanso e reiniciando pela primeira mensagem ativa.");
                WaitMinutes(g_restMinutes.load(), L"Próximo ciclo em");
                if (g_run) Log(L"Novo ciclo iniciado pela primeira mensagem preenchida.");
            }
        }
    }
}

static void Start() {
    if (g_run) return;
    g_game = FindGame();
    if (!g_game) { Log(L"ERRO: Abra o GTA V primeiro!"); Status(L"GTA V não encontrado"); return; }
    const LRESULT escolha = SendMessageW(g_interval, CB_GETCURSEL, 0, 0);
    g_intervalMinutes = (escolha >= 0 && escolha <= 9) ? (int)escolha + 1 : 1;
    g_restMinutes = IntOf(g_rest, 0);
    g_run = true;
    g_discordPresence.SetState(2);
    if (g_th.joinable()) g_th.join();
    g_th = std::thread(Worker);
    Log(L"Bot de Divulgação Iniciado!");
}

static void Stop() {
    g_run = false;
    g_discordPresence.SetState(0);
    if (g_th.joinable()) g_th.join();
    Status(L"Parado");
    Log(L"Parado.");
}

static void ApplyLogTheme() {
    if (!g_log) return;
    const auto theme = Theme();
    SendMessageW(g_log, EM_SETBKGNDCOLOR, 0, theme.input);
    CHARFORMAT2W cf{}; cf.cbSize = sizeof(cf); cf.dwMask = CFM_COLOR | CFM_BACKCOLOR;
    cf.crTextColor = theme.text; cf.crBackColor = theme.input;
    SendMessageW(g_log, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&cf);
}

static void BuildUi() {
    // Abas próprias: elimina completamente o fundo branco do TabControl do Windows.
    g_buildPage = 0;
    Mk(L"BUTTON", L"PAINEL", BS_OWNERDRAW, 20, 70, 140, 38, ID_TAB);
    Mk(L"BUTTON", L"PERSONALIZAÇÃO", BS_OWNERDRAW, 164, 70, 146, 38, ID_TAB_CUSTOM);
    Mk(L"BUTTON", L"NOVA SESSÃO", BS_OWNERDRAW, 314, 70, 132, 38, ID_TAB_SESSION);
    Mk(L"BUTTON", L"CONFIGURAÇÃO", BS_OWNERDRAW, 450, 70, 130, 38, ID_TAB_CONFIG);
    // As abas ficam visíveis nas três páginas; não pertencem a nenhum painel.
    g_panelControls.resize(g_panelControls.size() - 4);

    const int x = 28;
    g_buildPage = 0;
    Mk(L"STATIC", L"CONFIGURAÇÕES DE AUTOMAÇÃO", 0, x, 120, 300, 20, 0);
    Mk(L"STATIC", L"Intervalo entre mensagens", 0, x, 152, 210, 18, 0);
    g_interval = Mk(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP,
                    x, 174, 190, 220, ID_INTERVAL, WS_EX_CLIENTEDGE);
    for (int i = 1; i <= 10; ++i) {
        wchar_t option[32];
        _snwprintf_s(option, _countof(option), _TRUNCATE, L"%d minuto%s", i, i == 1 ? L"" : L"s");
        SendMessageW(g_interval, CB_ADDSTRING, 0, (LPARAM)option);
    }
    SendMessageW(g_interval, CB_SETCURSEL, 0, 0);

    Mk(L"STATIC", L"Descanso após todas as mensagens (minutos)", 0, x + 220, 152, 250, 18, 0);
    g_rest = Mk(L"EDIT", L"1", ES_NUMBER | ES_CENTER, x + 220, 174, 190, 32, ID_REST, WS_EX_CLIENTEDGE);
    Mk(L"STATIC", L"DICA: o intervalo de 1 a 10 minutos controla o tempo entre cada mensagem.", SS_OWNERDRAW,
       x, 216, 510, 22, 0);
    Mk(L"STATIC", L"F8 inicia a divulgação | F9 para | ALT solicita a troca de sessão. O tempo por sessão é configurado na aba Nova Sessão.", 0,
       x, 238, 510, 30, 0);
    Mk(L"BUTTON", L"INICIAR BOT", BS_OWNERDRAW | BS_DEFPUSHBUTTON, x, 278, 150, 44, ID_START);
    Mk(L"BUTTON", L"PARAR", BS_OWNERDRAW, x + 166, 278, 150, 44, ID_STOP);
    Mk(L"BUTTON", L"LIMPAR LOG", BS_OWNERDRAW, x + 332, 278, 150, 44, ID_CLEAR);
    g_status = Mk(L"STATIC", L"●  PARADO  |  F8 para iniciar", 0, x, 328, 400, 22, ID_STATUS);
    g_countdown = Mk(L"STATIC", L"", SS_CENTER | SS_CENTERIMAGE, x + 425, 326, 65, 38, ID_COUNTDOWN);
    Mk(L"STATIC", L"ATIVIDADE DO BOT", 0, x, 360, 250, 18, 0);
    g_log = Mk(L"RICHEDIT50W", L"", WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY,
               x, 384, 502, 142, ID_LOG, WS_EX_CLIENTEDGE);
    if (g_log) {
        // RichEdit não respeita WM_CTLCOLOREDIT como um EDIT comum.
        ApplyLogTheme();
    }

    g_buildPage = 1;
    Mk(L"STATIC", L"ESCOLHA QUAL MENSAGEM DESEJA PERSONALIZAR", 0, x, 120, 510, 20, 0);
    const int buttonW = 94, gap = 7;
    const int ids[10] = { ID_MSG1, ID_MSG2, ID_MSG3, ID_MSG4, ID_MSG5, ID_MSG6, ID_MSG7, ID_MSG8, ID_MSG9, ID_MSG10 };
    for (int i = 0; i < 10; ++i) {
        wchar_t label[32]{};
        _snwprintf_s(label, _countof(label), _TRUNCATE, L"MENSAGEM %d", i + 1);
        const int col = i % 5, row = i / 5;
        Mk(L"BUTTON", label, BS_OWNERDRAW, x + col * (buttonW + gap), 154 + row * 44, buttonW, 36, ids[i]);
    }
    Mk(L"STATIC", L"TEXTO DA MENSAGEM SELECIONADA (MÁXIMO 200 CARACTERES)", 0, x, 248, 500, 18, 0);
    g_messageEdit = Mk(L"EDIT", L"", ES_MULTILINE | ES_AUTOVSCROLL | WS_VSCROLL |
                       WS_TABSTOP | ES_WANTRETURN, x, 272, 502, 170, ID_MSG_EDIT, WS_EX_CLIENTEDGE);
    SendMessageW(g_messageEdit, EM_LIMITTEXT, 200, 0);
    g_messageCount = Mk(L"STATIC", L"0 / 200 caracteres",
                        0, x, 448, 510, 22, ID_MSG_COUNT);
    Mk(L"BUTTON", L"SALVAR ALTERAÇÕES", BS_OWNERDRAW, x, 482, 210, 42, ID_MSG_SAVE);
    Mk(L"STATIC", L"ATENÇÃO: acima de 150 caracteres, revise os 50 finais. O GTA envia em partes de até 140; escreva a continuação com cuidado para não cortar palavras nem perder o sentido.", SS_OWNERDRAW, x, 530, 510, 64, 0);

    g_buildPage = 2;
    Mk(L"STATIC", L"TROCA AUTOMÁTICA DE SESSÃO", 0, x, 126, 480, 24, 0);
    Mk(L"STATIC", L"Defina quantos minutos deseja permanecer em cada sessão:", 0, x, 160, 440, 20, 0);
    g_sessionMinutes = Mk(L"EDIT", L"5", ES_NUMBER | ES_CENTER | WS_TABSTOP, x, 188, 100, 34, ID_SESSION_MINUTES, WS_EX_CLIENTEDGE);
    Mk(L"STATIC", L"minutos (1 a 240)", 0, x + 112, 196, 180, 20, 0);
    g_sessionStatus = Mk(L"STATIC", L"05:00 restantes | Aguardando início", 0, x, 238, 510, 34, ID_SESSION_STATUS);
    Mk(L"BUTTON", L"INICIAR CONTAGEM", BS_OWNERDRAW, x, 294, 155, 46, ID_SESSION_START);
    Mk(L"BUTTON", L"PAUSAR", BS_OWNERDRAW, x + 170, 294, 145, 46, ID_SESSION_PAUSE);
    Mk(L"BUTTON", L"REINICIAR", BS_OWNERDRAW, x + 330, 294, 155, 46, ID_SESSION_RESET);
    Mk(L"BUTTON", L"TROCAR AGORA", BS_OWNERDRAW, x, 354, 485, 44, ID_SESSION_NOW);
    Mk(L"STATIC", L"Ao trocar, o divulgador termina a mensagem atual, pausa os envios e retoma da próxima mensagem após a tentativa de troca.",
        0, x, 416, 510, 48, 0);
    Mk(L"STATIC", L"ALT solicita imediatamente a troca para uma nova Sessão Pública. O GTA ainda precisa do fluxo de troca do próprio jogo.",
        0, x, 478, 510, 58, 0);
    Mk(L"STATIC", L"DICA: configure acima quantos minutos ficará em cada sessão; esse cronômetro é independente do intervalo entre mensagens.", SS_OWNERDRAW, x, 548, 510, 34, 0);

    g_buildPage = 3;
    Mk(L"STATIC", L"PERSONALIZE A APARÊNCIA DO GUIX", 0, x, 128, 500, 24, 0);
    Mk(L"STATIC", L"Escolha um tema visual. Isso altera apenas a aparência do painel.", 0, x, 162, 510, 30, 0);
    Mk(L"BUTTON", L"TEMA DOURADO / PRETO", BS_OWNERDRAW, x, 220, 230, 54, ID_THEME_GOLD);
    Mk(L"BUTTON", L"TEMA ROXO / PRETO", BS_OWNERDRAW, x + 245, 220, 230, 54, ID_THEME_PURPLE);
    Mk(L"STATIC", L"A escolha será salva automaticamente para a próxima abertura.", 0, x, 294, 500, 24, 0);
    Mk(L"STATIC", L"DICA: os avisos importantes são identificados pelo triângulo de alerta premium.", SS_OWNERDRAW, x, 340, 510, 34, 0);

    g_buildPage = 0;
    Mk(L"STATIC", L"V.1.05", SS_RIGHT, x + 420, 620, 110, 18, 0);
    if (!g_panelControls.empty()) g_panelControls.pop_back(); // Versao fixa em todas as abas.
    ShowPage(0);
}

static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
        case WM_APP_LOG: {
            auto* line = (std::wstring*)l;
            if (line) {
                if (g_log) {
                    const LONG len = (LONG)GetWindowTextLengthW(g_log);
                    SendMessageW(g_log, EM_SETSEL, len, len);
                    const auto theme = Theme();
                    CHARFORMAT2W cf{};
                    cf.cbSize = sizeof(cf);
                    cf.dwMask = CFM_COLOR | CFM_BOLD | CFM_BACKCOLOR;
                    if (w) {
                        cf.dwEffects = CFE_BOLD;
                        cf.crTextColor = RGB(35, 190, 255);
                        cf.crBackColor = RGB(8, 35, 62);
                    } else {
                        cf.dwEffects = 0;
                        cf.crTextColor = theme.text;
                        cf.crBackColor = theme.input;
                    }
                    SendMessageW(g_log, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
                    SendMessageW(g_log, EM_REPLACESEL, FALSE, (LPARAM)line->c_str());
                    SendMessageW(g_log, EM_SCROLLCARET, 0, 0);
                }
                delete line;
            }
            return 0;
        }
        case WM_APP_STATUS: {
            auto* status = (std::wstring*)l;
            if (status) {
                if (g_status) SetWindowTextW(g_status, status->c_str());
                delete status;
            }
            return 0;
        }
        case WM_APP_COUNTDOWN:
            if (g_countdown) {
                wchar_t number[8]{};
                if (w) _snwprintf_s(number, _countof(number), _TRUNCATE, L"%u", (unsigned)w);
                SetWindowTextW(g_countdown, number);
                InvalidateRect(g_countdown, nullptr, TRUE);
            }
            return 0;
        case WM_APP_ALT:
            Log(L"ALT pressionado globalmente: solicitando troca imediata para uma nova Sessão Pública.");
            SendMessageW(h, WM_COMMAND, MAKEWPARAM(ID_SESSION_NOW, 0), 0);
            return 0;
        case WM_APP_SESSION:
            if (g_sessionStatus) {
                const int seconds = (int)w;
                wchar_t label[128]{};
                const wchar_t* state = !g_sessionRun ? L"Aguardando início" : (g_sessionPaused ? L"Pausado" : L"Contagem ativa");
                _snwprintf_s(label, _countof(label), _TRUNCATE, L"%02d:%02d restantes | %s",
                    seconds / 60, seconds % 60, state);
                SetWindowTextW(g_sessionStatus, label);
            }
            return 0;
        case WM_CREATE: {
            g_main = h; // Define o pai antes de criar os controles filhos.
            Gdiplus::GdiplusStartupInput gdiplusInput; Gdiplus::GdiplusStartup(&g_gdiplusToken, &gdiplusInput, nullptr);
            ApplyThemeBrushes();
            wchar_t exePath[MAX_PATH]{};
            GetModuleFileNameW(nullptr, exePath, MAX_PATH);
            std::wstring iconPath(exePath);
            const size_t iconSlash = iconPath.find_last_of(L"\\\\/");
            if (iconSlash != std::wstring::npos) iconPath.resize(iconSlash + 1);
            iconPath += L"GuiX.ico";
            g_appIcon = (HICON)LoadImageW(nullptr, iconPath.c_str(), IMAGE_ICON, 32, 32, LR_LOADFROMFILE);
            if (g_appIcon) {
                SendMessageW(h, WM_SETICON, ICON_BIG, (LPARAM)g_appIcon);
                SendMessageW(h, WM_SETICON, ICON_SMALL, (LPARAM)g_appIcon);
            }
            HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
            if (dwm) {
                using DwmSetWindowAttributeFn = HRESULT (WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
                auto setDwm = reinterpret_cast<DwmSetWindowAttributeFn>(GetProcAddress(dwm, "DwmSetWindowAttribute"));
                if (setDwm) {
                    BOOL darkTitle = TRUE;
                    HRESULT hr = setDwm(h, 20, &darkTitle, sizeof(darkTitle));
                    if (FAILED(hr)) setDwm(h, 19, &darkTitle, sizeof(darkTitle));
                }
                FreeLibrary(dwm);
            }
            LoadLibraryW(L"Msftedit.dll");
            LoadMessages(); // Carrega mensagens salvas antes de montar o editor.
            g_discordPresence.Start();
            Log(L"Conectando ao Discord Rich Presence (se o Discord Desktop estiver aberto)...");
            if (PrepareAlertAudio()) Log(L"Alerta sonoro inicial do GTA preparado em volume reduzido.");
            else Log(L"Aviso: não foi possível preparar o alerta sonoro do GTA.");
            g_visualTheme = (int)GetPrivateProfileIntW(L"Visual", L"Tema", 0, ConfigPath().c_str());
            if (g_visualTheme < 0 || g_visualTheme > 1) g_visualTheme = 0;
            ApplyThemeBrushes();
            LoadThemeLogo();
            BuildUi();
            {
                const std::wstring configPath = ConfigPath();
                int savedMinutes = (int)GetPrivateProfileIntW(L"Sessao", L"Minutos", 5, configPath.c_str());
                const bool defaultFiveMigrated = GetPrivateProfileIntW(L"Sessao", L"Padrao5Migrado", 0, configPath.c_str()) != 0;
                if (!defaultFiveMigrated && savedMinutes == 30) savedMinutes = 5;
                if (savedMinutes < 1 || savedMinutes > 240) savedMinutes = 5;
                WritePrivateProfileStringW(L"Sessao", L"Padrao5Migrado", L"1", configPath.c_str());
                g_sessionIntervalMinutes = savedMinutes;
                g_sessionSeconds = savedMinutes * 60;
                SetWindowTextW(g_sessionMinutes, std::to_wstring(savedMinutes).c_str());
                SetWindowTextW(g_sessionStatus, L"Aguardando início");
            }
            // Hook global trata F8/F9/ALT em qualquer aba e com o GTA em primeiro plano.
            // Não bloqueia as teclas: ALT+TAB e o teclado normal continuam funcionando.
            g_keyboardHook = SetWindowsHookExW(WH_KEYBOARD_LL, LowLevelKeyboardProc, GetModuleHandleW(nullptr), 0);
            if (g_keyboardHook) {
                Log(L"Atalhos globais F8/F9/ALT ativados. Funcionam em qualquer aba e com o GTA em primeiro plano.");
            } else {
                Log(L"ERRO: não foi possível ativar a captura global do ALT. Código: %lu", GetLastError());
            }
            SetTimer(h, 1, 33, nullptr);
            Log(L"GuiX Divulgador pronto!");
            return 0;
        }
        case WM_ERASEBKGND: {
            RECT rc; GetClientRect(h, &rc);
            FillRect((HDC)w, &rc, g_darkBrush);
            return 1;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC targetDC = BeginPaint(h, &ps);
            RECT rc; GetClientRect(h, &rc);
            HDC bufferDC = CreateCompatibleDC(targetDC);
            HBITMAP bufferBitmap = CreateCompatibleBitmap(targetDC, (std::max)(1, (int)rc.right), (std::max)(1, (int)rc.bottom));
            HGDIOBJ oldBufferBitmap = bufferBitmap ? SelectObject(bufferDC, bufferBitmap) : nullptr;
            HDC dc = bufferBitmap ? bufferDC : targetDC;
            // Limpa a regiao invalidada antes de redesenhar, impedindo rastros dos flocos.
            FillRect(dc, &ps.rcPaint, g_darkBrush);
            const auto theme = Theme();
            HBRUSH panel = CreateSolidBrush(theme.surface);
            RECT head = { 12, 8, rc.right - 12, 66 };
            FillRect(dc, &head, panel);
            HPEN pen = CreatePen(PS_SOLID, 2, theme.accent);
            HGDIOBJ oldPen = SelectObject(dc, pen);
            HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
            RoundRect(dc, 12, 8, rc.right - 12, 66, 14, 14);
            SelectObject(dc, oldBrush);
            SelectObject(dc, oldPen);
            DeleteObject(pen);
            DeleteObject(panel);

            SetBkMode(dc, TRANSPARENT);
            const wchar_t* brand = L"GuiX Divulgador";
            if (g_logoImage) {
                Gdiplus::Graphics graphics(dc);
                graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
                graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
                const float iw = (float)g_logoImage->GetWidth(), ih = (float)g_logoImage->GetHeight();
                // Logo menor e centralizada: mantém proporção e deixa respiro no cabeçalho.
                const float scale = (std::min)(40.0f / iw, 40.0f / ih);
                const float dw = iw * scale, dh = ih * scale;
                graphics.DrawImage(g_logoImage, 25.0f + (40.0f - dw) / 2.0f, 17.0f + (40.0f - dh) / 2.0f, dw, dh);
            }
            {
                Gdiplus::Graphics graphics(dc);
                graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
                graphics.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
                Gdiplus::FontFamily family(L"Bahnschrift");
                Gdiplus::GraphicsPath path;
                Gdiplus::RectF textRect(82.0f, 14.0f, 390.0f, 48.0f);
                Gdiplus::StringFormat format;
                path.AddString(brand, -1, &family, Gdiplus::FontStyleBold, 29.0f, textRect, &format);

                // Brilho externo discreto e faixa neon branca que percorre o preenchimento.
                const auto toColor = [](COLORREF c, BYTE a = 255) {
                    return Gdiplus::Color(a, GetRValue(c), GetGValue(c), GetBValue(c));
                };
                const Gdiplus::Color glow = toColor(theme.accentBright, 95);
                Gdiplus::Pen glowPen(glow, 3.2f);
                glowPen.SetLineJoin(Gdiplus::LineJoinRound);
                graphics.DrawPath(&glowPen, &path);

                Gdiplus::Color colors[5] = {
                    toColor(theme.accent),
                    toColor(theme.accentBright),
                    Gdiplus::Color(255, 255, 255, 255),
                    toColor(theme.accentBright),
                    toColor(theme.accent)
                };
                Gdiplus::REAL stops[5] = { 0.0f, 0.38f, 0.50f, 0.62f, 1.0f };
                Gdiplus::LinearGradientBrush neonBrush(
                    Gdiplus::Rect(82, 14, 530, 48),
                    colors[0], colors[4], Gdiplus::LinearGradientModeHorizontal);
                neonBrush.SetInterpolationColors(colors, stops, 5);
                neonBrush.SetWrapMode(Gdiplus::WrapModeTileFlipX);
                Gdiplus::Matrix sweep;
                const float offset = (float)((g_animPhase * 2) % 530);
                sweep.Translate(-530.0f + offset, 0.0f);
                neonBrush.SetTransform(&sweep);
                graphics.FillPath(&neonBrush, &path);
            }

            // Neve premium: partículas circulares suavizadas, translúcidas e em três planos.
            // Sem cruzes ou riscos; deriva lateral sutil para simular flocos levados pelo vento.
            {
                Gdiplus::Graphics snowGraphics(dc);
                snowGraphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
                snowGraphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
                const int spanX = (std::max)(1, (int)rc.right - 24);
                const int spanY = (std::max)(1, (int)rc.bottom - 112);
                for (int i = 0; i < 34; ++i) {
                    const int layer = i % 3;
                    const float speed = 0.55f + layer * 0.38f + (i % 4) * 0.09f;
                    const float phase = (float)(g_animPhase * speed + i * 37);
                    const int baseX = 12 + ((i * 137 + 53) % spanX);
                    const float sway = (float)(((g_animPhase / 3 + i * 11) % 25) - 12) * (0.12f + layer * 0.08f);
                    const float x = (float)baseX + sway;
                    const float y = 72.0f + (float)((int)phase % spanY);
                    const float radius = 0.85f + layer * 0.48f + (i % 4) * 0.12f;
                    const BYTE alpha = (BYTE)(65 + layer * 35 + (i % 3) * 8);
                    const bool accentFlake = (i % 9 == 0);
                    const Gdiplus::Color tint = accentFlake
                        ? Gdiplus::Color((BYTE)(alpha * 0.55f), GetRValue(theme.accentBright), GetGValue(theme.accentBright), GetBValue(theme.accentBright))
                        : Gdiplus::Color(alpha, 245, 248, 255);
                    Gdiplus::SolidBrush halo(Gdiplus::Color((BYTE)(alpha * 0.16f), tint.GetR(), tint.GetG(), tint.GetB()));
                    Gdiplus::SolidBrush flake(tint);
                    snowGraphics.FillEllipse(&halo, x - radius * 2.0f, y - radius * 2.0f, radius * 4.0f, radius * 4.0f);
                    snowGraphics.FillEllipse(&flake, x - radius, y - radius, radius * 2.0f, radius * 2.0f);
                }
            }
            if (bufferBitmap) {
                BitBlt(targetDC, ps.rcPaint.left, ps.rcPaint.top,
                    ps.rcPaint.right - ps.rcPaint.left, ps.rcPaint.bottom - ps.rcPaint.top,
                    bufferDC, ps.rcPaint.left, ps.rcPaint.top, SRCCOPY);
                SelectObject(bufferDC, oldBufferBitmap);
                DeleteObject(bufferBitmap);
                DeleteDC(bufferDC);
            }
            EndPaint(h, &ps);
            return 0;
        }
        case WM_TIMER:
            ++g_animPhase;
            // Atualiza apenas o cabeçalho do neon e a área da neve, sem apagar a janela inteira.
            // A animação redesenha somente a faixa do texto; a logo fica estática.
            { RECT headerArea{ 78, 8, 620, 66 }; InvalidateRect(h, &headerArea, FALSE); }
            { RECT snowArea{ 12, 72, 620, 620 }; InvalidateRect(h, &snowArea, FALSE); }
            return 0;
        case WM_CTLCOLORSTATIC: {
            HDC dc = (HDC)w;
            if ((HWND)l == g_countdown) {
                SetTextColor(dc, RGB(255, 45, 45));
                SetBkColor(dc, RGB(5, 7, 12));
                SetBkMode(dc, OPAQUE);
                return (LRESULT)g_darkBrush;
            }
            wchar_t staticText[256]{};
            GetWindowTextW((HWND)l, staticText, 256);
            const auto theme = Theme();
            if (staticText[0] == 0x26A0) SetTextColor(dc, theme.accentBright);
            else if (wcsstr(staticText, L"CONFIGURAÇÕES") || wcsstr(staticText, L"ATIVIDADE") || wcsstr(staticText, L"TROCA AUTOMÁTICA") || wcsstr(staticText, L"ESCOLHA QUAL") || wcsstr(staticText, L"PERSONALIZE")) SetTextColor(dc, theme.accentBright);
            else SetTextColor(dc, theme.text);
            SetBkColor(dc, theme.bg);
            SetBkMode(dc, OPAQUE);
            return (LRESULT)g_darkBrush;
        }
        case WM_CTLCOLORLISTBOX: {
            HDC dc = (HDC)w; const auto theme = Theme();
            SetTextColor(dc, theme.text); SetBkColor(dc, theme.input); return (LRESULT)g_editBrush;
        }
        case WM_CTLCOLOREDIT: {
            HDC dc = (HDC)w;
            const auto theme = Theme();
            SetTextColor(dc, theme.text);
            SetBkColor(dc, theme.input);
            return (LRESULT)g_editBrush;
        }
        case WM_DRAWITEM: {
            DRAWITEMSTRUCT* dis = (DRAWITEMSTRUCT*)l;
            const auto theme = Theme();
            if (dis->CtlType == ODT_STATIC) {
                wchar_t tip[512]{}; GetWindowTextW(dis->hwndItem, tip, 512);
                RECT r = dis->rcItem; HBRUSH bg = CreateSolidBrush(theme.accentSoft); HPEN edge = CreatePen(PS_SOLID, 1, theme.border);
                HGDIOBJ op = SelectObject(dis->hDC, edge); HGDIOBJ ob = SelectObject(dis->hDC, bg);
                RoundRect(dis->hDC, r.left, r.top, r.right, r.bottom, 10, 10);
                SelectObject(dis->hDC, op); SelectObject(dis->hDC, ob); DeleteObject(edge); DeleteObject(bg);
                SetBkMode(dis->hDC, TRANSPARENT);
                HFONT warningFont = CreateFontW(22, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_OUTLINE_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI Symbol");
                HGDIOBJ oldWarningFont = SelectObject(dis->hDC, warningFont);
                SetTextColor(dis->hDC, theme.accentBright);
                const wchar_t warningGlyph[] = L"\u26A0";
                TextOutW(dis->hDC, r.left+8, r.top+2, warningGlyph, 1);
                SelectObject(dis->hDC, oldWarningFont); DeleteObject(warningFont);
                HFONT tipFont = CreateFontW(15, 0, 0, 0, FW_MEDIUM, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_OUTLINE_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
                oldWarningFont = SelectObject(dis->hDC, tipFont);
                RECT tr = {r.left+34,r.top+2,r.right-8,r.bottom-2}; DrawTextW(dis->hDC, tip, -1, &tr, DT_LEFT|DT_VCENTER|DT_WORDBREAK);
                SelectObject(dis->hDC, oldWarningFont); DeleteObject(tipFont);
                return TRUE;
            }
            if (dis->CtlType == ODT_BUTTON) {
                if (dis->CtlID == ID_TAB || dis->CtlID == ID_TAB_CUSTOM || dis->CtlID == ID_TAB_SESSION || dis->CtlID == ID_TAB_CONFIG) {
                    const bool active = (dis->CtlID == ID_TAB && g_activePage == 0) ||
                                        (dis->CtlID == ID_TAB_CUSTOM && g_activePage == 1) ||
                                        (dis->CtlID == ID_TAB_SESSION && g_activePage == 2) ||
                                        (dis->CtlID == ID_TAB_CONFIG && g_activePage == 3);
                    COLORREF tabFill = active ? theme.accentSoft : theme.surface;
                    HBRUSH tb = CreateSolidBrush(tabFill);
                    HPEN tp = CreatePen(PS_SOLID, active ? 2 : 1,
                        active ? theme.accentBright : theme.border);
                    HGDIOBJ op = SelectObject(dis->hDC, tp);
                    HGDIOBJ ob = SelectObject(dis->hDC, tb);
                    RoundRect(dis->hDC, dis->rcItem.left + 1, dis->rcItem.top + 1,
                        dis->rcItem.right - 1, dis->rcItem.bottom - 1, 12, 12);
                    SelectObject(dis->hDC, op); SelectObject(dis->hDC, ob);
                    SetBkMode(dis->hDC, TRANSPARENT);
                    SetTextColor(dis->hDC, active ? theme.accentBright : theme.muted);
                    HFONT tf = CreateFontW(15, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Bahnschrift");
                    HGDIOBJ of = SelectObject(dis->hDC, tf);
                    wchar_t tl[64]{}; GetWindowTextW(dis->hwndItem, tl, 64);
                    DrawTextW(dis->hDC, tl, -1, &dis->rcItem, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                    SelectObject(dis->hDC, of);
                    DeleteObject(tf); DeleteObject(tb); DeleteObject(tp);
                    return TRUE;
                }
                COLORREF fill = (dis->CtlID == ID_START || dis->CtlID == ID_SESSION_START) ? RGB(18, 105, 78) :
                                (dis->CtlID == ID_STOP || dis->CtlID == ID_SESSION_PAUSE) ? RGB(105, 30, 43) : theme.raised;
                if (dis->itemState & ODS_SELECTED)
                    fill = (dis->CtlID == ID_START || dis->CtlID == ID_SESSION_START) ? RGB(12, 75, 57) :
                           (dis->CtlID == ID_STOP || dis->CtlID == ID_SESSION_PAUSE) ? RGB(76, 22, 34) : theme.accentSoft;
                HBRUSH br = CreateSolidBrush(fill);
                HPEN pn = CreatePen(PS_SOLID, 1, (dis->CtlID == ID_START || dis->CtlID == ID_SESSION_START) ? RGB(75, 235, 180) :
                                    (dis->CtlID == ID_STOP || dis->CtlID == ID_SESSION_PAUSE) ? RGB(255, 105, 130) : theme.accent);
                HGDIOBJ op = SelectObject(dis->hDC, pn);
                HGDIOBJ ob = SelectObject(dis->hDC, br);
                RoundRect(dis->hDC, dis->rcItem.left + 1, dis->rcItem.top + 1,
                    dis->rcItem.right - 1, dis->rcItem.bottom - 1, 12, 12);
                SelectObject(dis->hDC, op); SelectObject(dis->hDC, ob);
                SetBkMode(dis->hDC, TRANSPARENT);
                SetTextColor(dis->hDC, theme.text);
                HFONT bf = CreateFontW(16, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                    DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                    CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Bahnschrift");
                HGDIOBJ of = SelectObject(dis->hDC, bf);
                wchar_t label[64]{}; GetWindowTextW(dis->hwndItem, label, 64);
                DrawTextW(dis->hDC, label, -1, &dis->rcItem, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                SelectObject(dis->hDC, of);
                DeleteObject(bf); DeleteObject(br); DeleteObject(pn);
                return TRUE;
            }
            break;
        }
        case WM_APP_START_BOT:
            Start();
            return 0;
        case WM_APP_STOP_BOT:
            Stop();
            return 0;
        case WM_COMMAND:
            if (LOWORD(w) == ID_MSG_EDIT && HIWORD(w) == EN_CHANGE) {
                UpdateMessageCount();
                return 0;
            }
            switch (LOWORD(w)) {
                case ID_TAB:
                    g_activePage = 0; ShowPage(0);
                    InvalidateRect(g_main, nullptr, FALSE);
                    InvalidateRect(GetDlgItem(g_main, ID_TAB), nullptr, TRUE);
                    InvalidateRect(GetDlgItem(g_main, ID_TAB_CUSTOM), nullptr, TRUE);
                    InvalidateRect(GetDlgItem(g_main, ID_TAB_SESSION), nullptr, TRUE);
                    InvalidateRect(GetDlgItem(g_main, ID_TAB_CONFIG), nullptr, TRUE);
                    break;
                case ID_TAB_CUSTOM:
                    g_activePage = 1; ShowPage(1);
                    InvalidateRect(g_main, nullptr, FALSE);
                    InvalidateRect(GetDlgItem(g_main, ID_TAB), nullptr, TRUE);
                    InvalidateRect(GetDlgItem(g_main, ID_TAB_CUSTOM), nullptr, TRUE);
                    InvalidateRect(GetDlgItem(g_main, ID_TAB_SESSION), nullptr, TRUE);
                    InvalidateRect(GetDlgItem(g_main, ID_TAB_CONFIG), nullptr, TRUE);
                    break;
                case ID_TAB_SESSION:
                    g_activePage = 2; ShowPage(2);
                    InvalidateRect(g_main, nullptr, FALSE);
                    InvalidateRect(GetDlgItem(g_main, ID_TAB), nullptr, TRUE);
                    InvalidateRect(GetDlgItem(g_main, ID_TAB_CUSTOM), nullptr, TRUE);
                    InvalidateRect(GetDlgItem(g_main, ID_TAB_SESSION), nullptr, TRUE);
                    InvalidateRect(GetDlgItem(g_main, ID_TAB_CONFIG), nullptr, TRUE);
                    break;
                case ID_TAB_CONFIG:
                    g_activePage = 3; ShowPage(3);
                    for (int id : { ID_TAB, ID_TAB_CUSTOM, ID_TAB_SESSION, ID_TAB_CONFIG }) InvalidateRect(GetDlgItem(g_main, id), nullptr, TRUE);
                    break;
                case ID_THEME_GOLD: g_visualTheme = 0; ApplyThemeBrushes(); LoadThemeLogo(); ApplyLogTheme(); WritePrivateProfileStringW(L"Visual", L"Tema", L"0", ConfigPath().c_str()); RedrawWindow(g_main, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW); Log(L"Tema dourado/preto aplicado em toda a interface."); break;
                case ID_THEME_PURPLE: g_visualTheme = 1; ApplyThemeBrushes(); LoadThemeLogo(); ApplyLogTheme(); WritePrivateProfileStringW(L"Visual", L"Tema", L"1", ConfigPath().c_str()); RedrawWindow(g_main, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW); Log(L"Tema roxo/preto aplicado em toda a interface."); break;
                case ID_START: Start(); break;
                case ID_STOP: Stop(); break;
                case ID_CLEAR: SetWindowTextW(g_log, L""); break;
                case ID_MSG1: LoadEditorMessage(0); break;
                case ID_MSG2: LoadEditorMessage(1); break;
                case ID_MSG3: LoadEditorMessage(2); break;
                case ID_MSG4: LoadEditorMessage(3); break;
                case ID_MSG5: LoadEditorMessage(4); break;
                case ID_MSG6: LoadEditorMessage(5); break;
                case ID_MSG7: LoadEditorMessage(6); break;
                case ID_MSG8: LoadEditorMessage(7); break;
                case ID_MSG9: LoadEditorMessage(8); break;
                case ID_MSG10: LoadEditorMessage(9); break;
                case ID_MSG_SAVE: SaveEditorMessage(); break;
                case ID_SESSION_START:
                    if (!g_sessionRun) {
                        int minutes = IntOf(g_sessionMinutes, 30);
                        if (minutes < 1 || minutes > 240) { Log(L"Defina um tempo entre 1 e 240 minutos."); break; }
                        g_sessionIntervalMinutes = minutes;
                        WritePrivateProfileStringW(L"Sessao", L"Minutos", std::to_wstring(minutes).c_str(), ConfigPath().c_str());
                        g_sessionSeconds = minutes * 60;
                        g_sessionPaused = false;
                        g_sessionChangeRequested = false;
                        g_sessionTransition = false;
                        g_sessionRun = true;
                        if (g_sessionTh.joinable()) g_sessionTh.join();
                        g_sessionTh = std::thread([] {
                            const int configured = g_sessionIntervalMinutes.load();
                            Log(L"Cronômetro iniciado: troca a cada %d minuto(s).", configured);
                            while (g_sessionRun) {
                                while (g_sessionRun && g_sessionSeconds.load() > 0 && !g_sessionChangeRequested.load()) {
                                    if (g_sessionPaused) { Sleep(200); continue; }
                                    const int left = g_sessionSeconds.load();
                                    PostMessageW(g_main, WM_APP_SESSION, (WPARAM)left, 0);
                                    Sleep(1000);
                                    if (!g_sessionPaused && !g_sessionChangeRequested) --g_sessionSeconds;
                                }
                                if (!g_sessionRun) break;
                                const bool manual = g_sessionChangeRequested.exchange(false);
                                if (manual) Log(L"Troca manual solicitada pelo usuário.");
                                else Log(L"Tempo configurado concluído. Iniciando troca automática.");
                                PostMessageW(g_main, WM_APP_SESSION, 0, 0);
                                Beep(1100, 220);

                                // Aguarda a mensagem em andamento terminar para não cortar texto no meio.
                                while (g_sessionRun && g_messageInProgress) Sleep(200);
                                if (!g_sessionRun) break;
                                g_sessionTransition = true;
                                Log(L"Divulgação pausada para a troca de sessão.");
                                // Traz o GTA para frente automaticamente; não exige que o usuário clique nele.
                                bool focused = false;
                                for (int attempt = 0; attempt < 8 && g_sessionRun; ++attempt) {
                                    if (CanType()) { focused = true; break; }
                                    Status(L"Preparando o GTA V para trocar de sessão...");
                                    Sleep(500);
                                    g_game = FindGame();
                                }
                                if (g_sessionRun && focused && g_game && IsWindow(g_game)) {
                                    // Fluxo: ESC > aba ONLINE > ENTER para ativar a lista
                                    // > 4 setas para cima > ENTER > ENTER para confirmar Sessão Pública.
                                    bool sent = PressVK(VK_ESCAPE);
                                    Sleep(1200);
                                    if (sent && GetForegroundWindow() != g_game) sent = false;

                                    if (sent) {
                                        sent = PressVK(VK_RIGHT); // seleciona a aba ONLINE
                                        Sleep(800);
                                    }
                                    if (sent && GetForegroundWindow() == g_game) {
                                        sent = PressEnter(); // ativa a lista de opções da aba ONLINE
                                        Sleep(800);
                                    } else {
                                        sent = false;
                                    }

                                    for (int step = 0; step < 4 && sent; ++step) {
                                        if (GetForegroundWindow() != g_game) {
                                            sent = false;
                                            Log(L"Troca interrompida: o GTA perdeu o foco durante a navegação.");
                                            break;
                                        }
                                        sent = PressVK(VK_UP);
                                        if (sent) Sleep(450);
                                    }

                                    if (sent) {
                                        Sleep(500);
                                        sent = GetForegroundWindow() == g_game && PressEnter();
                                    }
                                    if (sent) {
                                        Sleep(1800);
                                        sent = GetForegroundWindow() == g_game && PressEnter();
                                    }
                                    if (sent) {
                                        Sleep(900);
                                        sent = GetForegroundWindow() == g_game && PressEnter();
                                    }

                                    if (sent) {
                                        Log(L"Comandos enviados: ONLINE > ENTER > 4 setas para cima > ENTER > ENTER > ENTER.");
                                        Status(L"Comandos enviados - aguardando carregamento do GTA");
                                        // Margem fixa de segurança após solicitar a nova sessão.
                                        // Não é detecção visual: aguarda 2 minutos antes de liberar o divulgador.
                                        Log(L"Aguardando 2 minutos para o GTA concluir o carregamento antes de retomar as mensagens.");
                                        Status(L"Aguardando 2 minutos para a nova sessão carregar...");
                                        for (int i = 0; i < 120 && g_sessionRun; ++i) Sleep(1000);
                                    } else {
                                        Log(L"Falha na sequência de troca. Divulgação parada por segurança para evitar mensagens no menu ou carregamento.");
                                        Status(L"Falha na troca - divulgação parada por segurança");
                                        g_run = false;
                                        g_sessionRun = false;
                                        g_sessionTransition = false;
                                    }
                                } else if (g_sessionRun) {
                                    Log(L"Troca cancelada: não foi possível colocar o GTA V em primeiro plano. Divulgação parada por segurança.");
                                    Status(L"Não foi possível focar o GTA - divulgação parada");
                                    g_run = false;
                                    g_sessionRun = false;
                                    g_sessionTransition = false;
                                }
                                if (g_sessionRun) {
                                    g_sessionTransition = false;
                                    g_sessionSeconds = g_sessionIntervalMinutes.load() * 60;
                                    Log(L"Divulgação liberada. Nova contagem de %d minuto(s) iniciada.", g_sessionIntervalMinutes.load());
                                    Status(L"Nova sessão solicitada - divulgação retomada");
                                }
                            }
                            g_sessionTransition = false;
                            PostMessageW(g_main, WM_APP_SESSION, (WPARAM)g_sessionSeconds.load(), 0);
                        });
                    }
                    break;
                case ID_SESSION_NOW:
                    if (g_sessionRun && !g_sessionTransition) {
                        g_sessionPaused = false;
                        g_sessionChangeRequested = true;
                        Log(L"Troca imediata solicitada. O divulgador concluirá a mensagem atual antes de pausar.");
                        Status(L"Troca manual solicitada");
                    } else if (g_sessionTransition) {
                        Log(L"Uma troca já está em andamento. Aguarde a divulgação ser retomada.");
                    } else if (!g_sessionRun) {
                        // Permite trocar imediatamente mesmo se o cronômetro ainda não foi iniciado.
                        SendMessageW(g_main, WM_COMMAND, MAKEWPARAM(ID_SESSION_START, 0), 0);
                        if (g_sessionRun) {
                            g_sessionChangeRequested = true;
                            Log(L"Contagem iniciada automaticamente e troca para Sessão Pública solicitada.");
                            Status(L"Preparando troca para Sessão Pública");
                        } else {
                            Log(L"Não foi possível iniciar a troca. Confira o intervalo configurado.");
                        }
                    }
                    break;
                case ID_SESSION_PAUSE:
                    if (g_sessionRun) {
                        g_sessionPaused = !g_sessionPaused.load();
                        PostMessageW(g_main, WM_APP_SESSION, (WPARAM)g_sessionSeconds.load(), 0);
                        Log(g_sessionPaused ? L"Cronômetro de sessão pausado." : L"Cronômetro de sessão retomado.");
                    }
                    break;
                case ID_SESSION_RESET:
                    g_sessionRun = false;
                    g_sessionPaused = false;
                    g_sessionChangeRequested = false;
                    g_sessionTransition = false;
                    {
                        int minutes = IntOf(g_sessionMinutes, g_sessionIntervalMinutes.load());
                        if (minutes < 1 || minutes > 240) minutes = g_sessionIntervalMinutes.load();
                        g_sessionIntervalMinutes = minutes;
                        g_sessionSeconds = minutes * 60;
                        SetWindowTextW(g_sessionMinutes, std::to_wstring(minutes).c_str());
                    }
                    if (g_sessionTh.joinable()) g_sessionTh.join();
                    PostMessageW(g_main, WM_APP_SESSION, (WPARAM)g_sessionSeconds.load(), 0);
                    Log(L"Contagem reiniciada para %d minuto(s).", g_sessionIntervalMinutes.load());
                    break;
            }
            return 0;
        case WM_CLOSE:
            Stop();
            g_sessionRun = false;
            if (g_sessionTh.joinable()) g_sessionTh.join();
            DestroyWindow(h);
            return 0;
        case WM_DESTROY:
            KillTimer(h, 1);
            g_discordPresence.Stop();
            if (g_keyboardHook) {
                UnhookWindowsHookEx(g_keyboardHook);
                g_keyboardHook = nullptr;
            }
            if (g_darkBrush) DeleteObject(g_darkBrush);
            if (g_editBrush) DeleteObject(g_editBrush);
            if (g_appIcon) { DestroyIcon(g_appIcon); g_appIcon = nullptr; }
            if (g_appIconBig) { DestroyIcon(g_appIconBig); g_appIconBig = nullptr; }
            if (g_appIconSmall) { DestroyIcon(g_appIconSmall); g_appIconSmall = nullptr; }
            if (g_logoImage) { delete g_logoImage; g_logoImage = nullptr; }
            if (g_logoStream) { g_logoStream->Release(); g_logoStream = nullptr; }
            if (g_gdiplusToken) { Gdiplus::GdiplusShutdown(g_gdiplusToken); g_gdiplusToken = 0; }
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

static void UpdaterLog(const std::wstring& message) {
    wchar_t local[MAX_PATH]{};
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
    if (!n || n >= MAX_PATH) return;
    std::wstring dir = local; dir += L"\\GuiX Divulgador";
    CreateDirectoryW(dir.c_str(), nullptr);
    std::wstring path = dir + L"\\updater.log";
    HANDLE file = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    SYSTEMTIME now{}; GetLocalTime(&now);
    wchar_t line[2048]{};
    swprintf_s(line, L"[%04u-%02u-%02u %02u:%02u:%02u] %s\r\n", now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond, message.c_str());
    char utf8[4096]{};
    int bytes = WideCharToMultiByte(CP_UTF8, 0, line, -1, utf8, (int)sizeof(utf8), nullptr, nullptr);
    if (bytes > 1) { DWORD written = 0; WriteFile(file, utf8, bytes - 1, &written, nullptr); }
    CloseHandle(file);
}

static std::string HttpGetText(const char* url) {
    HINTERNET session = InternetOpenW(L"GuiX-Divulgador/1.0", INTERNET_OPEN_TYPE_PRECONFIG, nullptr, nullptr, 0);
    if (!session) { UpdaterLog(L"Falha ao iniciar WinINet (InternetOpen). "); return {}; }
    DWORD timeout = 15000;
    InternetSetOptionW(session, INTERNET_OPTION_CONNECT_TIMEOUT, &timeout, sizeof(timeout));
    InternetSetOptionW(session, INTERNET_OPTION_RECEIVE_TIMEOUT, &timeout, sizeof(timeout));
    HINTERNET request = InternetOpenUrlA(session, url, "User-Agent: GuiX-Divulgador/1.0\r\nAccept: application/vnd.github+json\r\n",
        0, INTERNET_FLAG_SECURE | INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE, 0);
    if (!request) {
        DWORD error = GetLastError();
        UpdaterLog(L"Falha ao consultar GitHub (InternetOpenUrl). Codigo WinINet: " + std::to_wstring(error));
        InternetCloseHandle(session); return {};
    }
    DWORD status = 0, statusSize = sizeof(status);
    if (HttpQueryInfoW(request, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &status, &statusSize, nullptr)) {
        if (status != 200) UpdaterLog(L"GitHub respondeu HTTP " + std::to_wstring(status) + L" na consulta de versao.");
    }
    std::string data;
    char buffer[8192]; DWORD got = 0;
    for (;;) {
        if (!InternetReadFile(request, buffer, sizeof(buffer), &got)) {
            UpdaterLog(L"Falha durante a leitura da resposta do GitHub. Codigo WinINet: " + std::to_wstring(GetLastError()));
            data.clear(); break;
        }
        if (!got) break;
        data.append(buffer, got);
    }
    InternetCloseHandle(request); InternetCloseHandle(session);
    return data;
}

static std::string JsonStringValue(const std::string& json, const std::string& key, size_t start = 0) {
    const std::string token = "\"" + key + "\"";
    size_t p = json.find(token, start);
    if (p == std::string::npos) return {};
    p = json.find(':', p + token.size());
    if (p == std::string::npos) return {};
    p = json.find('"', p + 1);
    if (p == std::string::npos) return {};
    ++p;
    std::string value;
    bool escaped = false;
    for (; p < json.size(); ++p) {
        char c = json[p];
        if (escaped) { value.push_back(c); escaped = false; continue; }
        if (c == '\\') { escaped = true; continue; }
        if (c == '"') break;
        value.push_back(c);
    }
    return value;
}

static unsigned long long VersionNumber(const std::string& version) {
    unsigned long long parts[3] = { 0,0,0 };
    size_t p = 0;
    for (int i = 0; i < 3; ++i) {
        while (p < version.size() && (version[p] < '0' || version[p] > '9')) ++p;
        while (p < version.size() && version[p] >= '0' && version[p] <= '9') {
            parts[i] = parts[i] * 10 + (unsigned)(version[p] - '0'); ++p;
        }
    }
    return parts[0] * 1000000000000ULL + parts[1] * 1000000ULL + parts[2];
}

static std::string NarrowVersion() {
    char out[64]{};
    WideCharToMultiByte(CP_UTF8, 0, GUIX_VERSION, -1, out, (int)sizeof(out), nullptr, nullptr);
    return out;
}

static bool DownloadReleaseAsset(const std::string& url, const std::wstring& destination) {
    HINTERNET session = InternetOpenW(L"GuiX-Divulgador-Updater/1.0", INTERNET_OPEN_TYPE_PRECONFIG, nullptr, nullptr, 0);
    if (!session) return false;
    HINTERNET request = InternetOpenUrlA(session, url.c_str(), "User-Agent: GuiX-Divulgador\r\n",
        0, INTERNET_FLAG_SECURE | INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE, 0);
    if (!request) { InternetCloseHandle(session); return false; }
    HANDLE file = CreateFileW(destination.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY, nullptr);
    if (file == INVALID_HANDLE_VALUE) { InternetCloseHandle(request); InternetCloseHandle(session); return false; }
    char buffer[16384]; DWORD got = 0, written = 0; bool ok = true;
    for (;;) {
        if (!InternetReadFile(request, buffer, sizeof(buffer), &got)) { ok = false; break; }
        if (!got) break;
        if (!WriteFile(file, buffer, got, &written, nullptr) || written != got) { ok = false; break; }
    }
    FlushFileBuffers(file); CloseHandle(file);
    InternetCloseHandle(request); InternetCloseHandle(session);
    if (ok) {
        WIN32_FILE_ATTRIBUTE_DATA info{};
        HANDLE check = CreateFileW(destination.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        BYTE signature[2]{}; DWORD read = 0;
        if (check == INVALID_HANDLE_VALUE || !GetFileAttributesExW(destination.c_str(), GetFileExInfoStandard, &info) ||
            !ReadFile(check, signature, sizeof(signature), &read, nullptr) || read != 2 || signature[0] != 'M' || signature[1] != 'Z' ||
            (((ULONGLONG)info.nFileSizeHigh << 32) | info.nFileSizeLow) < 100000ULL) ok = false;
        if (check != INVALID_HANDLE_VALUE) CloseHandle(check);
    }
    if (!ok) DeleteFileW(destination.c_str());
    return ok;
}

static std::wstring PsQuote(const std::wstring& value) {
    std::wstring out = L"'";
    for (wchar_t c : value) { out += c; if (c == L'\'') out += L'\''; }
    out += L"'"; return out;
}

static bool StartUpdateApply(const std::wstring& downloadedExe) {
    wchar_t current[MAX_PATH]{}, tempDir[MAX_PATH]{}, scriptPath[MAX_PATH]{};
    GetModuleFileNameW(nullptr, current, MAX_PATH);
    if (!GetTempPathW(MAX_PATH, tempDir)) return false;
    if (!GetTempFileNameW(tempDir, L"gxu", 0, scriptPath)) return false;
    wchar_t localAppData[MAX_PATH]{};
    GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData, MAX_PATH);
    const std::wstring updaterLog = std::wstring(localAppData) + L"\\GuiX Divulgador\\updater.log";
    std::wstring script =
        L"$target=" + PsQuote(current) + L"; $download=" + PsQuote(downloadedExe) +
        L"; $log=" + PsQuote(updaterLog) + L"; $owner=" + std::to_wstring(GetCurrentProcessId()) + L"; "
        L"function Log($m){try{Add-Content -LiteralPath $log -Value ('['+(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')+'] UPDATER: '+$m) -Encoding UTF8}catch{}}; "
        L"Log('Helper iniciado'); "
        L"while(Get-Process -Id $owner -ErrorAction SilentlyContinue){Start-Sleep -Milliseconds 300}; "
        L"Log('Processo anterior encerrado'); "
        L"try { Copy-Item -LiteralPath $download -Destination $target -Force -ErrorAction Stop; "
        L"if(-not(Test-Path -LiteralPath $target)){throw 'Executavel de destino nao encontrado apos copia'}; "
        L"Log('Executavel substituido com sucesso'); "
        L"Start-Process -FilePath $target -ErrorAction Stop; Log('Nova versao iniciada'); "
        L"Remove-Item -LiteralPath $download -Force -ErrorAction SilentlyContinue; } "
        L"catch { Log('ERRO: '+$_.Exception.Message); Add-Type -AssemblyName System.Windows.Forms; "
        L"[System.Windows.Forms.MessageBox]::Show(('Falha ao instalar a atualizacao: '+$_.Exception.Message),'GuiX Divulgador') } "
        L"finally { Log('Helper finalizado'); Remove-Item -LiteralPath $PSCommandPath -Force -ErrorAction SilentlyContinue }";
    HANDLE f = CreateFileW(scriptPath, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    const WORD bom = 0xFEFF;
    DWORD written = 0;
    WriteFile(f, &bom, sizeof(bom), &written, nullptr);
    WriteFile(f, script.data(), (DWORD)(script.size() * sizeof(wchar_t)), &written, nullptr);
    CloseHandle(f);
    // PowerShell -File exige extensao .ps1. GetTempFileNameW cria .tmp,
    // entao renomeamos o script antes de executa-lo.
    std::wstring ps1Path = std::wstring(scriptPath) + L".ps1";
    if (!MoveFileExW(scriptPath, ps1Path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        UpdaterLog(L"Falha ao renomear o script temporario para .ps1. Codigo: " + std::to_wstring(GetLastError()));
        DeleteFileW(scriptPath);
        return false;
    }
    std::wstring args = L"-NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File \"" + ps1Path + L"\"";
    HINSTANCE launched = ShellExecuteW(nullptr, L"open", L"powershell.exe", args.c_str(), nullptr, SW_HIDE);
    if ((INT_PTR)launched <= 32) { UpdaterLog(L"Falha ao iniciar PowerShell. Codigo ShellExecute: " + std::to_wstring((INT_PTR)launched)); DeleteFileW(ps1Path.c_str()); return false; }
    return true;
}

static void CheckForUpdates() {
    UpdaterLog(L"Iniciando verificacao. Versao instalada: " + std::wstring(GUIX_VERSION));
    const std::string json = HttpGetText(GUIX_RELEASE_API);
    if (json.empty()) {
        UpdaterLog(L"Nao foi possivel obter os dados da ultima Release. O aplicativo sera aberto normalmente.");
        return;
    }

    const std::string latest = JsonStringValue(json, "tag_name");
    if (latest.empty()) {
        UpdaterLog(L"Resposta do GitHub recebida, mas tag_name nao foi encontrada.");
        return;
    }
    UpdaterLog(L"Ultima versao publicada no GitHub: " + std::wstring(latest.begin(), latest.end()));
    if (VersionNumber(latest) <= VersionNumber(NarrowVersion())) {
        UpdaterLog(L"O aplicativo ja esta atualizado.");
        return;
    }

    const size_t assets = json.find("\"assets\"");
    if (assets == std::string::npos) {
        UpdaterLog(L"A Release mais recente nao contem a lista de assets.");
        MessageBoxW(nullptr, L"Uma nova versão foi encontrada, mas o arquivo de atualização ainda não está disponível. Tente novamente mais tarde.",
            L"GuiX Divulgador", MB_ICONWARNING | MB_TOPMOST | MB_SETFOREGROUND);
        return;
    }

    const std::string nameToken = "\"name\"";
    size_t namePos = json.find(nameToken, assets);
    std::string downloadUrl;
    while (namePos != std::string::npos) {
        const size_t nextName = json.find(nameToken, namePos + nameToken.size());
        const std::string assetName = JsonStringValue(json, "name", namePos);
        if (assetName == "gtaspam.exe") {
            // O objeto do asset possui um objeto uploader aninhado. Nao procure o primeiro
            // '}' para delimita-lo: browser_download_url vem depois desse objeto interno.
            const size_t urlPos = json.find("\"browser_download_url\"", namePos);
            if (urlPos != std::string::npos && (nextName == std::string::npos || urlPos < nextName))
                downloadUrl = JsonStringValue(json, "browser_download_url", namePos);
            break;
        }
        namePos = nextName;
    }

    if (downloadUrl.empty()) {
        UpdaterLog(L"A versao nova existe, mas o asset gtaspam.exe nao foi localizado na resposta. Verifique a Release.");
        MessageBoxW(nullptr, L"Uma nova versão foi encontrada, mas o arquivo GTASPAM.EXE não foi localizado na publicação. Avise o administrador.",
            L"GuiX Divulgador", MB_ICONWARNING | MB_TOPMOST | MB_SETFOREGROUND);
        return;
    }

    UpdaterLog(L"Arquivo de atualizacao localizado. Exibindo confirmacao ao usuario.");
    const int choice = MessageBoxW(nullptr,
        (L"Uma nova versao do GuiX Divulgador (" + std::wstring(latest.begin(), latest.end()) +
         L") está disponível.\n\nVersão instalada: " + GUIX_VERSION +
         L"\n\nDeseja baixar e instalar agora? Suas mensagens e configurações serão preservadas.").c_str(),
        L"Atualização disponível - GuiX Divulgador",
        MB_ICONINFORMATION | MB_YESNO | MB_DEFBUTTON1 | MB_TOPMOST | MB_SETFOREGROUND);
    if (choice != IDYES) {
        UpdaterLog(L"Usuario escolheu atualizar depois.");
        return;
    }

    wchar_t tempDir[MAX_PATH]{}, tempExe[MAX_PATH]{};
    if (!GetTempPathW(MAX_PATH, tempDir) || !GetTempFileNameW(tempDir, L"gxu", 0, tempExe)) {
        UpdaterLog(L"Falha ao preparar arquivo temporario para download.");
        MessageBoxW(nullptr, L"Não foi possível preparar o download.", L"GuiX Divulgador", MB_ICONERROR | MB_TOPMOST);
        return;
    }
    DeleteFileW(tempExe);
    std::wstring downloadPath = tempExe;
    downloadPath += L".exe";
    UpdaterLog(L"Iniciando download do executavel de atualizacao.");
    if (!DownloadReleaseAsset(downloadUrl, downloadPath)) {
        UpdaterLog(L"Download falhou ou o arquivo baixado nao passou na validacao MZ/tamanho.");
        MessageBoxW(nullptr, L"Não foi possível baixar a atualização. Verifique sua conexão e tente novamente.",
            L"GuiX Divulgador", MB_ICONERROR | MB_TOPMOST);
        return;
    }
    UpdaterLog(L"Download concluido e executavel validado.");
    if (!StartUpdateApply(downloadPath)) {
        UpdaterLog(L"Falha ao iniciar o processo que substitui o executavel.");
        DeleteFileW(downloadPath.c_str());
        MessageBoxW(nullptr, L"Não foi possível iniciar o instalador da atualização.",
            L"GuiX Divulgador", MB_ICONERROR | MB_TOPMOST);
        return;
    }
    UpdaterLog(L"Instalador iniciado. Encerrando versao atual para permitir a substituicao.");
    ExitProcess(0);
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE, LPSTR, int) {
    CheckForUpdates();
    INITCOMMONCONTROLSEX controls{ sizeof(controls), ICC_TAB_CLASSES };
    InitCommonControlsEx(&controls);
    // Ícones incorporados no executável: a atualização de um único EXE mantém a identidade visual.
    g_appIconBig = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(IDI_GUIX_APP), IMAGE_ICON, 48, 48, LR_DEFAULTCOLOR);
    g_appIconSmall = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(IDI_GUIX_APP), IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR);
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.hIcon = g_appIconBig;
    wc.hIconSm = g_appIconSmall;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = L"GtaSpam";
    RegisterClassExW(&wc);

    g_main = CreateWindowExW(0, L"GtaSpam", L"GuiX Divulgador",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN,
        CW_USEDEFAULT, CW_USEDEFAULT, 600, 700, nullptr, nullptr, inst, nullptr);
    ShowWindow(g_main, SW_SHOW);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
