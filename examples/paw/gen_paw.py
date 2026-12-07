# 원숭이 손 생성기 4 (세부) — 손 좌표 (손바닥 = +z · 손가락 = +y) 로 만든 뒤 TILT 만큼 기울임
#   메타볼: 손바닥 살집 · 손가락 마디 · 손금 / 마디 주름 = 음수 공 (표면을 찾아 그 위에 놓아 홈을 팜) · 사마귀 혹
import math, random
random.seed(5)
TILT=-38; OFF=[0.1,0.0,0]
L=[]
def T(p):
    a=math.radians(TILT); c,s=math.cos(a),math.sin(a)
    return [c*p[0]-s*p[1]+OFF[0], s*p[0]+c*p[1]+OFF[1], p[2]+OFF[2]]
def f(v): return "%.4f"%v
def nrm(d): n=math.sqrt(sum(t*t for t in d)); return [t/n for t in d]
def add(a,b,k=1): return [a[i]+b[i]*k for i in range(3)]
def rot_for(d):
    dx,dy,dz=nrm(d); return math.degrees(math.atan2(dz,dy)), math.degrees(math.asin(max(-1,min(1,-dx))))
def shape(kind,id,a,b,w,col,prm):
    a,b=T(a),T(b); d=[b[i]-a[i] for i in range(3)]; ln=math.sqrt(sum(t*t for t in d)); c=[(a[i]+b[i])/2 for i in range(3)]
    x,z=rot_for(d); h=ln+(w if kind=="capsule" else 0)
    L.append(f'    oje.setShape([{f(c[0])}, {f(c[1])}, {f(c[2])}], [{f(w)}, {f(h)}, {f(w*0.8)}], "{id}", "{kind}", {prm}, "{col}");')
    L.append(f'    oje.setRotation("{id}", [{f(x)}, 0, {f(z)}]);')
def field(B,p):
    s=0
    for b in B:
        d2=(p[0]-b[0])**2+(p[1]-b[1])**2+(p[2]-b[2])**2+1e-9
        s+= (b[3]**2/d2) if b[3]>0 else -(b[3]**2/d2)
    return s-1
def surf(B,o,d,tmax=0.6):
    # o 에서 d 쪽으로 가다 처음 밖으로 나가는 곳
    d=nrm(d); t=0
    while t<tmax and field(B,add(o,d,t))>0: t+=0.003
    return add(o,d,t)
def blob(id,B,res,col,zs=1.0):
    bs=[]
    for b in B:
        p=T(b[:3]); bs.append(f"[{f(p[0])}, {f(p[1])}, {f(p[2]/zs)}, {f(b[3])}]")
    L.append(f'    oje.setBlob([0, 0, 0], [1, 1, {zs}], "{id}", [{", ".join(bs)}], {res}, "{col}");')
def chain(pts,rads,sp=0.03):
    out=[]
    for k in range(len(pts)-1):
        a,b=pts[k],pts[k+1]; d=[b[i]-a[i] for i in range(3)]; ln=math.sqrt(sum(t*t for t in d)); n=max(1,int(ln/sp))
        for j in range(n):
            t=j/n; out.append(add(a,d,t)+[rads[k]+(rads[k+1]-rads[k])*t])
    out.append(list(pts[-1])+[rads[-1]]); return out
INK=[]
def ink(pts,w,col,zs=1.0):
    pts=[[q[0],q[1],q[2]*zs] for q in pts]
    for k in range(len(pts)-1):
        shape("capsule",f"K{len(INK)}",pts[k],pts[k+1],w,col,"[5, 0.5]"); INK.append(1)
def groove(B,line,o_dir,r,depth=-0.05,step=0.018,wob=0.004,zs=None):
    # line = 손 좌표 점들 (x, y) → 표면 위 (o_dir 쪽) 에 음수 공 사슬 · zs 를 주면 홈 바닥에 어두운 선
    G=[]; S=[]
    for k in range(len(line)-1):
        a,b=line[k],line[k+1]; n=max(1,int(math.dist(a,b)/step))
        for j in range(n+(k==len(line)-2)):
            t=j/n; x=a[0]+(b[0]-a[0])*t; y=a[1]+(b[1]-a[1])*t
            p=surf(B,[x,y,0],o_dir); G.append(add(p,o_dir,r*depth+random.uniform(-wob,wob))+[-r*random.uniform(0.85,1.1)])
            S.append(add(p,o_dir,-r*0.05))
    if zs: ink(S[::2]+([S[-1]] if len(S)%2==0 else []),max(0.006,r*0.45),"#2a1d12",zs)
    return G
def bumps(B,n,area,o_dir,r0,r1):
    G=[]
    for _ in range(n):
        x=random.uniform(*area[0]); y=random.uniform(*area[1]); p=surf(B,[x,y,0],o_dir)
        if field(B,[x,y,0])<=0: continue
        r=random.uniform(r0,r1); G.append(add(p,o_dir,-r*0.55)+[r])
    return G
