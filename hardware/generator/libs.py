import os,copy
from sexp import *
LIBDIR='/usr/share/kicad/symbols'
_cache={}
def lib(name):
    if name not in _cache:
        _cache[name]=parse(open(f'{LIBDIR}/{name}.kicad_sym').read())[0]
    return _cache[name]
def raw(libname,sym):
    L=lib(libname)
    for e in find(L,'symbol'):
        if val(e[1])==sym: return e
    raise KeyError(f'{libname}:{sym}')
def flat(libname,sym):
    """return flattened symbol sexp with name libname:sym"""
    e=copy.deepcopy(raw(libname,sym))
    ext=find(e,'extends')
    if ext:
        parent=flat(libname,val(ext[0][1]))
        pname=val(raw(libname,val(ext[0][1]))[1])
        # take parent's body, child's properties
        newe=[ 'symbol', S(sym)]
        for x in parent[2:]:
            if isinstance(x,list) and x[0]=='property': continue
            if isinstance(x,list) and x[0]=='symbol':
                x=copy.deepcopy(x); x[1]=S(val(x[1]).replace(pname.split(':')[-1],sym,1))
            newe.append(x)
        props=find(e,'property')
        # insert props after header items
        hdr=[x for x in newe[2:] if not (isinstance(x,list) and x[0]=='symbol')]
        units=[x for x in newe[2:] if isinstance(x,list) and x[0]=='symbol']
        e=['symbol',S(sym)]+[x for x in hdr]+props+units
    return e
def pins(symsexp):
    out=[]
    for u in find(symsexp,'symbol'):
        nm=val(u[1]); parts=nm.split('_'); unit=int(parts[-2]); style=int(parts[-1])
        for p in find(u,'pin'):
            at=find(p,'at')[0]; num=val(find(p,'number')[0][1]); name=val(find(p,'name')[0][1])
            hidden='hide' in p
            out.append(dict(unit=unit,style=style,num=num,name=name,x=float(at[1]),y=float(at[2]),a=float(at[3]) if len(at)>3 else 0,etype=p[1],hidden=hidden,length=float(find(p,'length')[0][1])))
    return out
