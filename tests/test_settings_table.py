"""Combat settings table parity (plain CPython, no UE).

  python tests\\test_settings_table.py     "ok name" / "FAIL name: detail" per check, exit 1 on any FAIL

combat_settings.lua is the single table for the in-game Combat settings page. It is compared with four C++ sources:
  1. SETTING_BOUNDS rows (min, max)            mods/MSFleet/mb_logic.hpp
  2. Config struct field defaults              mods/MSFleet/mb_logic.hpp
  3. ensure_key("key", "default", ...)         mods/MSFleet/mb_config.hpp
  4. reload parse lines nc.k = clamp(to_int(kv["k"], FALLBACK), LO, HI) (and the strtod form, and the "if (nc.k < N)" floors)
Keys with no SETTING_BOUNDS row (kill_switch, log_interval_seconds): max is a UI-only limit and is not compared.
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LUA = os.path.join(ROOT, "mods", "FleetUI", "Scripts", "combat_settings.lua")
HPP_L = os.path.join(ROOT, "mods", "MSFleet", "mb_logic.hpp")
HPP_C = os.path.join(ROOT, "mods", "MSFleet", "mb_config.hpp")
KINDS = {"chk", "int", "dec"}
SECS = ["escort", "range", "aim", "drive", "safety", "attacker", "mining", "dev"]
DEAD = ["trace_interval_seconds", "escort_lookahead_ds", "escort_fight_orbit_dps", "escort_fight_leash_m", "escort_fight_standoff_m"]
FAILS = 0
CMP = {}   # source -> number of comparisons made


def report(name, problems):
    global FAILS
    if problems:
        FAILS += 1
        print("FAIL %s: %s" % (name, "; ".join(problems[:8]) + (" (+%d more)" % (len(problems) - 8) if len(problems) > 8 else "")))
    else:
        print("ok %s" % name)


def num(s):
    return {"true": 1.0, "false": 0.0}.get(s, None) if s in ("true", "false") else float(s)


def parse_lua(raw):
    rows = []
    for line in raw.splitlines():
        if not re.match(r"\s*\{ k = ", line):
            continue
        row = {}
        for m in re.finditer(r'(\w+)\s*=\s*("(?:[^"\\]|\\.)*"|[^,}\s]+)', line.strip()[1:]):
            v = m.group(2)
            row[m.group(1)] = v[1:-1] if v.startswith('"') else (float(v) if re.match(r"^-?[\d.]+$", v) else v)
        rows.append(row)
    return rows


def cmp(src, k, what, got, want, pr):
    CMP[src] = CMP.get(src, 0) + 1
    if abs(got - want) > 1e-9:
        pr.append("%s %s: table %s, %s %s" % (k, what, got, src, want))


def main():
    with open(LUA, "rb") as fh:
        raw_b = fh.read()
    raw = raw_b.decode("utf-8")
    hl, hc = open(HPP_L, encoding="utf-8").read(), open(HPP_C, encoding="utf-8").read()
    rows = parse_lua(raw)
    by = {r["k"]: r for r in rows}
    report("rows_parsed", [] if len(rows) >= 50 else ["only %d rows" % len(rows)])

    # structure
    report("crlf", [] if raw.count("\r\n") == raw.count("\n") and b"\r\n" in raw_b else ["file is not all CRLF"])
    report("unique_keys", ["duplicate " + k for k in {r["k"] for r in rows if sum(1 for x in rows if x["k"] == r["k"]) > 1}])
    need = ("k", "label", "unit", "kind", "def", "min", "max", "step", "dp", "sec", "tip")
    report("fields_present", ["%s missing %s" % (r.get("k"), f) for r in rows for f in need if f not in r])
    report("kinds_valid", ["%s kind %s" % (r["k"], r.get("kind")) for r in rows if r.get("kind") not in KINDS])
    report("sections_valid", ["%s sec %s" % (r["k"], r.get("sec")) for r in rows if r.get("sec") not in SECS])
    order = [SECS.index(r["sec"]) for r in rows if r.get("sec") in SECS]
    report("ordered_by_section", [] if order == sorted(order) else ["rows are not grouped in section order"])
    sizes = {s: sum(1 for r in rows if r.get("sec") == s) for s in SECS}
    print("info section sizes: %s total %d" % (sizes, len(rows)))
    report("section_size_max_16", ["%s has %d rows" % (s, n) for s, n in sizes.items() if n > 16])
    report("min_le_max", ["%s min %s > max %s" % (r["k"], r["min"], r["max"]) for r in rows if r["min"] > r["max"]])
    report("def_in_range", ["%s def %s outside %s..%s" % (r["k"], r["def"], r["min"], r["max"]) for r in rows if not r["min"] <= r["def"] <= r["max"]])
    report("chk_is_0_1", ["%s chk must be 0..1 step 1" % r["k"] for r in rows if r["kind"] == "chk" and (r["min"], r["max"], r["step"]) != (0, 1, 1)])
    report("dec_has_dp", ["%s dec needs dp >= 1" % r["k"] for r in rows if r["kind"] == "dec" and r["dp"] < 1] +
           ["%s non-dec needs dp 0" % r["k"] for r in rows if r["kind"] != "dec" and r["dp"] != 0])
    report("tips_nonempty", ["%s tip/label empty" % r["k"] for r in rows if not r["tip"].strip() or not r["label"].strip()])
    report("dead_keys_absent", [k for k in DEAD if k in by])

    # pairs: three lo/hi range pairs, hi = lo + 50 minimum in the engine
    pr = []
    pairs = [(r["k"], r["mate"]) for r in rows if r.get("pair") == "lo"]
    if len(pairs) != 3: pr.append("expected 3 lo/hi pairs, got %d" % len(pairs))
    for lo, hi in pairs:
        if hi not in by or by[hi].get("pair") != "hi" or by[hi].get("mate") != lo: pr.append("pair %s/%s not mutual" % (lo, hi)); continue
        if not (by[lo]["def"] + 50 <= by[hi]["def"]): pr.append("%s default is not lo+50" % hi)
        if not hi.endswith("_hi_m") or not lo.endswith("_lo_m") or hi[:-5] != lo[:-5]: pr.append("pair names differ %s/%s" % (lo, hi))
        if (by[lo]["min"], by[lo]["max"]) != (by[hi]["min"], by[hi]["max"]): pr.append("pair bounds differ %s/%s" % (lo, hi))
    for pat in ("esc_fight_range_lo_m", "esc_fight_range_small_lo_m", "esc_fight_range_fast_lo_m"):
        if pat not in [p[0] for p in pairs]: pr.append("missing pair " + pat)
    # engine raise rule exists for each pair in mb_config.hpp
    for lo, hi in pairs:
        if not re.search(r"if \(nc\.%s < nc\.%s \+ 50\) nc\.%s = nc\.%s \+ 50;" % (hi, lo, hi, lo), hc): pr.append("engine +50 rule not found for " + hi)
    report("pairs", pr)

    # 1. SETTING_BOUNDS
    bounds = {m.group(1): (float(m.group(2)), float(m.group(3))) for m in
              re.finditer(r'\{"(\w+)",\s*([\d.]+),\s*([\d.]+),\s*(?:true|false),\s*(?:true|false)\}', hl)}
    pr = []
    for k, r in by.items():
        if k not in bounds: continue
        cmp("SETTING_BOUNDS", k, "min", r["min"], bounds[k][0], pr)
        cmp("SETTING_BOUNDS", k, "max", r["max"], bounds[k][1], pr)
    report("parity_setting_bounds", pr)
    print("info keys without a SETTING_BOUNDS row (max not compared): %s" % sorted(k for k in by if k not in bounds))

    # 2. Config struct defaults
    body = hl[hl.index("struct Config"):]
    body = body[:body.index("\n    };")]
    cfg = {m.group(2): num(m.group(3)) for m in re.finditer(r"^\s*(int|double|bool)\s+(\w+)\s*=\s*(-?[\d.]+|true|false);", body, re.M)}
    report("keys_in_config", [k for k in by if k not in cfg])
    pr = []
    for k, r in by.items():
        if k in cfg: cmp("Config", k, "default", r["def"], cfg[k], pr)
    report("parity_config_defaults", pr)

    # 3. ensure_key defaults
    ens = {m.group(1): m.group(2) for m in re.finditer(r'ensure_key\("(\w+)",\s*"([^"]*)"', hc)}
    for m in re.finditer(r'"(\w+)=([\d.]+)\\n"', hc):   # first-run INI template text (log_interval_seconds has no ensure_key)
        ens.setdefault(m.group(1), m.group(2))
    pr = [k + " has no ensure_key or INI template line" for k in by if k not in ens]
    for k, r in by.items():
        if k in ens: cmp("ensure_key", k, "default", r["def"], float(ens[k]), pr)
    report("parity_ensure_key_defaults", pr)

    # 4. reload parse: clamp(to_int(kv["k"], fallback), lo, hi), strtod form, the bool/no-clamp form, and "< N" floors
    pr, seen = [], set()
    for m in re.finditer(r'nc\.(\w+) = std::clamp\(to_int\(kv\["(\w+)"\], (-?\d+)\), (-?\d+), (-?\d+)\)', hc):
        k = m.group(2)
        if k in by and m.group(1) == k:
            seen.add(k); cmp("reload clamp", k, "fallback", by[k]["def"], float(m.group(3)), pr)
            cmp("reload clamp", k, "min", by[k]["min"], float(m.group(4)), pr); cmp("reload clamp", k, "max", by[k]["max"], float(m.group(5)), pr)
    for m in re.finditer(r'nc\.(\w+) = std::clamp\(e != kv\["(\w+)"\]\.c_str\(\) \? g : ([\d.]+), ([\d.]+), ([\d.]+)\)', hc):
        k = m.group(2)
        if k in by:
            seen.add(k); cmp("reload clamp", k, "fallback", by[k]["def"], float(m.group(3)), pr)
            cmp("reload clamp", k, "min", by[k]["min"], float(m.group(4)), pr); cmp("reload clamp", k, "max", by[k]["max"], float(m.group(5)), pr)
    for m in re.finditer(r'nc\.(\w+) = to_int\(kv\["(\w+)"\], (-?\d+)\)', hc):   # no clamp: only the fallback exists (the floor is checked below)
        k = m.group(2)
        if k in by and k not in seen:
            seen.add(k); cmp("reload clamp", k, "fallback", by[k]["def"], float(m.group(3)), pr)
            fl = re.search(r"if \(nc\.%s < (\d+)\) nc\.%s = \1;" % (k, k), hc)
            if fl: cmp("reload clamp", k, "floor=min", by[k]["min"], float(fl.group(1)), pr)
    for m in re.finditer(r'nc\.(\w+) = to_int\(kv\["(\w+)"\], (-?\d+)\) != 0', hc):   # bools: watchdog, kill_switch, flee_on_target
        k = m.group(2)
        if k in by and k not in seen:
            seen.add(k); cmp("reload clamp", k, "fallback", by[k]["def"], float(m.group(3)), pr)
    pr += [k + " has no reload parse line" for k in by if k not in seen]
    report("parity_reload_parse", pr)

    # pass 16: one-time default migrations (MIGS) and the band_from_pref hook
    mp = []
    migs = set(re.findall(r'\{"(\w+)", "(\d+)", "(\d+)"\}', hc))
    for row in [("esc_fight_range_fast_lo_m", "120", "250"), ("esc_fight_range_fast_lo_m", "200", "250"), ("esc_fight_range_fast_hi_m", "250", "350"),
                ("esc_fight_range_fast_hi_m", "300", "350"), ("esc_fight_range_small_lo_m", "150", "250")]:
        if row not in migs: mp.append("MIGS row missing: %s %s->%s" % row)
    if any(m[0] == "esc_burst_hold" for m in migs): mp.append("stale MIGS row esc_burst_hold")
    if ("esc_fight_range_fast_lo_m", "120", "200") in migs: mp.append("stale MIGS row 120->200 still present")
    if "band_from_pref(nc.esc_fight_dist_m, nc.esc_fight_range_small_lo_m" not in hc or "band_from_pref(nc.esc_fight_dist_m, nc.esc_fight_range_fast_lo_m" not in hc: mp.append("band_from_pref not applied to the small and fast bands")
    for k, d in (("esc_fight_dist_m", 300), ("esc_min_dist_m", 250), ("esc_dodge_when_hit", 1), ("esc_weave_after_hit_s", 4), ("esc_fast_reach_m", 300), ("esc_fight_range_fast_lo_m", 250), ("esc_fight_range_fast_hi_m", 350), ("esc_fight_range_small_lo_m", 250), ("esc_fight_range_small_hi_m", 350), ("esc_lead_sweep_pct", 25)):
        if k not in by or by[k]["def"] != d: mp.append("%s default is not %s" % (k, d))
    report("parity_migrations", mp)

    wp = []   # pass 18: attacker aim+fire in EVADE / RETREAT / avoid, weave gate wiring
    ar = open(os.path.join(ROOT, "mods", "MSFleet", "mb_attackrun.hpp"), encoding="utf-8").read()
    for ln in ar.splitlines():
        for w in ("retreat", "evade", "avoid"):
            if 'atk_nofire(sid, s, STR("%s"))' % w in ln and "atk_aimfire" not in ln: wp.append("attacker %s stops the guns without atk_aimfire" % w)
    if ar.count("atk_aimfire(") < 3: wp.append("atk_aimfire not used in retreat / evade / avoid")
    fh = open(os.path.join(ROOT, "mods", "MSFleet", "mb_fight.hpp"), encoding="utf-8").read()
    if "&& wv;" not in fh or "burst_hold" in fh or "PROBE fire_suppressed" not in fh: wp.append("mb_fight.hpp: weave gate / fire_suppressed missing or burst_hold present")
    report("wiring_pass18", wp)

    print("info comparisons made: %s" % CMP)
    print("%d FAIL" % FAILS)
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
