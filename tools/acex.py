import re,sys,os
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
from acsig import split_top, first_paren
ROOT=os.path.join(os.path.dirname(os.path.abspath(__file__)),'..')
""" 자동완성 매개변수 예시: python3 tools/acex.py [write]
    - 넣는 글(5번째 칸)에 모든 매개변수 예시 값이 들어가게 채움 (이미 개수가 맞으면 그대로)
    - 도움말(4번째 칸)의 형식.이름 뒤에 =예시 를 붙임 (float.posX=0)
    acsig.py write 뒤에 돌림 (acsig 가 도움말을 다시 쓰면 이것도 다시) """
BAD=[]
SIMPLE=re.compile(r'^(int|float|string|bit|color|colour|list|json|compound|any|matrix|data)\.([A-Za-z_][\w]*)$')
def ex_of(ty,name):
    if ty=='int': return '0'
    if ty=='float': return '0'
    if ty=='bit': return '1'
    if ty in('color','colour'): return '"#ffffff"'
    if ty=='string': return '"'+name+'"'
    if ty in('list','matrix'): return '[]'
    if ty=='json': return '{}'
    return '0'
def gen(tok):
    t=tok.strip()
    if t.startswith('[') and t.endswith(']'):
        ins=split_top(t[1:-1]); out=[]
        for x in ins:
            m=SIMPLE.match(x.strip())
            if not m: return None
            out.append(ex_of(m.group(1),m.group(2)))
        return '['+', '.join(out)+']'
    m=SIMPLE.match(t)
    return ex_of(m.group(1),m.group(2)) if m else None
def okv(t,e):
    m=SIMPLE.match(t); e=e.replace('$0','').strip()
    if not m or e=='': return True
    ty=m.group(1); idf=re.match(r'^[A-Za-z_][\w.]*$',e) is not None and e not in('true','false')
    if ty in('int','float'): return re.match(r'^-?[\d.]',e) is not None or idf
    if ty=='bit': return e in('0','1','true','false') or idf
    if ty in('string','color','colour'): return e.startswith('"') or idf
    if ty in('list','matrix'): return e.startswith('[') or idf
    return True
def ok(tok,ex):
    t=tok.strip(); e=ex.strip()
    if t.startswith('[') and t.endswith(']'):
        if not e.replace('$0','').startswith('['): return False
        a=split_top(t[1:-1]); b=split_top(e[1:-1])
        return len(a)!=len(b) or all(okv(x,y) for x,y in zip(a,b))
    return okv(t,e)
def shown(t,e):
    v=e.replace('$0','').strip()
    if v in('','""'): g=gen(t); return g if g else v
    return v
def annot(tok,ex):
    t=tok.strip(); e=ex.strip()
    if t.startswith('[') and t.endswith(']') and e.startswith('[') and e.endswith(']'):
        a=split_top(t[1:-1]); b=split_top(e[1:-1])
        if len(a)==len(b) and all(SIMPLE.match(x) for x in a):
            return '['+', '.join(x+'='+shown(x,y) for x,y in zip(a,b))+']'
        return t
    if SIMPLE.match(t): return t+'='+shown(t,e)
    return t
def annot2(tok,ex):
    t=tok.strip()
    for sep in (' | ',' or '):
        if sep in t:
            ps=t.split(sep); e0=ex if ex and (ex.strip().startswith('[')==ps[0].strip().startswith('[')) else (gen(ps[0]) or '')
            return sep.join([annot(ps[0],e0)]+[annot(x,gen(x) or '') for x in ps[1:]])
    if t.startswith('[') and '…' in t:
        a=split_top(t[1:-1]); return '['+', '.join(x if x.strip()=='…' else annot(x,gen(x) or '') for x in a)+']'
    if t=='…': return t
    return annot(t,ex)
def special(f,inner,rest,exs):
    i=inner.find('[,')
    if i>=0:
        d0=0
        for j in range(i,len(inner)):
            d0+=inner[j] in '[('; d0-=inner[j] in '])'
            if d0==0: break
        if inner[j+1:].strip(): return f,0
    req=inner[:i] if i>=0 else inner; opt=inner[i+1:].rstrip()[:-1] if i>=0 else ''
    rt=split_top(req); ot=split_top(opt[1:]) if opt else []
    out=[]
    for k,t in enumerate(rt+ot):
        e=exs[k] if k<len(exs) else (gen(t) or '')
        out.append(annot2(t,e))
    d='('+', '.join(out[:len(rt)])+(('[, '+', '.join(out[len(rt):])+']') if ot else '')+')'+rest
    return f[:3]+[d]+f[4:], int(d!=f[3])
