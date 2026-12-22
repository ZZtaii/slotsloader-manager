#!/usr/bin/env python3
"""Zen Mode's rule table, from the Lua it replaces.

profile_mod/zen_rules.lua is the source of truth: it started as the `exclude` table of ZenMode.lua. This script turns it
into profile_mod/zen_rules.inc (C++). A path's category is the one it names (`cat = "..."` inside the path), else the
one the Lua worked out from the names (SCREEN_CATEGORY, label_for_path).

  python tools/zen/gen_zen_rules.py            write the .inc
  python tools/zen/gen_zen_rules.py --check    1 when the .inc is not what the .lua gives
  python tools/zen/gen_zen_rules.py --json     the table as JSON (to compare with the Lua run in the game)
"""
import hashlib, json, re, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / "profile_mod" / "zen_rules.lua"
OUT = ROOT / "profile_mod" / "zen_rules.inc"

# ZenMode.lua's SCREEN_CATEGORY: whole elements carry their category by name
# (the rank gauges were whole elements there too: theirs are leaves since 21/12, each with its `cat`)
SCREEN_CATEGORY = {
    "RankUp": "Rank-up animation",
    "BattleHud_WinCount": "Win streak", "BattleHud_InputTypeIcon": "Control type",
    "BattleHud_ProfileName": "Player name", "BattleHud_TitlePlate": "Player title",
}


def label_for_path(path):
    """ZenMode.lua's label_for_path, test for test, in its order."""
    leaf = path[-1]
    joined = "/".join(path).lower()
    if "nationalflag" in joined: return "National flag"
    if "rankicon" in joined or "rank_num" in leaf.lower() or leaf == "e_text_rank": return "Rank icon"
    if "master" in joined or "scrolllist_chara" in joined or "masterrating" in joined: return "Master rate"
    if "league" in joined or "lp_num" in joined or "_lp" in joined or "leaguepoint" in joined: return "League points"
    if "streak" in joined: return "Win streak"
    if "chance" in joined: return "Rank-up chance"
    if "typeicon" in joined or "inputtype" in joined: return "Control type"
    if "platformicon" in joined: return "Platform icon"
    if "titleplate" in joined or "c_emblem" in joined: return "Player title"
    if "c_circle" in joined or "circleemblem" in joined: return "Team / club"
    if leaf == "e_text_name" or "c_fighter" in joined: return "Player name"
    return leaf


# What `cat = "..."` may name (a typo there would otherwise make a category of its own)
KNOWN = {"National flag", "Rank icon", "Master rate", "League points", "Win streak", "Rank-up chance", "Control type",
         "Platform icon", "Player title", "Team / club", "Player name", "Rank gauge"} | set(SCREEN_CATEGORY.values())


# Whose the element at the end of a path is (zen_logic.hpp zen::Who). Said in the owner (its keys) or in the path (overrides).
#   who = "mine"      about the player himself (his own banner, Battle Settings)
#   who = "others"    about another player (or not known offline: counted as another's)
#   who = "side", at = N, base = B    a match's side: the digit the %d of the path's N-th segment matched (1 = the first
#                     segment), B its value for player 1 (0 or 1); mapped through the player's own side in that match
#   who = "1P" / "2P" a match's side, fixed (the rank gauges, one element each)
#   who = "name", row = N, name = "e_..."   a row of a list: the player's own when the name text found under the path's N-th
#                     segment (a control whose name holds that text) shows his own name
#   who = "profile"   a tab of the CFN profile on screen: the player's own when that profile is his
WHO = {"others": 0, "mine": 1, "side": 2, "1P": 3, "2P": 4, "name": 5, "profile": 6}
OWNER_KEYS = {"whole", "who", "at", "base", "row", "name"}
PATH_KEYS = {"cat", "who", "at", "base", "row", "name"}


