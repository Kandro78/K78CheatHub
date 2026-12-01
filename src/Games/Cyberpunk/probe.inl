// Cyberpunk.Module.Probe.dll only (build.cmd probe; never packaged): one row that triggers what the script hooks act on,
// so a test can read the effect without playing; the probe build also loads the last save from the main menu by itself
// (CheckState), as rows do not run there. Included inside adapter.cpp's namespace.
se::Row ProbeRow()
{
    se::Row r;
    r.id = "cp.probe"; r.label = "Probe the script hooks"; r.tab = "Debug"; r.kind = se::Action;
    r.verbs = { "XP and crafting", "Burn NPCs and yourself" };
    r.act = [](double verb, const std::string&, const std::string&) -> std::string {
      try {
        auto m = P();
        std::string out;
        if (verb == 0)
        {
            // XP: once from native code (InternalCall), once from a script function (the VM's call)
            auto dev = DevData(m);
            int64_t type = Enum("gamedataProficiencyType", "StrengthSkill"), reason = Enum("telemetryLevelGainReason", "Gameplay");
            auto xp = [&] { return Get<int32_t>(Method(dev, "GetCurrentLevelProficiencyExp", { &type })); };
            int32_t amount = 7, a = xp();
            bool no = false;
            Method(dev, "AddExperience", { &amount, &type, &reason, &no });
            int32_t b = xp();
            Obj req = New("AddExperience");
            Method(req, "Set", { (void*)&m.weak, &amount, &type, &no });
            Obj sys = Static("PlayerDevelopmentSystem", "GetInstance", { (void*)&m.player }).obj();
            Method(sys, "OnExperienceAdded", { &req });
            int32_t c = xp();
            out = "xp 7 native +" + std::to_string(b - a) + ", 7 script +" + std::to_string(c - b);
            // crafting: the one-parameter overloads call the hooked two-parameter one
            Obj craft = Static("CraftingSystem", "GetInstance", { &m.gi }).obj();
            CBaseFunction* byData = nullptr;
            for (auto f : craft.instance->GetType()->funcs)
                if (f->params.Size() == 1 && std::string(f->fullName.ToString()).rfind("GetItemCraftingCost", 0) == 0 &&
                    std::string(f->params[0]->type->GetName().ToString()).find("ItemData") != std::string::npos) byData = f;
            if (!byData) return out + "; no GetItemCraftingCost(itemData)";
            auto ts = Sys("GetTransactionSystem");
            auto list = Fn(ts.instance->GetType(), "GetItemList", 2);
            Val items = Param(list, 1);
            Call(ts.instance, list, { (void*)&m.weak, items.p });
            auto arr = (RED4ext::CRTTIArrayType*)items.type;
            uint32_t n = std::min<uint32_t>(arr->GetLength(items.p), 300), parts = 0, priced = 0;
            for (uint32_t i = 0; i < n; i++)
            {
                Val cost = Call(craft.instance, byData, { arr->GetElement(items.p, i) });
                uint32_t len = ((RED4ext::CRTTIArrayType*)cost.type)->GetLength(cost.p);
                parts += len;
                if (len) priced++;
            }
            out += "; craft cost of " + std::to_string(n) + " carried items: " + std::to_string(parts) + " ingredients on " + std::to_string(priced) + " items";
            Obj weapon = ActiveWeapon(m);
            Obj data = weapon ? Method(weapon, "GetItemData").obj() : Obj();
            if (!data) return out + "; no weapon in hand";
            WObj wd(data);
            Val up = Method(craft, "GetItemFinalUpgradeCost", { &wd });
            out += "; upgrade cost " + std::to_string(((RED4ext::CRTTIArrayType*)up.type)->GetLength(up.p));
            return out;
        }
        // damage: burning on up to three characters near you, credited to you, and on yourself
        auto se = Sys("GetStatusEffectSystem");
        TweakDBID burn("BaseStatusEffect.Burning"), none;
        uint64_t zero = 0;
        uint32_t count = 1;
        RED4ext::Vector4 dir{};
        bool no = false;
        auto targeting = Sys("GetTargetingSystem");
        Val q = Glob("TSQ_NPC");
        auto qc = Class("TargetSearchQuery");
        Set<float>(qc, q.p, "maxDistance", 60.f);
        Set<bool>(qc, q.p, "filterObjectByDistance", true);
        auto f = Fn(targeting.instance->GetType(), "GetTargetParts", 3);
        Val parts = Param(f, 2);
        Call(targeting.instance, f, { (void*)&m.weak, q.p, parts.p });
        auto arr = (RED4ext::CRTTIArrayType*)parts.type;
        std::set<uint64_t> done;
        int hostile = 0;
        for (uint32_t i = 0; i < arr->GetLength(parts.p) && done.size() < 3; i++)
        {
            Obj comp = Static("TS_TargetPartInfo", "GetComponent", { arr->GetElement(parts.p, i) }).obj();
            Obj npc = comp ? Method(comp, "GetEntity").obj() : Obj();
            if (!npc || !KillableAny(npc)) continue;
            uint64_t id = Get<uint64_t>(Method(npc, "GetEntityID"));
            if (!done.insert(id).second) continue;
            if (Killable(npc)) hostile++;
            Method(se, "ApplyStatusEffect", { &id, &burn, &none, &m.eid, &count, &dir, &no, &zero });
        }
        bool self = Get<bool>(Method(se, "ApplyStatusEffect", { &m.eid, &burn, &none, &zero, &count, &dir, &no, &zero }));
        return "burning on " + std::to_string(done.size()) + " of " + std::to_string(arr->GetLength(parts.p)) + " target parts (" +
               std::to_string(hostile) + " hostile), on yourself " + (self ? "yes" : "no");
      } catch (const se::InputError&) { throw; }
      catch (const std::exception& e) { throw se::InputError(e.what()); } // the row stays usable
    };
    return r;
}
