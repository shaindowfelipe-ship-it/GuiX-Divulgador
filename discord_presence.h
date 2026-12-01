#pragma once
#include <windows.h>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <string>
#include <thread>
#include <chrono>

class GuiXDiscordPresence {
    static constexpr const char* APP_ID = "1577163832953151519";
    static constexpr const char* LARGE_ASSET_KEY = "guix_banner";
    static constexpr const char* SMALL_ASSET_KEY = "guix_logo";
    HANDLE pipe_ = INVALID_HANDLE_VALUE;
    std::thread worker_;
    std::atomic<bool> running_{false};
    std::atomic<int> state_{0};
    std::uint64_t startedAt_ = 0;
    int lastSent_ = -1;
    bool assetsEnabled_ = true;

    static void Diagnostic(const wchar_t* message) {
        wchar_t base[MAX_PATH]{};
        DWORD n = GetEnvironmentVariableW(L"APPDATA", base, MAX_PATH);
        if (!n || n >= MAX_PATH) return;
        std::wstring dir = std::wstring(base) + L"\\GuiXDivulgador";
        CreateDirectoryW(dir.c_str(), nullptr);
        std::wstring path = dir + L"\\discord_rpc.log";
        FILE* f = nullptr;
        if (_wfopen_s(&f, path.c_str(), L"a, ccs=UTF-8") == 0 && f) {
            SYSTEMTIME t{}; GetLocalTime(&t);
            fwprintf(f, L"[%02u:%02u:%02u] %ls\n", t.wHour, t.wMinute, t.wSecond, message);
            fclose(f);
        }
    }
    static bool WriteAll(HANDLE h, const void* data, DWORD size) {
        const char* p = static_cast<const char*>(data);
        while (size) {
            DWORD done = 0;
            if (!WriteFile(h, p, size, &done, nullptr) || !done) return false;
            p += done; size -= done;
        }
        return true;
    }
    static bool ReadAll(HANDLE h, void* data, DWORD size) {
        char* p = static_cast<char*>(data);
        while (size) {
            DWORD done = 0;
            if (!ReadFile(h, p, size, &done, nullptr) || !done) return false;
            p += done; size -= done;
        }
        return true;
    }
    bool SendFrame(std::uint32_t opcode, const std::string& payload) {
        if (pipe_ == INVALID_HANDLE_VALUE) return false;
        const std::uint32_t header[2] = { opcode, static_cast<std::uint32_t>(payload.size()) };
        return WriteAll(pipe_, header, sizeof(header)) &&
               (payload.empty() || WriteAll(pipe_, payload.data(), static_cast<DWORD>(payload.size())));
    }
    bool ReadFrame(std::uint32_t& opcode, std::string& body) {
        std::uint32_t header[2]{};
        if (!ReadAll(pipe_, header, sizeof(header)) || header[1] > 1024 * 1024) return false;
        opcode = header[0];
        body.assign(header[1], '\0');
        return body.empty() || ReadAll(pipe_, body.data(), header[1]);
    }
    bool Connect() {
        for (int i = 0; i < 10 && running_; ++i) {
            wchar_t name[64]{};
            swprintf_s(name, L"\\\\?\\pipe\\discord-ipc-%d", i);
            pipe_ = CreateFileW(name, GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
            if (pipe_ == INVALID_HANDLE_VALUE && GetLastError() == ERROR_PIPE_BUSY) {
                if (WaitNamedPipeW(name, 500))
                    pipe_ = CreateFileW(name, GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
            }
            if (pipe_ == INVALID_HANDLE_VALUE) continue;
            DWORD mode = PIPE_READMODE_BYTE;
            SetNamedPipeHandleState(pipe_, &mode, nullptr, nullptr);
            const std::string hello = std::string("{\"v\":1,\"client_id\":\"") + APP_ID + "\"}";
            std::uint32_t op = 0; std::string response;
            if (!SendFrame(0, hello) || !ReadFrame(op, response) || op != 1 ||
                response.find("\"evt\":\"READY\"") == std::string::npos) {
                Diagnostic(L"Discord IPC: handshake recusado ou resposta inesperada.");
                CloseHandle(pipe_); pipe_ = INVALID_HANDLE_VALUE; continue;
            }
            lastSent_ = -1;
            Diagnostic(L"Discord IPC conectado e autenticado com sucesso.");
            return true;
        }
        Diagnostic(L"Discord Desktop nao encontrado. Abra o aplicativo Discord para Windows.");
        return false;
    }
    bool SendActivity(int state, bool withAssets) {
        const char* details = state == 1 ? "Divulgando mensagens" :
                              state == 2 ? "Aguardando proxima mensagem" : "Painel iniciado";
        const char* status = state == 1 ? "Bot ativo" :
                             state == 2 ? "Intervalo entre mensagens" : "Bot parado";
        char json[1600]{};
        if (withAssets) {
            std::snprintf(json, sizeof(json),
                "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":%lu,\"activity\":{\"type\":0,\"details\":\"%s\",\"state\":\"%s\",\"timestamps\":{\"start\":%llu},\"assets\":{\"large_image\":\"%s\",\"large_text\":\"GuiX Divulgador\",\"small_image\":\"%s\",\"small_text\":\"GuiX Divulgador\"}}},\"nonce\":\"guix-%d\"}",
                GetCurrentProcessId(), details, status, (unsigned long long)startedAt_, LARGE_ASSET_KEY, SMALL_ASSET_KEY, state);
        } else {
            std::snprintf(json, sizeof(json),
                "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":%lu,\"activity\":{\"type\":0,\"details\":\"%s\",\"state\":\"%s\",\"timestamps\":{\"start\":%llu}}},\"nonce\":\"guix-basic-%d\"}",
                GetCurrentProcessId(), details, status, (unsigned long long)startedAt_, state);
        }
        if (!SendFrame(1, json)) return false;
        DWORD available = 0;
        for (int i = 0; i < 40; ++i) {
            if (!PeekNamedPipe(pipe_, nullptr, 0, nullptr, &available, nullptr)) return false;
            if (available >= 8) break;
            Sleep(25);
        }
        if (available < 8) {
            Diagnostic(L"Discord IPC: sem confirmacao do SET_ACTIVITY.");
            return false;
        }
        std::uint32_t op = 0; std::string response;
        if (!ReadFrame(op, response) || op != 1) return false;
        if (response.find("\"evt\":\"ERROR\"") != std::string::npos) {
            Diagnostic(L"Discord rejeitou os assets Rich Presence; tentando publicar sem imagens.");
            return false;
        }
        Diagnostic(L"Atividade GuiX publicada e confirmada pelo Discord.");
        return true;
    }
    bool Publish(int state) {
        if (SendActivity(state, assetsEnabled_)) return true;
        if (assetsEnabled_ && SendActivity(state, false)) {
            assetsEnabled_ = false;
            Diagnostic(L"Atividade publicada sem imagens; verifique as chaves dos Art Assets.");
            return true;
        }
        return false;
    }
    void Run() {
        std::uint64_t lastPublishAt = 0;
        while (running_) {
            if (pipe_ == INVALID_HANDLE_VALUE && !Connect()) { Sleep(2000); continue; }
            const int desired = state_.load();
            const std::uint64_t now = GetTickCount64();
            if (desired != lastSent_ || now - lastPublishAt >= 15000) {
                if (!Publish(desired)) {
                    Diagnostic(L"Falha ao publicar atividade; reconectando ao Discord.");
                    CloseHandle(pipe_); pipe_ = INVALID_HANDLE_VALUE; lastSent_ = -1;
                    Sleep(500);
                    continue;
                }
                lastSent_ = desired;
                lastPublishAt = now;
            }
            Sleep(250);
        }
        if (pipe_ != INVALID_HANDLE_VALUE) {
            SendFrame(1, std::string("{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":") +
                std::to_string(GetCurrentProcessId()) + ",\"activity\":null},\"nonce\":\"guix-clear\"}");
            CloseHandle(pipe_); pipe_ = INVALID_HANDLE_VALUE;
        }
    }
public:
    void Start() {
        if (running_) return;
        Diagnostic(L"Iniciando integracao Discord Rich Presence.");
        startedAt_ = (std::uint64_t)std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        state_ = 0; running_ = true;
        worker_ = std::thread([this] { Run(); });
    }
    void SetState(int state) { state_ = state; }
    void Stop() {
        if (!running_) return;
        running_ = false;
        if (worker_.joinable()) worker_.join();
        Diagnostic(L"Integracao Discord encerrada.");
    }
};
