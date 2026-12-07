# 원숭이 손 2 (0.9.8 부드러운 모델링) — 손 전체 = 이어진 그물 하나 (oje.setSurface 상자 모델링) → oje.setSmooth 세분화
#   손바닥 · 손가락 살집 · 마디 혹 = oje.setFaceCurve (면을 이징 곡선으로 부풀림 · 음수 = 주름 홈)
#   손 좌표: 손바닥 = +z · 손가락 = +y → TILT 만큼 기울여 씀 · python3 gen_paw2.py > main.jb
import math, random
random.seed(11)
TILT=-34; OFF=[0.05,0.02,0]
def T(p):
    a=math.radians(TILT); c,s=math.cos(a),math.sin(a)
    return [c*p[0]-s*p[1]+OFF[0], s*p[0]+c*p[1]+OFF[1], p[2]+OFF[2]]
def f(v): return "%.4f"%v
def nrm(d): n=math.sqrt(sum(t*t for t in d)) or 1; return [t/n for t in d]
def add(a,b,k=1): return [a[i]+b[i]*k for i in range(3)]
def sub(a,b): return [a[i]-b[i] for i in range(3)]
def cross(a,b): return [a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]]
def dot(a,b): return sum(a[i]*b[i] for i in range(3))
V=[]; FC=[]   # 꼭짓점 · 면 (번호 0 부터 · 나중에 1 부터)
def vtx(p): V.append(list(p)); return len(V)-1
def face(ix, inside):   # inside = 그물 안쪽의 점 → 바깥에서 볼 때 시계 반대로 맞춤
    P=[V[i] for i in ix]; n=[0,0,0]
    for k in range(len(P)):
        a,b=P[k],P[(k+1)%len(P)]; n[0]+=(a[1]-b[1])*(a[2]+b[2]); n[1]+=(a[2]-b[2])*(a[0]+b[0]); n[2]+=(a[0]-b[0])*(a[1]+b[1])
    c=[sum(p[i] for p in P)/len(P) for i in range(3)]
    if dot(n,sub(c,inside))<0: ix=ix[::-1]
    FC.append(list(ix)); return len(FC)
def band(r0,r1,c0,c1,skip=()):   # 고리 둘 사이 사각형 (skip = 건너뛸 변 번호 · 엄지 뿌리)
    out=[]; n=len(r0)
    for k in range(n):
        if k in skip: out.append(None); continue
        k2=(k+1)%n; out.append(face([r0[k],r0[k2],r1[k2],r1[k]],[(c0[i]+c1[i])/2 for i in range(3)]))
    return out
# ── 손바닥 + 팔: 고리 10 점 (앞 f0..f4 · 뒤 b4..b0) ──
XS=[-0.27,-0.135,0.0,0.135,0.27]
def palm_ring(y,wk,zf,zb,bulge=0.0):
    pts=[]
    for i,x in enumerate(XS): pts.append([x*wk,y+0.02*(1-(x/0.27)**2)*(y>0.2),zf+bulge*(1-(x/0.27)**2)])
    for i,x in reversed(list(enumerate(XS))): pts.append([x*wk*0.96,y,zb-0.015*(1-(x/0.27)**2)])
    return pts
def arm_ring(y,rx,rz):
    return [[rx*math.cos(math.pi-math.radians(18+36*k)), y, rz*math.sin(math.pi-math.radians(18+36*k))] for k in range(10)]
RINGS=[(arm_ring(-1.6,0.17,0.14),[0,-1.6,0]),(arm_ring(-1.15,0.16,0.13),[0,-1.15,0]),(arm_ring(-0.7,0.15,0.12),[0,-0.7,0]),(arm_ring(-0.42,0.15,0.105),[0,-0.42,0]),
       (palm_ring(-0.28,0.78,0.06,-0.055),[0,-0.28,0]),(palm_ring(-0.13,0.95,0.085,-0.06,0.01),[0,-0.13,0]),(palm_ring(0.03,1.0,0.085,-0.06,0.012),[0,0.03,0]),
       (palm_ring(0.18,1.0,0.075,-0.058),[0,0.18,0]),(palm_ring(0.31,0.98,0.055,-0.05),[0,0.31,0])]
RI=[[vtx(p) for p in r] for r,_ in RINGS]
PALMF={}   # (고리, 변) → 면 번호
for j in range(len(RI)-1):
    sk=(4,) if j==5 else ()     # 엄지 자리: 고리 5 ~ 6 사이 x0 쪽 옆면 (변 9 = b0 → f0)
    sk=(9,) if j==5 else ()
    fs=band(RI[j],RI[j+1],RINGS[j][1],RINGS[j+1][1],sk)
    for k,fi in enumerate(fs): PALMF[(j,k)]=fi
