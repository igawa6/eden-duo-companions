"""Cold start and loading gaps. Keep the same automatic battle routing."""
from math import cos, sin, tau
from PIL import ImageDraw
from field import tex, text, vgrad
from menu import image


def backdrop():
    # Sunset bands, a rising sun and inked ridges. No packaged game artwork.
    w, h = 1240, 1080
    sky = vgrad(w, h, [(0, '#dc4516', 255), (.42, '#ffab20', 255),
                      (.68, '#ffe47d', 255), (1, '#f38815', 255)])
    overlay = sky.copy()
    d = ImageDraw.Draw(overlay)
    for i in range(36):
        a = i*tau/36
        d.polygon([(620, 525)] + [(620+1200*cos(t), 525+1200*sin(t))
                                   for t in (a, a+.064)], '#ffca48')
    from PIL import Image
    sky = Image.blend(sky, overlay, .37)
    d = ImageDraw.Draw(sky)
    d.ellipse((244, 89, 996, 841), '#ffdc65')
    d.ellipse((254, 99, 986, 831), '#fff09a')
    for x,y,r in [(0,335,102),(1240,468,108),(40,617,74),(1190,242,45)]:
        side = 1 if x < 620 else -1
        for dx,dy,size in [(0,0,1),(.96,.28,.72),(1.7,.49,.51),(2.3,.68,.32)]:
            cx,cy,rad = x+side*dx*r, y+dy*r, size*r
            d.ellipse((cx-rad,cy-rad,cx+rad,cy+rad),'#ffed99')
        d.polygon([(x,y+r*.84),(x+side*4.3*r,y+r),(x,y+r)],'#ffed99')
    for color,pts in [
        ('#ee8220',[(0,575),(87,540),(114,656),(184,645),(238,740),(358,666),(421,700),(680,824),(955,645),(1008,669),(1109,505),(1164,523),(1240,485)]),
        ('#bb4c19',[(0,586),(52,604),(121,738),(173,705),(205,765),(314,780),(468,836),(882,797),(987,705),(1044,714),(1156,626),(1240,640)]),
        ('#722d15',[(0,735),(130,790),(198,830),(384,852),(814,870),(1008,821),(1184,739),(1240,730)]),
        ('#32190f',[(0,844),(166,870),(326,950),(722,991),(1092,898),(1240,853)])]:
        d.polygon(pts+[(w,h),(0,h)],color)
    for y in range(1020,1080,12):
        for x in range((y//12%2)*6,w,12):
            r=(y-1000)//22
            d.ellipse((x-r,y-r,x+r,y+r),'#492111')
    return sky


def ribbon():
    from PIL import Image
    im=Image.new('RGBA',(1240,122))
    d=ImageDraw.Draw(im)
    # A single unobtrusive status ribbon.
    d.polygon([(0,0),(1240,0),(1240,121),(0,121)],'#ffcc48')
    d.rectangle((0,6,1240,114),'#32190f')
    for x in (40,75,110,1090,1125,1160):
        d.polygon([(x,108),(x+39,12),(x+60,12),(x+21,108)],'#995023')
    return im


def install(pages, asset, calc):
    # The game is paused, or its menu is open: the page stays, greyed out, and takes no touches.
    from PIL import Image
    shade = asset(Image.new('RGBA',(8,8),(38,34,35,190)))
    calc('game.held', 'game.loaded && kk.paused > 0')
    # A save can be populated at the title screen. Require the live character
    # and its HUD in this world, or an independently validated map or battle.
    # In the opening cinematic the HUD already holds a level-one Goku in
    # Area28. The tutorial fight can start directly from this state. He gains levels when it ends.
    calc('game.intro', 'ue.tens == 50 && ue.ones == 56 && pc.s0.level >= 1 && pc.s0.level <= 5 && kk.board < 0')
    calc('game.loaded', 'kk.vHold == 1 || kk.scene != 1 && ((kk.returning && ue.world > 0 && pc.top > 0) || ue.world > 0 && ue.pawn > 0 && (fight.active || '
         '(kk.loading != 1 && pc.field > 0 && (kk.ready || (game.intro == 0 && fight.world == ue.world && fight.hp > 0 && fight.hero == ue.pawn)))))')
    # After a scene the page the player had open comes back. A loss of the player goes to the Map.
    calc('game.stay', 'game.loaded || kk.talking == 1')
    background = asset(backdrop())
    strip = asset(ribbon())
    for page in pages:
        ws = page['widgets']
        for w in ws:
            need = w.get('need_bind')
            w['need_bind'] = calc('loaded.'+need, 'game.loaded && '+need) if need else 'game.loaded'
            if isinstance(w.get('scroll'),dict):  # its bar is drawn above everything, this screen too
                show=w['scroll']['show_bind']
                w['scroll']=dict(w['scroll'],show_bind=calc('free.'+show,'game.loaded && kk.paused == 0 && '+show))
        def layer(rect, src, **options):
            image(ws, rect, src, need_bind='!game.loaded', **options)
        layer((0,0,1240,1080), background)
        layer((70,146,1100,600), 'module:kk:story:0', src_bind='kk.storyLogo')
        waiting=dict(hide_bind='kk.wait', keep_min=0, keep_max=0)
        scene=dict(hide_bind='kk.wait', keep_min=1, keep_max=1)
        prompt=dict(hide_bind='kk.wait', keep_min=2, keep_max=2)
        layer((0,744,1240,122), strip)
        layer((160,755,920,100), text(920,100,46,'Waiting for the scene to finish...', 'FFF3CE','c','s180A04'), **scene)
        layer((160,755,920,100), text(920,100,46,'Waiting for game data to load...', 'FFF3CE','c','s180A04'), **waiting)
        layer((160,755,920,100), text(920,100,46,'Continue on the top screen', 'FFF3CE','c','s180A04'), **prompt)
        for i in range(7):
            # The seven Dragon Balls from the game's own files, picked by the module for every wait.
            layer((212+120*i,914,96,96), f'module:kk:ball:{i}:1:96', src_bind='kk.waitBall'+str(i), y_bind='ml'+str(i))
        def held(rect, src, **options):
            image(ws, rect, src, need_bind='game.held', **options)
        held((0,0,1240,1080), shade, input_block=True)
        held((200,290,840,300), 'module:kk:pause:840:300', hide_bind='kk.paused', keep_min=1, keep_max=2)
        held((130,290,980,300), 'module:kk:pause:980:300:1', hide_bind='kk.paused', keep_min=3, keep_max=3)
        held((0,622,1240,122), strip)
        held((160,633,920,100), text(920,100,46,'Continue on the top screen', 'FFF3CE','c','s180A04'), hide_bind='kk.paused', keep_min=1, keep_max=1)
        held((160,633,920,100), text(920,100,46,'Close the menu on the top screen to continue', 'FFF3CE','c','s180A04'), hide_bind='kk.paused', keep_min=2, keep_max=2)
        held((160,633,920,100), text(920,100,46,'Choose what to do on the top screen', 'FFF3CE','c','s180A04'), hide_bind='kk.paused', keep_min=3, keep_max=3)
