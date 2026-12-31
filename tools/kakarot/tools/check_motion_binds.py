# Every motion value the module publishes must be used by a widget in the package.
# usage: check_motion_binds.py package.dsmod.zip
import json,re,sys,zipfile
z=zipfile.ZipFile(sys.argv[1])
text=z.read(next(n for n in z.namelist() if n.endswith('dualscreen/manifest.json'))).decode()
used=set()
def walk(o):
    if isinstance(o,dict):
        for v in o.values():walk(v)
    elif isinstance(o,list):
        for v in o:walk(v)
    elif isinstance(o,str):used.update(re.findall(r'[A-Za-z_][\w.]*',o))
walk(json.loads(text))
s=open('native/kk/kk_motion.inc').read()
names=set()
for n,more in re.findall(r'\b(?:put|putF|pop|hop|slide)\("(\w+)"(\+)?',s):
    names|={n+str(i) for i in range({'mb':7,'mp':2,'ml':7,'mL':5,'mR':5}[n])} if more else {n}
missing=sorted(names-used)
print(len(names),'motion values, not used:',missing or 'none')
sys.exit(bool(missing))
