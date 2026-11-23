#!/usr/bin/env python3
"""Mix two language packs: every string from BASE, except the keys SELECT names,
which come from OVER. For screenshots of one kind of text under the stress
pseudo-locale while the rest keeps the Japanese widths (the sync pack), so a
frame-keyed script still reaches the same screens.

  tools/l10n/mix_pack.py BASE.json OVER.json OUT.json --keys card. --ids 2000-2999

--keys PREFIX (repeatable): keys starting with PREFIX ("card." = card names and
ability names). --ids A-B (repeatable): main-text keys "text.N" with A <= N <= B
(the card texts are 2000 + n, the profiles 2500 + n; docs/formats.md, Cards).
Fonts and numbers come from OVER.
"""
import argparse
import json


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('base')
    ap.add_argument('over')
    ap.add_argument('out')
    ap.add_argument('--keys', action='append', default=[])
    ap.add_argument('--ids', action='append', default=[])
    ap.add_argument('--name', default='mixed pseudo-locale')
    a = ap.parse_args()
    base = json.load(open(a.base, encoding='utf-8'))
    over = json.load(open(a.over, encoding='utf-8'))
    ranges = [tuple(int(x) for x in r.split('-')) for r in a.ids]

    def chosen(key):
        if any(key.startswith(p) for p in a.keys):
            return True
        if key.startswith('text.'):
            try:
                n = int(key.split('.')[1])
            except ValueError:
                return False
            return any(lo <= n <= hi for lo, hi in ranges)
        return False

    out = dict(base)
    out['name'] = a.name
    strings = dict(base['strings'])
    n = 0
    for k, v in over['strings'].items():
        if chosen(k):
            strings[k] = v
            n += 1
    out['strings'] = strings
    for k in ('fonts', 'numbers'):
        if k in over:
            out[k] = over[k]
    with open(a.out, 'w', encoding='utf-8') as f:
        json.dump(out, f, ensure_ascii=False, indent=1)
    print(f'{a.out}: {len(strings)} strings, {n} from {a.over}')


if __name__ == '__main__':
    main()