face(RI[0][::-1],[0,-1.4,0])   # 팔 끝 뚜껑
# ── 손가락: 고리 4 점 (앞왼 · 앞오 · 뒤오 · 뒤왼) — 뿌리 = 손바닥 맨 위 고리의 사각형 ──
top=RI[-1]
FING=[("I",0,12,[0.24,0.17,0.14],[22,40,42],0.05,0.038),
      ("M",1,3,[0.27,0.19,0.15],[18,38,42],0.053,0.04),
      ("R",2,-7,[0.255,0.18,0.145],[22,42,44],0.051,0.039),
      ("Q",3,-18,[0.2,0.145,0.125],[28,46,44],0.044,0.034)]
TIPS=[]; JF=[]   # 손가락 끝 (자리 · 방향 · 뒤쪽) · 마디 면 (앞 · 뒤)
def finger(root,root_c,sp,ls,cu,w,t,d0=None,n0=None,s0=None):
    if d0 is None:
        s=math.radians(sp); d0=[-math.sin(s),math.cos(s),0]; n0=[0,0,1]; s0=[math.cos(s),math.sin(s),0]
    prev=root; prevc=root_c; c=0.0; p=list(root_c); joints=[]
    def frame(c):
        d=[d0[i]*math.cos(c)+n0[i]*math.sin(c) for i in range(3)]; n=[n0[i]*math.cos(c)-d0[i]*math.sin(c) for i in range(3)]; return d,n
    def ring(center,ww,tt,c):
        d,n=frame(c); ss=s0
        r=[vtx(add(add(center,ss,-ww),n,tt)),vtx(add(add(center,ss,ww),n,tt)),vtx(add(add(center,ss,ww),n,-tt*1.05)),vtx(add(add(center,ss,-ww),n,-tt*1.05))]
        return r
    for k,L in enumerate(ls):
        c0=c; c+=math.radians(cu[k]); cm=(c0+c)/2 if k else c
        d,n=frame(c); wk=w*(1-0.1*k); tk=t*(1-0.08*k)
        seq=[(0.12,1.0 if k else 0.92,c0 if k else cm),(0.5,1.12,c),(0.86,1.0,c)]
        for u,sc,cc in seq:
            dd,_=frame(cc); q=add(p,dd,L*u) if u!=0.12 else add(p,frame(c)[0],L*u)
            r=ring(q,wk*sc,tk*sc,cc); fs=band(prev,r,prevc,q); prev=r; prevc=q
            if u==0.5: JF.append(("pad",fs))
        p=add(p,d,L)
        if k<len(ls)-1:   # 마디 고리 (조금 가늘게 · 앞 = 주름 · 뒤 = 혹)
            cj=c+math.radians(cu[k+1])/2; r=ring(p,wk*0.9,tk*0.95,cj); fs=band(prev,r,prevc,p); prev=r; prevc=p; JF.append(("joint",fs))
    d,n=frame(c); tip=add(p,d,0.02); r=ring(tip,w*0.55,t*0.6,c); band(prev,r,prevc,tip)
    face(r,add(tip,d,-0.03)); TIPS.append((p,d,n))
for nm,i,sp,ls,cu,w,t in FING:
    root=[top[i],top[i+1],top[9-(i+1)],top[9-i]]; rc=[sum(V[q][a] for q in root)/4 for a in range(3)]
    finger(root,rc,sp,ls,cu,w,t)
