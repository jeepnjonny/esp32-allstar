import sys,uuid,copy,math,datetime
sys.path.insert(0,'.')
from sexp import *
from libs import *
import libs, design
_cache=libs._cache
_cache['allstar']=parse(open('allstar.kicad_sym').read())[0]
PROJECT='allstar_node'
ROOT=str(uuid.uuid4())
U=lambda: str(uuid.uuid4())
POWER={'GND','+5V','+3V3','+5VA','+3.3VA','VBUS'}
FLAGS=['GND','+5V','+5VA','VBUS','VIN_DC','LED_5V','DRA_VCC']
def g(v): return round(round(v/1.27)*1.27,2)
items=[]; libsyms={}
def libsym(lib,sym):
    key=f'{lib}:{sym}'
    if key not in libsyms:
        f=flat(lib,sym); f=copy.deepcopy(f); f[1]=S(key); libsyms[key]=f
    return libsyms[key]
def bodybox(f,unit):
    xs=[];ys=[]
    for u in find(f,'symbol'):
        nm=val(u[1]); un=int(nm.split('_')[-2]); st=int(nm.split('_')[-1])
        if st not in (0,1) or un not in (0,unit): continue
        for r in find(u,'rectangle'):
            s=find(r,'start')[0]; e=find(r,'end')[0]; xs+= [float(s[1]),float(e[1])]; ys+=[float(s[2]),float(e[2])]
        for p in find(u,'polyline'):
            for xy in find(find(p,'pts')[0],'xy'): xs.append(float(xy[1])); ys.append(float(xy[2]))
        for c in find(u,'circle'):
            cc=find(c,'center')[0]; rr=float(find(c,'radius')[0][1]); xs+=[float(cc[1])-rr,float(cc[1])+rr]; ys+=[float(cc[2])-rr,float(cc[2])+rr]
    if not xs: return (-1.27,-1.27,1.27,1.27)
    return (min(xs),min(ys),max(xs),max(ys))
pwr_n=[0]
def power_sym(net,x,y,dx=0):
    lib='power'; sym=net if net!='+3.3VA' else '+3.3VA'
    libsym(lib,sym); pwr_n[0]+=1; ref=f'#PWR{pwr_n[0]:03d}'
    gnd=(net=='GND')
    angle=0 if dx==0 else ({-1:270,1:90}[dx] if gnd else {-1:90,1:270}[dx])
    vat=[x,y+(3.81 if gnd else -3.81),0] if dx==0 else [round(x+dx*(3.0+len(net)*0.55),2),y+(0 if gnd else 0),angle]
    items.append(['symbol',['lib_id',S(f'power:{sym}')],['at',x,y,angle],['unit',1],['in_bom','no'],['on_board','yes'],['dnp','no'],['uuid',S(U())],
      ['property',S('Reference'),S(ref),['at',x,y,0],['effects',['font',['size',1.27,1.27]],'hide']],
      ['property',S('Value'),S(net),['at']+vat,['effects',['font',['size',1.27,1.27]]]],
      ['property',S('Footprint'),S(''),['at',x,y,0],['effects',['font',['size',1.27,1.27]],'hide']],
      ['property',S('Datasheet'),S(''),['at',x,y,0],['effects',['font',['size',1.27,1.27]],'hide']],
      ['pin',S('1'),['uuid',S(U())]],
      ['instances',['project',S(PROJECT),['path',S('/'+ROOT),['reference',S(ref)],['unit',1]]]]])
def flag(net,x,y):
    libsym('power','PWR_FLAG'); pwr_n[0]+=1; ref=f'#FLG{pwr_n[0]:03d}'
    items.append(['symbol',['lib_id',S('power:PWR_FLAG')],['at',x,y,0],['unit',1],['in_bom','no'],['on_board','yes'],['dnp','no'],['uuid',S(U())],
      ['property',S('Reference'),S(ref),['at',x,y,0],['effects',['font',['size',1.27,1.27]],'hide']],
      ['property',S('Value'),S('PWR_FLAG'),['at',x,y-3.81,0],['effects',['font',['size',1.27,1.27]]]],
      ['property',S('Footprint'),S(''),['at',x,y,0],['effects',['font',['size',1.27,1.27]],'hide']],
      ['property',S('Datasheet'),S(''),['at',x,y,0],['effects',['font',['size',1.27,1.27]],'hide']],
      ['pin',S('1'),['uuid',S(U())]],
      ['instances',['project',S(PROJECT),['path',S('/'+ROOT),['reference',S(ref)],['unit',1]]]]])
