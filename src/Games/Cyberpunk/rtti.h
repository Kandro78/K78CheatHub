// Calling the game's script functions (redscript names) through its RTTI, on the game's main thread.
// Every lookup throws std::runtime_error with the missing name, so a renamed function marks only its rows broken.
#pragma once
#include "red.h"
#include <initializer_list>
#include <string>

namespace cp
{
    using RED4ext::CBaseFunction;
    using RED4ext::CClass;
    using RED4ext::IScriptable;
    using Obj = RED4ext::Handle<IScriptable>;
    using WObj = RED4ext::WeakHandle<IScriptable>;

    // A value of any RTTI type, constructed and destructed by its type (handles keep their reference).
    struct Val
    {
        RED4ext::rtti::IType* type = nullptr;
        void* p = nullptr;
        Val() = default;
        explicit Val(RED4ext::rtti::IType* t);
        Val(Val&& o) noexcept : type(o.type), p(o.p) { o.type = nullptr; o.p = nullptr; }
        Val& operator=(Val&& o) noexcept;
        Val(const Val&) = delete;
        ~Val();
        template<class T> T& as() const { return *(T*)p; }
        // The object of a handle or weak handle value; null for none, an expired weak handle or another type.
        Obj obj() const;
    };

    CClass* Class(const char* name);                                  // native or script name
    int64_t Enum(const char* enumName, const char* value);           // native or script enum name
    std::string EnumName(const char* enumName, int64_t value);       // "" when not listed
    // A function by short name and parameter count (opt parameters count; pass all of them): methods and statics of the
    // class and its parents.
    CBaseFunction* Fn(CClass* c, const char* name, int params);
    CBaseFunction* Global(const char* name, int params);

    // Calls f; args point to values laid out as the parameters' types (an enum: an int64_t works, as values are little-endian
    // and at most 8 bytes). The result is a Val of the return type (empty for none).
    Val Call(IScriptable* self, CBaseFunction* f, std::initializer_list<void*> args = {});
    Val Method(const Obj& self, const char* name, std::initializer_list<void*> args = {});
    Val Static(const char* cls, const char* name, std::initializer_list<void*> args = {});
    Val Glob(const char* name, std::initializer_list<void*> args = {});
    // An empty value of f's parameter i (for out parameters such as arrays).
    Val Param(CBaseFunction* f, int i);

    Obj New(const char* cls);                                         // new <cls>() as a handle
    // A property's storage in an object or a struct value (script properties live in the object's value holder).
    void* Prop(CClass* cls, void* instance, const char* name);
    template<class T> void Set(CClass* cls, void* instance, const char* name, T v) { *(T*)Prop(cls, instance, name) = v; }

    RED4ext::ScriptGameInstance Game();                               // GetGameInstance()
    std::string Str(const Val& v);                                    // a String value
    // GetLocalizedTextByKey for a localization key ("" when the key has no text).
    std::string Loc(RED4ext::CName key);
}
