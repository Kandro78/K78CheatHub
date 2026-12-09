// The host: a port of src/Lua/host.lua (and Host.cs) to C++. Runs only on the frame thread (ServeFrame).
// Every call into the game's rows goes through Call(): C++ exceptions and SEH faults become an error text.
#include <windows.h>
#include <map>
#include <memory>
#include <set>
#include <algorithm>
#include "host.h"
#include "json.h"

void PipeSend(const char* s, size_t n);
void PipeTake(std::vector<std::string>& out);
bool KeyDown(const char* name);

namespace se
{
    static const char* NOT_RUNNING = "load a save first";

    static std::string Hex(DWORD v) { char b[16]; sprintf_s(b, "0x%08X", v); return b; }

    // SEH frame with no C++ objects (C2712); fn catches the C++ exceptions itself.
    static DWORD Seh(void (*fn)(void*), void* ctx)
    {
        __try { fn(ctx); return 0; }
        __except (EXCEPTION_EXECUTE_HANDLER) { return GetExceptionCode(); }
    }

    enum Outcome { Ok, Input, Fault };

    // Runs f(); err gets the text of an InputError (Input), another exception or an SEH fault (Fault).
    // shortcut: an SEH fault skips the destructors of the faulting row's frames (/EHsc); a leak, not a crash.
    template <class F> static Outcome Call(F&& f, std::string& err)
    {
        struct Ctx { F* f; std::string* err; Outcome r; } c{ &f, &err, Ok };
        DWORD code = Seh([](void* p) {
            auto& c = *(Ctx*)p;
            try { (*c.f)(); }
            catch (const InputError& e) { *c.err = e.what(); c.r = Input; }
            catch (const std::exception& e) { *c.err = e.what(); c.r = Fault; }
            catch (...) { *c.err = "unknown C++ exception"; c.r = Fault; }
        }, &c);
        if (code) { err = "fault " + Hex(code); return Fault; }
        return c.r;
    }

    struct Item
    {
        Row row;
        double value = 0;
        bool broken = false;
        std::string error;
    };

    class Host
    {
        Game game;
        std::vector<Item> list;
        std::map<std::string, size_t> byId;
        std::set<std::string> pending; // number rows set since their last run
        std::set<std::string> applied; // toggles that have run since their last off
        std::set<std::string> held;    // hotkeys down on the last tick (by cheat id)
        std::map<std::string, std::string> hotkeys;
        bool connected = false;
        bool hasLast = false;
        std::string lastState;

        void Send(const std::string& s) { PipeSend(s.data(), s.size()); }
        void Error(const std::string& id, const std::string& text)
        {
            json::Object o; o.str("Type", "error");
            if (!id.empty()) o.str("CheatId", id);
            Send(o.str("Text", text).done());
        }

        Item* Find(const std::string& id) { auto it = byId.find(id); return it == byId.end() ? nullptr : &list[it->second]; }

        std::string InfoJson(const Item& e) const
        {
            const Row& r = e.row;
            json::Object o;
            o.str("Id", r.id).str("Name", r.label).str("Group", r.tab).num("Kind", r.kind).num("Value", e.value);
            o.num("Min", r.kind == Toggle ? 0 : r.min).num("Max", r.kind == Toggle ? 1 : r.max).boolean("Broken", e.broken);
            if (e.broken) o.str("Error", e.error);
            if (!r.options.empty()) o.strs("Options", r.options);
            if (!r.argsHint.empty()) o.str("ArgsHint", r.argsHint);
            if (r.def) o.num("Default", *r.def);
            if (!r.verbs.empty()) o.strs("Verbs", r.verbs);
            if (!r.listParent.empty()) o.str("ListParent", r.listParent);
            if (!r.desc.empty()) o.str("Tip", r.desc);
            return o.done();
        }

    public:
        // the hello's Cheats array (also CheatsJson below)
        std::string Infos() const
        {
            std::string s = "[";
            for (size_t i = 0; i < list.size(); i++) { if (i) s += ','; s += InfoJson(list[i]); }
            return s + "]";
        }

    private:
        void SendState() { Send(json::Object().str("Type", "state").raw("Cheats", Infos()).done()); }

        // A row that faults is marked broken instead of taking the game down.
        void Mark(Item& e, const std::string& msg)
        {
            e.broken = true; e.error = msg;
            if (e.row.kind == Toggle) e.value = 0;
            applied.erase(e.row.id);
            Log("row " + e.row.id + " broken: " + msg);
        }

