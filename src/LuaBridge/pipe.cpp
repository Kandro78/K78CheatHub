// Named pipe server, as src/Games/Common/PipeServer.cs: one client at a time, accepts again after a disconnect,
// 65536-byte buffers, one UTF-8 line per message. A worker thread reads and queues lines (plus the synthetic
// connected/disconnected lines) for the game thread; the game thread writes under a lock.
#include <windows.h>
#include <sddl.h>
#include <mutex>
#include <string>
#include <vector>

void Log(const std::string& line);

static std::wstring g_name;
static std::mutex g_queueLock, g_writeLock;
static std::vector<std::string> g_queue;
static HANDLE g_pipe = INVALID_HANDLE_VALUE; // the connected client's pipe, guarded by g_writeLock
static HANDLE g_writeEvent;
static SECURITY_ATTRIBUTES g_sa{ sizeof g_sa, nullptr, FALSE }; // only the user running the game (and SYSTEM)
static const size_t MaxLine = 1 << 20; // a client that sends 1 MB without a newline is dropped

#pragma comment(lib, "advapi32.lib")
// The default pipe DACL lets Everyone and anonymous read; this one admits only this process's user and SYSTEM.
// Leaves g_sa without a descriptor (the default) if anything fails, and says so.
static void BuildSecurity()
{
    HANDLE tok = nullptr;
    DWORD n = 0;
    std::vector<BYTE> buf;
    wchar_t* sid = nullptr;
    PSECURITY_DESCRIPTOR sd = nullptr;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok))
    {
        GetTokenInformation(tok, TokenUser, nullptr, 0, &n);
        buf.resize(n);
        if (n && GetTokenInformation(tok, TokenUser, buf.data(), n, &n)
            && ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(buf.data())->User.Sid, &sid))
        {
            std::wstring sddl = std::wstring(L"D:P(A;;GA;;;") + sid + L")(A;;GA;;;SY)";
            if (ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl.c_str(), SDDL_REVISION_1, &sd, nullptr)) g_sa.lpSecurityDescriptor = sd;
            LocalFree(sid);
        }
        CloseHandle(tok);
    }
    if (!g_sa.lpSecurityDescriptor) Log("pipe: could not build a per-user security descriptor (error " + std::to_string(GetLastError()) + "); default security");
}

static void Queue(std::string line) { std::lock_guard<std::mutex> g(g_queueLock); g_queue.push_back(std::move(line)); }

void PipeTake(std::vector<std::string>& out)
{
    std::lock_guard<std::mutex> g(g_queueLock);
    out.swap(g_queue);
    g_queue.clear();
}

// Overlapped I/O waits on its own event; true when all `n` bytes went through.
static bool Io(HANDLE h, bool write, void* buf, DWORD n, DWORD* done, HANDLE ev, DWORD timeoutMs)
{
    OVERLAPPED ov{}; ov.hEvent = ev;
    BOOL ok = write ? WriteFile(h, buf, n, nullptr, &ov) : ReadFile(h, buf, n, nullptr, &ov);
    if (!ok && GetLastError() != ERROR_IO_PENDING) return false;
    if (WaitForSingleObject(ev, timeoutMs) != WAIT_OBJECT_0)
    {
        CancelIoEx(h, &ov);
        GetOverlappedResult(h, &ov, done, TRUE);
        return false;
    }
    return GetOverlappedResult(h, &ov, done, FALSE) && (!write || *done == n);
}

void PipeSend(const char* s, size_t n)
{
    std::string line(s, n);
    line += '\n';
    std::lock_guard<std::mutex> g(g_writeLock);
    if (g_pipe == INVALID_HANDLE_VALUE) return;
    DWORD done = 0;
    // The 64 KB buffer takes a line at once; only a client that stops reading makes this wait, and then it's dropped.
    if (!Io(g_pipe, true, line.data(), (DWORD)line.size(), &done, g_writeEvent, 1000))
    {
        Log("pipe write failed, dropping the client");
        DisconnectNamedPipe(g_pipe); // the reader's pending read fails and it accepts again
    }
}

static DWORD WINAPI Loop(LPVOID)
{
    HANDLE ev = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    std::vector<char> buf(65536);
    while (true)
    {
        // First instance: if another process already owns this name, fail instead of joining it; no network clients.
        HANDLE h = CreateNamedPipeW(g_name.c_str(), PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
            PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 1, 65536, 65536, 0, &g_sa);
        if (h == INVALID_HANDLE_VALUE) { Log("CreateNamedPipe error " + std::to_string(GetLastError())); Sleep(1000); continue; }
        OVERLAPPED ov{}; ov.hEvent = ev;
        BOOL ok = ConnectNamedPipe(h, &ov);
        DWORD err = ok ? 0 : GetLastError(), done = 0;
        bool connected = ok || err == ERROR_PIPE_CONNECTED || (err == ERROR_IO_PENDING && GetOverlappedResult(h, &ov, &done, TRUE));
        if (!connected) { CloseHandle(h); Sleep(100); continue; }

        { std::lock_guard<std::mutex> g(g_writeLock); g_pipe = h; }
        Queue("{\"Type\":\"connected\"}");
        std::string partial;
        while (Io(h, false, buf.data(), (DWORD)buf.size(), &done, ev, INFINITE) && done > 0)
        {
            partial.append(buf.data(), done);
            if (partial.size() > MaxLine && partial.find('\n') == std::string::npos) { Log("pipe: line over 1 MB, dropping the client"); break; }
            size_t nl;
            while ((nl = partial.find('\n')) != std::string::npos)
            {
                std::string line = partial.substr(0, nl);
                partial.erase(0, nl + 1);
                if (!line.empty() && line.back() == '\r') line.pop_back();
                if (!line.empty()) Queue(std::move(line));
            }
        }
        { std::lock_guard<std::mutex> g(g_writeLock); g_pipe = INVALID_HANDLE_VALUE; CloseHandle(h); }
        Queue("{\"Type\":\"disconnected\"}");
    }
}

bool PipeStart(const std::string& name)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, name.c_str(), -1, nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, name.c_str(), -1, w.data(), n);
    w.pop_back();
    g_name = L"\\\\.\\pipe\\" + w;
    g_writeEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    BuildSecurity();
    HANDLE t = CreateThread(nullptr, 0, Loop, nullptr, 0, nullptr);
    if (!t) return false;
    CloseHandle(t);
    return true;
}
