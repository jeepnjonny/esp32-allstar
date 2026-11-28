import sys,xml.etree.ElementTree as ET
sys.path.insert(0,'.')
import design
from libs import *
import libs
libs._cache['allstar']=parse(open('allstar.kicad_sym').read())[0]
t=ET.parse('net.xml').getroot()
actual={}  # (ref,pin)->net
nets={}
for n in t.iter('net'):
    nm=n.get('name'); nodes=[(x.get('ref'),x.get('pin'),x.get('pintype')) for x in n.iter('node')]
    nets[nm]=nodes
    for r,p,ty in nodes: actual[(r,p)]=nm
errs=[]; warn=[]
# intended
intended={}
for p in design.parts:
    for k,v in p['pins'].items():
        if v: intended[(p['ref'],k)]=v
# map kicad net names (local labels get '/' prefix)
def norm(n): return n.lstrip('/')
grp={}
for (r,pn),n in intended.items():
    a=actual.get((r,pn))
    if a is None: errs.append(f'{r}.{pn} intended {n} but unconnected in KiCad'); continue
    grp.setdefault(n,set()).add(norm(a))
for n,s in grp.items():
    if len(s)>1: errs.append(f'net {n} split into {s}')
inv={}
for n,s in grp.items():
    for a in s: inv.setdefault(a,set()).add(n)
for a,s in inv.items():
    if len(s)>1: errs.append(f'KiCad net {a} merges intended nets {s}')
# pins with no intent but connected
for (r,pn),a in actual.items():
    if r.startswith('#'): continue
    if (r,pn) not in intended and not a.startswith('unconnected'):
        # hidden stacked pins are ok if same net as a stacked sibling
        warn.append(f'{r}.{pn} connected to {a} without explicit intent')
# electrical: nets with fewer than 2 real nodes
for nm,nodes in nets.items():
    real=[x for x in nodes if not x[0].startswith('#')]
    if len(real)<2 and not nm.startswith('unconnected'): errs.append(f'net {nm} has only {len(real)} part pin(s): {real}')
    types=[x[2] for x in real]
    outs=[x for x in real if x[2] in ('output','power_out')]
    if len([x for x in real if x[2]=='output'])>1: errs.append(f'net {nm}: multiple outputs {outs}')
    ins=[x for x in real if x[2]=='input']
    if ins and not any(x[2] in ('output','power_out','bidirectional','passive','tri_state','open_collector','open_emitter') for x in real):
        errs.append(f'net {nm}: inputs with no driver {ins}')
print('ERRORS',len(errs)); print('\n'.join(errs[:80]))
print('WARNINGS',len(warn)); print('\n'.join(warn[:40]))
print('nets',len(nets))