ZS=0.62
# ── 손바닥 ── (z 는 blob 좌표 · 나중에 ZS 배)
P=[]
for y in [-0.14,-0.03,0.08,0.19,0.3]:
    k=0.8+0.2*(y+0.14)/0.44
    for x in [-0.2,-0.1,0,0.1,0.2]:
        if y<-0.1 and abs(x)>0.15: continue
        if abs(x)>0.15 and (y>0.25 or y<-0.1): continue
        P.append([x*k,y,0,0.053])
P+=[[0,-0.25,0,0.06],[-0.03,-0.33,0,0.05]]                                  # 손목 쪽
P+=[[-0.19,-0.08,0.07,0.05],[-0.22,0.02,0.06,0.045],[-0.15,-0.15,0.06,0.04]]  # 엄지 두덩
P+=[[0.18,-0.02,0.06,0.042],[0.2,0.1,0.05,0.04],[0.17,-0.12,0.05,0.036]]     # 새끼 두덩
for x in [-0.22,-0.075,0.075,0.21]: P.append([x,0.33,0.06,0.036])          # 손가락 뿌리 살
for x in [-0.22,-0.075,0.075,0.21]: P.append([x*0.9,0.12,-0.07,0.026])       # 손등 뼈 (뒤)
up=[0,0,1]
G =groove(P,[(0.27,0.24),(0.15,0.27),(0.02,0.27),(-0.1,0.31),(-0.16,0.36)],up,0.026,zs=ZS)   # 위 손금
G+=groove(P,[(-0.26,0.17),(-0.12,0.15),(0.03,0.12),(0.16,0.06)],up,0.02)               # 가운데 손금
G+=groove(P,[(-0.22,0.2),(-0.14,0.1),(-0.11,-0.02),(-0.1,-0.14),(-0.06,-0.26)],up,0.022) # 엄지 둘레
G+=groove(P,[(0.02,-0.28),(0.03,-0.1),(0.04,0.08)],up,0.018,0.0,zs=ZS)                       # 세로 잔금
G+=groove(P,[(-0.12,-0.3),(0.06,-0.31)],up,0.02,0.0,zs=ZS)                                  # 손목 주름
for _ in range(6):                                                                     # 잔주름
    x=random.uniform(-0.18,0.18); y=random.uniform(-0.2,0.28); a=random.uniform(0,math.pi); l=random.uniform(0.04,0.09)
    G+=groove(P,[(x,y),(x+math.cos(a)*l,y+math.sin(a)*l)],up,0.012,0.0,zs=ZS)
Bm=bumps(P,22,((-0.2,0.2),(-0.25,0.3)),up,0.008,0.015)
blob("palm",P+G+Bm,96,"#5e4a33",ZS)
# ── 손가락 ── 뿌리 · 벌림 · 마디 길이 · 굽힘 (앞 +z 로 누적) · 굵기
F=[("I",-0.23,0.4,15,[0.34,0.24,0.19],[10,26,30],0.03),
   ("M",-0.075,0.45,4,[0.39,0.27,0.21],[8,24,30],0.031),
   ("R",0.075,0.43,-8,[0.36,0.25,0.2],[12,30,34],0.03),
   ("Q",0.22,0.35,-21,[0.29,0.2,0.17],[18,34,34],0.026)]
