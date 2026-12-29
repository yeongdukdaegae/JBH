import re,json,sys
import glob,collections,os
ROOT=os.path.join(os.path.dirname(os.path.abspath(__file__)),'..')
def load_specs():
    src=''.join(open(f,encoding='utf-8').read() for f in sorted(glob.glob(ROOT+'/runtime/src/check/c0*.c')))
    T={}
    for m in re.finditer(r'static const Spec (\w+)\[\]\s*=\s*\{(.*?)\{NULL\}',src,re.S):
        L=collections.defaultdict(list)
        for e in re.finditer(r'\{"([^"]+)",\s*(\d+)\s*(?:,\s*\{([^}]*)\})?\}',m.group(2)):
            ts=[t.strip() for t in (e.group(3) or '').split(',') if t.strip() and t.strip()!='0']
            L[e.group(1)].append(ts[:int(e.group(2))])
        T[m.group(1)]=dict(L)
    return T
SP=load_specs()
LIBT={'DisPlayer':['DIS_FUNCS'],'obJector':['OJE_FUNCS','DIS_FUNCS'],'Canvas':['CAN_FUNCS'],'Magellan':['MAG_FUNCS'],'soundMaster':['SND_FUNCS'],'SeongBin':['CAM_FUNCS'],'YunMint':['YUN_FUNCS'],'jook':['BOX_FUNCS'],'colliders':['COL_FUNCS'],'jawbreaker':['BUILTINS'],'Zerver':['ZER_FUNCS'],'Locmitt':['LM_FUNCS'],'PageJaw':['PJ_FUNCS'],'Store':['STORE_FUNCS'],'Neuron':['NN_FUNCS'],'NeuronPlus':['NUP_FUNCS'],'NeuronPP':['NPP_FUNCS'],'advMath':['ADV_FUNCS'],'Graphite':['GPH_FUNCS'],'optix':['OPX_FUNCS','OPX_BM1'],'Terra':['TRA_FUNCS'],'Fluwery':['FLW_FUNCS'],'GLManager':['GLM_FUNCS'],'SteamFunk':['SFK_FUNCS3','SFK_FUNCS2'],'wakppuBall':['WAK_FUNCS3','WAK_FUNCS2'],'KefRame':['KEF_FUNCS3','KEF_FUNCS2']}
TN={'I_':'int','F_':'float','S_':'string','B_':'bit','C_':'color','L_':'list','A_':'any','J_':'json','CP':'compound','M12':'mat12','M13':'mat13'}
TW=r'(?:int|float|double|string|bit|color|colour|list|json|compound|any|matrix|mat12|mat13|bool)'
def split_top(s):
    out=[];d=0;cur=''
    for ch in s:
        if ch in '[({':d+=1
        if ch in '])}':d-=1
        if ch==',' and d==0: out.append(cur);cur=''
        else: cur+=ch
    if cur.strip(): out.append(cur)
    return [x.strip() for x in out]
def first_paren(s):
    if not s.startswith('('): return None
    d=0
    for i,ch in enumerate(s):
        if ch=='(':d+=1
        elif ch==')':
            d-=1
            if d==0: return s[1:i], s[i+1:]
    return None
def camel(words):
    w=[x for x in words if x]
    if not w: return ''
    r=w[0][0].lower()+w[0][1:]
    for x in w[1:]: r+=x[0].upper()+x[1:]
    return r
KO={'이름':'name','변수':'variable','모음':'collection','값':'value','키':'key','연결번호':'conn','색':'color','경로':'path','요청번호':'request','글':'text','글자':'text','머리':'headers','또는':'or','타이머':'timer','주소':'address','번호':'number','메시지':'message','인자':'arg','알림':'event','함수':'func','포트':'port','시작':'start','개수':'count','짧은 쪽':'shortSide','원본':'source','새':'new','속도':'speed','가로':'width','세로':'height','너비':'width','높이':'height','줄':'line','부모':'parent','명령':'command','인증서':'cert','비밀번호':'password','최대 바이트':'maxBytes','초당':'perSec','폴더':'folder','상태':'status','머리 이름':'headerName','방법':'method','본문':'body','최대 인원':'maxPlayers','일련번호':'serial','코드':'code','답신 코드':'replyCode','타일맵':'tilemap','탄성':'bounce','중력':'gravity','스피커':'speaker','제목':'title','그림':'image','탭 제목':'tabTitle','배경':'background'}
def nm(tok):
    t=tok.strip().strip('"').strip()
    for k in sorted(KO,key=len,reverse=True): t=t.replace(k,' '+KO[k]+' ')
    t=re.sub(r'\.(ttf|png|obj|wav|mp3|json|jb|jbl|txt)$','',t)
    t=re.sub(r'^'+TW+r'\b\s*','',t)
    t=t.split('=')[0]
    w=re.findall(r'[A-Za-z][A-Za-z0-9]*',t)
    return camel(w)