# 엄지: 고리 5 · 6 의 x0 쪽 옆면에서 앞 · 바깥 · 위로
r5,r6=RI[5],RI[6]; root=[r5[0],r6[0],r6[9],r5[9]]   # 앞아래 · 앞위 · 뒤위 · 뒤아래
rc=[sum(V[q][a] for q in root)/4 for a in range(3)]
d0=nrm([-0.8,0.45,0.55]); s0=nrm(cross([0,0,1],d0)); s0=[0,1,0]; n0=nrm(cross(d0,s0)) if False else None
# 엄지 틀: 뿌리 꼭짓점 차례 (앞아래 = -s+n …) 에 맞춰 s = 위 (y) · n = 앞 (z) 을 d 에 수직으로
up=[0,1,0]; n0=nrm(sub([0,0,1],[d0[i]*dot([0,0,1],d0) for i in range(3)])); s0=nrm(cross(n0,d0))
if dot(s0,up)<0: s0=[-v for v in s0]
finger(root,rc,0,[0.2,0.17],[16,28],0.05,0.04,d0=d0,n0=n0,s0=s0)
# ── 쓰기 ──
L=[]
def blobchain(id,pts,rads,res,col):
    out=[]
    for k in range(len(pts)-1):
        a,b=pts[k],pts[k+1]; dd=sub(b,a); ln=math.sqrt(dot(dd,dd)); n=max(1,int(ln/0.009))
        for j in range(n): tt=j/n; q=T(add(a,dd,tt)); out.append(f"[{f(q[0])}, {f(q[1])}, {f(q[2])}, {f(rads[k]+(rads[k+1]-rads[k])*tt)}]")
    q=T(pts[-1]); out.append(f"[{f(q[0])}, {f(q[1])}, {f(q[2])}, {f(rads[-1])}]")
    L.append(f'    oje.setBlob([0, 0, 0], [1, 1, 1], "{id}", [{", ".join(out)}], {res}, "{col}");')
vs=", ".join(f"[{f(T(v)[0])}, {f(T(v)[1])}, {f(T(v)[2])}]" for v in V)
fs=", ".join("["+", ".join(str(i+1) for i in fc)+"]" for fc in FC)
L.append(f'    oje.setSurface([0, 0, 0], [1, 1, 1], "hand", [{vs}], [{fs}], "#5c4630");')
# 면 곡선: 손바닥 살집 (앞 · 둥근 지붕) · 손가락 배 · 마디 (앞 홈 · 뒤 혹) · 팔 근육
CV=[]   # 꼭 필요한 곳만 (모든 면에 주면 누빈 이불처럼 됨) · 이징 1 (in-out) = 가장자리가 매끈한 살집
PADS={(4,0):0.04,(5,0):0.045,(4,3):0.03,(5,3):0.032,(7,0):0.022,(7,1):0.024,(7,2):0.024,(7,3):0.02,(6,1):-0.012,(6,2):-0.01,   # 엄지 두덩 · 새끼 두덩 · 손가락 뿌리 살 · 오목한 가운데
      (7,5):0.018,(7,6):0.022,(7,7):0.022,(7,8):0.018,(2,1):0.025,(2,7):0.02}                                                  # 손등 뼈 마디 · 팔 근육
for key,h in PADS.items():
    if PALMF.get(key): CV.append((PALMF[key],h,1))
for kind,fsx in JF:
    if kind=="joint": CV.append((fsx[0],-0.01,1)); CV.append((fsx[2],0.02,1))   # 마디: 앞 = 주름 홈 · 뒤 = 혹
for fi,h,e in CV: L.append(f'    oje.setFaceCurve("hand", {fi}, {h}, {e});')
L.append('    oje.setSmooth("hand", 2);')
# 발톱: 끝 마디 뒤에서 나와 손바닥 쪽으로 휨 (메타볼 사슬)
for k,(p,d,n) in enumerate(TIPS):
    b=add(add(p,d,-0.035),n,-0.02); cd=d[:]; cp=[b]; cr=[0.0125]
    for j in range(14):
        cd=nrm(add(cd,n,0.11)); b=add(b,cd,0.019); cp.append(b); cr.append(0.0125*(1-(j+1)/14.5)**0.7+0.001)
    blobchain(f"N{k}",cp,cr,48,"#1e150c")
# 손금 · 마디 주름 잉크 (손바닥 앞 · 얕게 묻힘)
INK=0
def ink(pts,w):
    global INK
    for a,b in zip(pts,pts[1:]):
        a2,b2=T(a),T(b); dd=sub(b2,a2); ln=math.sqrt(dot(dd,dd)); c=[(a2[i]+b2[i])/2 for i in range(3)]; dd=nrm(dd)
        rx=math.degrees(math.atan2(dd[2],dd[1])); rz=math.degrees(math.asin(max(-1,min(1,-dd[0]))))
        L.append(f'    oje.setShape([{f(c[0])}, {f(c[1])}, {f(c[2])}], [{f(w)}, {f(ln+w)}, {f(w*0.7)}], "K{INK}", "capsule", [5, 0.5], "#24180e");'); L.append(f'    oje.setRotation("K{INK}", [{f(rx)}, 0, {f(rz)}]);'); INK+=1
