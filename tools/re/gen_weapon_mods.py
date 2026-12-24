#!/usr/bin/env python3
"""Weapon customization catalog (0.13.0): src/weapon_mods_catalog.inc and the name.weapon_part keys of the locale files.

  python3 gen_weapon_mods.py weapon_slots.json finishes.json cat_sp.json EN_BASE,EN_STORY ../.. de-DE=DE_BASE,DE_STORY ...

weapon_slots.json and finishes.json come from weapon_mods/run_all.sh (every weapon's slots, the parts each takes, their
stats and needs, and the finish palettes; research/weapons/MODS.md). Names come from the game's own text in each language
(the same label table gen_items.py reads); slot names are Kerosene's, worked out from the parts (the game keeps none).
"""
import json, os, re, sys
from gen_weapons import texts, clean  # noqa: E402

L_SHORT, L_NAME = 0x73186832, 0x1E32A1BB

# Finish slots: (region, aspect). The region names are the shop's own ("Primary Frame", "Secondary Parts & Attachments",
# "Polymer Furniture", "Wood Furniture", "Details"); which slot pair is which is inferred (MODS.md).
FINISH = {
    "45302DEC": ("Primary Frame", "Color"), "CB1BAF9F": ("Primary Frame", "Coating"),
    "AA5F82D3": ("Secondary Parts", "Color"), "3DAD1679": ("Secondary Parts", "Coating"),
    "02474CD2": ("Accent Metal", "Color"), "6C9AA1B6": ("Accent Metal", "Coating"),
    "197D1EB0": ("Details", "Color"), "79F7931E": ("Details", "Coating"),
    "9D70DBEB": ("Polymer Furniture", "Color"), "C312A58A": ("Polymer Furniture", "Coating"),
    "8D89D952": ("Polymer Furniture 2", "Color"), "CF468D2A": ("Polymer Furniture 2", "Coating"),
    "8CF182E6": ("Wood Furniture", "Stain"),
    "06FF21B4": ("Camo & Pattern", "Pattern"), "E52C5697": ("Camo & Pattern", "Option A"), "EE5C0DB9": ("Camo & Pattern", "Option B"),
}
REGIONS = ["Primary Frame", "Secondary Parts", "Accent Metal", "Details", "Polymer Furniture", "Polymer Furniture 2",
           "Wood Furniture", "Camo & Pattern", "Weapon Finishes"]
PART_NAME = {"Slide (likely)": "Slide", "Receiver / Body (likely)": "Receiver", "Furniture material (likely stock/handguard)": "Furniture",
             "Fire Mode (likely)": "Fire Mode", "Part (unidentified)": "Part", "Engraving": "Engraving"}
SKIP_PARTS = {"Empty slot (no catalog parts)", "Hidden part (unnamed)"}
NEEDS = ["frame", "handguard", "barrel", "stock", "rail", "foregrip", "optic", "muzzle", "magazine", "grip", "pistol grip", "forend"]


def esc(s):
    return s.replace("\\", "\\\\").replace('"', '\\"')


