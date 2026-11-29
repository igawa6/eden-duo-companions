# SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
# SPDX-License-Identifier: GPL-3.0-or-later
import os as _os
_R = _os.environ.get('RTDX_ROOT', '.')
_HERE = _os.path.dirname(_os.path.abspath(__file__))
import struct, sys
def farc_entries(data):
    assert data[:4]==b'FARC'
    n = struct.unpack_from('<I', data, 0x20)[0]
    # entries start at 0xa0? derive: header field at 0x24=0x80 (sir0 base?), 0x28=0xa0 (entry table), 0x2c=0x180 (data base)
    tbl = struct.unpack_from('<I', data, 0x28)[0]
    base = struct.unpack_from('<I', data, 0x2c)[0]
    out=[]
    for i in range(n):
        h,_,off,ln = struct.unpack_from('<IIII', data, tbl+i*16)
        out.append((h, base+off, ln))
    return out
if __name__=='__main__':
    d=open(sys.argv[1],'rb').read()
    for e in farc_entries(d): print(hex(e[0]), hex(e[1]), hex(e[2]))