def snip(sn):
    i=sn.find('(')
    if i<0: return None
    p=first_paren(sn[i:])
    return (sn[:i],p[0],p[1]) if p else None
FILL=re.compile(r'\b(int|float|string|bit|color|colour|list|json|compound|any|matrix)\.([A-Za-z_]\w*)(?![\w=])')
def proc(f):
    g,c=proc0(f)
    if len(g)>5 and g[2] in('func','builtin'):
        p=first_paren(g[3])
        if p and '=' not in p[0].replace('==',''):
            d='('+FILL.sub(lambda m:m.group(0)+'='+ex_of(m.group(1),m.group(2)),p[0])+')'+p[1]
            if d!=g[3]: g=g[:3]+[d]+g[4:]; c=1
    return g,c
def proc0(f):
    if len(f)<6 or f[2] not in('func','builtin'): return f,0
    p=first_paren(f[3])
    if not p: return f,0
    inner,rest=p
    if '=' in inner or '(,' in inner: return f,0
    m=snip(f[4])
    if any(x in inner for x in ('|','…','[,',' or ')):
        return special(f,inner,rest,split_top(m[1]) if m and m[1].strip() else [])
    toks=split_top(inner)
    if not toks: return f,0
    if not m: return f,0
    head,args,tail=m; cur=split_top(args) if args.strip() else []
    changed=0
    vecbad=any(t.startswith('[') and e.strip().startswith('[') and len(split_top(t[1:-1]))!=len(split_top(e.strip()[1:-1])) and SIMPLE.match(split_top(t[1:-1])[0]) for t,e in zip(toks,cur))
    if [x for x in cur if x.strip() not in('$0','')] and len(cur)==len(toks) and not vecbad: exs=cur
    else:
        exs=[]
        for k,t in enumerate(toks):
            if k<len(cur) and t.startswith('[') and cur[k].strip().startswith('[') and len(split_top(t[1:-1]))!=len(split_top(cur[k].strip()[1:-1])):
                g=gen(t)
                if g: exs.append('[$0'+g[1:] if '$0' in cur[k] else g); continue
            if k<len(cur) and cur[k].strip() not in('$0',''): exs.append(cur[k]); continue
            g=gen(t)
            if g is None: return f,0
            exs.append(g)
        if '$0' not in ''.join(exs):
            e=exs[0]; i=1 if e.startswith('[') else 0
            if e[i:i+1]=='"': i+=1
            exs[0]=e[:i]+'$0'+e[i:]
        if not all(ok(t,e) for t,e in zip(toks,exs)): return f,0
        f=f[:4]+[head+'('+', '.join(exs)+')'+tail]+f[5:]; changed=1
    if not all(ok(t,e) for t,e in zip(toks,exs)): BAD.append((f[0],f[1])); return f,changed
    d='('+', '.join(annot(t,e) for t,e in zip(toks,exs))+')'+rest
    if d!=f[3]: f=f[:3]+[d]+f[4:]; changed=1
    return f,changed
if __name__=='__main__':
    tot=0
    for k in ['ko','en','ja','zh-CN','zh-TW']:
        p=ROOT+f'/editor/native/ac-{k}.txt'; L=open(p,encoding='utf-8').read().split('\n'); out=[]
        for l in L:
            f,c=proc(l.split('\t')); tot+=c; out.append('\t'.join(f))
        if len(sys.argv)>1: open(p,'w',encoding='utf-8').write('\n'.join(out))
    if len(sys.argv)>1:
        import glob,json,acsig
        h=glob.glob(ROOT+'/lite/src/js/*_tsig_data.js')[0]; t=open(h,encoding='utf-8').read()
        line='const AC_TSIG='+json.dumps(acsig.lite_json(),ensure_ascii=False,separators=(',',':'))+';   // tools/acsig.py · acex.py 가 씀 — 자동완성 서명 (형식.이름=예시)'
        t=re.sub(r'const AC_TSIG=.*\n',lambda m:line+'\n',t,count=1); open(h,'w',encoding='utf-8').write(t)
    print('changed',tot,'skipped (type mismatch)',sorted(set(BAD)))