def main():
    slots_path, fin_path, catsp_path, en_dirs, out = sys.argv[1:6]
    langs = dict(a.split("=", 1) for a in sys.argv[6:])
    W = json.load(open(slots_path))
    F = json.load(open(fin_path))
    cs = json.load(open(catsp_path))
    labels = {}
    for e in cs["50b297c8"]:
        labels[e["6098a50e"]] = {f["3165b05d"]: f["33429e55"] for f in e["063fa3f2"]["c9b8217d"]}

    def name_in(h, T):
        for kind in (L_SHORT, L_NAME):
            hs = labels.get(h, {}).get(kind) or []
            if hs and clean(T.get(hs[0], "")):
                return clean(T.get(hs[0], ""))
        return ""
    EN = texts(en_dirs)

    # finish palettes, once each
    ftypes, fitems, ftIndex = [], [], {}
    for t in F["types"]:
        if t["type"] in ftIndex:
            continue
        first = len(fitems)
        # the named ones first, by name (the game's shop order isn't in the catalog), then the unnamed ones
        for it in sorted(t["items"], key=lambda it: (not it.get("name"), (it.get("name") or "").lower(), it.get("variant") or "")):
            nm = it.get("name") or ""
            if nm and it.get("variant"):
                nm = f"{nm} ({it['variant']})"
            fitems.append((int(it["hash"], 16), nm))
        ftIndex[t["type"]] = len(ftypes)
        ftypes.append((int(t["type"], 16), first, len(fitems) - first))

    kinds = []  # slot display names (English), index stored per slot
    def kind_of(name):
        if name not in kinds:
            kinds.append(name)
        return kinds.index(name)

    parts, slots, weapons = [], [], []
    named_parts = {}
    for wh, w in sorted(W.items(), key=lambda kv: kv[1]["name"].lower()):
        first = len(slots)
        for s in sorted(w["slots"], key=lambda s: (s.get("kind") == "finish", s["name"])):
            if s.get("parent") == "gun":
                continue  # the base part and unique variants: Unique Variants (weapons.cpp)
            if s.get("kind") == "finish":
                reg, asp = FINISH.get(s["slot"], ("Weapon Finishes", "Finish"))
                k = kind_of(f"{reg}|{asp}")
                ft = ftIndex.get(s.get("finishType", ""), -1)
                pfirst = len(parts)
                if ft < 0:
                    for p in s["parts"]:
                        parts.append((int(p["hash"], 16), 0, 0, 0, 0, 0, 0, p.get("name") or ""))
                slots.append((int(s["slot"], 16), k, 1, pfirst, len(parts) - pfirst, ft))
                continue
            if s["name"] in SKIP_PARTS:
                continue
            opts = s["parts"]
            if s["name"] == "Fixed part (single option)" or (len(opts) == 1 and opts[0].get("default")):
                continue  # nothing to choose
            if not opts:
                continue
            name = PART_NAME.get(s["name"], s["name"])
            k = kind_of(f"Parts|{name}")
            pfirst = len(parts)
            for p in sorted(opts, key=lambda p: (not p.get("default"), p.get("name") or "~")):
                st = p.get("stats") or {}
                needs = sum(1 << NEEDS.index(r) for r in p.get("requires", []) if r in NEEDS)
                gives = sum(1 << NEEDS.index(r) for r in p.get("provides", []) if r in NEEDS)
                flags = 1 if p.get("default") else 0
                h = int(p["hash"], 16)
                parts.append((h, int(st.get("handling", 0)), int(st.get("accuracy", 0)), int(st.get("range", 0)), flags, needs, gives,
                              p.get("name") or ""))
                if p.get("name"):
                    named_parts[h] = p["name"]
            slots.append((int(s["slot"], 16), k, 0, pfirst, len(parts) - pfirst, -1))
        if len(slots) == first:
            continue
        weapons.append((int(wh, 16), int(w["baseSlot"], 16) if w.get("baseSlot") else 0, int(w["basePart"], 16) if w.get("basePart") else 0,
                        first, len(slots) - first))

    o = []
    o.append("// Generated by tools/re/gen_weapon_mods.py from the game's item catalog (1.0.2.1): don't edit. research/weapons/MODS.md.")
    o.append("// Every weapon with parts or finishes: its part slots (the parts each takes, default first, their stats and needs) and")
    o.append("// finish slots (a shared palette, or its own parts). Slot names are Kerosene's (\"Region|Aspect\", \"Parts|Name\").")
    o.append("struct WmPart { uint32_t hash; int8_t handling, accuracy, range; uint8_t flags; uint16_t needs, gives; const char* name; };")
    o.append("struct WmSlot { uint32_t slot; uint16_t kind; uint8_t finish; uint16_t first, count; int16_t palette; };")
    o.append("struct WmWeapon { uint32_t weapon, baseSlot, basePart; uint16_t first, count; };")
    o.append("struct WmPalette { uint32_t type; uint16_t first, count; };")
    o.append("struct WmFinish { uint32_t hash; const char* name; };")
    o.append(f"static const char* const kWmNeeds[] = {{{', '.join(chr(34) + n + chr(34) for n in NEEDS)}}};")
    o.append(f"static const char* const kWmKinds[] = {{")
    for k in kinds:
        o.append(f'    "{esc(k)}",')
    o.append("};")
    o.append(f"static const char* const kWmRegions[] = {{{', '.join(chr(34) + r + chr(34) for r in REGIONS)}}};")
    o.append("static const WmPart kWmParts[] = {")
    for p in parts:
        o.append(f'    {{0x{p[0]:08X}u, {p[1]}, {p[2]}, {p[3]}, {p[4]}, {p[5]}, {p[6]}, "{esc(p[7])}"}},')
    o.append("};")
    o.append("static const WmSlot kWmSlots[] = {")
    for s in slots:
        o.append(f"    {{0x{s[0]:08X}u, {s[1]}, {s[2]}, {s[3]}, {s[4]}, {s[5]}}},")
    o.append("};")
    o.append("static const WmWeapon kWmWeapons[] = {")
    for w in weapons:
        o.append(f"    {{0x{w[0]:08X}u, 0x{w[1]:08X}u, 0x{w[2]:08X}u, {w[3]}, {w[4]}}},")
    o.append("};")
    o.append("static const WmPalette kWmPalettes[] = {")
    for t in ftypes:
        o.append(f"    {{0x{t[0]:08X}u, {t[1]}, {t[2]}}},")
    o.append("};")
    o.append("static const WmFinish kWmFinishes[] = {")
    for h, nm in fitems:
        o.append(f'    {{0x{h:08X}u, "{esc(nm)}"}},')
    o.append("};")
    open(os.path.join(out, "src", "weapon_mods_catalog.inc"), "w", encoding="utf-8", newline="\n").write("\n".join(o) + "\n")

    # locale names: name.weapon_part.0X<hash> (parts and named finishes)
    named = dict(named_parts)
    for h, nm in fitems:
        if nm:
            named[h] = nm
    for lang, dirs in [("en-US", None)] + sorted(langs.items()):
        T = EN if dirs is None else texts(dirs)
        want = {}
        for h, en in sorted(named.items()):
            local = en if dirs is None else name_in(h, T)
            if dirs is not None and not local:
                continue
            if dirs is not None and "(" in en and "(" not in local:  # a coating's sub-label ("Gold (Polished)")
                local = local + en[en.index(" ("):]
            want[f"name.weapon_part.0X{h:08X}"] = local
        path = os.path.join(out, "data", "locales", f"{lang}.ini")
        lines = [l for l in open(path, encoding="utf-8").read().split("\n") if not l.startswith("name.weapon_part.")]
        while lines and lines[-1] == "":
            lines.pop()
        if lines and lines[-1].startswith("# Weapon parts"):
            lines.pop()
        lines.append("# Weapon parts and finishes (0.13.0, tools/re/gen_weapon_mods.py: the game's own names)")
        lines += [f"{k}={v}" for k, v in want.items()]
        open(path, "w", encoding="utf-8", newline="\n").write("\n".join(lines) + "\n")
        print(lang, len(want), "names")
    print(len(weapons), "weapons,", len(slots), "slots,", len(parts), "parts,", len(ftypes), "palettes,", len(fitems), "finishes,",
          len(kinds), "slot kinds")


if __name__ == "__main__":
    main()