def parse(text):
    """`local exclude = { Name = { whole = true, who = "side", at = 3, base = 0, { "a", "b", cat = "C" }, ... }, ... };` ->
    [(name, {owner keys}, [({path keys}, [segments])])], in the file's order."""
    text = re.sub(r"--[^\n]*", "", text)
    tok_re = r'"[^"]*"|[A-Za-z_][A-Za-z0-9_]*|\d+|[{}=,;]'
    toks = re.findall(tok_re, text)
    rest = re.sub(tok_re + r"|\s+", "", text)
    if rest: raise SystemExit(f"zen_rules.lua: text not understood: {rest[:40]!r}")
    pos = 0

    def take(want=None):
        nonlocal pos
        if pos >= len(toks): raise SystemExit("zen_rules.lua: ends too soon")
        t = toks[pos]; pos += 1
        if want is not None and t != want: raise SystemExit(f"zen_rules.lua: {want!r} expected, {t!r} found (token {pos})")
        return t

    def value(where, k):
        v = take()
        if v.startswith('"'): return v[1:-1]
        if v in ("true", "false"): return v == "true"
        if v.isdigit(): return int(v)
        raise SystemExit(f"zen_rules.lua: {where}: {k} = {v}: not a value")

    take("local"); take("exclude"); take("="); take("{")
    owners = []
    while toks[pos] != "}":
        name = take()
        if not re.fullmatch(r"[A-Za-z_][A-Za-z0-9_]*", name): raise SystemExit(f"zen_rules.lua: a name expected, {name!r} found")
        take("="); take("{")
        paths, opts = [], {}
        while toks[pos] != "}":
            if toks[pos] != "{":                                 # an owner's key
                k = take()
                if k not in OWNER_KEYS: raise SystemExit(f"zen_rules.lua: {name}: {k}: not an owner key")
                take("=")
                opts[k] = value(name, k)
                if toks[pos] == ",": pos += 1
                continue
            take("{")
            segs, keys = [], {}
            while toks[pos] != "}":
                t = take()
                if t.startswith('"'): segs.append(t[1:-1])
                elif t in PATH_KEYS:
                    take("=")
                    keys[t] = value(name, t)
                else: raise SystemExit(f"zen_rules.lua: {name}: a string or a path key expected, {t!r} found")
                if toks[pos] == ",": pos += 1
            take("}")
            if not segs: raise SystemExit(f"zen_rules.lua: {name}: an empty path")
            if "cat" in keys and keys["cat"] not in KNOWN: raise SystemExit(f"zen_rules.lua: {name}: cat = {keys['cat']!r}: not a category")
            paths.append((keys, segs))
            if toks[pos] == ",": pos += 1
        take("}")
        if not paths: raise SystemExit(f"zen_rules.lua: {name}: no path")
        if any(n == name for n, _, _ in owners): raise SystemExit(f"zen_rules.lua: {name} twice")
        owners.append((name, opts, paths))
        if toks[pos] == ",": pos += 1
    take("}")
    return owners


SEG = re.compile(r"(?:[A-Za-z0-9_]|%d\+?)+")   # the only Lua pattern items the engine knows: plain text, %d, %d+


def whose(name, opts, keys, segs):
    """(who, at, base, name) of a path: at 0-based (the side's segment, or the row's), name None or the name text's"""
    k = {kk: v for kk, v in opts.items() if kk != "whole"}
    if "who" in keys:                                   # a path's own who: none of the owner's other keys
        k = {}
    k.update({kk: v for kk, v in keys.items() if kk != "cat"})
    w = k.get("who")
    where = f"{name} {segs}"
    if w not in WHO: raise SystemExit(f"zen_rules.lua: {where}: who = {w!r}: say whose it is (mine, others, side, 1P, 2P, name, profile)")
    extra = set(k) - {"who"} - ({"at", "base"} if w == "side" else {"row", "name"} if w == "name" else set())
    if extra: raise SystemExit(f"zen_rules.lua: {where}: {sorted(extra)} mean nothing with who = {w!r}")
    if w == "side":
        at, base = k.get("at"), k.get("base")
        if not isinstance(at, int) or not 1 <= at <= len(segs) or "%d" not in segs[at - 1]:
            raise SystemExit(f"zen_rules.lua: {where}: side: at = {at!r} is not a segment with a %d")
        if base not in (0, 1): raise SystemExit(f"zen_rules.lua: {where}: side: base = {base!r} (0 or 1)")
        return WHO[w], at - 1, base, None
    if w == "name":
        row, nm = k.get("row"), k.get("name")
        if not isinstance(row, int) or not 1 <= row < len(segs): raise SystemExit(f"zen_rules.lua: {where}: name: row = {row!r} is not a segment above the end")
        if not isinstance(nm, str) or not SEG.fullmatch(nm) or "%" in nm: raise SystemExit(f"zen_rules.lua: {where}: name = {nm!r}")
        return WHO[w], row - 1, 0, nm
    return WHO[w], 0, 0, None


