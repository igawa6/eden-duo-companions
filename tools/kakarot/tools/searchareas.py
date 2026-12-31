"""Step of a quest that each search area belongs to. The game names the marker <quest>_<part>_LightTower, where part is
the number in the step's own arrival point or in its phase id. Only identifiers are shipped."""
from pathlib import Path
import re
exec(Path('tools/progression.py').read_text().split('lines=')[0])
SKIP={'SIMPLE_TALK','CONDITIONAL_SIMPLE_TALK','START_DEMO_FADEIN','START_DEMO_FADEOUT','EVENT_SECTION_BEGIN','EVENT_SECTION_END','IDLING','DEMO','SYSTEM_MESSAGE','CHANGE_CHARACTER','BLUR','EMPTY','WINDOW_CLOSED','DOOR','TUTORIAL','REWARD','COMMUNITY','LOADING','START','CLEAR'}
own={};ids={}
for f in sorted(Path('build/map-art').glob('QuestPhaseParam_*.uasset')):
    q=f.stem[16:].replace('_EVT_MAIN_','_')
    for r in rows(f.stem).values():
        n=r['phase_no'];t=r['phase_type'].split('::')[-1]
        if n>=9999 or t in SKIP:continue
        m=re.match(re.escape(q)+r'_(\d+)_Arrival$',r['object_name'])
        if m:own[q+'_'+m[1]]=max(n,own.get(q+'_'+m[1],0))
        m=re.search(r'_(\d+)$',r['phase_id'])
        if m:ids[q+'_'+m[1]]=n
ids.update(own)
out='// Generated with tools/searchareas.py from local v1.70 data tables.\nstatic constexpr struct { const char* id;int step; } areaSteps[]={\n'
out+=''.join('{"%s",%d},\n'%(k,ids[k]) for k in sorted(ids))+'};\n'
Path('native/kk/kk_areas_gen.inc').write_text(out);print(len(ids),len(out))