MATHF={'sin','cos','tan','asin','acos','atan','atan2','sinRad','cosRad','tanRad','asinRad','acosRad','atanRad','atan2Rad','sqrt','pow','ln','log10','abs','floor','ceil','round','digits','min','max','random'}
CUR=['']
def guess(tok):
    t=tok.strip()
    if CUR[0] in MATHF: return 'float'
    n=nm(t)
    if n in('s','t','old','new','sep','text','name','path','key','id','code','url','kind','axis','ease','part','obj','expr','message','collection'): return 'string'
    if n in('from','n','count','conn','number','request','port','line'): return 'int'
    if re.match(r'is[A-Z]',n): return 'bit'
    if re.search(r'Ms$',n) or n=='ms': return 'int'
    if re.search(r'(?i)angle|strength|radius|force|speed|scale|hours|amount',n): return 'float'
    if n in('true','false','on'): return 'bit'

    m=re.match(TW+r'\b',t)
    if m: return {'double':'float','colour':'color','bool':'bit','matrix':'mat'}.get(m.group(0),m.group(0))
    if t.startswith('"#') or re.search(r'\bcolou?r\b|#',t): return 'color'
    if t.startswith('"'): return 'string'
    if t.startswith('['): return 'mat'
    if re.search(r'\bms\b|count|times|index|\bn\b',t): return 'int'
    return 'any'
FB={'int':'n','float':'value','string':'text','bit':'on','color':'color','list':'items','json':'data','compound':'value','any':'value'}
def vec(tok,ty,k):
    inner=split_top(tok.strip()[1:-1]) if tok.strip().startswith('[') else []
    names=[REN.get(nm(x),nm(x)) if nm(x) in('w','h','d','r') else nm(x) for x in inner]
    if len(inner)!=k or not all(names):
        base=nm(tok) if not tok.strip().startswith('[') else (names[0] if len(names)==1 else '')
        base=base or ('size' if VN[0]>0 else 'pos'); names=[base+a for a in 'XYZ'[:k]]
    elif all(len(n)==1 and n in 'xyz' for n in names):
        lb=CUR[0]; base='pos'
        if 'Velocity' in lb: base='vel'
        elif lb=='push': base='force'
        elif 'Spin' in lb: base='spin'
        elif lb.startswith('rotate'): base='rot'
        elif VN[0]>0: base='size'
        names=[base+n.upper() for n in names]
    VN[0]+=1
    return '['+', '.join('float.'+n for n in names)+']'
REN={'r':'radius','w':'width','h':'height','d':'depth','m':'mass','rough':'roughness','str':'strength','rad':'radius','tex':'texture','img':'image','dist':'distance','rep':'repeat','mat':'material','e':'bounce','f':'force','k':'amount','v':'value','s':'text','t':'text2'}
VN=[0]
def typed(toks,types):
    out=[];seen={};VN[0]=0
    for i,tok in enumerate(toks):
        ty=TN.get(types[i],types[i].lower()) if types and i<len(types) else guess(tok)
        if ty in('mat12','mat13') or (ty=='mat' and tok.strip().startswith('[')):
            k=3 if ty=='mat13' else 2 if ty=='mat12' else len(split_top(tok.strip()[1:-1]))
            out.append(vec(tok,ty,k)); continue
        if ty=='mat': ty='matrix'
        n=nm(tok) or FB.get(ty,'value')
        if CUR[0] not in MATHF:
            if n=='f': n='gravity' if CUR[0]=='setGravity' else 'friction' if 'Friction' in CUR[0] else 'force'
            n=REN.get(n,n)
        if n in seen: seen[n]+=1; n=n+str(seen[n])
        else: seen[n]=1
        out.append(ty+'.'+n)
    return out
def spec(lib,name,cnt):
    cands=[]
    for t in LIBT.get(lib,[]):
        cands+=SP.get(t,{}).get(name,[])
    for c in cands:
        if len(c)==cnt: return c
    return None
OVR={('Zerver','ping'):'(string.name[, int.conn])',('soundMaster','break'):'(string.speaker, bit.now)',('jook','groupizeObj'):'(string.id, string.id2, …)',
 ('KefRame','setBone'):'(string.parent, string.child[, float.strength])',
 ('optix','setSpark'):'([float.posX, float.posY, float.posZ][, [float.dirX, float.dirY, float.dirZ], float.angle], color.color, float.radius, float.strength, int.inMs, int.outMs)',
 ('jawbreaker','setCoreShare'):'([int.share, …])',
 ('SteamFunk','density'):'(string.id, [float.posX, float.posY, float.posZ])',
 ('obJector','setPolyPanel'):'([float.x1, float.y1], [float.x2, float.y2], [float.x3, float.y3], string.id, color.color)'}
