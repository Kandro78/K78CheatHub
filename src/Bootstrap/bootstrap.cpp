// Loaded into the game by Injector.exe. Starts a managed module inside the game's
// already-running .NET Framework 4 CLR, or else in Unity's Mono runtime; type "native" calls a native module's export, type
// "coreclr|<type>" loads a .NET (CoreCLR) module through the process's hostfxr, type "jni|<class>" calls a Java module jar
// in the process's JVM. Reads inject.txt next to this DLL:
//   line 1 module path, line 2 type, line 3 static method int M(string), line 4 argument.
#include <windows.h>
#include <metahost.h>
#include <jni.h>
#include <string>
#include <vector>
#include <fstream>
#include <sstream>

static HMODULE g_self;

static std::wstring SelfDir()
{
    wchar_t buf[MAX_PATH];
    GetModuleFileNameW(g_self, buf, MAX_PATH);
    std::wstring p(buf);
    return p.substr(0, p.find_last_of(L"\\/") + 1);
}

static void Log(const std::wstring& line)
{
    std::wofstream f(SelfDir() + L"bootstrap.log", std::ios::app);
    SYSTEMTIME t; GetLocalTime(&t);
    wchar_t ts[32];
    swprintf_s(ts, L"%04d-%02d-%02d %02d:%02d:%02d ", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    f << ts << L"pid " << GetCurrentProcessId() << L": " << line << L"\n";
}

static std::wstring Hex(HRESULT hr)
{
    wchar_t b[16]; swprintf_s(b, L"0x%08X", (unsigned)hr); return b;
}

static bool ReadConfig(std::vector<std::wstring>& lines)
{
    std::ifstream f(SelfDir() + L"inject.txt", std::ios::binary);
    if (!f) return false;
    std::stringstream ss; ss << f.rdbuf();
    std::string all = ss.str();
    if (all.size() >= 3 && (unsigned char)all[0] == 0xEF) all = all.substr(3); // UTF-8 BOM
    std::istringstream in(all);
    std::string line;
    while (std::getline(in, line))
    {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        int n = MultiByteToWideChar(CP_UTF8, 0, line.c_str(), (int)line.size(), nullptr, 0);
        std::wstring w(n, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, line.c_str(), (int)line.size(), w.data(), n);
        lines.push_back(w);
    }
    return lines.size() >= 4;
}

static std::string Utf8(const std::wstring& w)
{
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}

static std::wstring Wide(const char* s)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s, -1, w.data(), n);
    w.pop_back();
    return w;
}

