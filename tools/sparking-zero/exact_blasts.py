"""Append kFighterExact to native/sz/missions_gen.h: per fighter, the blast groups whose move is that fighter's own
move by name (Perform <move> orders in "My fighters"). A group is shared by look-alike moves (Goku's Spirit Bomb
group also holds Super Spirit Bomb); the game only credits the order to fighters whose move has the same name,
e.g. Goku (Z - Mid) "Spirit Bomb" counts, Goku (Z - End) "Super Spirit Bomb" does not (user report 2026-12-06)."""
import json, re, pathlib
R = pathlib.Path(__file__).resolve().parent.parent
names = json.load(open(R / 'companion/names.json', encoding='utf-8'))
H = R / 'native/sz/missions_gen.h'
s = H.read_text()
s = s.split('\n// Fighter -> blast groups that are its own moves')[0].rstrip() + '\n'
key = lambda fid: str(int(fid[:4]) * 100 + int(fid[5:7]))
TAB = {'B1': 'b1', 'B2': 'b2', 'UB': 'ub'}
rows = []
for fid, tags in re.findall(r'\{"(\d{4}_\d\d)", "([^"]*)"\}', s):
    keep = []
    for g in re.findall(r'GR(\d{4}_\d\d)(B1|B2|UB)', tags):
        t = names.get(TAB[g[1]], {})
        mine, owner = t.get(key(fid)), t.get(key(g[0]))
        if mine and owner and mine == owner:
            keep.append(f'GR{g[0]}{g[1]}')
    rows.append(f'    {{"{fid}", ",{",".join(keep)},"}},')
s += ('\n// Fighter -> blast groups that are its own moves (same move name), for "My fighters" (tools/exact_blasts.py).\n'
      'static const FighterTags kFighterExact[] = {\n' + '\n'.join(rows) + '\n};\n')
H.write_text(s)
print(len(rows), 'fighters')
