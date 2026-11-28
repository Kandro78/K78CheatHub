// Minimal JSON for the pipe protocol: a parser for the app's messages (Trainer.Core's DataContractJsonSerializer
// output: nulls, numbers, strings with \u escapes, the Hotkeys object) and an object writer for the host's messages.
#pragma once
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace se::json
{
    struct Value
    {
        enum Type { Null, Bool, Num, Str, Arr, Obj } type = Null;
        bool b = false;
        double n = 0;
        std::string s;
        std::vector<Value> a;
        std::vector<std::pair<std::string, Value>> o;

        const Value* get(const char* key) const
        {
            for (auto& kv : o) if (kv.first == key) return &kv.second;
            return nullptr;
        }
        std::string str(const char* key) const { auto v = get(key); return v && v->type == Str ? v->s : ""; }
        double num(const char* key) const { auto v = get(key); return v && v->type == Num ? v->n : 0; }
    };

    class Parser
    {
        const char* p;
        const char* end;
        void ws() { while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++; }
        bool lit(const char* w) { size_t n = strlen(w); if ((size_t)(end - p) < n || strncmp(p, w, n)) return false; p += n; return true; }
        static void utf8(std::string& out, unsigned c)
        {
            if (c < 0x80) out += (char)c;
            else if (c < 0x800) { out += (char)(0xC0 | c >> 6); out += (char)(0x80 | (c & 0x3F)); }
            else if (c < 0x10000) { out += (char)(0xE0 | c >> 12); out += (char)(0x80 | (c >> 6 & 0x3F)); out += (char)(0x80 | (c & 0x3F)); }
            else { out += (char)(0xF0 | c >> 18); out += (char)(0x80 | (c >> 12 & 0x3F)); out += (char)(0x80 | (c >> 6 & 0x3F)); out += (char)(0x80 | (c & 0x3F)); }
        }
        bool hex4(unsigned& c)
        {
            if (end - p < 4) return false;
            c = 0;
            for (int i = 0; i < 4; i++, p++)
            {
                char h = *p;
                int d = h >= '0' && h <= '9' ? h - '0' : h >= 'a' && h <= 'f' ? h - 'a' + 10 : h >= 'A' && h <= 'F' ? h - 'A' + 10 : -1;
                if (d < 0) return false;
                c = c * 16 + d;
            }
            return true;
        }
        bool string(std::string& out)
        {
            if (p >= end || *p != '"') return false;
            p++;
            while (p < end && *p != '"')
            {
                if (*p != '\\') { out += *p++; continue; }
                if (++p >= end) return false;
                char e = *p++;
                switch (e)
                {
                case '"': case '\\': case '/': out += e; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                case 'u':
                {
                    unsigned c;
                    if (!hex4(c)) return false;
                    if (c >= 0xD800 && c < 0xDC00 && end - p >= 6 && p[0] == '\\' && p[1] == 'u')
                    {
                        p += 2;
                        unsigned lo;
                        if (!hex4(lo) || lo < 0xDC00 || lo > 0xDFFF) return false;
                        c = 0x10000 + ((c - 0xD800) << 10) + (lo - 0xDC00);
                    }
                    utf8(out, c);
                    break;
                }
                default: return false;
                }
            }
            if (p >= end) return false;
            p++;
            return true;
        }
        bool value(Value& v, int depth)
        {
            if (depth > 32) return false;
            ws();
            if (p >= end) return false;
            if (*p == '{')
            {
                v.type = Value::Obj; p++; ws();
                if (p < end && *p == '}') { p++; return true; }
                while (true)
                {
                    ws();
                    std::pair<std::string, Value> kv;
                    if (!string(kv.first)) return false;
                    ws();
                    if (p >= end || *p++ != ':' || !value(kv.second, depth + 1)) return false;
                    v.o.push_back(std::move(kv));
                    ws();
                    if (p < end && *p == ',') { p++; continue; }
                    if (p < end && *p == '}') { p++; return true; }
                    return false;
                }
            }
            if (*p == '[')
            {
                v.type = Value::Arr; p++; ws();
                if (p < end && *p == ']') { p++; return true; }
                while (true)
                {
                    v.a.emplace_back();
                    if (!value(v.a.back(), depth + 1)) return false;
                    ws();
                    if (p < end && *p == ',') { p++; continue; }
                    if (p < end && *p == ']') { p++; return true; }
                    return false;
                }
            }
            if (*p == '"') { v.type = Value::Str; return string(v.s); }
            if (lit("null")) { v.type = Value::Null; return true; }
            if (lit("true")) { v.type = Value::Bool; v.b = true; return true; }
            if (lit("false")) { v.type = Value::Bool; return true; }
            auto r = std::from_chars(p, end, v.n);
            if (r.ec != std::errc()) return false;
            v.type = Value::Num; p = r.ptr;
            return true;
        }
    public:
        // False on anything but one well-formed value.
        static bool Parse(const std::string& text, Value& out)
        {
            Parser ps;
            ps.p = text.data(); ps.end = text.data() + text.size();
            if (!ps.value(out, 0)) return false;
            ps.ws();
            return ps.p == ps.end;
        }
    };

    inline void Quote(std::string& out, const std::string& s)
    {
        out += '"';
        for (unsigned char c : s)
        {
            if (c == '"' || c == '\\') { out += '\\'; out += (char)c; }
            else if (c < 0x20) { char u[8]; sprintf_s(u, "\\u%04x", c); out += u; }
            else out += (char)c;
        }
        out += '"';
    }

    inline std::string Number(double v)
    {
        if (!std::isfinite(v)) return "0"; // the host never keeps NaN or infinity; JSON has no spelling for them
        char buf[32];
        auto r = std::to_chars(buf, buf + sizeof buf, v);
        return std::string(buf, r.ptr);
    }

    // {"a":...,"b":...}: fields in call order.
    class Object
    {
        std::string s = "{";
        Object& key(const char* k) { if (s.size() > 1) s += ','; Quote(s, k); s += ':'; return *this; }
    public:
        Object& str(const char* k, const std::string& v) { key(k); Quote(s, v); return *this; }
        Object& num(const char* k, double v) { key(k); s += Number(v); return *this; }
        Object& boolean(const char* k, bool v) { key(k); s += v ? "true" : "false"; return *this; }
        Object& raw(const char* k, const std::string& json) { key(k); s += json; return *this; }
        Object& strs(const char* k, const std::vector<std::string>& v)
        {
            key(k); s += '[';
            for (size_t i = 0; i < v.size(); i++) { if (i) s += ','; Quote(s, v[i]); }
            s += ']';
            return *this;
        }
        std::string done() const { return s + "}"; }
    };
}
