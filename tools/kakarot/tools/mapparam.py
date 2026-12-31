"""Write companion/mapparam.json: the numbers the Area Map needs from the game's MapParam table.
maps: every row with a map picture (field areas and town maps): row name, world box, picture,
field area number and the message rows of its name. landmarks: landmark centres and name rows.
The maps from Area35_P on belong to the stories sold separately. They come from the live table of
v1.70 (HANDOFF 1.32.0) and are kept as they are.
Input: build/map-fields.json (MapParam rows exported locally). The output holds no game text."""
import json
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
rows = json.loads((ROOT / 'build/map-fields.json').read_text(encoding='utf8'))
maps, landmarks = [], []
for key, r in rows.items():
    tex = r['TexturePath'].rsplit('/', 1)[-1]
    kind = r['MapType'].split('::')[-1]
    field = r['FieldAreaName']
    if tex != 'None' and kind in ('Field', 'Town') and field.startswith('Area'):
        name = r['AreaLocationNameMessageId'] if kind == 'Town' else r['AreaNameMessageId']
        maps.append([key, *r['LeftUp'], *r['RightDown'], tex, int(field[4:6]), name])
    elif kind == 'Landmark' and r['AreaLocationNameMessageId'] != 'None':
        (lx, ly), (rx, ry) = r['LeftUp'], r['RightDown']
        landmarks.append([int(key[6:8]), (lx + rx) / 2, (ly + ry) / 2, r['AreaLocationNameMessageId']])
target=ROOT / 'companion/mapparam.json'
maps += json.loads(target.read_text(encoding='utf8'))['maps'][len(maps):]
target.write_text(json.dumps({'maps': maps, 'landmarks': landmarks}, indent=1), encoding='utf8')
print(len(maps), 'maps', len(landmarks), 'landmarks')