def wire(x1,y1,x2,y2):
    items.append(['wire',['pts',['xy',x1,y1],['xy',x2,y2]],['stroke',['width',0],['type','default']],['uuid',S(U())]])
GLOBAL=set()
def label(net,x,y,ang):
    if net in GLOBAL:
        just={0:['justify','left'],180:['justify','right'],90:['justify','left'],270:['justify','right']}[ang]
        items.append(['global_label',S(net),['shape','bidirectional'],['at',x,y,ang],['fields_autoplaced'],['effects',['font',['size',1.27,1.27]],just],['uuid',S(U())],
            ['property',S('Intersheetrefs'),S('${INTERSHEET_REFS}'),['at',x,y,0],['effects',['font',['size',1.27,1.27]],'hide']]])
        return
    just={0:['justify','left','bottom'],180:['justify','right','bottom'],90:['justify','left','bottom'],270:['justify','right','bottom']}[ang]
    items.append(['label',S(net),['at',x,y,ang],['fields_autoplaced'],['effects',['font',['size',1.27,1.27]],just],['uuid',S(U())]])
def nc(x,y): items.append(['no_connect',['at',x,y],['uuid',S(U())]])
def text(t,x,y,size=2.54,bold=True):
    items.append(['text',S(t),['at',x,y,0],['effects',['font',['size',size,size]]+(['bold'] if bold else []),['justify','left','bottom']],['uuid',S(U())]])
def connect(net,px,py,dx,dy):
    L=2.54
    ex,ey=round(px+dx*L,2),round(py+dy*L,2)
    wire(px,py,ex,ey)
    if net in POWER:
        power_sym(net,ex,ey,dx)
    else:
        ang={(1,0):0,(-1,0):180,(0,-1):90,(0,1):270}[(dx,dy)]
        label(net,ex,ey,ang)

# ---- normalise 2-pin passives: GND on pin 2 (bottom), positive rails on pin 1 (top)
for p in design.parts:
    if p['sym'] in ('R','C','FerriteBead_Small','L') and set(p['pins'])=={'1','2'}:
        a,b=p['pins']['1'],p['pins']['2']
        if a=='GND' or (b in POWER and b!='GND' and a not in POWER):
            p['pins']={'1':b,'2':a}
# ---- nets crossing blocks become global labels
from collections import defaultdict
netblocks=defaultdict(set)
for p in design.parts:
    for v in p['pins'].values():
        if v: netblocks[v].add(p['block'])
for n,bs in netblocks.items():
    if len(bs)>1 and n not in POWER: GLOBAL.add(n)
for n in FLAGS:
    if n not in POWER: GLOBAL.add(n)
ROTATABLE={'R','C','C_Polarized','FerriteBead_Small','L','Polyfuse_Small'}
insts=[]
for p in design.parts:
    f=libsym(p['lib'],p['sym']); ps=[q for q in pins(f) if q['style'] in (0,1)]
    units=sorted({q['unit'] for q in ps if q['unit']>0}) or [1]
    for un in units:
        up=[q for q in ps if q['unit'] in (0,un)]
        bb=bodybox(f,un); rot=0
        nets=[v for v in p['pins'].values()]
        if p['sym'] in ROTATABLE and len(up)==2 and all(int(q['a'])%180==90 for q in up) and not any(n in POWER for n in nets):
            rot=90
            up=[dict(q,x=-q['y'],y=q['x'],a=(int(q['a'])+90)%360) for q in up]
            bb=(-bb[3],bb[0],-bb[1],bb[2])
        insts.append(dict(part=p,unit=un,pins=up,bb=bb,f=f,rot=rot))
def extent(inst):
    xs=[q['x'] for q in inst['pins']]+[inst['bb'][0],inst['bb'][2]]
    ys=[q['y'] for q in inst['pins']]+[inst['bb'][1],inst['bb'][3]]
    def netlen(side):
        L=[]
        for q in inst['pins']:
            if not side(q): continue
            n=inst['part']['pins'].get(q['num']) or ''
            L.append(6 if n in POWER else len(n)*1.05+(4 if n in GLOBAL else 0))
        return max(L+[0])
    left=netlen(lambda q: q['a']==0)+4; right=netlen(lambda q: q['a']==180)+4
    up=netlen(lambda q: q['a']==270)+4; down=netlen(lambda q: q['a']==90)+4
    if inst['rot']: up=max(up,5); down=max(down,6)
    else:
        right=max(right,14)
        if all(q['a'] in (0,180) for q in inst['pins']) and (inst['bb'][2]-inst['bb'][0])<8: up=max(up,8)
    return (min(xs)-left, -max(ys)-up, max(xs)+right, -min(ys)+down)
