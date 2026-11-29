"""Standalone clean-up guard (plain CPython, no UE needed).

The Fleet mod and the Fleet pak must carry no standalone Mining Bench code, F4 menu, BlockPak or pak98/99 leftovers.

  python -I tests\\test_standalone_clean.py    prints "ok name" / "FAIL name" per check, exit 1 on any FAIL

Token checks only. The bare word MiningUnitUI stays legal (/Game/MiningUnitUI/ paths, the ue\\MiningUnitUI project).
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SKIP_DIRS = ("build", "out", "Saved", ".git", "__pycache__")

REMOVED = (
    "mods\\MiningUnitUI",
    "mods\\MiningUnitBlockPak",
    "ue\\MiningUnitUI\\Content\\MiningUnitUI\\WBP_MiningUnit.uasset",
    "ue\\MiningUnitUI\\scripts\\gen_paste.py",
)
FLEET_TOKENS = (
    "count_bench", "BPO_MiningBenchBlock", "BPO_MinerModuleBlock", "ships.txt",
    "g_bench_ids", "is_bench_ship", "ship_weapon_read", "laser_step",
)
PACKAGE_RE = re.compile(r"pakchunk9[89]|MiningUnitBlockPak|(?<!ue[\\/])MiningUnitUI")
PACK_FLEET = os.path.join("ue", "MiningUnitUI", "scripts", "pack_fleet.ps1")


def p(rel):
    return os.path.join(ROOT, *rel.split("\\"))


def read(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        return f.read()


def files_under(rel, exts=None):
    out = []
    if not os.path.isdir(p(rel)):
        return out
    for dp, dns, fs in os.walk(p(rel)):
        dns[:] = [d for d in dns if d not in SKIP_DIRS]
        for f in fs:
            if exts is None or f.lower().endswith(exts):
                out.append(os.path.join(dp, f))
    return out


def rel(path):
    return os.path.relpath(path, ROOT)


def check_removed_paths():
    return ["still present: " + r for r in REMOVED if os.path.exists(p(r))]


def check_no_f4_in_lua():
    return ["%s: Key.F4" % rel(f) for f in files_under("mods", (".lua",)) if "Key.F4" in read(f)]


def check_fleet_no_standalone_tokens():
    hits = []
    for f in files_under(os.path.join("mods", "MSFleet")):
        txt = read(f)
        for tok in FLEET_TOKENS:
            if tok in txt:
                hits.append("%s: %s" % (rel(f), tok))
    return hits


def check_package_ps1_clean():
    hits = []
    for n, line in enumerate(read(p("scripts\\package.ps1")).splitlines(), 1):
        for m in sorted(set(PACKAGE_RE.findall(line))):
            hits.append("package.ps1:%d: %s" % (n, m))
    return hits


def check_pack_fleet_stages_only_t_textures():
    # any Copy-Item that touches the MiningUnitUI content must copy T_* textures only
    hits = []
    for n, line in enumerate(read(p(PACK_FLEET)).splitlines(), 1):
        if "Copy-Item" in line and re.search(r"MiningUnitUI|\$tx\b|\$td\b", line) and "T_" not in line:
            hits.append("pack_fleet.ps1:%d: %s" % (n, line.strip()))
    return hits


STANDALONE_TOKEN = "miningbenchmod"
WD = "mods/MSFleet/mb_wd_logic.hpp"
TAIL_LINE = 'const std::wstring tail = L"'   # the one path literal that detects the standalone mod (mb_is_standalone_path)


def check_no_shared_paths():
    # Fleet and the standalone mining mod share no file: its name may appear only in the mb_is_standalone_path tail literal
    hits = []
    for d in ("MSFleet", "FleetUI"):
        for f in files_under(os.path.join("mods", d)):
            for n, line in enumerate(read(f).splitlines(), 1):
                if STANDALONE_TOKEN in line.lower() and not (os.path.samefile(f, p(WD)) and line.strip().startswith(TAIL_LINE)):
                    hits.append("%s:%d: %s" % (rel(f), n, line.strip()[:80]))
    wd = read(p(WD))
    i = wd.find("inline std::filesystem::path mb_data_dir_from(")
    body = wd[i:wd.find("}", i)] if i >= 0 else ""
    if not body or STANDALONE_TOKEN in body.lower() or "return module_dir;" not in body:
        hits.append("mb_data_dir_from must return module_dir and never name another mod")
    if wd.lower().count(STANDALONE_TOKEN) != 1:
        hits.append("mb_wd_logic.hpp must hold exactly one standalone name token (the mb_is_standalone_path tail)")
    return hits


def check_block_guards():
    # while the standalone handles mining: every Mine start path refuses with the same text; extras are never dropped
    err = 'STR("error: Mining mod is handling mining")'
    guard = "if (start && g_mine_blocked) return " + err + ";"
    want = (
        ("mods/MSFleet/mb_testcmd.hpp", 'if (g_mine_blocked && cmd == "ship_enable") return ' + err + ";"),
        ("mods/MSFleet/mb_mining.hpp", guard),
        ("mods/MSFleet/mb_actions.hpp", '(g_mine_blocked && act == "mine_start") ? std::wstring(' + err + ")"),
        ("mods/MSFleet/mb_ships.hpp", "const bool mine_or_extra = !g_mine_blocked && g_ships_extra.count(id) > 0;"),
        ("mods/MSFleet/mod_mine.hpp", "if (g_mine_blocked) mining.clear();"),
    )
    hits = []
    for rl, pat in want:
        if pat not in read(p(rl)):
            hits.append("%s lacks: %s" % (rl, pat[:70]))
    if read(p("mods/MSFleet/mb_mining.hpp")).count(guard) != 2:
        hits.append("mine_cmd and mine_cmd_all both need the guard")
    mm = read(p("mods/MSFleet/mod_mine.hpp"))
    for pat in ("EnumProcessModules", "mb_is_standalone_path(buf)", "blocked = true;", "mine_forget_ship(sid)", "FleetStatus.txt", "[Fleet] Mining mod is handling mining", "[Fleet] Mining mod gone"):
        if pat not in mm:
            hits.append("mod_mine.hpp lacks " + pat)
    if "g_mine_disabled" in mm or "mb_old_dll_present" in mm:
        hits.append("old g_mine_disabled / mb_old_dll_present still used")
    for f in files_under(os.path.join("mods", "MSFleet"), (".hpp", ".cpp")):
        t = read(f)
        for legacy in ("SC_set_host", "SC_set_tune", "SC_tick_speed", "SC_tick_frame", "SC_tick_bubble"):
            if '"%s"' % legacy in t:
                hits.append("%s resolves legacy export %s" % (rel(f), legacy))
    return hits


CHECKS = (
    ("no_shared_paths", check_no_shared_paths),
    ("block_guards", check_block_guards),
    ("removed_paths", check_removed_paths),
    ("no_f4_in_lua", check_no_f4_in_lua),
    ("fleet_no_standalone_tokens", check_fleet_no_standalone_tokens),
    ("package_ps1_clean", check_package_ps1_clean),
    ("pack_fleet_stages_only_t_textures", check_pack_fleet_stages_only_t_textures),
)

if __name__ == "__main__":
    rc = 0
    for name, fn in CHECKS:
        hits = fn()
        if hits:
            rc = 1
            print("FAIL", name, "(%d hit(s))" % len(hits))
            for h in hits[:20]:
                print("   ", h)
        else:
            print("ok", name)
    sys.exit(rc)