def palmz(x,y): return 0.098+0.03*math.exp(-((x+0.12)**2+(y+0.05)**2)/0.02)+0.02*math.exp(-((x-0.15)**2+(y-0.02)**2)/0.015)-0.02
for line in ([(0.26,0.22),(0.12,0.25),(0.0,0.24),(-0.12,0.28),(-0.18,0.31)],[(-0.26,0.16),(-0.12,0.13),(0.04,0.1),(0.17,0.05)],[(-0.22,0.18),(-0.13,0.06),(-0.1,-0.06),(-0.06,-0.2)]):
    pts=[]
    for a,b in zip(line,line[1:]):
        for s in range(4): u=s/4; x=a[0]+(b[0]-a[0])*u; y=a[1]+(b[1]-a[1])*u; pts.append([x,y,palmz(x,y)])
    pts.append([line[-1][0],line[-1][1],palmz(*line[-1])]); ink(pts,0.007)
# 팔 털 (꺾인 두 마디)
HC=["#140d07","#1d140c","#261a10","#2f2115","#3a2a1b"]
H=0
for i in range(560):
    a=random.uniform(0,2*math.pi); t=random.random()**1.4; y=-0.3-1.25*t
    base=[0.14*math.cos(a),y,0.115*math.sin(a)]; out=nrm([math.cos(a),0,math.sin(a)])
    d1=nrm(add(add(out,[0,-1.2,0]),[random.uniform(-0.4,0.4),random.uniform(-0.2,0.2),random.uniform(-0.4,0.4)]))
    ln=random.uniform(0.07,0.15)*(0.9+0.6*t); m=add(base,d1,ln*0.55); d2=nrm(add(d1,[0,-0.7,0])); e=add(m,d2,ln*0.55)
    w=random.uniform(0.011,0.02); col=random.choice(HC)
    for (pa,pb,kind,ww,prm) in ((base,m,"capsule",w,"[5, 0.5]"),(add(m,d1,-0.004),e,"cone",w*0.9,"[5]")):
        a2,b2=T(pa),T(pb); dd=sub(b2,a2); ln2=math.sqrt(dot(dd,dd)); c=[(a2[k]+b2[k])/2 for k in range(3)]; dd=nrm(dd)
        rx=math.degrees(math.atan2(dd[2],dd[1])); rz=math.degrees(math.asin(max(-1,min(1,-dd[0]))))
        L.append(f'    oje.setShape([{f(c[0])}, {f(c[1])}, {f(c[2])}], [{f(ww)}, {f(ln2+(ww if kind=="capsule" else 0))}, {f(ww*0.8)}], "H{H}", "{kind}", {prm}, "{col}");'); L.append(f'    oje.setRotation("H{H}", [{f(rx)}, 0, {f(rz)}]);'); H+=1
head='''Use jawbreaker call jaw;
Use obJector call oje;
// 말라비틀어진 원숭이 손 2 — 0.9.8 부드러운 모델링 예제 (원래 디자인)
//   손 = 이어진 그물 하나 (oje.setSurface · 상자 모델링: 팔 → 손바닥 → 손가락 다섯) → oje.setSmooth 2 단계 세분화로 매끈하게
//   손바닥 살집 · 손가락 배 · 마디 혹 · 마디 앞 주름 · 팔 근육 = oje.setFaceCurve (면을 이징 곡선으로 부풀림 · 음수 = 홈)
//   발톱 = 메타볼 사슬 · 손금 = 가는 캡슐 · 털 = 꺾인 두 마디 · 빈 곳 끌기 = 돌려 보기
//   이 파일은 생성기 gen_paw2.py 로 만듦 (python3 gen_paw2.py > main.jb)
run{
    oje.setDisplay();
    oje.setResol(720);
    oje.setupObject();
    oje.setDisplayColor("#140e08");
    oje.setLight([0.8, 0.75, 0.6], 0.12);'''
tail='''    oje.setLight("hand", 0.05, "#ffb43a");
    oje.setPoint("lampF", [-0.9, 1.3, 1.2]);
    oje.setObjLight("lampF", 1.2, "#ffd56b");
    oje.setPoint("lampB", [0.4, 0.5, -1.2]);
    oje.setObjLight("lampB", 1.2, "#ffe600");
    oje.setCamera([0.35, 0.2, 2.3], [0.2, 0.28, 0]);
    oje.orbitDrag(1);
    loop [true]{ jaw.wait(16); }
}'''
print(head); print("\n".join(L)); print(tail)
import sys; print(f"// v={len(V)} f={len(FC)} curves={len(CV)}", file=sys.stderr)