PAPERS=[('A3',420,297),('A2',594,420),('A1',841,594)]
blocks=[]
for i in insts:
    if i['part']['block'] not in blocks: blocks.append(i['part']['block'])
import textwrap
TITLE_H=5.0; DESC_LH=2.3; PAD=4.0
def flow(bi,colw):
    x=0;y=0;rowh=0;maxw=0
    for i in bi:
        e=extent(i); w=e[2]-e[0]; h=e[3]-e[1]
        if x+w>colw and x>0: x=0; y+=rowh+2; rowh=0
        i['_rel']=(x-e[0], y-e[1]); x+=w+2; rowh=max(rowh,h); maxw=max(maxw,x)
    return maxw, y+rowh
def group_box(gi,title,desc):
    tot=sum(extent(i)[2]-extent(i)[0] for i in gi)
    colw=max(70,min(tot,170 if len(gi)>2 else tot+1))
    w,h=flow(gi,colw)
    w=max(w,70,len(title)*1.6)
    lines=textwrap.wrap(desc,int(w/1.15)) if desc else []
    head=TITLE_H+len(lines)*DESC_LH+2
    return dict(insts=gi,title=title,lines=lines,w=w+2*PAD,h=h+head+2*PAD,head=head)
def pack(boxes,colw):
    x=0;y=0;rowh=0;maxw=0
    for bx in boxes:
        if x+bx['w']>colw and x>0: x=0; y+=rowh+6; rowh=0
        bx['pos']=(x,y); x+=bx['w']+6; rowh=max(rowh,bx['h']); maxw=max(maxw,x)
    return maxw,y+rowh
def rect(x1,y1,x2,y2,dash=True,width=0.2):
    items.append(['rectangle',['start',x1,y1],['end',x2,y2],['stroke',['width',width],['type','dash' if dash else 'default']],['fill',['type','none']],['uuid',S(U())]])
def poly(pts,width=0.3):
    items.append(['polyline',['pts']+[['xy',x,y] for x,y in pts],['stroke',['width',width],['type','default']],['fill',['type','none']],['uuid',S(U())]])
def sch_doc(uuid_,title,paper,body,page_items):
    return ['kicad_sch',['version',20230121],['generator','eeschema'],['uuid',S(uuid_)],paper,
     ['title_block',['title',S(title)],['date',S(datetime.date.today().isoformat())],['rev',S('A-draft3')],['company',S('ESP32-S3 AllStar node')],
      ['comment',1,S('Same label name = same wire.')],
      ['comment',2,S('Arrow labels continue on other sheets.')],
      ['comment',3,S('Dashed boxes = function groups.')]],
     ['lib_symbols']+list(body.values())]+page_items
