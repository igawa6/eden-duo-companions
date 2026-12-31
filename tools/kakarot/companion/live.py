"""Read-only v1.70 points. Every hop is relative to the active game executable."""
BUILD='E99DFFA39354B606'
BUILD_ID='E99DFFA39354B6068F8E7C984C77BC8400000000000000000000000000000000'
WORLD='main+0x9D05518'
NAMES='main+0x8FB9E38'
CONTROLLER=[WORLD,'0x170','0x38','0x0','0x30']
PAWN=CONTROLLER+['0x260']
ROOT=PAWN+['0x148']


def data():
    points={}
    def at(label,path,kind='u64',**kw):
        points[label]=dict(type=kind,ptr=path,**kw)
    at('ue.world',[WORLD])
    at('ue.level',[WORLD,'0x30'])
    at('ue.levelOwner',[WORLD,'0x30','0x20'])
    at('ue.players',[WORLD,'0x170','0x40'],'u32')
    at('ue.pawn',PAWN)
    at('ue.character',CONTROLLER+['0x270'])
    at('ue.pawnLevel',PAWN+['0x20'])
    at('ue.owner',ROOT+['0x20'])
    at('ue.parent',ROOT+['0xD8'])
    at('ue.capsule',PAWN+['0x2A0'])
    at('ue.root',ROOT)
    for i,axis in enumerate('xyz'):
        at('ue.'+axis,ROOT+[hex(0x1f0+4*i)],'f32')
        at('ue.rel'+axis,ROOT+[hex(0x134+4*i)],'f32')
    at('ue.yaw',ROOT+['0x144'],'f32')
    # UWorld.NamePrivate -> FNamePool block and 2-byte entry index.
    # Both selectors are read afresh, so IDs never carry over between boots.
    at('ue.block',[WORLD,'0x18'],'u32',shift=16,mask=8191)
    at('ue.index',[WORLD,'0x18'],'u32',mask=65535)
    for key,off,kind in [('header',0,'u16'),('prefix',2,'u32'),('tens',6,'u8'),
                         ('ones',7,'u8'),('suffix',8,'u16')]:
        at('ue.'+key,[NAMES,dict(offset=0,stride=8,index_bind='ue.block'),
                      dict(offset=off,stride=2,index_bind='ue.index')],kind)
    import battle, menu, party
    return dict(points=points,derived=expressions()+battle.reader(at,CONTROLLER,NAMES)+menu.reader(at,WORLD,NAMES)+party.reader(at,WORLD,NAMES))


def expressions():
    # Require the same player, level and unattached collision root throughout.
    # The other side of every equality comes from an independent field.
    checks=[
        'ue.world > 0', 'ue.level > 0', 'ue.world == ue.levelOwner',
        'ue.players == 1', 'ue.pawn > 0', 'ue.pawn == ue.character',
        'ue.pawnLevel == ue.level', 'ue.root > 0', 'ue.root == ue.capsule',
        'ue.owner == ue.pawn', 'ue.parent == 0', 'abs(ue.yaw) <= 360',
        'floor(ue.header / 64) == 8', 'ue.header % 2 == 0',
        f"ue.prefix == {int.from_bytes(b'Area','little')}",
        'ue.tens >= 48', 'ue.tens <= 57', 'ue.ones >= 48', 'ue.ones <= 57',
        f"ue.suffix == {int.from_bytes(b'_P','little')}",
    ]
    for a in 'xyz':
        checks += [f'abs(ue.{a}) < 1600000',f'abs(ue.{a} - ue.rel{a}) < 500']  # read while the game moves the player
    expr={
        'live.ready':' && '.join(checks),
        'live.area':'live.ready ? (ue.tens - 48) * 10 + ue.ones - 48 : -1',
        # Only Area03 has a surveyed overview. Out-of-bounds samples use a local tile.
        'live.survey':'live.ready && live.area == 3 && abs(ue.x) < 385000 && abs(ue.y) < 385000',
        'live.overview':'live.survey && @flag:zoom == 3',
        'live.view':'live.overview ? 3 : @flag:zoom == 3 ? 1 : @flag:zoom',
        'live.yaw':'floor(ue.yaw + 720.5) % 360',
        'live.step':'live.view == 0 ? 10 : live.view == 1 ? 25 : 100',
        'live.zoom':'(live.view + 1) % (live.survey ? 4 : 3)',
    }
    for a in 'xyz':
        expr['live.'+a]=f'floor(ue.{a} / 100 + 0.5)'
    # Single atomic touch stores a plan, area and two signed metre coordinates.
    # At most 40 bits, exactly representable throughout the expression engine.
    expr['live.pin']='((@flag:slot * 100 + live.area + 1) * 32768 + live.x + 16384) * 32768 + live.y + 16384'
    expr['live.same']='floor(@flag:localPin / 1073741824) == @flag:slot * 100 + live.area + 1'
    expr['live.px']='floor(@flag:localPin / 32768) % 32768 - 16384'
    expr['live.py']='@flag:localPin % 32768 - 16384'
    for a in 'xy':
        # Snap to eight-square tiles with a one-square margin on each side.
        expr['live.c'+a]=f'live.overview ? 0 : floor(ue.{a} / (800 * live.step) + 0.5) * 8 * live.step'
        expr['live.d'+a]=f'live.overview ? floor(ue.{a} * 0.0007 + 0.5) : floor((ue.{a} / 100 - live.c{a}) * 60 / live.step + 0.5)'
        expr['live.pin'+a]=f'live.overview ? floor(live.p{a} * 0.07 + 0.5) : floor((live.p{a} - live.c{a}) * 60 / live.step + 0.5)'
    expr['live.showPin']='live.ready && live.same && abs(live.pinx) <= 280 && abs(live.piny) <= 280'
    expr['live.status']='live.same ? (live.showPin ? 1 : 2) : 0'
    return [dict(name=name,expr=value) for name,value in expr.items()]
