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
#include <cmath>
#include <random>
#include <string>
#include <thread>
#include <vector>
#include <wininet.h>
#include <shellapi.h>
#include <sstream>

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "wininet.lib")
#pragma comment(lib, "shell32.lib")

static constexpr wchar_t GUIX_VERSION[] = L"1.0.2";
static constexpr char GUIX_RELEASE_API[] = "https://api.github.com/repos/shaindowfelipe-ship-it/GuiX-Divulgador/releases/latest";

enum { ID_INTERVAL, ID_BURST, ID_REST, ID_START, ID_STOP,
       ID_LOG, ID_STATUS, ID_CLEAR, ID_TAB, ID_MSG_EDIT, ID_MSG_COUNT,
       ID_MSG_SAVE, ID_MSG1, ID_MSG2, ID_MSG3, ID_MSG4, ID_MSG5, ID_MSG6, ID_MSG7, ID_MSG8, ID_MSG9, ID_MSG10, ID_TAB_CUSTOM, ID_COUNTDOWN,
       ID_TAB_SESSION, ID_SESSION_START, ID_SESSION_PAUSE, ID_SESSION_RESET, ID_SESSION_STATUS, ID_SESSION_MINUTES, ID_SESSION_NOW,
       ID_HINT_MAIN = 5001, ID_HINT_CUSTOM = 5002, ID_HINT_SESSION = 5003, ID_HINT_ALT = 5004 };

static constexpr UINT WM_APP_LOG = WM_APP + 1;
static constexpr UINT WM_APP_STATUS = WM_APP + 2;
static constexpr UINT WM_APP_COUNTDOWN = WM_APP + 3;
static constexpr UINT WM_APP_SESSION = WM_APP + 4;
static constexpr UINT WM_APP_ALT = WM_APP + 5;
static constexpr UINT WM_APP_START_BOT = WM_APP + 6;
static constexpr UINT WM_APP_STOP_BOT = WM_APP + 7;

static HWND g_log, g_status, g_interval, g_burst, g_rest, g_main, g_game;
static HWND g_tab, g_messageEdit, g_messageCount, g_countdown, g_sessionStatus, g_sessionMinutes;
static std::vector<HWND> g_panelControls, g_customControls, g_sessionControls;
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
static std::atomic<int> g_sessionSeconds{1800};
static std::atomic<int> g_sessionIntervalMinutes{30};
static std::atomic<bool> g_sessionChangeRequested{false};
static std::atomic<bool> g_sessionTransition{false};
static std::atomic<bool> g_messageInProgress{false};
static HBRUSH g_darkBrush = nullptr;
static HBRUSH g_editBrush = nullptr;
static HFONT g_uiFont = nullptr;
static HICON g_appIcon = nullptr;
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
        if (g_uiFont) SendMessageW(control, WM_SETFONT, (WPARAM)g_uiFont, TRUE);
        if (g_buildPage == 0) g_panelControls.push_back(control);
        else if (g_buildPage == 1) g_customControls.push_back(control);
        else g_sessionControls.push_back(control);
    }
    return control;
}

static HWND MkHint(const wchar_t* text, int x, int y, int w, int h, int id) {
    return Mk(L"STATIC", text, SS_OWNERDRAW, x, y, w, h, id);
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
    wchar_t path[MAX_PATH]{};
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    std::wstring result(path);
    const size_t slash = result.find_last_of(L"\\\\/");
    if (slash != std::wstring::npos) result.resize(slash + 1);
    result += L"GuiXDivulgador.ini";
    return result;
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
        if (MENSAGENS[i].size() > 140) MENSAGENS[i].resize(140);
    }
}

static void UpdateMessageCount() {
    if (!g_messageEdit || !g_messageCount) return;
    const int count = GetWindowTextLengthW(g_messageEdit);
    wchar_t label[160]{};
    _snwprintf_s(label, _countof(label), _TRUNCATE,
        L"%d / 140 caracteres", count);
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
    if (value.size() > 140) value.resize(140);
    SetWindowTextW(g_messageEdit, value.c_str());
    UpdateMessageCount();
    {
        std::lock_guard<std::mutex> lock(g_messageMutex);
        MENSAGENS[g_selectedMessage] = value;
    }
    wchar_t key[24]{};
    _snwprintf_s(key, _countof(key), _TRUNCATE, L"Mensagem%d", g_selectedMessage + 1);
    const std::wstring path = ConfigPath();
    if (WritePrivateProfileStringW(L"Mensagens", key, value.c_str(), path.c_str())) {
        Log(L"Mensagem %d personalizada e salva (%d caracteres).",
            g_selectedMessage + 1, length);
        Status(L"Personalização salva com sucesso");
    } else {
        Log(L"Erro ao gravar o arquivo de personalização.");
    }
}