sheets=[]
import re
def fname(b): return re.sub(r'[^a-z0-9]+','_',b.lower()).strip('_')[:40]+'.kicad_sch'
for bn,b in enumerate(blocks):
    bi=[i for i in insts if i['part']['block']==b]
    gorder=[]
    for i in bi:
        if i['part']['group'] not in gorder: gorder.append(i['part']['group'])
    boxes=[group_box([i for i in bi if i['part']['group']==gname],gname,design.groups.get((b,gname),'')) for gname in gorder]
    for (pname,PW,PH) in PAPERS:
        w,h=pack(boxes,PW-45)
        if h<=PH-60: break
    items.clear(); libsyms.clear(); pwr_n[0]=0
    SHEET=str(uuid.uuid4()); path='/'+ROOT+'/'+SHEET
    x0,y0=20,32
    text(b,x0,y0-10,3.5)
    for bx in boxes:
        bxX=g(x0+bx['pos'][0]); bxY=g(y0+bx['pos'][1])
        rect(bxX,bxY,bxX+bx['w'],bxY+bx['h'])
        text(bx['title'],bxX+2,bxY+TITLE_H,2.0)
        for k,l in enumerate(bx['lines']): text(l,bxX+2,bxY+TITLE_H+DESC_LH*(k+1)+0.3,1.5,bold=False)
        ox=bxX+PAD; oy=bxY+PAD+bx['head']
        for i in bx['insts']:
            X=g(ox+i['_rel'][0]); Y=g(oy+i['_rel'][1]); p=i['part']; bb=i['bb']
            small=(bb[2]-bb[0])<8; rot=i['rot']
            if rot: refat=[X,Y-bb[3]-1.6,rot]; valat=[X,Y-bb[1]+2.6,rot]; just=None
            else:
                horiz=small and all(q['a'] in (0,180) for q in i['pins'])
                if horiz: refat=[X+bb[0],Y-bb[3]-4.3,0]; valat=[X+bb[0],Y-bb[3]-1.8,0]
                elif small: refat=[X+bb[2]+1.5,Y-1.27,0]; valat=[X+bb[2]+1.5,Y+1.27,0]
                else: refat=[X+bb[0],Y-bb[3]-1.27,0]; valat=[X+bb[0],Y-bb[1]+2.54,0]
                just=['justify','left']
            eff=lambda: ['effects',['font',['size',1.27,1.27]]]+([just] if just else [])
            props=[['property',S('Reference'),S(p['ref']),['at']+refat,eff()],
               ['property',S('Value'),S(p['value']),['at']+valat,eff()],
               ['property',S('Footprint'),S(p['fp']),['at',X,Y,0],['effects',['font',['size',1.27,1.27]],'hide']],
               ['property',S('Datasheet'),S(''),['at',X,Y,0],['effects',['font',['size',1.27,1.27]],'hide']],
               ['property',S('Note'),S(p['note']),['at',X,Y,0],['effects',['font',['size',1.27,1.27]],'hide']],
               ['property',S('LCSC'),S(p['lcsc']),['at',X,Y,0],['effects',['font',['size',1.27,1.27]],'hide']]]
            libsym(p['lib'],p['sym'])
            sym=['symbol',['lib_id',S(f"{p['lib']}:{p['sym']}")],['at',X,Y,rot],['unit',i['unit']],['in_bom','yes'],['on_board','yes'],['dnp','yes' if p['dnp'] else 'no'],['uuid',S(U())]]+props
            for q in i['pins']: sym.append(['pin',S(q['num']),['uuid',S(U())]])
            sym.append(['instances',['project',S(PROJECT),['path',S(path),['reference',S(p['ref'])],['unit',i['unit']]]]])
            items.append(sym)
            seen=set()
            for q in i['pins']:
                if q['hidden']: continue
                px,py=round(X+q['x'],2),round(Y-q['y'],2)
                if (px,py) in seen: continue
                seen.add((px,py))
                dx,dy={0:(-1,0),180:(1,0),90:(0,1),270:(0,-1)}[int(q['a'])%360]
                net=p['pins'].get(q['num'],'__MISSING__')
                if net=='__MISSING__': raise SystemExit(f"{p['ref']} pin {q['num']} ({q['name']}) unassigned")
                if net is None: nc(px,py)
                else: connect(net,px,py,dx,dy)
    if bn==0:
        fx=x0; fy=PH-28
        text('PWR_FLAG markers (tell ERC these rails are driven; not real parts)',fx,fy-10,1.8)
        for n in FLAGS:
            flag(n,fx,fy); wire(fx,fy,fx,fy+2.54)
            if n in POWER: power_sym(n,fx,fy+2.54)
            else: label(n,fx,fy+2.54,270)
            fx+=22
    for it in items:
        if it[0]=='symbol':
            for e in it:
                if isinstance(e,list) and e[0]=='instances':
                    e[1][2][1]=S(path)
    doc=sch_doc(SHEET,b,['paper',pname],dict(libsyms),list(items))
    fn=fname(b); open(fn,'w').write(dump(doc)+'\n')
    sheets.append((b,fn,SHEET))
for p in design.parts:
    f=libsym(p['lib'],p['sym']); nums={q['num'] for q in pins(f)}
    for k in p['pins']:
        if k not in nums: raise SystemExit(f"{p['ref']} has no pin {k}")
# root sheet: sheet symbols arranged as a signal-flow block diagram
POS={  # block-name prefix -> (x, y, w, desc)
 'Speaker mic':(30,85,75,'Front-panel K1 jacks, mic bias, PTT sense, 30 dB mic preamp'),
 'Speaker amp':(140,85,75,'LM386: speaker-mic speaker + switchable panel speaker'),
 'Power':(250,30,110,'DC 6-15 V or USB-C 5 V -> +5V, +3V3, +5VA, +3.3VA (used on every sheet)'),
 'Radio RX':(140,145,75,'Picks DB9 / DIN 9600 / DIN 1200 audio, buffers with x1/x4/x10 gain'),
 'Audio conv':(250,145,75,'PCM1808 ADC + PCM5102A DAC, 16 kHz I2S'),
 'ESP32':(350,145,55,'WiFi, IAX2, web UI, repeater logic'),
 'Radio port':(30,200,75,'DB9 (RC210) + mini-DIN-6, COS/CTCSS buffers, PTT with hardware timers'),
 'Radio TX':(140,200,75,'DAC level, optional 30 dB pad, build-out resistors'),
 'Ethernet':(350,200,55,'Optional WIZ850io plug-in module'),
 'Optional radio':(30,30,75,'Optional 1 W VHF/UHF module with harmonic filter. Uses RX mux input 4, TX audio, PTT_OUT and the DIN COS buffer'),
}
H=24
root_items=[]; items.clear()
def bpos(b):
    for k,v in POS.items():
        if b.startswith(k): return v
    raise SystemExit('no root position for '+b)
