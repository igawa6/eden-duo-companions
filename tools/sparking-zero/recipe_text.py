#!/usr/bin/env python3
"""Replace game text in the recorded recipes with references into the game's own text tables.

Each text op's string becomes 'parts': ["literal"] for our own words (labels, numbers, punctuation) or
[ref, start, end, upper, hash] = characters start:end of norm(text of 'Namespace|Key'), upper-cased if upper == 1,
where norm() collapses every whitespace run (incl. U+3000 and line breaks) to one space and strips the ends, and
hash = FNV-1a 32 of norm(text) so the module can tell when the player's game has different text.

python3 recipe_text.py <locres_all.json> [raw.json.gz] [out.json.gz]
locres_all.json: {"Namespace|Key": "text"} from the game's Game/Data/Event/Scenario locres (build machine only)."""
import ast
import glob
import gzip
import json
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
TOK = re.compile(r"\s+|[A-Za-z0-9]+|[^\sA-Za-z0-9]")


def norm(s):
    return ' '.join(s.replace('　', ' ').split())


def fnv(s):
    h = 0x811C9DC5
    for b in s.encode('utf-8'):
        h = ((h ^ b) * 0x01000193) & 0xFFFFFFFF
    return h


def our_vocab():
    words, texts = set(), []
    for p in glob.glob(str(HERE / '*.py')):
        if Path(p).name in ('recipe_text.py', 'record.py', 'replay.py'):
            continue
        tree = ast.parse(open(p, encoding='utf-8').read())
        for n in ast.walk(tree):
            if isinstance(n, ast.Constant) and isinstance(n.value, str):
                words.update(t for t in TOK.findall(n.value) if t.strip())
                texts.append(n.value)
    our_vocab.text = '\n'.join(texts)
    return words


class Catalogue:
    def __init__(self, table, preferred=()):
        self.keys, self.texts, self.pref = [], [], []
        seen = {}
        preferred = set(preferred)
        for k, v in table.items():
            t = norm(v)
            if len(t) < 2:
                continue
            if t in seen:  # same text under several keys: keep a key the companion's own data uses
                i = seen[t]
                if k in preferred and not self.pref[i]:
                    self.keys[i], self.pref[i] = k, True
                continue
            seen[t] = len(self.texts)
            self.keys.append(k)
            self.texts.append(t)
            self.pref.append(k in preferred)
        self.upper = [t.upper() for t in self.texts]
        self.by_word = {}
        for i, t in enumerate(self.texts):
            for w in set(TOK.findall(t)):
                if w.strip():
                    self.by_word.setdefault(w, set()).add(i)
                    self.by_word.setdefault(w.upper(), set()).add(i)

    def find(self, piece):
        """(index, start, upper) of a catalogue text containing piece (exact or upper-cased), preferring whole texts."""
        ws = [w for w in TOK.findall(piece) if w.strip()]
        if not ws:
            return None
        cand = None
        for w in ws:
            s = self.by_word.get(w)
            if not s:
                return None
            cand = s if cand is None else cand & s
            if not cand:
                return None
        best = None
        for i in cand:
            for up, hay in ((0, self.texts[i]), (1, self.upper[i])):
                at = hay.find(piece)
                if at >= 0:
                    score = (hay == piece, self.pref[i], -len(hay))
                    if best is None or score > best[0]:
                        best = (score, i, at, up)
        return best and best[1:]


def resolve(s, cat, vocab):
    toks = TOK.findall(s)
    n = len(toks)
    INF = float('inf')
    cost = [INF] * (n + 1)
    back = [None] * (n + 1)
    cost[0] = 0.0

    def ours(t):
        return not t.strip() or not re.search(r'[A-Za-z]', t) or t in vocab

    for i in range(n):
        if cost[i] == INF:
            continue
        t = toks[i]
        if ours(t):
            c = cost[i] + (0.0 if not re.search(r'[A-Za-z]', t) else 0.4)
            if c < cost[i + 1]:
                cost[i + 1], back[i + 1] = c, ('lit', i)
        if not t.strip():
            continue
        # game piece: longest runs first, ending on a non-space token
        j = i + 1
        last_ok = None
        while j <= n:
            if toks[j - 1].strip():
                piece = ''.join(toks[i:j])
                hit = cat.find(piece)
                if hit is None:
                    break
                last_ok = (j, hit)
                c = cost[i] + 1.0
                if c < cost[j]:
                    cost[j], back[j] = c, ('ref', i, hit)
            j += 1
    if cost[n] == INF:
        return None
    parts, j = [], n
    while j > 0:
        b = back[j]
        if b[0] == 'lit':
            i = b[1]
            if parts and parts[-1][0] == 'lit':
                parts[-1] = ('lit', toks[i] + parts[-1][1])
            else:
                parts.append(('lit', toks[i]))
        else:
            i, (idx, at, up) = b[1], b[2]
            piece = ''.join(toks[i:j])
            parts.append(('ref', idx, at, at + len(piece), up))
        j = i
    parts.reverse()
    out = []
    for p in parts:
        if p[0] == 'lit':
            out.append([p[1]])
        else:
            _, idx, a, b, up = p
            out.append([cat.keys[idx], a, b, up, fnv(cat.texts[idx])])
    return out


def rebuild(parts, table):
    s = ''
    for p in parts:
        if len(p) == 1:
            s += p[0]
        else:
            t = norm(table[p[0]])[p[1]:p[2]]
            s += t.upper() if p[3] else t
    return s


def main():
    table = json.load(open(sys.argv[1], encoding='utf-8'))
    raw = sys.argv[2] if len(sys.argv) > 2 else str(HERE / 'recipes' / 'raw.json.gz')
    out = sys.argv[3] if len(sys.argv) > 3 else str(HERE / 'recipes' / 'recipes.json.gz')
    with gzip.open(raw, 'rt', encoding='utf-8') as f:
        r = json.load(f)
    preferred = set()
    for f in ('loc_en.json', 'loc_ep.json', 'loc_ep2.json'):
        p = HERE / 'data' / f
        if p.exists():
            preferred.update(json.load(open(p, encoding='utf-8')))
    cat, vocab = Catalogue(table, preferred), our_vocab()
    memo, failed, refs = {}, [], 0
    for n in r['nodes']:
        if n['op'] == 'draw' and n['f'] == 'text':
            s = n.pop('s')
            if s not in memo:
                memo[s] = resolve(s, cat, vocab)
                if memo[s] is None or rebuild(memo[s], table) != s:
                    failed.append(s)
            n['p'] = memo[s] or [[s]]
            refs += sum(1 for p in n['p'] if len(p) > 1)
    # leak check: no literal may hold 3+ words in a row of any game text
    leaks = []
    for s, parts in memo.items():
        for p in parts or []:
            if len(p) == 1:
                ws = re.findall(r"[A-Za-z]+(?:'[a-z]+)?", p[0])
                for k in range(len(ws) - 2):
                    probe = ' '.join(ws[k:k + 3])
                    if cat.find(probe) and probe not in our_vocab.text:
                        leaks.append((s, p[0]))
                        break
    with gzip.open(out, 'wt', encoding='utf-8') as f:
        json.dump(r, f, separators=(',', ':'))
    print(f'{len(memo)} distinct strings, {refs} game references, {len(failed)} unresolved, {len(leaks)} possible leaks')
    for s in failed[:30]:
        print('  unresolved:', repr(s))
    for s, p in leaks[:30]:
        print('  leak?', repr(s), '->', repr(p))


if __name__ == '__main__':
    main()