COL=["#5a4630","#544129","#5d4931","#503e2a"]
def finger(nm,x0,y0,sp,ls,cu,w,col,z0=0.0,thumb=None):
    s=math.radians(sp); p=[x0,y0,z0]; c=0; pts=[p]; rad=[w*1.2]; joints=[]; dirs=[]
    for k in range(len(ls)):
        if thumb: d=nrm(thumb[k])
        else:
            c+=math.radians(cu[k]); d=[-math.sin(s)*math.cos(c),math.cos(s)*math.cos(c),math.sin(c)]
        mid=add(p,d,ls[k]*0.5); q=add(p,d,ls[k])
        last=k==len(ls)-1
        pts+=[mid,q]; rad+=[w*(0.86-0.06*k), w*0.7 if last else w*(1.18-0.08*k)]
        joints.append((q,d)); dirs.append(d); p=q
    B=chain(pts,rad)
    # 손가락 배 (앞) 살 · 마디 혹 (뒤)
    for k,(q,d) in enumerate(joints):
        prev=pts[2*k]; mid=pts[2*k+1]
        front=nrm([d[1]*0-d[2]*0, 0, 1]); 
        B.append(add(mid,[0,0,1],w*0.9)+[w*0.55])                     # 손가락 배
        if k<len(joints)-1: B.append(add(q,[0,0,-1],w*0.9)+[w*0.8]); B.append(add(q,[0,0,0.0],0)+[w*0.55])   # 마디 뒤 혹
    # 주름: 마디마다 앞쪽 가로 홈 2~3 줄 · 뒤쪽 동그란 주름
    G=[]
    for k,(q,d) in enumerate(joints[:-1]):
        side=nrm([d[1],-d[0],0])
        for off in (-0.022,0.0,0.022)[: (3 if k==0 else 2)]:
            cc=add(q,d,off)
            ln=[(cc[0]+side[0]*w*1.6, cc[1]+side[1]*w*1.6),(cc[0]-side[0]*w*1.6, cc[1]-side[1]*w*1.6)]
            row=[]
            for t in range(9):
                u=t/8; x=ln[0][0]+(ln[1][0]-ln[0][0])*u; y=ln[0][1]+(ln[1][1]-ln[0][1])*u
                zc=cc[2]; o=[x,y,zc]; pz=surf(B,o,[0,0,1],0.2)
                G.append(add(pz,[0,0,1],-0.001)+[-0.013]); row.append(add(pz,[0,0,1],-0.004))
                pb=surf(B,o,[0,0,-1],0.2); G.append(add(pb,[0,0,-1],-0.001)+[-0.011])
            row=[q for q in row if abs(q[2]-cc[2])<0.2]
            if len(row)>2: ink(row[1:-1:2],0.006,"#2a1d12")
    # 마디 사이 잔주름 · 사마귀
    for k in range(len(joints)):
        a=pts[2*k]; b=pts[2*k+2]
        for _ in range(4):
            u=random.uniform(0.25,0.75); cc=add(a,[b[i]-a[i] for i in range(3)],u)
            pz=surf(B,cc,[0,0,1],0.2); G.append(add(pz,[0,0,1],0.0)+[-0.009])
        if random.random()<0.6:
            u=random.uniform(0.2,0.8); cc=add(a,[b[i]-a[i] for i in range(3)],u); dd=nrm([random.uniform(-1,1),0,random.uniform(-1,1)])
            pz=surf(B,cc,dd,0.2); G.append(add(pz,dd,-0.004)+[0.011])
    blob("F"+nm,B+G,80,col)
    # 손톱: 손톱 바닥 (끝 마디 뒤) + 휜 발톱 (원뿔 셋 · 점점 앞으로 굽음)
    q,d=joints[-1]
    bed=add(q,d,-0.05); bed=add(bed,[0,0,-1],w*0.35)
    # 발톱 = 메타볼 사슬 (뿌리 굵고 끝 뾰족 · 손바닥 쪽으로 휨)
    p=add(q,d,-0.045); p=add(p,[0,0,-1],w*0.25); cdir=d[:]; cp=[p]; cr=[0.0105]
    for k in range(9):
        cdir=nrm(add(cdir,[0,0,1],0.13)); p=add(p,cdir,0.026); cp.append(p); cr.append(0.0105*(1-(k+1)/9.5)**0.7+0.0015)
    blob("N"+nm,chain(cp,cr,0.009),56,"#241a10")
for (nm,x0,y0,sp,ls,cu,w),col in zip(F,COL): finger(nm,x0,y0,sp,ls,cu,w,col)
finger("T",-0.25,-0.02,0,[0.24,0.2],None,0.031,"#58452f",z0=0.05,thumb=[(-0.75,0.55,0.38),(-0.35,0.8,0.55)])
# ── 팔목 ── + 털 (꺾인 두 마디 가닥 · 손목 가장자리에 몰림)
A=chain([[0,-0.22,-0.01],[0,-0.6,-0.01],[0,-1.5,-0.01]],[0.044,0.042,0.05])
A+=[[0.0,-0.4,0.06,0.03],[-0.05,-0.75,-0.07,0.03]]
blob("arm",A,64,"#3f3024")
HC=["#21180f","#2b2016","#35281b","#3f3021","#4b3a27","#57442d"]
for i in range(520):
    a=random.uniform(0,2*math.pi); t=random.random()**1.5; y=-0.18-1.3*t
    if t<0.08 and random.random()<0.5: y=-0.2+random.uniform(0,0.12)
    r=0.19+0.015*t; base=[r*math.sin(a),y,r*math.cos(a)*0.82]
    out=[math.sin(a),0,math.cos(a)*0.85]; d1=nrm(add(out,[0,-1.1,0],1)); d1=nrm(add(d1,[random.uniform(-0.4,0.4),random.uniform(-0.2,0.2),random.uniform(-0.4,0.4)]))
    ln=random.uniform(0.07,0.16)*(0.9+0.7*t); m=add(base,d1,ln*0.55)
    d2=nrm(add(d1,[0,-0.7,0],1)); e=add(m,d2,ln*0.55)
    w=random.uniform(0.012,0.024); col=random.choice(HC)
    shape("cone",f"H{i}a",base,m,w,col,"[5]") if False else None
    shape("capsule",f"H{i}a",base,m,w,col,"[5, 0.5]"); shape("cone",f"H{i}b",add(m,d1,-0.004),e,w*0.9,col,"[5]")
# 손등 · 손가락 위 짧은 털 (뒤쪽)
for i in range(80):
    x=random.uniform(-0.22,0.22); y=random.uniform(-0.2,0.32); p=surf(P,[x,y,0],[0,0,-1]); p[2]*=ZS
    d=nrm([random.uniform(-0.3,0.3),-1,-0.6]); shape("cone",f"G{i}",p,add(p,d,random.uniform(0.05,0.09)),0.012,random.choice(HC),"[4]")
print("\n".join(L))
