# SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
# SPDX-License-Identifier: GPL-3.0-or-later
import os as _os
_R = _os.environ.get('RTDX_ROOT', '.')
_HERE = _os.path.dirname(_os.path.abspath(__file__))
import struct, sys
sys.path.insert(0, _HERE)
from farc import farc_entries
def load(path):
    d=open(path,'rb').read()
    out={}
    for h,off,ln in farc_entries(d):
        s=d[off:off+ln]
        ch=struct.unpack_from('<Q',s,8)[0]
        cnt=struct.unpack_from('<I',s,ch)[0]; ptr=struct.unpack_from('<Q',s,ch+8)[0]
        ents=[]
        for i in range(cnt):
            sp,hh,a,b=struct.unpack_from('<QIHH',s,ptr+i*16)
            e=sp
            while s[e:e+2]!=b'\0\0': e+=2
            ents.append(dict(ptr=sp,hash=hh,cat=a,b=b,text=s[sp:e].decode('utf-16le',errors='replace')))
        out[h]=ents
    return out