OVR.update({('DisPlayer','setFog'):'([float.posX, float.posY] | string.followId, [float.dirX, float.dirY], float.angle, color.colour, float.radius, float.density, int.intervalMs, int.lifeMs, string.id)',
 ('obJector','setFog'):'([float.posX, float.posY, float.posZ] | string.followId, [float.dirX, float.dirY, float.dirZ], float.angle, color.colour, float.radius, float.density, int.intervalMs, int.lifeMs, string.id)'})
OVR.update({('DisPlayer','setBright'):'(float.bright)',
 ('DisPlayer','setContrast'):'(float.contrast)',
 ('DisPlayer','setSaturation'):'(float.saturation)',
 ('DisPlayer','setWarmth'):'(float.warmth)',
 ('DisPlayer','setGamma'):'(float.gamma)',
 ('DisPlayer','setTint'):'(color.tint, float.amount)',
 ('DisPlayer','setVignette'):'(float.amount, float.start)',
 ('DisPlayer','setObjAlpha'):'(string.id, int.alpha)',
 ('obJector','setBright'):'(float.bright)',
 ('obJector','setContrast'):'(float.contrast)',
 ('obJector','setSaturation'):'(float.saturation)',
 ('obJector','setWarmth'):'(float.warmth)',
 ('obJector','setGamma'):'(float.gamma)',
 ('obJector','setTint'):'(color.tint, float.amount)',
 ('obJector','setVignette'):'(float.amount, float.start)',
 ('obJector','setObjAlpha'):'(string.id, int.alpha)',
 ('obJector','setPanel'):'([float.x1, float.y1, float.z1], [float.x2, float.y2, float.z2], string.id, color.color)',
 ('obJector','setAmbient'):'(float.ambient)',
 ('optix','setRealTransRate'):'(float.rate)',
 ('optix','setObjRefract'):'(string.id, float.ior)',
 ('Zerver','banIp'):'(string.name, string.ipOrConn)',
 ('Zerver','banId'):'(string.name, string.idOrConn)',
 ('Zerver','receiveFor'):'(string.name, string.keyOrList)',
 ('Zerver','handle'):'(string.name, string.keyOrList, string.func)',
 ('Zerver','getHeader'):'(compound.headers, string.name)',
 ('Zerver','getCookie'):'(compound.headers, string.name)'})
OVR.update({('optix','setLight'):'([float.posX, float.posY, float.posZ], float.strength, color.color[, [float.dirX, float.dirY, float.dirZ] or string.id, float.angle])',
 ('optix','setRefraction'):'(bit.on, string.id)',('optix','setBlendMode'):'(int.mode[, string.id])',('Terra','caveTunnel'):'(string.id, [[float.x, float.y, float.z], …], float.radius, float.roughness)',
 ('Terra','saveCave'):'(string.id, string.file, [float.loX, float.loY, float.loZ], [float.hiX, float.hiY, float.hiZ])',('Terra','dropCave'):'(string.id, [float.loX, float.loY, float.loZ], [float.hiX, float.hiY, float.hiZ])'})
OVR.update({('DisPlayer','nudgeObj'):'(string.id, [bit.left, bit.up], float.xGap, float.yGap)',('obJector','nudgeObj'):'(string.id, [bit.left, bit.up], float.xGap, float.yGap)',
 ('DisPlayer','setFogWind'):'([float.windX, float.windY])',('obJector','setFogWind'):'([float.windX, float.windY, float.windZ])'})
for lib in ('colliders','jook'): OVR[(lib,'setMaterial')]='(string.material, float.friction, float.density, float.bounce)'
OVR[('obJector','setCamera')]='([float.posX, float.posY, float.posZ], [float.lookX, float.lookY, float.lookZ])'
OVR_SIG={('KefRame','setPointMovement',6):'(string.part, [string.p1, string.p2], int.mode, [float.startX, float.startY, float.startZ], [float.endX, float.endY, float.endZ], int.ease)',
 ('KefRame','setPointMovement',7):'(string.part, [string.p1, string.p2], int.mode, string.axis, float.angle, bit.isRadian, int.ease)',('obJector','setLight',2):'([float.posX, float.posY, float.posZ], float.strength)',('obJector','setShape',6):'([float.posX, float.posY, float.posZ], [float.sizeX, float.sizeY, float.sizeZ], string.id, string.shape, any.values, color.color)',('SteamFunk','setWind',6):'([float.x1, float.y1, float.z1], [float.x2, float.y2, float.z2], [float.dirX, float.dirY, float.dirZ], float.strength, int.ms, bit.pass)'}