        void Break(Item& e, const std::string& msg)
        {
            Mark(e, msg);
            Error(e.row.id, msg);
            SendState();
        }

        void Run(Item& e, double value, const std::string& args, const std::string& key)
        {
            if (!e.row.act && !e.row.run) return;
            std::string done, err;
            Outcome r = Call([&] { if (e.row.act) done = e.row.act(value, args, key); else e.row.run(value); }, err);
            if (r == Ok) { if (!done.empty()) Send(json::Object().str("Type", "done").str("CheatId", e.row.id).str("Text", done).done()); }
            else if (r == Input && (e.row.kind == Action || e.row.kind == List)) Error(e.row.id, err);
            else if (r == Input && e.row.kind == Number) { Error(e.row.id, err); ReadBack(e); } // refused for now (game state): the row stays usable
            else Break(e, err);
        }

        // After a refused Number: the app shows the game's value again (unchanged when the row cannot read).
        void ReadBack(Item& e)
        {
            if (!e.row.read) return;
            std::optional<double> v;
            std::string err;
            if (Call([&] { v = e.row.read(); }, err) != Ok) Break(e, err);
            else if (v) { SetValue(e, *v); SendState(); }
        }

        void Off(Item& e)
        {
            if (!e.row.off) return;
            std::string err;
            if (Call([&] { e.row.off(); }, err) != Ok) Break(e, err);
        }

        void SwitchOffApplied()
        {
            auto ids = std::move(applied);
            applied.clear();
            for (auto& id : ids) if (Item* e = Find(id)) Off(*e);
        }

        // On entering Running (or a new client connecting in it): show the game's own values. Only reads.
        void ReportGameValues()
        {
            for (auto& e : list)
            {
                if (e.broken || !e.row.read || (e.row.kind == Toggle && e.value != 0)) continue;
                std::optional<double> v;
                std::string err;
                if (Call([&] { v = e.row.read(); }, err) != Ok) Break(e, err);
                else if (v) SetValue(e, *v);
            }
            SendState();
        }

        // CheatTable.Set: NaN and infinity are refused, the value is clamped to Min..Max when the row has them.
        bool SetValue(Item& e, double v)
        {
            if (!std::isfinite(v) || e.broken) return false;
            double lo = e.row.kind == Toggle ? 0 : e.row.min, hi = e.row.kind == Toggle ? 1 : e.row.max;
            if (hi > lo) v = v < lo ? lo : v > hi ? hi : v;
            e.value = v;
            return true;
        }

        void Set(const std::string& id, double value)
        {
            Item* e = Find(id);
            if (!e || !SetValue(*e, value)) { Error(id, "unknown or broken cheat"); return; }
            if (e->row.kind == Number) pending.insert(id);
            if (e->row.kind == Toggle && e->value == 0 && applied.erase(id)) Off(*e);
            SendState();
        }

        std::vector<std::string> Entries(Item& e, const std::string& key)
        {
            if (e.broken) return {};
            std::vector<Entry> got;
            std::string err;
            Outcome r = Call([&] { got = e.row.entries(key); }, err);
            if (r == Input) { Error(e.row.id, err); return {}; } // bad key: the row stays usable
            if (r == Fault) { Break(e, err); return {}; }
            std::vector<std::string> out;
            for (auto& x : got) out.push_back(x.key + "\t" + x.label);
            return out;
        }

