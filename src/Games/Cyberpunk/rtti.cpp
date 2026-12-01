#include "rtti.h"
#include "host.h"
#include <malloc.h>
#include <map>
#include <mutex>
#include <stdexcept>
#include <vector>

using namespace RED4ext;

namespace cp
{
    namespace
    {
        [[noreturn]] void Missing(const std::string& what) { throw std::runtime_error("game has no " + what); }
        CRTTISystem* Rtti() { return CRTTISystem::Get(); }
        std::mutex cacheLock; // the lookup caches: the script hooks (adapter.cpp) run on the game's script threads too
    }

    Val::Val(rtti::IType* t) : type(t)
    {
        auto align = t->GetAlignment();
        p = _aligned_malloc(t->GetSize() ? t->GetSize() : 1, align < 8 ? 8 : align);
        memset(p, 0, t->GetSize());
        t->Construct(p);
    }

    Val& Val::operator=(Val&& o) noexcept
    {
        if (this != &o) { this->~Val(); type = o.type; p = o.p; o.type = nullptr; o.p = nullptr; }
        return *this;
    }

    Val::~Val()
    {
        if (p) { type->Destruct(p); _aligned_free(p); }
        p = nullptr;
    }

    Obj Val::obj() const
    {
        if (!p) return {};
        auto k = type->GetType();
        if (k == ERTTIType::Handle) return as<Obj>();
        if (k == ERTTIType::WeakHandle) return as<WObj>().Lock();
        return {};
    }

    CClass* Class(const char* name)
    {
        std::lock_guard<std::mutex> g(cacheLock);
        static std::map<std::string, CClass*> cache;
        auto& c = cache[name];
        if (!c) c = Rtti()->GetClass(name);
        if (!c) c = Rtti()->GetClassByScriptName(name);
        if (!c) Missing(std::string("class ") + name);
        return c;
    }

    namespace
    {
        CEnum* EnumType(const char* name)
        {
            auto e = Rtti()->GetEnum(name);
            if (!e) e = Rtti()->GetEnumByScriptName(name);
            if (!e) Missing(std::string("enum ") + name);
            return e;
        }
    }

    int64_t Enum(const char* enumName, const char* value)
    {
        auto e = EnumType(enumName);
        CName v(value);
        for (uint32_t i = 0; i < e->hashList.Size(); i++)
            if (e->hashList[i] == v) return e->valueList[i];
        Missing(std::string(enumName) + "." + value);
    }

    std::string EnumName(const char* enumName, int64_t value)
    {
        auto e = EnumType(enumName);
        for (uint32_t i = 0; i < e->valueList.Size(); i++)
            if (e->valueList[i] == value) return e->hashList[i].ToString();
        return "";
    }

    CBaseFunction* Fn(CClass* c, const char* name, int params)
    {
        CName n(name);
        // Script functions may carry the mangled name ("GetData;GameObject") in shortName too, so also match by text.
        std::string pre = std::string(name) + ";", seen;
        auto hit = [&](CBaseFunction* f) {
            if ((int)f->params.Size() != params) return false;
            if (f->shortName == n || f->fullName == n) return true;
            std::string s = f->shortName.ToString(), full = f->fullName.ToString();
            return s.rfind(pre, 0) == 0 || full.rfind(pre, 0) == 0;
        };
        for (auto k = c; k; k = k->parent)
        {
            for (auto f : k->funcs) if (hit(f)) return f;
            for (auto f : k->staticFuncs) if (hit(f)) return f;
        }
        for (auto k = c; k; k = k->parent)
            for (void* arr : { (void*)&k->funcs, (void*)&k->staticFuncs })
                for (auto f : *static_cast<DynArray<CBaseFunction*>*>(arr))
                    if (std::string(f->fullName.ToString()).find(name) != std::string::npos)
                        seen += std::string(" [") + k->GetName().ToString() + " short=" + f->shortName.ToString() + " full=" +
                                f->fullName.ToString() + " params=" + std::to_string(f->params.Size()) + " flags=" +
                                std::to_string(*reinterpret_cast<uint32_t*>(&f->flags)) + "]";
        se::Log(std::string("lookup ") + c->GetName().ToString() + "." + name + " failed, candidates:" + (seen.empty() ? " none" : seen) +
                ", funcs " + std::to_string(c->funcs.Size()) + ", static " + std::to_string(c->staticFuncs.Size()));
        Missing(std::string(c->GetName().ToString()) + "." + name + " with " + std::to_string(params) + " parameters");
    }

