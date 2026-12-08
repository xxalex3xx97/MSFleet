# WHAT: checks the planned release zip content of scripts\package.ps1 -ListOnly (no game, no DLL, no pak needed).
# Usage: python -I tests\test_package.py   -> "ok <check>" per pass, "FAIL <check>: why" + exit 1 on any failure.
import os
import re
import subprocess

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
fails = []


def rd(rel):
    with open(os.path.join(ROOT, rel), encoding="utf-8") as f:
        return f.read()


def kver(rel):
    m = re.search(r'kVersion\s*=\s*"([^"]+)"', rd(rel))
    assert m, "kVersion not found in " + rel
    return m.group(1)


def listonly():
    p = subprocess.run(["powershell", "-NoProfile", "-File", os.path.join("scripts", "package.ps1"), "-ListOnly"],
                       cwd=ROOT, capture_output=True, text=True)
    assert p.returncode == 0, "package.ps1 -ListOnly rc %d: %s" % (p.returncode, p.stderr.strip())
    lines = [l.strip() for l in p.stdout.splitlines() if l.strip()]
    return [l[5:] for l in lines if l.startswith("FILE ")], [l[9:] for l in lines if l.startswith("REQUIRES ")]


FILES, REQ = listonly()


def c_files():
    want = {"Mods/MSFleet/dlls/main.dll", "Mods/MSFleet/enabled.txt", "Mods/FleetUI/enabled.txt",
            "Paks/pakchunk103-FleetUI_P.pak", "Paks/pakchunk103-FleetUI_P.ucas", "Paks/pakchunk103-FleetUI_P.utoc"}
    want |= {"Mods/FleetUI/Scripts/" + n for n in os.listdir(os.path.join(ROOT, "mods", "FleetUI", "Scripts"))
             if os.path.isfile(os.path.join(ROOT, "mods", "FleetUI", "Scripts", n))}
    assert len(FILES) == len(set(FILES)), "duplicate FILE lines"
    assert set(FILES) == want, "extra %s missing %s" % (sorted(set(FILES) - want), sorted(want - set(FILES)))


def c_requires():
    assert len(REQ) == 1, "want exactly one REQUIRES line, got %d" % len(REQ)
    assert "xxalex3xx97/ShipControl@" + kver("external/ShipControl/sc_version.hpp") in REQ[0].split(","), "ShipControl version: " + REQ[0]
    assert "xxalex3xx97/MSCore@0.10.1" in REQ[0].split(","), "MSCore@0.10.1 missing: " + REQ[0]


def c_no_junk():
    for f in FILES:
        assert not re.search(r"debug_probes|save_scrub|\.ini$|\.log$", f), "bad path " + f
        if f.endswith(".txt"):
            assert f in ("Mods/MSFleet/enabled.txt", "Mods/FleetUI/enabled.txt"), "bad txt " + f


def c_release_mod_clean():
    assert "save_scrub" not in rd("scripts/release-mod.ps1"), "release-mod.ps1 mentions save_scrub"


def c_version():
    v = kver("mods/MSFleet/mb_version.hpp")
    assert v != "0.5.0", "version still 0.5.0"
    assert not re.search(r"\$Version\s*=\s*'", rd("scripts/package.ps1")), "package.ps1 hard-codes a version"


for name, fn in [("files", c_files), ("requires", c_requires), ("no_junk", c_no_junk),
                 ("release_mod_clean", c_release_mod_clean), ("version", c_version)]:
    try:
        fn()
        print("ok %s" % name)
    except Exception as e:
        fails.append(name)
        print("FAIL %s: %s" % (name, e))

raise SystemExit(1 if fails else 0)
