#!/usr/bin/env python3
"""Kerosene research (0.9.2, vehicle variants): pull the game's vehicle definitions out of YOUR game files.

Writes, under research/vehicles/:
  listing.txt        every entry of the vehicle archives (vicerpf find), for exact categories
  vehicles_exact.txt data/vehicles.txt with the game's own categories (tools/extract_models.py --listing)
  xml/...            each vehicle's vehicleinfo, the shared part / livery / recipe tables (_common/*) and the AI
                     vehicle model sets, converted from the game's compiled data (PSIN) to XML
  extract.log        what ran

Nothing is changed in the game folder. Usage: python extract_vehicle_data.py GAME_DIR VICERPF_EXE
"""
import os, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
game, exe = sys.argv[1], sys.argv[2]
log = open(os.path.join(HERE, "extract.log"), "w", encoding="utf-8")

def say(s):
    print(s); log.write(s + "\n"); log.flush()

def run(args):
    r = subprocess.run([exe] + args, capture_output=True, text=True, errors="replace")
    if r.returncode != 0:
        log.write(f"! vicerpf {' '.join(args)} -> {r.returncode}\n{r.stderr[-2000:]}\n")
    return r.stdout.splitlines()

def find(pattern):
    out = [l.strip() for l in run(["find", game, pattern]) if l.strip()]
    say(f"find {pattern}: {len(out)}")
    return out

def full(p):
    return p if os.path.isabs(p) else os.path.join(game, p)

# 1. Exact categories: the vehicle archives' entries.
listing = find("*vehicles_*.rpf/*") + find("*/vehicleinfo.*")
with open(os.path.join(HERE, "listing.txt"), "w", encoding="utf-8") as f:
    f.write("\n".join(listing) + "\n")
r = subprocess.run([sys.executable, os.path.join(ROOT, "tools", "extract_models.py"), "--listing", os.path.join(HERE, "listing.txt"),
                    "--out", os.path.join(HERE, "exact")], capture_output=True, text=True, errors="replace")
say(r.stdout.strip() or r.stderr.strip())

# 2. The definitions, as XML.
want = []
for pat in ["*/vehicleinfo.*", "*/vehicleinfostr.*", "_common/*", "*vehiclemodelsets*", "*vehicle_scenario_layouts_police*"]:
    want += find(pat)
want = sorted(set(want))
out = os.path.join(HERE, "xml")
os.makedirs(out, exist_ok=True)
say(f"converting {len(want)} entries to XML...")
done = [0]
def conv(p):
    run(["convert", full(p), "-o", out])
    done[0] += 1
    if done[0] % 50 == 0: print(f"  {done[0]} / {len(want)}")
with ThreadPoolExecutor(6) as pool:
    list(pool.map(conv, want))
n = sum(len(fs) for _, _, fs in os.walk(out))
say(f"done: {n} files in research\\vehicles\\xml")