    CBaseFunction* Global(const char* name, int params)
    {
        std::lock_guard<std::mutex> g(cacheLock);
        static std::map<std::pair<std::string, int>, CBaseFunction*> cache;
        auto& f = cache[{ name, params }];
        if (f) return f;
        DynArray<CBaseFunction*> all;
        Rtti()->GetGlobalFunctions(all);
        CName n(name);
        for (auto g : all) if (g->shortName == n && (int)g->params.Size() == params) return f = g;
        Missing(std::string("global ") + name + " with " + std::to_string(params) + " parameters");
    }

    Val Call(IScriptable* self, CBaseFunction* f, std::initializer_list<void*> args)
    {
        if (args.size() != f->params.Size()) throw std::runtime_error(std::string("wrong argument count for ") + f->shortName.ToString());
        std::vector<CStackType> stackArgs;
        uint32_t i = 0;
        for (auto a : args) stackArgs.emplace_back(f->params[i++]->type, a);
        Val out;
        CStackType result;
        if (f->returnType) { out = Val(f->returnType->type); result.type = out.type; result.value = out.p; }
        CStack stack(self, stackArgs.data(), (uint32_t)stackArgs.size(), f->returnType ? &result : nullptr);
        if (!f->Execute(&stack)) throw std::runtime_error(std::string("call failed: ") + f->shortName.ToString());
        return out;
    }

    Val Method(const Obj& self, const char* name, std::initializer_list<void*> args)
    {
        if (!self) throw std::runtime_error(std::string("no object for ") + name);
        return Call(self.instance, Fn(self.instance->GetType(), name, (int)args.size()), args);
    }

    std::string lastStaticMiss; // logged only when the class lookup fails too

    // Script static functions are not in the class's tables: redscript registers them as globals named "Class::Name;Args".
    CBaseFunction* ScriptStatic(const char* cls, const char* name, int params)
    {
        std::lock_guard<std::mutex> g(cacheLock);
        static std::map<std::pair<std::string, int>, std::pair<bool, CBaseFunction*>> cache; // misses cached too: natives ask every frame
        std::string pre = std::string(cls) + "::" + name;
        auto& [done, f] = cache[{ pre, params }];
        lastStaticMiss = "script static " + pre + " not found (see the first miss)";
        if (done) return f;
        done = true;
        // a script static on a native class (RPGManager) may be registered under the native name (gameRPGManager::)
        std::vector<std::string> pres{ pre };
        if (auto c = Rtti()->GetClassByScriptName(cls)) pres.push_back(std::string(c->GetName().ToString()) + "::" + name);
        DynArray<CBaseFunction*> all;
        Rtti()->GetGlobalFunctions(all);
        std::string seen;
        for (auto g : all)
        {
            std::string full = g->fullName.ToString();
            if (full.find(name) != std::string::npos && seen.size() < 600) seen += " [" + full + " params=" + std::to_string(g->params.Size()) + "]";
            if ((int)g->params.Size() != params) continue;
            for (auto& p : pres) if (full == p || full.rfind(p + ";", 0) == 0) return f = g;
        }
        lastStaticMiss = "script static " + pre + " not among " + std::to_string(all.Size()) + " globals; similar:" + (seen.empty() ? " none" : seen);
        return nullptr;
    }

    Val Static(const char* cls, const char* name, std::initializer_list<void*> args)
    {
        if (auto f = ScriptStatic(cls, name, (int)args.size())) return Call(nullptr, f, args);
        CBaseFunction* f;
        try { f = Fn(Class(cls), name, (int)args.size()); }
        catch (const std::exception&) { se::Log(lastStaticMiss); throw; }
        return Call(nullptr, f, args);
    }

    Val Glob(const char* name, std::initializer_list<void*> args)
    {
        return Call(nullptr, Global(name, (int)args.size()), args);
    }

    Val Param(CBaseFunction* f, int i) { return Val(f->params[i]->type); }

    Obj New(const char* cls)
    {
        auto c = Class(cls);
        return Obj(reinterpret_cast<IScriptable*>(c->CreateInstance(true)));
    }

    void* Prop(CClass* cls, void* instance, const char* name)
    {
        auto prop = cls->GetProperty(name);
        if (!prop) Missing(std::string(cls->GetName().ToString()) + "." + name);
        return prop->GetValuePtr<uint8_t>(instance);
    }

    ScriptGameInstance Game() { return ScriptGameInstance(); }

    std::string Str(const Val& v) { return v.p ? std::string(v.as<CString>().c_str()) : ""; }

    std::string Loc(CName key)
    {
        auto s = Str(Glob("GetLocalizedTextByKey", { &key }));
        return s.rfind("LocKey", 0) == 0 ? "" : s;
    }
}
