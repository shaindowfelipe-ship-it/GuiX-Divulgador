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
    // Chaves exatamente iguais aos nomes cadastrados em Rich Presence > Art Assets.
    static constexpr const char* LARGE_ASSET_KEY = "guix_banner";
    static constexpr const char* SMALL_ASSET_KEY = "guix_logo";
    HANDLE pipe_ = INVALID_HANDLE_VALUE;
    std::thread worker_;
    std::atomic<bool> running_{false};
    std::atomic<int> state_{0}; // 0=aberto/parado, 1=divulgando, 2=aguardando
    std::uint64_t startedAt_ = 0;
    int lastSent_ = -1;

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
               WriteAll(pipe_, payload.data(), static_cast<DWORD>(payload.size()));
    }
    bool ReadFrame() {
        std::uint32_t header[2]{};
        if (!ReadAll(pipe_, header, sizeof(header)) || header[1] > 1024 * 1024) return false;
        std::string body(header[1], '\0');
        return body.empty() || ReadAll(pipe_, body.data(), header[1]);
    }
    bool Connect() {
        for (int i = 0; i < 10 && running_; ++i) {
            wchar_t name[64]{};
            swprintf_s(name, L"\\\\?\\pipe\\discord-ipc-%d", i);
            if (!WaitNamedPipeW(name, 250)) continue;
            pipe_ = CreateFileW(name, GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                                OPEN_EXISTING, 0, nullptr);
            if (pipe_ == INVALID_HANDLE_VALUE) continue;
            DWORD mode = PIPE_READMODE_BYTE;
            SetNamedPipeHandleState(pipe_, &mode, nullptr, nullptr);
            const std::string handshake = std::string("{\"v\":1,\"client_id\":\"") +
                std::string(APP_ID) + "\"}";
            if (!SendFrame(0, handshake) || !ReadFrame()) {
                CloseHandle(pipe_); pipe_ = INVALID_HANDLE_VALUE; continue;
            }
            lastSent_ = -1;
            return true;
        }
        return false;
    }
    bool Publish(int state) {
        const char* details = state == 1 ? "Divulgando mensagens" :
                              state == 2 ? "Aguardando próxima mensagem" : "Painel iniciado";
        const char* status = state == 1 ? "Bot ativo" :
                             state == 2 ? "Intervalo entre mensagens" : "Bot parado";
        char json[1200]{};
        std::snprintf(json, sizeof(json),
            "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":%lu,\"activity\":{"
            "\"type\":0,\"details\":\"%s\",\"state\":\"%s\","
            "\"timestamps\":{\"start\":%llu},"
            "\"assets\":{\"large_image\":\"%s\",\"large_text\":\"GuiX Divulgador\","
            "\"small_image\":\"%s\",\"small_text\":\"GuiX Divulgador\"}}},"
            "\"nonce\":\"guix-presence-%d\"}",
            GetCurrentProcessId(), details, status,
            static_cast<unsigned long long>(startedAt_), LARGE_ASSET_KEY, SMALL_ASSET_KEY, state);
        if (!SendFrame(1, json)) return false;
        // Consome a resposta RPC quando ela estiver disponível, sem bloquear o painel.
        for (int i = 0; i < 20; ++i) {
            DWORD available = 0;
            if (!PeekNamedPipe(pipe_, nullptr, 0, nullptr, &available, nullptr)) return false;
            if (available >= 8) return ReadFrame();
            Sleep(25);
        }
        return true;
    }
    void Run() {
        std::uint64_t lastPublishAt = 0;
        while (running_) {
            if (pipe_ == INVALID_HANDLE_VALUE && !Connect()) {
                Sleep(1500);
                continue;
            }
            const int desired = state_.load();
            const std::uint64_t now = GetTickCount64();
            if (desired != lastSent_ || now - lastPublishAt >= 15000) {
                if (!Publish(desired)) {
                    CloseHandle(pipe_); pipe_ = INVALID_HANDLE_VALUE; lastSent_ = -1;
                    continue;
                }
                lastSent_ = desired;
                lastPublishAt = now;
            }
            Sleep(250);
        }
        if (pipe_ != INVALID_HANDLE_VALUE) {
            SendFrame(1, std::string("{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":") +
                std::to_string(GetCurrentProcessId()) + ",\"activity\":null},\"nonce\":\"guix-presence-clear\"}");
            CloseHandle(pipe_);
            pipe_ = INVALID_HANDLE_VALUE;
        }
    }
public:
    void Start() {
        if (running_) return;
        startedAt_ = static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::seconds>(
                std::chrono::system_clock::now().time_since_epoch()).count());
        state_ = 0;
        running_ = true;
        worker_ = std::thread([this] { Run(); });
    }
    void SetState(int state) { state_ = state; }
    void Stop() {
        if (!running_) return;
        running_ = false;
        if (worker_.joinable()) worker_.join();
    }
};