for n,(b,fn,SH) in enumerate(sheets):
    sx,sy,w,desc=bpos(b)
    root_items.append(['sheet',['at',sx,sy],['size',w,H],['fields_autoplaced'],['stroke',['width',0.3],['type','solid']],['fill',['color',0,0,0,0.0]],['uuid',S(SH)],
      ['property',S('Sheetname'),S(b),['at',sx,sy-0.7,0],['effects',['font',['size',1.8,1.8],'bold'],['justify','left','bottom']]],
      ['property',S('Sheetfile'),S(fn),['at',sx,sy+H+0.6,0],['effects',['font',['size',1.0,1.0]],['justify','left','top']]],
      ['instances',['project',S(PROJECT),['path',S('/'+ROOT),['page',S(str(n+2))]]]]])
    for k,l in enumerate(textwrap.wrap(desc,int(w/1.2))): text(l,sx+2,sy+6+k*3.2,1.6,bold=False)
    text(f'page {n+2}',sx+2,sy+H-2,1.4)
def arrow(pts,lbl,lx,ly,both=False):
    poly(pts,0.35)
    def head(p0,p1):
        dx=p1[0]-p0[0]; dy=p1[1]-p0[1]; L=math.hypot(dx,dy); ux,uy=dx/L,dy/L
        bx,by=p1[0]-ux*2.5,p1[1]-uy*2.5
        poly([(bx-uy*1.2,by+ux*1.2),p1,(bx+uy*1.2,by-ux*1.2)],0.35)
    head(pts[-2],pts[-1])
    if both: head(pts[1],pts[0])
    text(lbl,lx,ly,1.5,bold=False)
arrow([(105,204),(122,204),(122,157),(140,157)],'RX audio',107,202)
arrow([(215,157),(250,157)],'RX to ADC L',217,155)
arrow([(67,109),(67,128),(240,128),(240,151),(250,151)],'Mic preamp to ADC R',120,126)
arrow([(287,145),(287,97),(215,97)],'DAC R (speaker audio)',217,95)
arrow([(140,97),(105,97)],'SPK_OUT',112,95)
arrow([(270,169),(270,212),(215,212)],'DAC L (TX audio)',217,210)
arrow([(140,216),(105,216)],'TX audio',110,214)
arrow([(325,157),(350,157)],'I2S',330,155,both=True)
arrow([(67,224),(67,245),(412,245),(412,157),(405,157)],'COS, CTCSS, PTT request + heartbeat, RX source select',120,243,both=True)
arrow([(377,169),(377,200)],'SPI',379,186,both=True)
text('ESP32-S3 AllStar node - rev A draft 3 (2026-12-04) - block diagram',130,18,3.2)
notes=["Each box is a sheet. Double-click (or go to the page number) to open it. Arrows show the main signal paths; every connection is listed on the sheets.",
 "PTT safety: PTT only while PTT_REQ is high AND PTT_HB pulses arrive (74LVC1G123), with a hard limit of about 180 s (74HC4060).",
 "Status: generated from the design script, net check clean, ERC run (see README). Not yet breadboard-verified."]
for k,t in enumerate(notes): text(t,20,262+k*6,1.8,bold=False)
root=['kicad_sch',['version',20230121],['generator','eeschema'],['uuid',S(ROOT)],['paper','A3'],
     ['title_block',['title',S('ESP32-S3 AllStar node')],['date',S(datetime.date.today().isoformat())],['rev',S('A-draft3')],['comment',1,S('Block diagram: each box is a sheet')]],
     ['lib_symbols']]+root_items+list(items)+[['sheet_instances',['path',S('/'),['page',S('1')]]]]
open('allstar_node.kicad_sch','w').write(dump(root)+'\n')
open('allstar_node.kicad_pro','w').write('{"meta":{"filename":"allstar_node.kicad_pro","version":1},"sheets":[],"text_variables":{}}\n')
open('sym-lib-table','w').write('(sym_lib_table\n  (lib (name "allstar")(type "KiCad")(uri "${KIPRJMOD}/allstar.kicad_sym")(options "")(descr "Project symbols"))\n)\n')
print('sheets',[(b,fn) for b,fn,_ in sheets])
