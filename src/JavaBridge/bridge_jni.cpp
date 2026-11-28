// JavaBridge.dll: the natives of trainer.Bridge (src\Games\PZ\java\trainer\Bridge.java), loaded by System.load from the
// module jar's folder. It is LuaBridge's pipe server (pipe.cpp, compiled in) and key names (keys.cpp) for a Java module:
// open starts the pipe thread, poll hands the game thread the next queued line (null when none), send writes a line,
// keyDown is trainer_keydown, log appends to bridge.log next to this DLL.
// JNI: native method names "Java_" + class binary name with '/' as '_' + "_" + method (short names, nothing is
// overloaded), JNIEnv* and the jclass of a static method first: https://docs.oracle.com/en/java/javase/21/docs/specs/jni/design.html
// NewString, GetStringLength, GetStringRegion: https://docs.oracle.com/en/java/javase/21/docs/specs/jni/functions.html
// Strings cross as UTF-16 (NewString/GetStringRegion), not modified UTF-8, so the pipe's UTF-8 lines keep every character.
#include <windows.h>
#include <jni.h>
#include <deque>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>

bool PipeStart(const std::string& name);
void PipeSend(const char* s, size_t n);
void PipeTake(std::vector<std::string>& out);
bool KeyDown(const char* name);

static std::wstring g_dir; // ends with '\'
static std::deque<std::string> g_lines; // taken from the pipe queue, read by poll() on the game thread only

void Log(const std::string& line)
{
    static std::mutex lock;
    std::lock_guard<std::mutex> g(lock);
    std::ofstream f(g_dir + L"bridge.log", std::ios::app | std::ios::binary);
    SYSTEMTIME t; GetLocalTime(&t);
    char ts[32];
    sprintf_s(ts, "%04d-%02d-%02d %02d:%02d:%02d ", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    f << ts << line << "\r\n";
}

static std::string Utf8(JNIEnv* env, jstring s)
{
    if (!s) return {};
    jsize n = env->GetStringLength(s);
    if (n <= 0) return {}; // GetStringRegion wants start < length
    std::wstring w(n, L'\0');
    env->GetStringRegion(s, 0, n, (jchar*)w.data());
    int m = WideCharToMultiByte(CP_UTF8, 0, w.data(), n, nullptr, 0, nullptr, nullptr);
    std::string out(m, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), n, out.data(), m, nullptr, nullptr);
    return out;
}

extern "C" JNIEXPORT jboolean JNICALL Java_trainer_Bridge_open(JNIEnv* env, jclass, jstring pipeName)
{
    std::string name = Utf8(env, pipeName);
    bool ok = PipeStart(name);
    Log(ok ? "pipe " + name : "pipe thread failed");
    return ok ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jstring JNICALL Java_trainer_Bridge_poll(JNIEnv* env, jclass)
{
    if (g_lines.empty())
    {
        std::vector<std::string> taken;
        PipeTake(taken);
        g_lines.insert(g_lines.end(), taken.begin(), taken.end());
        if (g_lines.empty()) return nullptr;
    }
    std::string line = std::move(g_lines.front());
    g_lines.pop_front();
    int n = MultiByteToWideChar(CP_UTF8, 0, line.data(), (int)line.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, line.data(), (int)line.size(), w.data(), n);
    return env->NewString((const jchar*)w.data(), n); // NULL with OutOfMemoryError pending on failure
}

extern "C" JNIEXPORT void JNICALL Java_trainer_Bridge_send(JNIEnv* env, jclass, jstring line)
{
    std::string s = Utf8(env, line);
    PipeSend(s.data(), s.size());
}

extern "C" JNIEXPORT jboolean JNICALL Java_trainer_Bridge_keyDown(JNIEnv* env, jclass, jstring key)
{
    return KeyDown(Utf8(env, key).c_str()) ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT void JNICALL Java_trainer_Bridge_log(JNIEnv* env, jclass, jstring line)
{
    Log(Utf8(env, line));
}

BOOL APIENTRY DllMain(HMODULE mod, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        wchar_t buf[MAX_PATH];
        GetModuleFileNameW(mod, buf, MAX_PATH);
        g_dir = buf;
        g_dir.erase(g_dir.find_last_of(L"\\/") + 1);
    }
    return TRUE;
}