        void Handle(const json::Value& m, const std::string& line, const std::string& state)
        {
            std::string t = m.str("Type"), id = m.str("CheatId");
            if (t == "connected")
            {
                std::string v, err;
                if (Call([&] { v = game.version(); }, err) != Ok) v = "?";
                json::Object hello;
                hello.str("Type", "hello").str("Game", game.name).str("Version", v).raw("Cheats", Infos());
                std::vector<std::string> items;
                if (game.items && Call([&] { items = game.items(); }, err) == Ok) hello.strs("Items", items);
                Send(hello.done());
                connected = true;
                hasLast = false; // resend the paused state to the new client
            }
            else if (t == "disconnected")
            {
                connected = false;
                SwitchAllOff();
            }
            else if (t == "hotkeys")
            {
                hotkeys.clear();
                if (auto h = m.get("Hotkeys")) for (auto& kv : h->o) if (kv.second.type == json::Value::Str) hotkeys[kv.first] = kv.second.s;
            }
            else if (t == "set") Set(id, m.num("Value"));
            else if (t == "action")
            {
                Item* e = Find(id);
                if (!e || e->broken || (e->row.kind != Action && e->row.kind != List)) Error(id, "unknown or broken action");
                else if (state != "Running") Error(id, NOT_RUNNING);
                else
                {
                    Run(*e, m.num("Value"), m.str("Text"), m.str("Key"));
                    ReportGameValues(); // actions change numbers the app shows
                }
            }
            else if (t == "list")
            {
                Item* e = Find(id);
                if (e && e->row.entries)
                {
                    auto items = state == "Running" ? Entries(*e, m.str("Key")) : std::vector<std::string>{};
                    Send(json::Object().str("Type", "list").str("CheatId", id).strs("Items", items).done());
                }
            }
            else if (game.extra)
            {
                std::string reply, err;
                if (Call([&] { reply = game.extra(line); }, err) != Ok) Error("", t + ": " + err);
                else if (!reply.empty()) Send(reply);
            }
        }

        void PollHotkeys(const std::string& state)
        {
            for (auto& [id, name] : hotkeys)
            {
                if (!KeyDown(name.c_str())) { held.erase(id); continue; }
                if (!held.insert(id).second) continue;
                Item* e = Find(id);
                if (!e) continue; // a hotkey for a cheat this game doesn't have is ignored
                if (e->row.kind == Toggle) Set(id, e->value == 0 ? 1 : 0);
                else if (e->row.kind == Action && state == "Running" && !e->broken) Run(*e, 0, "", "");
            }
        }

    public:
        bool IsConnected() const { return connected; }
        void SwitchAllOff()
        {
            for (auto& e : list) if (e.row.kind == Toggle) e.value = 0;
            SwitchOffApplied();
            pending.clear();
            for (auto& e : list) if (e.row.kind != Toggle) { if (e.row.def) e.value = *e.row.def; Off(e); }
            if (connected) SendState();
        }
        void RefreshIfRunning()
        {
            if (connected && lastState == "Running") ReportGameValues();
        }
        explicit Host(Game g) : game(std::move(g))
        {
            for (auto& r : game.rows)
            {
                if (r.kind < Toggle || r.kind > Info) { Log("row " + r.id + ": unknown kind, skipped"); continue; }
                if (byId.count(r.id)) { Log("duplicate row id " + r.id + ", skipped"); continue; }
                byId[r.id] = list.size();
                Item e; e.row = r;
                if (r.kind == Number && r.def) e.value = *r.def;
                list.push_back(std::move(e));
            }
            game.rows.clear();
        }

        std::string State()
        {
            std::string s, err;
            if (Call([&] { s = game.state(); }, err) != Ok || s.empty()) return "TitleScreen"; // can't tell: don't touch the game
            return s;
        }

        void Recv(const std::string& line)
        {
            json::Value m;
            if (!json::Parser::Parse(line, m) || m.type != json::Value::Obj) { Log("bad message: " + line.substr(0, 200)); return; }
            Handle(m, line, State());
        }

        void Tick()
        {
            std::string state = State();
            if (!hasLast || state != lastState)
            {
                if (state != "Running") SwitchOffApplied();
                hasLast = true; lastState = state;
                Send(json::Object().str("Type", "paused").str("Text", state).done());
                if (state == "Running") ReportGameValues();
            }

            for (size_t i = 0; i < game.frame.size();)
            {
                auto& step = game.frame[i];
                std::string err;
                if (Call([&] { step.run(state); }, err) == Ok) { i++; continue; }
                Log("frame step " + step.name + " dropped: " + err);
                Error("", step.name + " stopped: " + err);
                bool all = std::find(step.rows.begin(), step.rows.end(), "*") != step.rows.end(), any = false;
                for (auto& e : list)
                    if (!e.broken && (all || std::find(step.rows.begin(), step.rows.end(), e.row.id) != step.rows.end()))
                        { Mark(e, step.name + " stopped: " + err); any = true; }
                if (any) SendState();
                game.frame.erase(game.frame.begin() + i);
            }

            PollHotkeys(state);
            if (state != "Running") return;

            auto ids = std::move(pending);
            pending.clear();
            for (auto& id : ids) if (Item* e = Find(id); e && !e->broken) Run(*e, e->value, "", ""); // a step may have broken it since it was queued

            for (auto& e : list)
                if (e.row.kind == Toggle && e.value != 0 && !e.broken)
                {
                    Run(e, 1, "", "");
                    if (!e.broken) applied.insert(e.row.id);
                }
        }
    };

