import re
def tokenize(s):
    i=0;n=len(s)
    while i<n:
        c=s[i]
        if c in '()': yield c; i+=1
        elif c.isspace(): i+=1
        elif c=='"':
            j=i+1; buf=[]
            while s[j]!='"':
                if s[j]=='\\': buf.append(s[j+1]); j+=2
                else: buf.append(s[j]); j+=1
            yield ('S',''.join(buf)); i=j+1
        else:
            j=i
            while j<n and not s[j].isspace() and s[j] not in '()': j+=1
            yield s[i:j]; i=j
def parse(s):
    st=[[]]
    for t in tokenize(s):
        if t=='(': st.append([])
        elif t==')': x=st.pop(); st[-1].append(x)
        else: st[-1].append(t)
    return st[0]
class Q(str): pass
def dump(x,ind=0):
    if isinstance(x,list):
        if not x: return '()'
        inner=' '.join(dump(e,ind+1) for e in x)
        if len(inner)<100 and not any(isinstance(e,list) and len(e)>0 and isinstance(e[0],str) and e[0] in ('symbol','property','pin','rectangle','polyline') for e in x):
            return '('+inner+')'
        out='('+dump(x[0],ind+1)
        for e in x[1:]:
            out+='\n'+'  '*(ind+1)+dump(e,ind+1)
        return out+')'
    if isinstance(x,tuple): return '"'+x[1].replace('\\','\\\\').replace('"','\\"')+'"'
    return str(x)
def S(v): return ('S',v)
def find(x,key): return [e for e in x if isinstance(e,list) and e and e[0]==key]
def val(e): return e[1] if isinstance(e,tuple) else e