OVR_SN={('KefRame','setPointMovement',6):OVR_SIG[('KefRame','setPointMovement',6)],('KefRame','setPointMovement',7):OVR_SIG[('KefRame','setPointMovement',7)],
 ('obJector','rotateObj',3):'(string.id, [float.rotX, float.rotY, float.rotZ], int.ms)',('obJector','rotateObj',4):'(string.id, string.axis, float.angle, int.ease)',
 ('DisPlayer','setObjPlg',5):'([float.x1, float.y1], [float.x2, float.y2], [float.x3, float.y3], string.id, color.color)',('obJector','setObjPlg',5):'([float.x1, float.y1], [float.x2, float.y2], [float.x3, float.y3], string.id, color.color)'}
def snargs(sn):
    m=re.match(r'^[^(]*\((.*)\)',sn or '',re.S)
    return len(split_top(m.group(1))) if m and m.group(1).strip() else 0
def conv(lib,label,en_detail,detail,sn=''):
    CUR[0]=label
    p=first_paren(en_detail); q=first_paren(detail)
    if (lib,label,snargs(sn)) in OVR_SN and q: return OVR_SN[(lib,label,snargs(sn))]+q[1],'spec'
    if (lib,label) in OVR and q: return OVR[(lib,label)]+q[1],'spec'
    if not p or not q: return detail,None
    inner,_=p
    toks=split_top(inner)
    if (lib,label,len(toks)) in OVR_SIG: return OVR_SIG[(lib,label,len(toks))]+q[1],'spec'
    if not toks: return detail,None
    if all(re.match(r'^\w+\.\w',t) for t in toks): return detail,None
    sp=spec(lib,label,len(toks))
    new='('+', '.join(typed(toks,sp))+')'+q[1]
    return new,('spec' if sp else 'guess')
def lite_json():
    out={}
    for l in open(ROOT+'/editor/native/ac-en.txt',encoding='utf-8').read().split('\n'):
        f=l.split('\t')
        if len(f)<6 or f[2] not in('func','builtin'): continue
        p=first_paren(f[3])
        if p: out.setdefault(f[0],{}).setdefault(f[1],[]).append('('+p[0]+')')
    return out
if __name__=='__main__':
    """ 자동완성 서명을 '형식.이름' 꼴로: python3 tools/acsig.py [write]
        새 명령 줄 (ac-*.txt) 을 넣은 뒤 다시 돌리면 그 줄만 바뀜 (이미 형식.이름 인 줄은 그대로)
        write 와 함께 Lite (lite/src/jb.html) 의 AC_TSIG 도 다시 씀 · 그 뒤 tools/acex.py write 로 예시 값을 다시 붙임 """
    L={k:open(ROOT+f'/editor/native/ac-{k}.txt',encoding='utf-8').read().split('\n') for k in ['ko','en','ja','zh-CN','zh-TW']}
    for k in L:   # 다섯 파일은 줄이 나란해야 함 (한 언어만 늘어난 채 돌리면 값이 밀림)
        if [l.split('\t')[:3] for l in L[k]]!=[l.split('\t')[:3] for l in L['en']]: sys.exit(f'✖ ac-{k}.txt 와 ac-en.txt 의 줄 (라이브러리 · 이름 · 종류) 이 다릅니다 — 다섯 언어에 같은 줄을 넣고 다시 돌리세요')
    en=L['en']; st={'spec':0,'guess':0}; out={k:[] for k in L}
    for i,l in enumerate(en):
        f=l.split('\t')
        if len(f)<6 or f[2] not in('func','builtin'):
            for k in L: out[k].append(L[k][i])
            continue
        for k in L:
            g=L[k][i].split('\t')
            if len(g)<4: out[k].append(L[k][i]); continue
            nd,how=conv(f[0],f[1],f[3],g[3],f[4])
            if how and k=='en': st[how]+=1; print(how, f[0], f[1], nd)
            g[3]=nd; out[k].append('\t'.join(g))
    if len(sys.argv)>1:
        for k in L: open(ROOT+f'/editor/native/ac-{k}.txt','w',encoding='utf-8').write('\n'.join(out[k]))
        h=ROOT+'/lite/src/jb.html'; t=open(h,encoding='utf-8').read()
        line='const AC_TSIG='+json.dumps(lite_json(),ensure_ascii=False,separators=(',',':'))+';   // (0.10.2) tools/acsig.py 가 씀 — 자동완성 서명 (형식.이름)'
        t=re.sub(r'const AC_TSIG=.*\n',lambda m:line+'\n',t,count=1) if 'const AC_TSIG=' in t else t.replace('function acMembers(lib,after,ext,idx){',line+'\nfunction acMembers(lib,after,ext,idx){',1)
        open(h,'w',encoding='utf-8').write(t)