    std::string CheatsJson(Game g) { return Host(std::move(g)).Infos(); }

    static std::unique_ptr<Host> g_host;
    static bool g_makeFailed;
    static std::string g_makeError; // told to the app on each connect, as the Lua host's "Not started" (else: Connected, no rows)

    bool Connected() { return g_host && g_host->IsConnected(); }
    void SwitchAllOff() { if (g_host) g_host->SwitchAllOff(); }
    void RefreshValues() { if (g_host) g_host->RefreshIfRunning(); }

    namespace
    {
        std::string CleanSpotField(std::string s, size_t maxLen)
        {
            for (char& c : s) if (c == '\t' || c == '\r' || c == '\n') c = ' ';
            s = Trim(std::move(s));
            if (s.size() > maxLen) s.resize(maxLen);
            return s;
        }

        bool ParseDouble(const std::string& s, double& out)
        {
            auto r = std::from_chars(s.data(), s.data() + s.size(), out);
            return r.ec == std::errc() && r.ptr == s.data() + s.size() && std::isfinite(out);
        }

        bool ParseSpotLine(const std::string& line, Spot& s)
        {
            std::vector<std::string> parts;
            size_t p = 0;
            while (p <= line.size())
            {
                size_t e = line.find('\t', p);
                if (e == std::string::npos) { parts.push_back(line.substr(p)); break; }
                parts.push_back(line.substr(p, e - p));
                p = e + 1;
            }
            if (parts.empty()) return false;
            size_t s1 = parts[0].find(' ');
            size_t s2 = s1 == std::string::npos ? std::string::npos : parts[0].find(' ', s1 + 1);
            if (s1 == std::string::npos || s2 == std::string::npos) return false;
            if (!ParseDouble(parts[0].substr(0, s1), s.x)
                || !ParseDouble(parts[0].substr(s1 + 1, s2 - s1 - 1), s.y)
                || !ParseDouble(parts[0].substr(s2 + 1), s.z)) return false;
            s.name = parts.size() > 1 ? parts[1] : "";
            s.area = parts.size() > 2 ? parts[2] : "";
            s.areaLabel = parts.size() > 3 ? parts[3] : "";
            return true;
        }

        std::vector<Spot> ReadSpots(const std::wstring& path)
        {
            std::vector<Spot> v;
            FILE* f = nullptr;
            if (_wfopen_s(&f, path.c_str(), L"rb") != 0 || !f) return v;
            char buf[512];
            while (fgets(buf, sizeof buf, f))
            {
                std::string l = buf;
                while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
                Spot s;
                if (ParseSpotLine(l, s)) v.push_back(std::move(s));
            }
            fclose(f);
            return v;
        }

        void WriteSpots(const std::wstring& dst, const std::vector<Spot>& v)
        {
            std::wstring tmp = dst + L".tmp";
            FILE* f = nullptr;
            if (_wfopen_s(&f, tmp.c_str(), L"wb") != 0 || !f) throw std::runtime_error("could not write saved positions file");
            for (const auto& s : v)
            {
                std::string line = NumStr(s.x) + " " + NumStr(s.y) + " " + NumStr(s.z)
                    + "\t" + s.name + "\t" + s.area + "\t" + s.areaLabel + "\n";
                fwrite(line.data(), 1, line.size(), f);
            }
            bool ok = fflush(f) == 0;
            if (fclose(f) != 0 || !ok || !MoveFileExW(tmp.c_str(), dst.c_str(), MOVEFILE_REPLACE_EXISTING))
            {
                DeleteFileW(tmp.c_str());
                throw std::runtime_error("could not write saved positions file");
            }
        }

        std::string SpotLabel(const Spot& s)
        {
            char coords[96];
            sprintf_s(coords, "%.0f %.0f %.0f", s.x, s.y, s.z);
            std::string where = s.areaLabel.empty() ? std::string(coords) : (s.areaLabel + ", " + coords);
            return s.name.empty() ? where : (s.name + "  (" + where + ")");
        }
    }

