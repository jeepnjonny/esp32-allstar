#!/usr/bin/env python3
# Netlister for KiCad 7-10 schematic files without kicad-cli: wires, junctions, local/global labels, power symbols.
# Usage: python3 hardware/tools/netlist.py hardware/kicad > nets.txt   (diff two outputs to net-check an edit)
# minimal s-expression parser/writer preserving structure
import re
tok_re=re.compile(r'\s*(\(|\)|"(?:[^"\\]|\\.)*"|[^\s()"]+)',re.S)
def parse(s):
    pos=0; stack=[[]]
    for m in tok_re.finditer(s):
        t=m.group(1)
        if t=='(':
            stack.append([])
        elif t==')':
            x=stack.pop(); stack[-1].append(x)
        else:
            stack[-1].append(t)
    return stack[0][0]
def q(s): return s[1:-1] if s.startswith('"') else s
def find(node,key): return [c for c in node if isinstance(c,list) and c and c[0]==key]
def first(node,key):
    r=find(node,key); return r[0] if r else None
def prop(sym,name):
    for p in find(sym,'property'):
        if q(p[1])==name: return q(p[2])
# Netlister for KiCad schematic files (global/local labels, power symbols, wires, junction-free T joins)
import sys, os, math, glob, re

def libpins(sch):
    lib={}
    ls=first(sch,'lib_symbols')
    if not ls: return lib
    for sym in find(ls,'symbol'):
        name=q(sym[1]); pins=[]
        def walk(n,unit):
            for c in n:
                if isinstance(c,list) and c and c[0]=='symbol':
                    sub=q(c[1]); parts=sub.rsplit('_',2)
                    u=int(parts[-2]) if len(parts)>=3 and parts[-2].isdigit() else 0
                    walk(c,u)
                elif isinstance(c,list) and c and c[0]=='pin':
                    at=first(c,'at'); num=q(first(c,'number')[1]); nm=q(first(c,'name')[1])
                    pins.append((unit,num,nm,float(at[1]),float(at[2]),c[1]))
        walk(sym,0)
        lib[name]=pins
    return lib

def xf(px,py,sx,sy,rot,mirror):
    # KiCad: symbol pin coords y-up in lib; schematic y-down
    x,y=px,-py
    if mirror=='x': y=-y
    if mirror=='y': x=-x
    r=math.radians(-rot)  # rotate
    c,s=round(math.cos(r)),round(math.sin(r))
    # rotation in screen coords (y down): angle positive = counterclockwise visually
    xr= x*c + y*s
    yr=-x*s + y*c
    return (round(sx+xr,3), round(sy+yr,3))

def key(x,y): return (round(float(x)*100), round(float(y)*100))

class UF:
    def __init__(s): s.p={}
    def f(s,a):
        s.p.setdefault(a,a)
        while s.p[a]!=a:
            s.p[a]=s.p[s.p[a]]; a=s.p[a]
        return a
    def u(s,a,b): s.p[s.f(a)]=s.f(b)

def sheet_nets(path):
    sch=parse(open(path).read())
    lib=libpins(sch)
    sheet=os.path.basename(path)
    uf=UF(); pins=[]; labels=[]
    pts=set()
    wires=[]
    for w in find(sch,'wire'):
        xy=[ (c[1],c[2]) for c in first(w,'pts') if isinstance(c,list) and c[0]=='xy']
        a,b=key(*xy[0]),key(*xy[1]); wires.append((a,b)); uf.u(('p',sheet,a),('p',sheet,b)); pts.add(a); pts.add(b)
    # T-joins: a point lying on a wire segment interior connects only with junction in KiCad... KiCad connects wire endpoints touching a segment midpoint? Only if junction. Pin on a wire midpoint: not connected. Keep endpoints only, plus junctions.
    for j in find(sch,'junction'):
        at=first(j,'at'); k=key(at[1],at[2])
        for a,b in wires:
            if on_seg(k,a,b): uf.u(('p',sheet,k),('p',sheet,a))
    for kind in ['label','global_label','hierarchical_label']:
        for l in find(sch,kind):
            at=first(l,'at'); k=key(at[1],at[2]); name=q(l[1])
            net=('g',name) if kind=='global_label' else ('l',sheet,name)
            # label may sit on wire interior
            attach(uf,sheet,k,wires)
            uf.u(('p',sheet,k),net)
            labels.append((kind,name,k))
    for s in find(sch,'symbol'):
        lid=first(s,'lib_id')
        if lid is None: continue
        lid=q(lid[1]); at=first(s,'at'); sx,sy,rot=float(at[1]),float(at[2]),float(at[3]) if len(at)>3 else 0
        m=first(s,'mirror'); mirror=m[1] if m else None
        unit=int(first(s,'unit')[1]) if first(s,'unit') else 1
        ref=prop(s,'Reference'); val=prop(s,'Value')
        for (u,num,nm,px,py,etype) in lib.get(lid,[]):
            if u not in (0,unit): continue
            k=key(*xf(px,py,sx,sy,rot,mirror))
            node=('p',sheet,k)
            attach(uf,sheet,k,wires)
            if ref.startswith('#PWR') or ref.startswith('#FLG'):
                if ref.startswith('#PWR'): uf.u(node,('g','PWR:'+val))
                continue
            pins.append((ref,num,nm,node,lid,val))
    return uf,pins,labels

def on_seg(k,a,b):
    (x,y),(x1,y1),(x2,y2)=k,a,b
    if (x-x1)*(y2-y1)!=(y-y1)*(x2-x1): return False
    return min(x1,x2)<=x<=max(x1,x2) and min(y1,y2)<=y<=max(y1,y2)
def attach(uf,sheet,k,wires):
    for a,b in wires:
        if on_seg(k,a,b): uf.u(('p',sheet,k),('p',sheet,a))

def netlist(files):
    big=UF(); allpins=[]
    for f in files:
        uf,pins,labels=sheet_nets(f)
        for a in list(uf.p): big.u(a,uf.f(a))
        allpins+=pins
    nets={}
    for ref,num,nm,node,lid,val in allpins:
        r=big.f(node); nets.setdefault(r,[]).append((ref,num,nm))
    # name nets
    names={}
    for a in big.p:
        if a[0]=='g': names.setdefault(big.f(a),[]).append(a[1])
        elif a[0]=='l': names.setdefault(big.f(a),[]).append(a[1]+'@'+a[2].split('.')[0][:12])
    out={}
    for r,pl in nets.items():
        nm=sorted(names.get(r,[]))
        name='/'.join(nm) if nm else 'N$'+'-'.join(sorted(f"{x[0]}.{x[1]}" for x in pl))[:40]
        out.setdefault(name,[]).extend(pl)
    return out, allpins

if __name__=='__main__':
    d=sys.argv[1]
    files=sorted(glob.glob(d+'/*.kicad_sch'))
    files=[f for f in files if not f.endswith('allstar_node.kicad_sch')]
    skip=sys.argv[2].split(',') if len(sys.argv)>2 else []
    files=[f for f in files if not any(s in f for s in skip)]
    out,_=netlist(files)
    for n in sorted(out):
        print(n, ' '.join(sorted(f"{r}.{p}" for r,p,_ in out[n])))
