from pathlib import Path
from struct import unpack_from
def I(b,p):return unpack_from('<i',b,p)[0]
def load(k):
 global n,b
 f=Path('build/map-art',k)
 a=f.with_suffix('.uasset').read_bytes()
 b=f.with_suffix('.uexp').read_bytes()
 p=24+20*I(a,20)
 p+=8+I(a,p+4)+4
 num=I(a,p);p=I(a,p+4)
 n=[]
 for i in range(num):
  s=I(a,p);sz=s if s>0 else -2*s;n.append(a[p+4:p+4+sz].decode('utf8' if s>0 else 'utf-16le').rstrip(chr(0)));p+=8+sz
def name(p):
 v=I(b,p+4)
 return n[I(b,p)]+('_'+str(v-1) if v else '')

def rows(k):
 load(k)
 p=45;out={}
 for i in range(I(b,41)):
  key=name(p);p+=8;data={}
  while name(p)!='None':
   field=name(p);ty=name(p+8);size=I(b,p+16);idx=I(b,p+20)
   p+=25+{'EnumProperty':8,'ByteProperty':8,'ArrayProperty':8,'BoolProperty':1,'StructProperty':24}.get(ty,0)
   data[field+(str(idx) if idx else '')]=name(p) if ty in ('NameProperty','EnumProperty','ByteProperty') else I(b,p) if size==4 else b[p:p+size].hex()
   p+=size
  p+=8;out[key]=data
 return out

import json
load('messageData')
messages=set(n)
pas={k:bytes.fromhex(r['PassiveSkillNameID'])[4:-1].decode() for k,r in rows('PassiveSkillTable').items()}
data=rows('DT_SkillTree')
attacks=rows('DT_Skill')
out={'passive':pas,'trees':[]}
for hero in ['Gok','Ghn','Vgt','Krr','Ymc','Tsh','Coz','Pcl','Trk','Trk_B','A18','Gtn']:
 ids=rows('SkillTreeLayout_IdTbl_'+hero)
 cells=list(rows('SkillTreeLayout_'+hero).values())
 nodes=[]
 for y,row in enumerate(cells):
  for x,i in enumerate(row.values()):
   if i<=0:continue
   k=ids[str(i)]['SkillId']
   v=data[k];s=v['Skill'];msg=pas.get(s,'MSG_'+s)
   # Several tree rows share another fighter's display message in DT_Skill.
   if s.startswith('C001A_S_SKL011'):msg='MSG_'+s.replace('C001A_S_SKL011','C003A_S_SKL005')
   if s=='C011A_S_SKL009_S':msg='MSG_C002A_S_SKL002_S'
   if s=='C001A_S_SKL018':msg='ZCW_ITEM_0017_TITLE'
   if msg not in messages:
    shared=bytes.fromhex(attacks.get(s,{}).get('MessageID',''))[4:-1].decode()
    msg=next((a for a in [shared,'P_Z20_'+s+'_Name','MSG_'+s[:14]] if a in messages),'')
   nodes.append([i,x//2,y//2,msg,v['SkillLevel'],[v['Cost'+c] for c in ['Blue','','Green','Rainbow','White','PureWhite']],v['CharacterLevel'],int(v['OpenQuest']!='None')])
 assert len(nodes)==len(ids)
 out['trees'].append([nodes,[[x,y] for y,row in enumerate(cells) for x,i in enumerate(row.values()) if i==-1]])
Path('companion/skilltree.json').write_text(json.dumps(out,separators=(',',':')))
print(len(pas),list(pas)[:6],sum(not v[3] for nodes,_ in out['trees'] for v in nodes))

