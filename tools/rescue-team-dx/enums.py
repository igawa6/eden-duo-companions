# SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
# SPDX-License-Identifier: GPL-3.0-or-later
import os as _os
_R = _os.environ.get('RTDX_ROOT', '.')
_HERE = _os.path.dirname(_os.path.abspath(__file__))
import re
ROOT=_R+'/tech-ticks/skyeditor.romeditor.rtdx/SkyEditor.RomEditor.Rtdx/Domain/Rtdx/Constants/'
def parse_enum(fname, enum_name):
    src=open(ROOT+fname,encoding='utf-8-sig').read()
    m=re.search(r'enum\s+'+enum_name+r'\b[^{]*\{(.*?)\n\s*\}',src,re.S)
    body=re.sub(r'//[^\n]*','',m.group(1))
    body=re.sub(r'/\*.*?\*/','',body,flags=re.S)
    body=re.sub(r'\[[^\]]*\]','',body)
    out=[]; v=-1
    for part in body.split(','):
        part=part.strip()
        if not part: continue
        if '=' in part:
            n,val=[x.strip() for x in part.split('=',1)]
            try: v=int(val,0)
            except ValueError:
                d=dict(out); v=d[val]
        else:
            n=part; v+=1
        out.append((n,v))
    return out