    void AddSavedPositions(std::vector<Row>& rows, const std::string& saveId, const std::string& listId,
        const std::string& tab, const std::wstring& fileName,
        std::function<Spot()> readPos, std::function<std::string(const Spot&)> goPos)
    {
        Row save;
        save.id = saveId;
        save.label = "Save current position";
        save.tab = tab;
        save.kind = Action;
        save.verbs = { "Save" };
        save.argsHint = "Name=name";
        save.desc = "Up to 50 positions, kept beside this game's hub module.";
        save.act = [fileName, readPos](double, const std::string& args, const std::string&) {
            std::wstring path = ModuleDirW() + fileName;
            auto v = ReadSpots(path);
            Spot cur = readPos();
            cur.name = CleanSpotField(Fields(args)["name"], 40);
            cur.area = CleanSpotField(cur.area, 80);
            cur.areaLabel = CleanSpotField(cur.areaLabel, 60);
            auto existing = !cur.name.empty()
                ? std::find_if(v.begin(), v.end(), [&](const Spot& s) { return s.name == cur.name && s.area == cur.area; })
                : v.end();
            if (existing != v.end()) *existing = cur;
            else
            {
                if (v.size() >= 50) throw InputError("all 50 slots are used: delete one first");
                v.push_back(cur);
            }
            WriteSpots(path, v);
            return "Saved: " + SpotLabel(cur);
        };
        rows.push_back(std::move(save));

        Row saved;
        saved.id = listId;
        saved.label = "Saved positions";
        saved.tab = tab;
        saved.kind = List;
        saved.verbs = { "Travel", "Delete" };
        saved.desc = "Your saved positions for this game.";
        saved.entries = [fileName](const std::string&) {
            std::vector<Entry> out;
            auto v = ReadSpots(ModuleDirW() + fileName);
            for (size_t i = 0; i < v.size(); i++) out.push_back({ std::to_string(i), SpotLabel(v[i]) });
            return out;
        };
        saved.act = [fileName, goPos](double verb, const std::string&, const std::string& key) {
            std::wstring path = ModuleDirW() + fileName;
            auto v = ReadSpots(path);
            size_t i = Index(key, v.size(), "pick a saved position first");
            std::string label = SpotLabel(v[i]);
            if (verb == 1)
            {
                v.erase(v.begin() + (ptrdiff_t)i);
                WriteSpots(path, v);
                return "Deleted: " + label;
            }
            std::string msg = goPos(v[i]);
            return msg.empty() ? ("Teleporting: " + label) : msg;
        };
        rows.push_back(std::move(saved));
    }

    std::string ModuleDir()
    {
        HMODULE self = nullptr;
        GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)&ModuleDir, &self);
        char path[MAX_PATH];
        GetModuleFileNameA(self, path, MAX_PATH);
        std::string p(path);
        return p.substr(0, p.find_last_of("\\/") + 1);
    }

    std::wstring ModuleDirW()
    {
        HMODULE self = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&ModuleDirW, &self);
        wchar_t path[MAX_PATH];
        GetModuleFileNameW(self, path, MAX_PATH);
        std::wstring p(path);
        return p.substr(0, p.find_last_of(L"\\/") + 1);
    }

    // One frame on the frame thread: the game is made on the first one, then queued pipe lines, then the tick.
    void ServeFrame(Game (*make)())
    {
        std::vector<std::string> lines;
        PipeTake(lines); // also after a failed make, so the queue never grows
        if (!g_host)
        {
            if (!g_makeFailed)
            {
                Game g;
                std::string err;
                if (Call([&] { g = make(); }, err) == Ok)
                {
                    Log("serving " + g.name + ", " + std::to_string(g.rows.size()) + " rows, thread " + std::to_string(GetCurrentThreadId()));
                    g_host = std::make_unique<Host>(std::move(g));
                }
                else { g_makeFailed = true; g_makeError = err; Log("make failed: " + err); }
            }
            if (g_makeFailed)
            {
                for (auto& l : lines)
                    if (l == "{\"Type\":\"connected\"}")
                    {
                        auto s = json::Object().str("Type", "paused").str("Text", "Not started: " + g_makeError).done();
                        PipeSend(s.data(), s.size());
                    }
                return;
            }
        }
        for (auto& l : lines) g_host->Recv(l);
        g_host->Tick();
    }
}
