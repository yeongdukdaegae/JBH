import re,collections,json,sys
rows=[l.split('\t') for l in open('editor/native/ac-ko.txt',encoding='utf-8').read().split('\n') if l.count('\t')>=4]
libs=collections.OrderedDict(); desc={}
for r in rows:
    lib,name,kind=r[0],r[1],r[2]
    if kind not in('func','builtin'): continue
    libs.setdefault(lib,[])
    if name not in libs[lib]: libs[lib].append(name); desc[(lib,name)]=r[5] if len(r)>5 else ''
def words(n): return re.findall(r'[A-Z]?[a-z]+|[A-Z]+(?![a-z])|\d+',n)
def cands(n):
    W=words(n)
    if len(W)>=2:
        v=n[:len(W[0])]; w=W[1:]; b=''.join(x[0].upper() for x in w); out=[b]
        for i in range(len(w)-1,-1,-1):
            if len(w[i])>1: out.append(''.join((x[0].upper()+(x[1] if j==i else '')) for j,x in enumerate(w)))
        if len(w[-1])>2: out.append(b+w[-1][1:3])
        return [v+c for c in out if len(v+c)<=len(n)-3]
    return []
def cands0(n):
    w=[x.lower() for x in words(n)]
    ini=''.join(x[0] for x in w)
    out=[]
    if 1<=len(ini)<=4: out.append(ini)
    if len(ini)>4: out.append(ini[:2]+ini[-2:]); out.append(ini[:4])
    if len(ini)==1: out += [w[0][:1], w[0][:2], w[0][:3], w[0][:4]]
    # add 2nd letter of last word
    if len(ini)<4 and len(w[-1])>1: out.append(ini+w[-1][1])
    if len(ini)<=3 and len(w[-1])>2: out.append(ini+w[-1][1:3])
    for i in range(len(w)):
        if len(w[i])>1: c=(ini[:i+1]+w[i][1]+ini[i+1:])[:4]; out.append(c)
    if len(ini)>=4:
        for i in range(4): 
            if len(w[i])>1: out.append((ini[:i]+w[i][:2]+ini[i+1:])[:4])
    seen=[];[seen.append(c) for c in out if c not in seen and 1<=len(c)<=4]
    return seen
res=collections.OrderedDict(); fail=[]
BAD={'use','lib','call','var','if','else','loop','run','func','true','false','as','obj','cam','spk','to','for','do','in','or','is','of','and','not','new','int','str'}
BARE={'replaceStr','startsWith','fromBase64','randomToken','isKeyInput','fileExists','terminateThis','collectGarbage'}
shared={}
for lib,ns in libs.items():
    pool=set(n.lower() for n in ns)
    if lib=='obJector': pool|=set(n.lower() for n in libs.get('DisPlayer',[])); 
    used={}
    if lib=='obJector':
        for n,a in res.get('DisPlayer',{}).items(): used[a]=n
    out=collections.OrderedDict()
    for n in ns:
        if len(n)<10 or (lib=='jawbreaker' and n in BARE): continue
        if lib=='obJector' and n in res.get('DisPlayer',{}): out[n]=res['DisPlayer'][n]; continue
        for c in cands(n):
            if c in used or c.lower() in pool or c in BAD or (len(c)<2): continue
            used[c]=n; out[n]=c; break
        else: fail.append((lib,n))
    res[lib]=out
json.dump(res,open(sys.argv[1],'w'),ensure_ascii=False,indent=0)
print('fail',fail)
for lib,o in res.items(): print(lib, ' '.join(f'{n}={a}' for n,a in o.items()))