// Unity's Mono (mono-2.0-bdwgc.dll, already running the game): same module contract as the CLR route.
static DWORD StartMono(HMODULE mono, const std::vector<std::wstring>& cfg)
{
#define MONO(name, ret, ...) auto name = (ret(*)(__VA_ARGS__))GetProcAddress(mono, #name); \
    if (!name) { Log(L"missing export " + Wide(#name)); return 1; }
    MONO(mono_get_root_domain, void*)
    MONO(mono_thread_attach, void*, void*)
    MONO(mono_thread_detach, void, void*)
    MONO(mono_domain_assembly_open, void*, void*, const char*)
    MONO(mono_assembly_get_image, void*, void*)
    MONO(mono_class_from_name, void*, void*, const char*, const char*)
    MONO(mono_class_get_method_from_name, void*, void*, const char*, int)
    MONO(mono_string_new, void*, void*, const char*)
    MONO(mono_runtime_invoke, void*, void*, void*, void**, void**)
    MONO(mono_object_unbox, void*, void*)
    MONO(mono_object_get_class, void*, void*)
    MONO(mono_class_get_name, const char*, void*)
#undef MONO

    void* domain = mono_get_root_domain();
    if (!domain) { Log(L"mono_get_root_domain"); return 1; }
    void* thread = mono_thread_attach(domain);
    if (!thread) { Log(L"mono_thread_attach"); return 1; }

    DWORD result = 1;
    std::string type = Utf8(cfg[1]);
    size_t dot = type.find_last_of('.');
    std::string ns = dot == std::string::npos ? "" : type.substr(0, dot), name = type.substr(dot + 1);
    void* assembly = mono_domain_assembly_open(domain, Utf8(cfg[0]).c_str());
    void* image = assembly ? mono_assembly_get_image(assembly) : nullptr;
    void* cls = image ? mono_class_from_name(image, ns.c_str(), name.c_str()) : nullptr;
    void* method = cls ? mono_class_get_method_from_name(cls, Utf8(cfg[2]).c_str(), 1) : nullptr;
    if (!assembly) Log(L"mono_domain_assembly_open");
    else if (!image) Log(L"mono_assembly_get_image");
    else if (!cls) Log(L"mono_class_from_name");
    else if (!method) Log(L"mono_class_get_method_from_name");
    else
    {
        void* args[1] = { mono_string_new(domain, Utf8(cfg[3]).c_str()) };
        void* exc = nullptr;
        void* ret = mono_runtime_invoke(method, nullptr, args, &exc);
        if (exc) Log(L"mono_runtime_invoke threw " + Wide(mono_class_get_name(mono_object_get_class(exc))));
        else if (!ret) Log(L"mono_runtime_invoke");
        else
        {
            int n = *(int*)mono_object_unbox(ret);
            Log(L"started (mono) " + cfg[1] + L"." + cfg[2] + L" -> " + std::to_wstring(n));
            result = n == 0 || n == 1 ? 0 : 1; // module: 0 started, 1 already running, anything else failed
        }
    }
    mono_thread_detach(thread); // this thread exits next; Mono must not keep it registered
    return result;
}

// Native module (e.g. a Lua bridge): same contract, int __cdecl Method(const char* utf8Arg).
static DWORD StartNative(const std::vector<std::wstring>& cfg)
{
    HMODULE mod = LoadLibraryW(cfg[0].c_str());
    if (!mod) { Log(L"LoadLibrary " + cfg[0] + L" error " + std::to_wstring(GetLastError())); return 1; }
    auto fn = (int(__cdecl*)(const char*))GetProcAddress(mod, Utf8(cfg[2]).c_str());
    if (!fn) { Log(L"missing export " + cfg[2]); return 1; }
    int n = fn(Utf8(cfg[3]).c_str());
    Log(L"started (native) " + cfg[0] + L"." + cfg[2] + L" -> " + std::to_wstring(n));
    return n == 0 || n == 1 ? 0 : 1; // module: 0 started, 1 already running, anything else failed
}

static void __cdecl HostfxrError(const wchar_t* message) { Log(L"hostfxr: " + std::wstring(message)); }

// .NET (CoreCLR) game, type "coreclr|<assembly-qualified type>": loads the module into the running runtime's Default
// AssemblyLoadContext through the process's own hostfxr.dll and calls [UnmanagedCallersOnly] int Method(IntPtr utf8Arg).
// Docs: https://github.com/dotnet/runtime/blob/main/docs/design/features/native-hosting.md
//   hostfxr_initialize_for_runtime_config with a runtime already loaded returns a secondary context if the config is
//   compatible; it "can still be used to get a runtime delegate". hdt_load_assembly (.NET 8+) and hdt_get_function_pointer
//   with load_context NULL use the default load context. Every initialized context must be closed with hostfxr_close.
// Signatures and values: src/native/corehost/hostfxr.h, coreclr_delegates.h, error_codes.h (Success 0, _HostAlreadyInitialized 1,
//   _DifferentRuntimeProperties 2; the error writer is per-thread).
static DWORD StartCoreClr(const std::vector<std::wstring>& cfg)
{
    HMODULE fxr = GetModuleHandleW(L"hostfxr.dll");
    if (!fxr) { Log(L"no hostfxr in this process"); return 1; }
    typedef void(__cdecl* error_writer_fn)(const wchar_t*);
    auto setErrorWriter = (error_writer_fn(__cdecl*)(error_writer_fn))GetProcAddress(fxr, "hostfxr_set_error_writer");
    auto init = (int32_t(__cdecl*)(const wchar_t*, const void*, void**))GetProcAddress(fxr, "hostfxr_initialize_for_runtime_config");
    auto getDelegate = (int32_t(__cdecl*)(void*, int, void**))GetProcAddress(fxr, "hostfxr_get_runtime_delegate");
    auto close = (int32_t(__cdecl*)(void*))GetProcAddress(fxr, "hostfxr_close");
    if (!setErrorWriter || !init || !getDelegate || !close) { Log(L"hostfxr.dll lacks the context API"); return 1; }
    const int hdt_get_function_pointer = 6, hdt_load_assembly = 7;
    typedef int(__stdcall* load_assembly_fn)(const wchar_t*, void*, void*);
    typedef int(__stdcall* get_function_pointer_fn)(const wchar_t*, const wchar_t*, const wchar_t*, void*, void*, void**);
    const wchar_t* UNMANAGEDCALLERSONLY_METHOD = (const wchar_t*)-1;

    setErrorWriter(HostfxrError);
    std::wstring config = cfg[0].substr(0, cfg[0].find_last_of(L'.')) + L".runtimeconfig.json";
    std::wstring type = cfg[1].substr(cfg[1].find(L'|') + 1);
    DWORD result = 1;
    void* ctx = nullptr;
    int32_t rc = init(config.c_str(), nullptr, &ctx);
    if (rc < 0 || rc > 2) Log(L"hostfxr_initialize_for_runtime_config " + Hex(rc) + L" " + config);
    else
    {
        load_assembly_fn loadAssembly = nullptr;
        get_function_pointer_fn getFunction = nullptr;
        int(__stdcall* start)(const char*) = nullptr; // [UnmanagedCallersOnly] uses the platform default: stdcall on x86 Windows, same as the x64 ABI
        if ((rc = getDelegate(ctx, hdt_load_assembly, (void**)&loadAssembly)) != 0) Log(L"hdt_load_assembly " + Hex(rc));
        else if ((rc = getDelegate(ctx, hdt_get_function_pointer, (void**)&getFunction)) != 0) Log(L"hdt_get_function_pointer " + Hex(rc));
        else if ((rc = loadAssembly(cfg[0].c_str(), nullptr, nullptr)) != 0) Log(L"load_assembly " + Hex(rc) + L" " + cfg[0]);
        else if ((rc = getFunction(type.c_str(), cfg[2].c_str(), UNMANAGEDCALLERSONLY_METHOD, nullptr, nullptr, (void**)&start)) != 0)
            Log(L"get_function_pointer " + Hex(rc) + L" " + type + L"." + cfg[2]);
        else
        {
            int n = start(Utf8(cfg[3]).c_str());
            Log(L"started (coreclr) " + type + L"." + cfg[2] + L" -> " + std::to_wstring(n));
            result = n == 0 || n == 1 ? 0 : 1; // module: 0 started, 1 already running, anything else failed
        }
        close(ctx); // the function pointer lives as long as the process
    }
    setErrorWriter(nullptr);
    return result;
}

// Java game, type "jni|<binary class name>": calls static int Method(String) of a class in the module jar inside the
// process's running JVM (never loads a jvm.dll itself). Java SE 21 JNI spec:
//   https://docs.oracle.com/en/java/javase/21/docs/specs/jni/invocation.html : JNI_GetCreatedJavaVMs (jvm.dll export),
//   AttachCurrentThread with JavaVMAttachArgs {version, name, group}, and "a native thread attached to the VM must call
//   DetachCurrentThread() to detach itself before terminating".
//   https://docs.oracle.com/en/java/javase/21/docs/specs/jni/functions.html : FindClass through the Invocation Interface
//   uses ClassLoader.getSystemClassLoader; JNI functions return NULL with an exception pending on failure;
//   ExceptionOccurred/ExceptionClear; PushLocalFrame/PopLocalFrame free the local references.

// Clears the pending Java exception and returns it as "java exception <Throwable.toString()>".
static std::wstring JavaException(JNIEnv* env)
{
    jthrowable e = env->ExceptionOccurred();
    if (!e) return L"java exception (none pending)";
    env->ExceptionClear(); // before any further JNI call
    jclass object = env->FindClass("java/lang/Object");
    jmethodID toString = object ? env->GetMethodID(object, "toString", "()Ljava/lang/String;") : nullptr;
    jstring s = toString ? (jstring)env->CallObjectMethod(e, toString) : nullptr;
    std::wstring text = L"java exception";
    if (env->ExceptionCheck()) env->ExceptionClear();
    else if (const char* c = s ? env->GetStringUTFChars(s, nullptr) : nullptr)
    {
        text += L" " + Wide(c); // modified UTF-8, same as UTF-8 for anything but NUL and non-BMP characters
        env->ReleaseStringUTFChars(s, c);
    }
    return text;
}

// new URLClassLoader(new URL[] { new File(jar).toURI().toURL() }, ClassLoader.getSystemClassLoader()), then
// Class.forName(name, true, loader) and its static int <method>(String). Returns the module's int, or -1 after logging.
static int CallModule(JNIEnv* env, const std::vector<std::wstring>& cfg)
{
    std::wstring cls = cfg[1].substr(cfg[1].find(L'|') + 1);
    jclass fileC = nullptr, uriC = nullptr, urlC = nullptr, uclC = nullptr, loaderC = nullptr, classC = nullptr, mod = nullptr;
    jobject file = nullptr, uri = nullptr, url = nullptr, sys = nullptr, loader = nullptr;
    jobjectArray urls = nullptr;
    jstring jar = nullptr, name = nullptr, arg = nullptr;
    jmethodID m = nullptr;
    // Each step returns NULL on failure (exception pending), which stops the chain before the next JNI call.
    bool ok = (fileC = env->FindClass("java/io/File")) && (uriC = env->FindClass("java/net/URI"))
        && (urlC = env->FindClass("java/net/URL")) && (uclC = env->FindClass("java/net/URLClassLoader"))
        && (loaderC = env->FindClass("java/lang/ClassLoader")) && (classC = env->FindClass("java/lang/Class"))
        // shortcut: NewStringUTF takes modified UTF-8, so a non-BMP character in a path or argument arrives garbled; switch to NewString (UTF-16) if one ever needs it.
        && (jar = env->NewStringUTF(Utf8(cfg[0]).c_str())) && (name = env->NewStringUTF(Utf8(cls).c_str()))
        && (arg = env->NewStringUTF(Utf8(cfg[3]).c_str()))
        && (m = env->GetMethodID(fileC, "<init>", "(Ljava/lang/String;)V")) && (file = env->NewObject(fileC, m, jar))
        && (m = env->GetMethodID(fileC, "toURI", "()Ljava/net/URI;")) && (uri = env->CallObjectMethod(file, m))
        && (m = env->GetMethodID(uriC, "toURL", "()Ljava/net/URL;")) && (url = env->CallObjectMethod(uri, m))
        && (urls = env->NewObjectArray(1, urlC, url))
        && (m = env->GetStaticMethodID(loaderC, "getSystemClassLoader", "()Ljava/lang/ClassLoader;"))
        && (sys = env->CallStaticObjectMethod(loaderC, m))
        && (m = env->GetMethodID(uclC, "<init>", "([Ljava/net/URL;Ljava/lang/ClassLoader;)V")) && (loader = env->NewObject(uclC, m, urls, sys))
        && (m = env->GetStaticMethodID(classC, "forName", "(Ljava/lang/String;ZLjava/lang/ClassLoader;)Ljava/lang/Class;"))
        && (mod = (jclass)env->CallStaticObjectMethod(classC, m, name, JNI_TRUE, loader))
        && (m = env->GetStaticMethodID(mod, Utf8(cfg[2]).c_str(), "(Ljava/lang/String;)I"));
    jint n = ok ? env->CallStaticIntMethod(mod, m, arg) : -1;
    if (env->ExceptionCheck()) { Log(JavaException(env)); return -1; }
    if (!ok) { Log(L"jni: a step returned null without an exception"); return -1; }
    Log(L"started (jni) " + cls + L"." + cfg[2] + L" -> " + std::to_wstring(n));
    return n;
}

static DWORD StartJni(const std::vector<std::wstring>& cfg)
{
    HMODULE jvm = GetModuleHandleW(L"jvm.dll");
    auto getVms = jvm ? (decltype(&JNI_GetCreatedJavaVMs))GetProcAddress(jvm, "JNI_GetCreatedJavaVMs") : nullptr;
    JavaVM* vm = nullptr;
    jsize count = 0;
    if (!getVms || getVms(&vm, 1, &count) != JNI_OK || count < 1) { Log(L"no jvm in this process"); return 1; }
    JavaVMAttachArgs args{ JNI_VERSION_1_8, (char*)"trainer-jni", nullptr };
    JNIEnv* env = nullptr;
    jint rc = vm->AttachCurrentThread((void**)&env, &args);
    if (rc != JNI_OK) { Log(L"AttachCurrentThread " + std::to_wstring(rc)); return 1; }
    int n = -1;
    if (env->PushLocalFrame(32) == 0) { n = CallModule(env, cfg); env->PopLocalFrame(nullptr); }
    else Log(JavaException(env));
    vm->DetachCurrentThread(); // this thread exits next
    return n == 0 || n == 1 ? 0 : 1; // module: 0 started, 1 already running, anything else failed
}

static DWORD Work()
{
    std::vector<std::wstring> cfg;
    if (!ReadConfig(cfg)) { Log(L"inject.txt missing or short"); return 1; }

    if (cfg[1] == L"native") return StartNative(cfg);
    if (cfg[1].rfind(L"coreclr", 0) == 0) return StartCoreClr(cfg);
    if (cfg[1].rfind(L"jni|", 0) == 0) return StartJni(cfg);

    ICLRMetaHost* meta = nullptr;
    HRESULT hr = CLRCreateInstance(CLSID_CLRMetaHost, IID_PPV_ARGS(&meta));
    if (FAILED(hr)) { Log(L"CLRCreateInstance " + Hex(hr)); return 1; }

    IEnumUnknown* rts = nullptr;
    hr = meta->EnumerateLoadedRuntimes(GetCurrentProcess(), &rts);
    if (FAILED(hr)) { Log(L"EnumerateLoadedRuntimes " + Hex(hr)); return 1; }

    ICLRRuntimeHost* host = nullptr;
    IUnknown* u = nullptr;
    while (!host && rts->Next(1, &u, nullptr) == S_OK)
    {
        ICLRRuntimeInfo* info = nullptr;
        if (SUCCEEDED(u->QueryInterface(IID_PPV_ARGS(&info))))
        {
            wchar_t ver[32]; DWORD n = 32;
            if (SUCCEEDED(info->GetVersionString(ver, &n)) && ver[1] == L'4')
                info->GetInterface(CLSID_CLRRuntimeHost, IID_PPV_ARGS(&host));
            info->Release();
        }
        u->Release();
    }
    rts->Release();
    meta->Release();
    if (!host)
    {
        if (HMODULE mono = GetModuleHandleW(L"mono-2.0-bdwgc.dll")) return StartMono(mono, cfg);
        Log(L"no loaded v4 CLR or Unity Mono in this process");
        return 1;
    }

    DWORD ret = 0;
    hr = host->ExecuteInDefaultAppDomain(cfg[0].c_str(), cfg[1].c_str(), cfg[2].c_str(), cfg[3].c_str(), &ret);
    host->Release();
    Log(FAILED(hr) ? L"ExecuteInDefaultAppDomain " + Hex(hr) : L"started " + cfg[1] + L"." + cfg[2] + L" -> " + std::to_wstring(ret));
    return FAILED(hr) || ret > 1 ? 1 : 0; // module: 0 started, 1 already running, anything else failed
}

static DWORD WINAPI Run(LPVOID)
{
    if (Work() == 0) return 0;
    // Unload after a failed start, so the injector doesn't see us as loaded and the next connect can retry.
    Log(L"start failed, unloading");
    FreeLibraryAndExitThread(g_self, 1);
}

BOOL APIENTRY DllMain(HMODULE mod, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        g_self = mod;
        DisableThreadLibraryCalls(mod);
        // Never start the CLR under the loader lock.
        HANDLE t = CreateThread(nullptr, 0, Run, nullptr, 0, nullptr);
        if (t) CloseHandle(t);
    }
    return TRUE;
}
