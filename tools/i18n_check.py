#!/usr/bin/env python3
"""Lists interface strings (T("…"), TN(…), and the static label tables) that a
language file in assets/lang is missing, and translations whose %d/%s don't
match. Run from the project root: python3 tools/i18n_check.py"""
import glob, re, sys

SRC = [f for f in glob.glob('src/app/*.c') + glob.glob('src/views/*.c') + glob.glob('src/ui/*.c')
       + ['src/core/library.c', 'src/core/pack.c'] if 'devtools' not in f]
LIT = r'"((?:[^"\\]|\\.)*)"'

def keys():
    src = ''.join(open(f, encoding='utf-8').read() for f in SRC)
    out = re.findall(r'\bT\(' + LIT + r'\)', src)
    for a, b in re.findall(r'\bTN\([^,]+,\s*' + LIT + r',\s*' + LIT + r'\)', src): out += [a, b]
    for name in ('NAV_NAMES', 'SORT_NAMES', 'VINYL_NAMES'):
        m = re.search(name + r'\[[^\]]*\]\s*=\s*\{([^}]*)\}', src)
        if m: out += re.findall(LIT, m.group(1))
    m = re.search(r'static const char \*rows\[\]\[2\] = \{(.*?)\n    \};', src, re.S)
    if m:
        for a, b in re.findall(r'\{' + LIT + r', ' + LIT + r'\}', m.group(1)):
            if re.search(r'[a-z]{3}', a): out.append(a)
            out.append(b)
    return [k.replace('\\"', '"') for k in dict.fromkeys(out) if not k.startswith('Ctrl + ')]

ks = keys()
bad = 0
for path in sorted(glob.glob('assets/lang/*.tsv')):
    table = {}
    for line in open(path, encoding='utf-8'):
        line = line.rstrip('\n')
        if line and not line.startswith('#') and '\t' in line:
            k, v = line.split('\t', 1)
            table[k] = v
    missing = [k for k in ks if k not in table]
    wrong = [k for k in ks if k in table and re.findall(r'%[ds]', k) != re.findall(r'%[ds]', table[k])]
    print(f'{path}: {len(ks) - len(missing)}/{len(ks)}')
    for k in missing: print('  falta:', k)
    for k in wrong: print('  %d/%s distintos:', k)
    bad |= bool(missing or wrong)
sys.exit(1 if bad else 0)