def build(text):
    owners = parse(text)
    for name, _, paths in owners:
        if len(paths) > 32: raise SystemExit(f"{name}: more than 32 paths (the walk's mask is 32 bits)")
        for _, p in paths:
            if len(p) > 16: raise SystemExit(f"{name}: a path deeper than 16")
            for s in p:
                if not SEG.fullmatch(s): raise SystemExit(f"{name}: segment {s!r} uses a pattern item the engine does not know")
    # whole: said in the owner, or its one path is its c_main (the Lua's whole elements)
    table = [(name, [(keys.get("cat") or SCREEN_CATEGORY.get(name) or label_for_path(p), p, whose(name, opts, keys, p)) for keys, p in paths],
              opts.get("whole", len(paths) == 1 and len(paths[0][1]) == 1)) for name, opts, paths in owners]
    cats = sorted({c for _, rules, _ in table for c, _, _ in rules})   # table.sort's order: by bytes
    return table, cats


WHO_NAME = {v: k for k, v in WHO.items()}


def render(text):
    table, cats = build(text)
    digest = hashlib.sha256(text.replace("\r\n", "\n").encode("utf-8")).hexdigest()
    L = ["// GENERATED by tools/zen/gen_zen_rules.py from profile_mod/zen_rules.lua: do not edit, run the script.",
         f"// zen_rules.lua sha256 (LF): {digest}",
         f"inline constexpr int kCatCount = {len(cats)};",
         "inline constexpr const char* kCatNames[kCatCount] = {"]
    L += [f'    "{c}",' for c in cats]
    L += ["};", "", "// a rule: category, depth, path, whose (zen::Who), its segment (side / row), side's base, name text"]
    for oi, (name, rules, _) in enumerate(sorted(table)):
        for ri, (_, p, _) in enumerate(rules):
            L.append(f"inline constexpr const char* kPath_{oi}_{ri}[] = {{ " + ", ".join(f'"{s}"' for s in p) + " };")
        L.append(f"inline constexpr Rule kRules_{oi}[] = {{   // {name}")
        for ri, (c, p, (w, at, base, nm)) in enumerate(rules):
            nm_c = f'"{nm}"' if nm else "nullptr"
            L.append(f"    {{ {cats.index(c)}, {len(p)}, kPath_{oi}_{ri}, {w}, {at}, {base}, {nm_c} }},   // {c}, {WHO_NAME[w]}")
        L.append("};")
    L += ["", "// sorted by name", "inline constexpr Owner kOwners[] = {"]
    for oi, (name, rules, whole) in enumerate(sorted(table)):
        L.append(f'    {{ "{name}", kRules_{oi}, {len(rules)}, {"true" if whole else "false"} }},')
    L += ["};", f"inline constexpr int kOwnerCount = {len(table)};", f"inline constexpr int kRuleCount = {sum(len(r) for _, r, _ in table)};", ""]
    return "\n".join(L)


def main():
    text = SRC.read_text(encoding="utf-8")
    if "--json" in sys.argv:
        table, cats = build(text)
        print(json.dumps({"categories": cats, "owners": {n: {"whole": w, "rules": [{"category": c, "path": p, "who": WHO_NAME[wh[0]], "at": wh[1], "base": wh[2], "name": wh[3]}
                                                                         for c, p, wh in r]} for n, r, w in table}}, indent=1))
        return 0
    want = render(text)
    if "--check" in sys.argv:
        have = OUT.read_text(encoding="utf-8").replace("\r\n", "\n") if OUT.exists() else ""
        if have != want:
            print("zen_rules.inc is not what zen_rules.lua gives: run tools/zen/gen_zen_rules.py")
            return 1
        print("zen_rules.inc: up to date")
        return 0
    OUT.write_text(want, encoding="utf-8", newline="\n")
    print(f"wrote {OUT}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
