"""Compares the menu's drawing between two simulator theme runs (KEROSENE_SIM_THEME=1), call by call.

    python3 tools/theme_compare.py <run folder A> <run folder B> [prefix]

Each run writes theme_<theme>_<page>.txt; the files whose names start with PREFIX (default "theme_b", the built-in themes,
and "theme_gold") are compared. A picture's path is compared from its mods\\ folder on, so two run folders compare
equal. Exits 1 at the first difference, printing it; 0 when every call of every page is the same.
"""
import os
import re
import sys


def calls(path):
    out = []
    with open(path, encoding='utf-8', errors='replace') as f:
        for line in f:
            out.append(re.sub(r'^I \S*?/mods/', 'I mods/', line.rstrip('\n')))
    return out


def main():
    a, b = sys.argv[1], sys.argv[2]
    prefixes = sys.argv[3:] or ['theme_b', 'theme_gold']
    names = sorted(n for n in os.listdir(a) if n.endswith('.txt') and any(n.startswith(p) for p in prefixes))
    if not names:
        print('no theme drawings in', a)
        return 1
    bad = 0
    for n in names:
        pb = os.path.join(b, n)
        if not os.path.exists(pb):
            print(f'{n}: missing from {b}')
            bad += 1
            continue
        ca, cb = calls(os.path.join(a, n)), calls(pb)
        if ca != cb:
            bad += 1
            for i in range(max(len(ca), len(cb))):
                la = ca[i] if i < len(ca) else '(none)'
                lb = cb[i] if i < len(cb) else '(none)'
                if la != lb:
                    print(f'{n}: call {i + 1} differs ({len(ca)} and {len(cb)} calls)\n  A: {la}\n  B: {lb}')
                    break
    print(f'{len(names) - bad} of {len(names)} pages drawn the same')
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