static void ShowPage(int page) {
    for (HWND h : g_panelControls) ShowWindow(h, page == 0 ? SW_SHOW : SW_HIDE);
    for (HWND h : g_customControls) ShowWindow(h, page == 1 ? SW_SHOW : SW_HIDE);
    for (HWND h : g_sessionControls) ShowWindow(h, page == 2 ? SW_SHOW : SW_HIDE);
    if (page == 1) LoadEditorMessage(g_selectedMessage);
}

static void WaitMinutes(int minutes, const wchar_t* label) {
    const long long totalMs = (long long)minutes * 60LL * 1000LL;
    for (long long elapsed = 0; elapsed < totalMs && g_run; elapsed += 250) {
        while (g_run && g_sessionTransition) { Status(L"Divulgação pausada durante a troca de sessão"); Sleep(250); }
        if (elapsed == 0) Status(std::wstring(label) + L" " + std::to_wstring(minutes) + L" min...");
        Sleep(250);
    }
}

static void Worker() {
    // Tempo inicial para o usuário voltar ao GTA e pressionar ESC antes do primeiro envio.
    for (int remaining = 10; remaining > 0 && g_run; --remaining) {
        Status(L"Volte ao GTA e pressione ESC");
        PostMessageW(g_main, WM_APP_COUNTDOWN, (WPARAM)remaining, 0);
        Beep(880, 120);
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
    if (g_th.joinable()) g_th.join();
    g_th = std::thread(Worker);
    Log(L"Bot de Divulgação Iniciado!");
}

static void Stop() {
    if (!g_run) return;
    g_run = false;
    if (g_th.joinable()) g_th.join();
    Status(L"Parado");
    Log(L"Parado.");
}

static void BuildUi() {
    // Abas próprias: elimina completamente o fundo branco do TabControl do Windows.
    g_buildPage = 0;
    Mk(L"BUTTON", L"PAINEL", BS_OWNERDRAW, 20, 70, 180, 38, ID_TAB);
    Mk(L"BUTTON", L"PERSONALIZAÇÃO", BS_OWNERDRAW, 204, 70, 180, 38, ID_TAB_CUSTOM);
    Mk(L"BUTTON", L"NOVA SESSÃO", BS_OWNERDRAW, 388, 70, 192, 38, ID_TAB_SESSION);
    // As abas ficam visíveis nas três páginas; não pertencem a nenhum painel.
    g_panelControls.resize(g_panelControls.size() - 3);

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
    MkHint(L"DICA  |  Após a última mensagem preenchida, um novo ciclo começa automaticamente.",
       x, 218, 502, 34, ID_HINT_MAIN);
    Mk(L"BUTTON", L"INICIAR BOT", BS_OWNERDRAW | BS_DEFPUSHBUTTON, x, 262, 150, 44, ID_START);
    Mk(L"BUTTON", L"PARAR", BS_OWNERDRAW, x + 166, 262, 150, 44, ID_STOP);
    Mk(L"BUTTON", L"LIMPAR LOG", BS_OWNERDRAW, x + 332, 262, 150, 44, ID_CLEAR);
    g_status = Mk(L"STATIC", L"●  PARADO  |  F8 para iniciar", 0, x, 328, 400, 22, ID_STATUS);
    g_countdown = Mk(L"STATIC", L"", SS_CENTER | SS_CENTERIMAGE, x + 425, 318, 65, 38, ID_COUNTDOWN);
    Mk(L"STATIC", L"ATIVIDADE DO BOT", 0, x, 360, 250, 18, 0);
    g_log = Mk(L"RICHEDIT50W", L"", WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY,
               x, 384, 502, 142, ID_LOG, WS_EX_CLIENTEDGE);
    if (g_log) {
        // RichEdit não respeita WM_CTLCOLOREDIT como um EDIT comum.
        SendMessageW(g_log, EM_SETBKGNDCOLOR, 0, RGB(12, 10, 8));
        CHARFORMAT2W logFormat{};
        logFormat.cbSize = sizeof(logFormat);
        logFormat.dwMask = CFM_COLOR | CFM_BACKCOLOR;
        logFormat.crTextColor = RGB(238, 214, 164);
        logFormat.crBackColor = RGB(12, 10, 8);
        SendMessageW(g_log, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&logFormat);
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
    Mk(L"STATIC", L"TEXTO DA MENSAGEM SELECIONADA (MÁXIMO 140 CARACTERES)", 0, x, 248, 500, 18, 0);
    g_messageEdit = Mk(L"EDIT", L"", ES_MULTILINE | ES_AUTOVSCROLL | WS_VSCROLL |
                       WS_TABSTOP | ES_WANTRETURN, x, 272, 502, 170, ID_MSG_EDIT, WS_EX_CLIENTEDGE);
    SendMessageW(g_messageEdit, EM_LIMITTEXT, 140, 0);
    g_messageCount = Mk(L"STATIC", L"0 / 140 caracteres",
                        0, x, 448, 510, 22, ID_MSG_COUNT);
    Mk(L"BUTTON", L"SALVAR ALTERAÇÕES", BS_OWNERDRAW, x, 482, 210, 42, ID_MSG_SAVE);
    MkHint(L"DICA  |  Slots vazios são ignorados. Só as mensagens preenchidas são enviadas, em sequência.",
        x, 536, 502, 38, ID_HINT_CUSTOM);

    g_buildPage = 2;
    Mk(L"STATIC", L"TROCA AUTOMÁTICA DE SESSÃO", 0, x, 126, 480, 24, 0);
    Mk(L"STATIC", L"Defina quantos minutos deseja permanecer em cada sessão:", 0, x, 160, 440, 20, 0);
    g_sessionMinutes = Mk(L"EDIT", L"30", ES_NUMBER | ES_CENTER | WS_TABSTOP, x, 188, 100, 34, ID_SESSION_MINUTES, WS_EX_CLIENTEDGE);
    Mk(L"STATIC", L"minutos (1 a 240)", 0, x + 112, 196, 180, 20, 0);
    g_sessionStatus = Mk(L"STATIC", L"30:00 restantes | Aguardando início", 0, x, 238, 510, 34, ID_SESSION_STATUS);
    Mk(L"BUTTON", L"INICIAR CONTAGEM", BS_OWNERDRAW, x, 294, 155, 46, ID_SESSION_START);
    Mk(L"BUTTON", L"PAUSAR", BS_OWNERDRAW, x + 170, 294, 145, 46, ID_SESSION_PAUSE);
    Mk(L"BUTTON", L"REINICIAR", BS_OWNERDRAW, x + 330, 294, 155, 46, ID_SESSION_RESET);
    Mk(L"BUTTON", L"TROCAR AGORA", BS_OWNERDRAW, x, 354, 485, 44, ID_SESSION_NOW);
    MkHint(L"AVISO  |  Ao trocar, o divulgador conclui a mensagem atual, pausa os envios e continua pela próxima após a tentativa de troca.",
        x, 412, 502, 48, ID_HINT_SESSION);
    MkHint(L"ATALHO  |  ALT solicita a troca para uma nova Sessão Pública. A confirmação continua sendo feita pelo próprio GTA.",
        x, 470, 502, 48, ID_HINT_ALT);

    g_buildPage = 0;
    Mk(L"STATIC", L"V.1.16", SS_RIGHT, x + 420, 585, 110, 18, 0);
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
                    CHARFORMAT2W cf{};
                    cf.cbSize = sizeof(cf);
                    cf.dwMask = CFM_COLOR | CFM_BOLD | CFM_BACKCOLOR;
                    if (w) {
                        cf.dwEffects = CFE_BOLD;
                        cf.crTextColor = RGB(35, 190, 255);
                        cf.crBackColor = RGB(8, 35, 62);
                    } else {
                        cf.dwEffects = 0;
                        cf.crTextColor = RGB(238, 214, 164);
                        cf.crBackColor = RGB(27, 22, 15);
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
            g_darkBrush = CreateSolidBrush(RGB(12, 10, 8));
            g_editBrush = CreateSolidBrush(RGB(27, 22, 15));
            g_uiFont = CreateFontW(17, 0, 0, 0, FW_MEDIUM, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
            wchar_t exePath[MAX_PATH]{};
            GetModuleFileNameW(nullptr, exePath, MAX_PATH);
            std::wstring iconPath(exePath);
            const size_t iconSlash = iconPath.find_last_of(L"\\\\/");
            if (iconSlash != std::wstring::npos) iconPath.resize(iconSlash + 1);
            iconPath += L"GuiX.ico";
            g_appIcon = (HICON)LoadImageW(nullptr, iconPath.c_str(), IMAGE_ICON, 64, 64, LR_LOADFROMFILE);
            if (g_appIcon) {
                SendMessageW(h, WM_SETICON, ICON_BIG, (LPARAM)g_appIcon);
                SendMessageW(h, WM_SETICON, ICON_SMALL, (LPARAM)g_appIcon);
            }
            LoadLibraryW(L"Msftedit.dll");
            LoadMessages();
            BuildUi();
            {
                int savedMinutes = (int)GetPrivateProfileIntW(L"Sessao", L"Minutos", 30, ConfigPath().c_str());
                if (savedMinutes < 1 || savedMinutes > 240) savedMinutes = 30;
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
            SetTimer(h, 1, 90, nullptr);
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
            HDC dc = BeginPaint(h, &ps);
            RECT rc; GetClientRect(h, &rc);
            HBRUSH panel = CreateSolidBrush(RGB(25, 19, 11));
            RECT head = { 12, 12, rc.right - 12, 60 };
            FillRect(dc, &head, panel);
            HPEN pen = CreatePen(PS_SOLID, 2, RGB(225, 166, 52));
            HGDIOBJ oldPen = SelectObject(dc, pen);
            HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
            RoundRect(dc, 12, 12, rc.right - 12, 60, 12, 12);
            SelectObject(dc, oldBrush);
            SelectObject(dc, oldPen);
            DeleteObject(pen);
            DeleteObject(panel);

            // Emblema GuiX animado: aro duplo, estrela central e pontos orbitais.
            const int cx = 43, cy = 36;
            HPEN ring = CreatePen(PS_SOLID, 2, RGB(221, 164, 55));
            HPEN inner = CreatePen(PS_SOLID, 1, RGB(112, 78, 29));
            HBRUSH emblemFill = CreateSolidBrush(RGB(39, 27, 12));
            HGDIOBJ prevPen = SelectObject(dc, ring);
            HGDIOBJ prevBrush = SelectObject(dc, emblemFill);
            Ellipse(dc, cx - 23, cy - 23, cx + 23, cy + 23);
            SelectObject(dc, inner);
            SelectObject(dc, GetStockObject(NULL_BRUSH));
            Ellipse(dc, cx - 18, cy - 18, cx + 18, cy + 18);
            SelectObject(dc, prevBrush);
            SelectObject(dc, prevPen);
            DeleteObject(ring); DeleteObject(inner); DeleteObject(emblemFill);

            POINT star[10]{};
            for (int i = 0; i < 10; ++i) {
                const double angle = -1.57079632679 + i * 3.14159265359 / 5.0;
                const int radius = (i % 2 == 0) ? 13 : 6;
                star[i].x = cx + (int)(std::cos(angle) * radius);
                star[i].y = cy + (int)(std::sin(angle) * radius);
            }
            HPEN starPen = CreatePen(PS_SOLID, 1, RGB(255, 218, 133));
            HBRUSH starBrush = CreateSolidBrush(RGB(218, 151, 35));
            prevPen = SelectObject(dc, starPen);
            prevBrush = SelectObject(dc, starBrush);
            Polygon(dc, star, 10);
            SelectObject(dc, prevPen); SelectObject(dc, prevBrush);
            DeleteObject(starPen); DeleteObject(starBrush);

            for (int i = 0; i < 4; ++i) {
                const double a = (g_animPhase * 0.055) + i * 1.57079632679;
                const int ox = cx + (int)(std::cos(a) * 25);
                const int oy = cy + (int)(std::sin(a) * 25);
                const int r = (i == 0) ? 3 : 2;
                HBRUSH glow = CreateSolidBrush(i == 0 ? RGB(255, 231, 165) : RGB(190, 132, 38));
                HGDIOBJ old = SelectObject(dc, glow);
                Ellipse(dc, ox-r, oy-r, ox+r+1, oy+r+1);
                SelectObject(dc, old); DeleteObject(glow);
            }

            HFONT font = CreateFontW(30, 0, 0, 0, FW_HEAVY, TRUE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_OUTLINE_PRECIS, CLIP_DEFAULT_PRECIS,
                CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Bahnschrift");
            HGDIOBJ oldFont = SelectObject(dc, font);
            SetBkMode(dc, TRANSPARENT);
            const wchar_t* brand = L"GuiX Divulgador";
            int tx = 80;
            for (int i = 0; brand[i] != 0; ++i) {
                wchar_t ch[2] = { brand[i], 0 };
                SIZE cw{};
                GetTextExtentPoint32W(dc, ch, 1, &cw);
                int wave = (i - (g_animPhase / 2)) % 18;
                if (wave < 0) wave += 18;
                COLORREF c = (wave < 3) ? RGB(255, 248, 214) :
                             (wave < 8) ? RGB(255, 211, 111) : RGB(210, 151, 53);
                SetTextColor(dc, RGB(66, 39, 10));
                TextOutW(dc, tx - 2, 20, ch, 1);
                SetTextColor(dc, c);
                TextOutW(dc, tx, 18, ch, 1);
                tx += cw.cx;
            }
            SelectObject(dc, oldFont);
            DeleteObject(font);

            HFONT subFont = CreateFontW(10, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Bahnschrift");
            oldFont = SelectObject(dc, subFont);
            SetTextColor(dc, RGB(165, 135, 83));
            TextOutW(dc, 82, 43, L"PREMIUM AUTOMATION", 18);
            SelectObject(dc, oldFont); DeleteObject(subFont);

            // Indicador de atividade discreto no canto superior direito.
            HBRUSH led = CreateSolidBrush((g_animPhase % 12 < 6) ? RGB(93, 214, 151) : RGB(49, 125, 87));
            HGDIOBJ oldLed = SelectObject(dc, led);
            Ellipse(dc, rc.right - 126, 29, rc.right - 116, 39);
            SelectObject(dc, oldLed); DeleteObject(led);
            HFONT stateFont = CreateFontW(10, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Bahnschrift");
            oldFont = SelectObject(dc, stateFont);
            SetTextColor(dc, RGB(180, 190, 164));
            TextOutW(dc, rc.right - 110, 29, L"SYSTEM READY", 12);
            SelectObject(dc, oldFont); DeleteObject(stateFont);

            // Neve premium em camadas: flocos pequenos ao fundo e cristais maiores em primeiro plano.
            const int snowWidth = (std::max)(1, (int)rc.right - 36);
            const int snowHeight = (std::max)(1, (int)rc.bottom - 92);
            HPEN snowPens[3] = {
                CreatePen(PS_SOLID, 1, RGB(88, 82, 70)),
                CreatePen(PS_SOLID, 1, RGB(151, 132, 96)),
                CreatePen(PS_SOLID, 1, RGB(224, 211, 181))
            };
            HGDIOBJ oldSnowPen = SelectObject(dc, snowPens[0]);
            for (int i = 0; i < 58; ++i) {
                const int speed = 1 + (i % 4);
                const int drift = (int)(std::sin((g_animPhase + i * 17) * 0.035) * (3 + i % 5));
                int sx = 18 + (i * 97 + g_animPhase * speed / 3 + drift + snowWidth * 4) % snowWidth;
                int sy = 72 + (i * 61 + g_animPhase * speed) % snowHeight;
                const int size = (i % 13 == 0) ? 4 : ((i % 4 == 0) ? 3 : 1);
                SelectObject(dc, snowPens[i % 3]);
                if (size <= 1) {
                    MoveToEx(dc, sx, sy, nullptr); LineTo(dc, sx + 1, sy + 1);
                } else {
                    MoveToEx(dc, sx - size, sy, nullptr); LineTo(dc, sx + size + 1, sy);
                    MoveToEx(dc, sx, sy - size, nullptr); LineTo(dc, sx, sy + size + 1);
                    if (size == 4) {
                        MoveToEx(dc, sx - 2, sy - 2, nullptr); LineTo(dc, sx + 3, sy + 3);
                        MoveToEx(dc, sx + 2, sy - 2, nullptr); LineTo(dc, sx - 3, sy + 3);
                    }
                }
            }
            SelectObject(dc, oldSnowPen);
            for (HPEN p : snowPens) DeleteObject(p);
            EndPaint(h, &ps);
            return 0;
        }
        case WM_TIMER:
            ++g_animPhase;
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        case WM_CTLCOLORSTATIC: {
            HDC dc = (HDC)w;
            if ((HWND)l == g_countdown) {
                SetTextColor(dc, RGB(255, 45, 45));
                SetBkColor(dc, RGB(12, 10, 8));
                SetBkMode(dc, OPAQUE);
                return (LRESULT)g_darkBrush;
            }
            SetTextColor(dc, RGB(238, 214, 164));
            SetBkColor(dc, RGB(12, 10, 8));
            SetBkMode(dc, OPAQUE);
            return (LRESULT)g_darkBrush;
        }
        case WM_CTLCOLOREDIT: {
            HDC dc = (HDC)w;
            SetTextColor(dc, RGB(255, 237, 196));
            SetBkColor(dc, RGB(27, 22, 15));
            return (LRESULT)g_editBrush;
        }
        case WM_DRAWITEM: {
            DRAWITEMSTRUCT* dis = (DRAWITEMSTRUCT*)l;
            if (dis->CtlType == ODT_STATIC &&
                (dis->CtlID == ID_HINT_MAIN || dis->CtlID == ID_HINT_CUSTOM ||
                 dis->CtlID == ID_HINT_SESSION || dis->CtlID == ID_HINT_ALT)) {
                HBRUSH bubble = CreateSolidBrush(RGB(58, 34, 13));
                HPEN outline = CreatePen(PS_SOLID, 1, RGB(231, 139, 43));
                HGDIOBJ oldPen = SelectObject(dis->hDC, outline);
                HGDIOBJ oldBrush = SelectObject(dis->hDC, bubble);
                RoundRect(dis->hDC, dis->rcItem.left + 1, dis->rcItem.top + 1,
                    dis->rcItem.right - 1, dis->rcItem.bottom - 1, 12, 12);
                SelectObject(dis->hDC, oldPen);
                SelectObject(dis->hDC, oldBrush);
                DeleteObject(outline);
                DeleteObject(bubble);

                RECT accent = dis->rcItem;
                accent.left += 8; accent.top += 7; accent.bottom -= 7; accent.right = accent.left + 3;
                HBRUSH accentBrush = CreateSolidBrush(RGB(255, 157, 54));
                FillRect(dis->hDC, &accent, accentBrush);
                DeleteObject(accentBrush);

                RECT textRect = dis->rcItem;
                textRect.left += 19; textRect.right -= 10;
                textRect.top += 3; textRect.bottom -= 3;
                SetBkMode(dis->hDC, TRANSPARENT);
                SetTextColor(dis->hDC, RGB(255, 226, 188));
                HFONT hintFont = CreateFontW(13, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                    DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                    CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
                HGDIOBJ previousFont = SelectObject(dis->hDC, hintFont);
                wchar_t hint[512]{};
                GetWindowTextW(dis->hwndItem, hint, (int)_countof(hint));
                DrawTextW(dis->hDC, hint, -1, &textRect, DT_LEFT | DT_VCENTER | DT_WORDBREAK);
                SelectObject(dis->hDC, previousFont);
                DeleteObject(hintFont);
                return TRUE;
            }
            if (dis->CtlType == ODT_BUTTON) {
                if (dis->CtlID == ID_TAB || dis->CtlID == ID_TAB_CUSTOM || dis->CtlID == ID_TAB_SESSION) {
                    const bool active = (dis->CtlID == ID_TAB && g_activePage == 0) ||
                                        (dis->CtlID == ID_TAB_CUSTOM && g_activePage == 1) ||
                                        (dis->CtlID == ID_TAB_SESSION && g_activePage == 2);
                    COLORREF tabFill = active ? RGB(49, 32, 10) : RGB(19, 16, 13);
                    HBRUSH tb = CreateSolidBrush(tabFill);
                    HPEN tp = CreatePen(PS_SOLID, active ? 2 : 1,
                        active ? RGB(242, 181, 55) : RGB(105, 79, 39));
                    HGDIOBJ op = SelectObject(dis->hDC, tp);
                    HGDIOBJ ob = SelectObject(dis->hDC, tb);
                    RoundRect(dis->hDC, dis->rcItem.left + 1, dis->rcItem.top + 1,
                        dis->rcItem.right - 1, dis->rcItem.bottom - 1, 12, 12);
                    SelectObject(dis->hDC, op); SelectObject(dis->hDC, ob);
                    SetBkMode(dis->hDC, TRANSPARENT);
                    SetTextColor(dis->hDC, active ? RGB(255, 218, 126) : RGB(177, 151, 103));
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
                COLORREF fill = (dis->CtlID == ID_START || dis->CtlID == ID_SESSION_START) ? RGB(142, 96, 20) :
                                (dis->CtlID == ID_STOP || dis->CtlID == ID_SESSION_PAUSE) ? RGB(93, 35, 27) : RGB(67, 49, 25);
                if (dis->itemState & ODS_SELECTED)
                    fill = (dis->CtlID == ID_START || dis->CtlID == ID_SESSION_START) ? RGB(105, 70, 15) :
                           (dis->CtlID == ID_STOP || dis->CtlID == ID_SESSION_PAUSE) ? RGB(68, 25, 20) : RGB(48, 35, 18);
                HBRUSH br = CreateSolidBrush(fill);
                HPEN pn = CreatePen(PS_SOLID, 1, (dis->CtlID == ID_START || dis->CtlID == ID_SESSION_START) ? RGB(255, 210, 95) :
                                    (dis->CtlID == ID_STOP || dis->CtlID == ID_SESSION_PAUSE) ? RGB(190, 92, 65) : RGB(185, 143, 70));
                HGDIOBJ op = SelectObject(dis->hDC, pn);
                HGDIOBJ ob = SelectObject(dis->hDC, br);
                RoundRect(dis->hDC, dis->rcItem.left + 1, dis->rcItem.top + 1,
                    dis->rcItem.right - 1, dis->rcItem.bottom - 1, 12, 12);
                SelectObject(dis->hDC, op); SelectObject(dis->hDC, ob);
                SetBkMode(dis->hDC, TRANSPARENT);
                SetTextColor(dis->hDC, RGB(255, 255, 255));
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
                    break;
                case ID_TAB_CUSTOM:
                    g_activePage = 1; ShowPage(1);
                    InvalidateRect(g_main, nullptr, FALSE);
                    InvalidateRect(GetDlgItem(g_main, ID_TAB), nullptr, TRUE);
                    InvalidateRect(GetDlgItem(g_main, ID_TAB_CUSTOM), nullptr, TRUE);
                    InvalidateRect(GetDlgItem(g_main, ID_TAB_SESSION), nullptr, TRUE);
                    break;
                case ID_TAB_SESSION:
                    g_activePage = 2; ShowPage(2);
                    InvalidateRect(g_main, nullptr, FALSE);
                    InvalidateRect(GetDlgItem(g_main, ID_TAB), nullptr, TRUE);
                    InvalidateRect(GetDlgItem(g_main, ID_TAB_CUSTOM), nullptr, TRUE);
                    InvalidateRect(GetDlgItem(g_main, ID_TAB_SESSION), nullptr, TRUE);
                    break;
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
            if (g_keyboardHook) {
                UnhookWindowsHookEx(g_keyboardHook);
                g_keyboardHook = nullptr;
            }
            if (g_darkBrush) DeleteObject(g_darkBrush);
            if (g_editBrush) DeleteObject(g_editBrush);
            if (g_uiFont) DeleteObject(g_uiFont);
            if (g_appIcon) DestroyIcon(g_appIcon);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

static std::string HttpGetText(const char* url) {
    HINTERNET session = InternetOpenW(L"GuiX-Divulgador/1.0", INTERNET_OPEN_TYPE_PRECONFIG, nullptr, nullptr, 0);
    if (!session) return {};
    HINTERNET request = InternetOpenUrlA(session, url, "User-Agent: GuiX-Divulgador\r\nAccept: application/vnd.github+json\r\n",
        0, INTERNET_FLAG_SECURE | INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE, 0);
    if (!request) { InternetCloseHandle(session); return {}; }
    std::string data;
    char buffer[8192]; DWORD got = 0;
    while (InternetReadFile(request, buffer, sizeof(buffer), &got) && got) data.append(buffer, got);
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
    std::wstring script =
        L"$target=" + PsQuote(current) + L"; $download=" + PsQuote(downloadedExe) +
        L"; $owner=" + std::to_wstring(GetCurrentProcessId()) + L"; "
        L"while(Get-Process -Id $owner -ErrorAction SilentlyContinue){Start-Sleep -Milliseconds 400}; "
        L"try { Copy-Item -LiteralPath $download -Destination $target -Force -ErrorAction Stop; "
        L"Start-Process -FilePath $target; Remove-Item -LiteralPath $download -Force -ErrorAction SilentlyContinue; } "
        L"catch { Add-Type -AssemblyName PresentationFramework; [System.Windows.MessageBox]::Show('Falha ao instalar a atualização. Execute o GuiX novamente.','GuiX Divulgador') } "
        L"finally { Remove-Item -LiteralPath $PSCommandPath -Force -ErrorAction SilentlyContinue }";
    HANDLE f = CreateFileW(scriptPath, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    const WORD bom = 0xFEFF;
    DWORD written = 0;
    WriteFile(f, &bom, sizeof(bom), &written, nullptr);
    WriteFile(f, script.data(), (DWORD)(script.size() * sizeof(wchar_t)), &written, nullptr);
    CloseHandle(f);
    std::wstring args = L"-NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File \"" + std::wstring(scriptPath) + L"\"";
    HINSTANCE launched = ShellExecuteW(nullptr, L"open", L"powershell.exe", args.c_str(), nullptr, SW_HIDE);
    if ((INT_PTR)launched <= 32) { DeleteFileW(scriptPath); return false; }
    return true;
}

static void CheckForUpdates() {
    const std::string json = HttpGetText(GUIX_RELEASE_API);
    if (json.empty()) return; // Sem internet ou ainda sem Release: abre normalmente.
    const std::string latest = JsonStringValue(json, "tag_name");
    if (latest.empty() || VersionNumber(latest) <= VersionNumber(NarrowVersion())) return;

    const std::string assetsToken = "\"assets\"";
    size_t assets = json.find(assetsToken);
    if (assets == std::string::npos) return;
    size_t namePos = json.find("\"name\"", assets);
    std::string downloadUrl;
    while (namePos != std::string::npos) {
        const size_t nextName = json.find("\"name\"", namePos + 6);
        const size_t objectEnd = json.find('}', namePos);
        if (objectEnd == std::string::npos) break;
        const std::string assetObject = json.substr(namePos, objectEnd - namePos + 1);
        if (JsonStringValue(assetObject, "name") == "gtaspam.exe") {
            downloadUrl = JsonStringValue(assetObject, "browser_download_url");
            break;
        }
        namePos = nextName;
    }
    if (downloadUrl.empty()) return;

    const int choice = MessageBoxW(nullptr,
        (L"Uma nova versão do GuiX Divulgador (" + std::wstring(latest.begin(), latest.end()) +
         L") está disponível.\n\nVersão instalada: " + GUIX_VERSION +
         L"\n\nDeseja baixar e instalar agora? Suas mensagens e configurações serão preservadas.").c_str(),
        L"Atualização disponível - GuiX Divulgador", MB_ICONINFORMATION | MB_YESNO | MB_DEFBUTTON1);
    if (choice != IDYES) return;

    wchar_t tempDir[MAX_PATH]{}, tempExe[MAX_PATH]{};
    if (!GetTempPathW(MAX_PATH, tempDir) || !GetTempFileNameW(tempDir, L"gxu", 0, tempExe)) {
        MessageBoxW(nullptr, L"Não foi possível preparar o download.", L"GuiX Divulgador", MB_ICONERROR);
        return;
    }
    DeleteFileW(tempExe);
    std::wstring downloadPath = tempExe;
    downloadPath += L".exe";
    if (!DownloadReleaseAsset(downloadUrl, downloadPath)) {
        MessageBoxW(nullptr, L"Não foi possível baixar a atualização. Verifique sua conexão e tente novamente.",
            L"GuiX Divulgador", MB_ICONERROR);
        return;
    }
    if (!StartUpdateApply(downloadPath)) {
        DeleteFileW(downloadPath.c_str());
        MessageBoxW(nullptr, L"Não foi possível iniciar o instalador da atualização.",
            L"GuiX Divulgador", MB_ICONERROR);
        return;
    }
    ExitProcess(0);
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE, LPSTR, int) {
    CheckForUpdates();
    INITCOMMONCONTROLSEX controls{ sizeof(controls), ICC_TAB_CLASSES };
    InitCommonControlsEx(&controls);
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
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
