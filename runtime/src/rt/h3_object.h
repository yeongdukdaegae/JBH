/* rt/h3_object.h — 3D 모델 · 오브젝트 (Obj) · 그리기 목록
 * rt.h 가 차례대로 포함함 */

/* ---------- 오브젝트 ---------- */
/* M3D = obJector 의 3D 모델 · F3D = 그 면 (id_1 …) */
enum { OK_RECT, OK_TEXT, OK_CIRCLE, OK_POLY, OK_NONE, OK_M3D, OK_F3D };

/* obJector (3D · 0.9.2): 모델 = 꼭짓점 + 부분 (부분마다 삼각형 · UV · 기본 색) — 부분 k 는 오브젝트 "id_k" (색 ·
 * 투명도 · 텍스쳐) */
/* glTF 재질: 금속 · 거칠기 배수 · 노말 세기 · 발광 (선형) · 그림 경로 (노말 · 금속거칠기 · 둘레 가림 · 발광 · 없으면 NULL) */
typedef struct PbMat {
    float m, r, ns, em[3];
    const char *nor, *mr, *ao, *emt;
} PbMat;

/* nrm = 삼각형 모서리 법선 (부드러운 음영 · NULL = 면마다 평평) */
typedef struct Part3 {
    int ntri;
    int (*t)[3];
    float (*uv)[6];
    char color[8];
    const char *texPath;
    float (*nrm)[9];
    float (*fm)[3];
    const PbMat *pm;
    float (*fnrm)[9];
} Part3; /* pm = glTF 재질 · fnrm = 파일에 든 모서리 법선 (현실적인 재질로 그릴 때만 씀) */

/* glTF 뼈 · 동작 (oje/a01_anim.c) */
/* path 0 자리 · 1 돌림 (사원수) · 2 크기 · interp 0 뚝뚝 · 1 곧게 · 2 3차 곡선 */
typedef struct SkChan {
    int node;
    char path, interp;
    int nk;
    float *t, *v;
} SkChan;

typedef struct SkClip {
    const char *name;
    double dur;
    int nch;
    SkChan *ch;
} SkClip;

/* r = 기본 자세 (자리 3 · 사원수 4 · 크기 3) · hasM = 행렬로 적힌 마디 (L · 움직이지 않음) */
typedef struct SkNode {
    const char *name;
    int par, hasM;
    double r[10], L[16];
} SkNode;

typedef struct SkVtx {
    unsigned short j[4];
    unsigned char w[4];
} SkVtx;

/* np · pn · ib = 팔레트 (마디 · 묶음 행렬) · pc = 따라가는 꼭짓점의 둘레 구 · sb · sab = GPU 의 뼈 번호 · 무게 */
typedef struct Skel {
    int nn;
    SkNode *n;
    int *ord;
    int np;
    int *pn;
    double (*ib)[16], (*pc)[4];
    int nc;
    SkClip *c;
    double (*bv)[3];
    SkVtx *sv;
    int capv;
    double (*rg)[16];
    int *nodePal, *skinPal;
    struct Model3 *bind;
    unsigned *sb, sab;
    int gpu;
} Skel;

/* rad = 가장 먼 꼭짓점까지 (처음 그릴 때 잼 · 0 = 아직) */
typedef struct Model3 {
    struct Skel *sk;
    const char *name;
    int nv;
    int bbN;
    const void *bbV;
    double bbl[3], bbh[3];
    double (*v)[3];
    int np;
    Part3 *p;
    double rad;
    void *src;
    const char *shape;
    double prm[4];
    int relive;
    struct Model3 *lod, *col;
    int own;
    int cave, leafy;
    float *sky;
    float (*cvs)[3];
    int ncvs;
    float cvsky;
    double cvEye[3];
    int cvVer, cvVis;
    int cvCam;
    float *opl;
    unsigned oplKey;
    float (*vn)[3];
    int *uq, *uqS, *uqL;
    int liq, wat;
    float liqY, wf0;
    float cvBB[6];
    int cvBBv;
} Model3;

/* liq = Fluwery 액체 표면 · liqY = 가장 낮은 입자 높이 (기본 그리기: 이 높이를 바닥 층으로 — 그 아래 물체 (바닥
     * 판 · 통 바닥) 는 늘 액체보다 먼저 · 먼 것부터 칠할 때 큰 바닥 삼각형이 얇은 물 위에 점점이 덧그려졌음) */
/* uq = 같은 자리 꼭짓점의 대표 (optix 광선을 한 번만) · uqS/uqL = 대표마다 무리 (CSR) */
/* vn = 꼭짓점 법선 (optix 캐시용 · 처음 쓸 때) */
/* cave = 동굴 조각 (기본 그리기: 지형 층 · 언덕 가림 안 함) · sky = 꼭짓점마다 하늘빛 (해 · 둘레 빛에 곱함) */
/* own = 부분 색 그대로 (면 오브젝트의 색 · 텍스쳐를 쓰지 않음 · 아주 먼 나무) · col = 부딪힘만 쓰는 모양
     * (현실적인 나무 = 줄기만 · NULL = 모델 그대로) */
/* lod = 멀리서 쓰는 간단한 모양 (부분 수 같음 · 현실적인 나무) */ /* relive = setBlob 이 만든 것 (같은 id 로 다시 부르면 그 자리에서 내용만 바꿈 · 애니메이션) · src = 다각형 메쉬 (shapes.h ShPM · 세분화의 바탕 · NULL = 삼각형에서 다시 만듦) · shape = setShape 의 종류 (Emulator → ModelList) · prm = 그 값 */

typedef struct M3 {
    Model3 *model;
    double z, sz, rot[3];
    const char *owner;
    int part;
    const char **fids;
    int nf;
    int body, btrig, bhold, bisTrig, bgrav, banch, bcolN;
    double bvel[3], boff[3], bsize[3], brad, be, bmass, bfric, bdens, bcom[3], bw[3];
    int bfricSet, brot, bkin, bkv;
    double bkp[3];
    const char *btrigId, *bcolWith;
    double glow, glowC[3], lightK, lightC[3];
    int point;
    /* body = jook 몸 (0 없음 · 1 상자 · 2 공) */
    struct Obj *gpar;
    struct JGrp *grp;
    int smo;
    struct Model3 *base;
    struct Model3 *cbase;
    float *cvl;
    int ncv;
    struct JPoly *poly;
    char bhid;
    unsigned long long *svm;
    unsigned svKey;
    int svN;
    unsigned rtH;
    int rtStill;
    float *slc;
    unsigned slcKey;
    int rtIn;
    float rtS[4];
    unsigned svEvt;
    double swC[3], swR, swP[3];
    unsigned swG;
    int *dvl, ndvl, cdvl;
    float *dvf;
    unsigned dvKey;
    unsigned char lodCur, lodPrev;
    double lodT0;
    short impC, impP;
    double impT;
    struct Obj **vf;
    int nvf;
    struct Obj **fco;
    unsigned fcg;
    unsigned char rtr, refr;
    float ior;
    double metal, metalC[3], fluo;
    int blend;
    struct VidO *vsrc;
    double bflt;
    float bspl;
    double wkx, wkz, wkt; /* 마지막으로 물살 흔적을 남긴 자리 · 때 */
    unsigned char pb;
    float pbM, pbR;
    void *pbt[5];
    struct SkAnim *sa;
    float pvM[12];
    unsigned pvF; /* pvM = 지난 프레임의 자세 (3 × 4) · pvF = 그 프레임 번호 */
    /* opx.setMaterial: pb = 켬 · pbM · pbR = 금속 · 거칠기 (−1 = 정하지 않음 → 파일 값 · 기본) · pbt = 그림 (노말 · 거칠기 · 금속 · 둘레 가림 · 발광 · Img *) */ /* fluo = 형광 정도 0 ~ 1 (빛 · 그늘을 무시하고 제 색 그대로 · opx.setObjGlow) */
} M3; /* metal = opx.setObjMetal 반사율 (0 = 끔) · metalC = 금속 색 (0 ~ 1) */

/* fco = 면 오브젝트 주소 캐시 (fcg = 그때의 오브젝트 목록 세대 · gfx_obj_gen) */
/* vf = 함께 쓰는 면 (tra.addScatter 나무 · 면 오브젝트를 따로 안 만듦 · md->np 개) */
/* lodCur = 지금 단계 + 1 (0 아직) · lodPrev · lodT0 = 단계가 바뀐 때 (디더로 0.3 초 동안 바꿈) */
/* sw = 움직이는 범위 (미리 잡은 공 · 벗어나면 다시) · dvl = 그 범위의 그림자에 걸리는 꼭짓점 목록 */
/* slc = 꼭짓점마다 optix 빛 RGB (부드러운 음영 · 캐시) */
/* svm = opx.setRayTrace 꼭짓점마다 빛 보임 (빛마다 한 비트 · 캐시) */
/* cbase = 면 곡선 전 바탕 · cvl = 면 곡선 [면 높이 이징] × ncv (늘 새 배열 · 복제본과 같이 써도 안전) */
/* smo = oje.setSmooth + 1 (0 = 평평 (기본) · 1 = 부드러운 음영 · 2 ~ 5 = 세분화 1 ~ 4 단계) · base = 세분화 전 모델 */
/* gpar = 이 몸이 든 묶음 (jook.groupizeObj) · grp = 묶음이면 그 부분들 (body 3 · 모델 없음) */ /* glow = oje.setLight("id", 세기, 색) 자체 발광 · lightK = oje.setObjLight 광원 · point = oje.setPoint 마커 */

/* jook 폴리곤 몸 (body 4 · 움직이지 않음 · jpoly.c) — 조각 = 볼록 껍질 (상자도 꼭짓점 8 개 껍질) · 공 · 삼각형 그대로 (mesh)
 *   l* = 모델 좌표 (모델 꼭짓점 그대로 · 크기 전) · w* = 세계 (자리 · 돌림 · 크기가 바뀌면 key 로 알고 다시) */
/* pl = 삼각형 평면 (n · x = d · n 바깥쪽) · nrm = 서로 다른 면 법선 (SAT) */
typedef struct JHull {
    int nv, nt, ne, nn;
    double (*lv)[3], (*v)[3];
    int (*t)[3];
    int (*e)[2];
    double (*pl)[4];
    double (*nrm)[3];
    double c[3], lo[3], hi[3];
} JHull;

/* mode 3 = 껍질 · 4 = 삼각형 · 1 · 2 = 상자/공 조각 · s = 공 (가운데 · 반지름) · t = 삼각형 · tb = 삼각형 상자 */
typedef struct JPoly {
    int mode;
    int nh;
    JHull *h;
    int ns;
    double (*ls)[4], (*s)[4];
    int nt;
    double (*lt)[9], (*t)[9];
    float (*tb)[6];
    double key[10];
    double lo[3], hi[3];
} JPoly;

JPoly *jp_new_hull(const Model3 *md, int maxPts); /* 모델 꼭짓점의 볼록 껍질 (꼭짓점이 많으면 maxPts 방향의 끝점만) */
JPoly *jp_new_mesh(const Model3 *md); /* 모델 삼각형 그대로 */
/* many 0 = 상자 또는 공 하나 · 1 = 높이로 나눈 여러 개 (줄기 · 수관) */
JPoly *jp_new_parts(const Model3 *md, int many);
void jp_free(JPoly *p);
int jp_hull_build(JHull *H, double (*pts)[3], int n); /* 점들 → 껍질 (H->lv · t) — 0 = 평평함 */
/* 세계 모양 다시 (key 가 같으면 그대로) */
void jp_update(JPoly *p, const double *pos, const double *rot, const double *scale);
/* 몸 (1 상자 c · R · 반 크기 hs / 2 공 c · r) 과 닿은 점들 — n = 몸 → 폴리곤 · 0 = 안 닿음 */
int jp_contacts(JPoly *p, int body, const double *c, const double *R, const double *hs, double r, double *n,
                double *dep, double (*pts)[3], double *pd);

/* zoom = YunMint 카메라의 배율 · roll = 기울임 (도) */
typedef struct {
    double eye[3], at[3], fov, light[3], amb;
    int orbit, drag;
    double yaw, pitch, dist, zoom, roll;
} Cam3;

extern Cam3 CAM3;
extern int BOX_VIS; /* jook.setBoxVisible */
/* oje.setRenderMode (0 all · 1 range · 2 watchable) · setRenderDistance (0 = 끝 없음) · setExRender (흐리게 시작하는
 * 거리 · 0 = 끔) · setAntiAliasing */
extern int OJE_RMODE;
extern double OJE_RDIST;
extern double OJE_EXR;
extern int OJE_AA;
extern double OJE_FOCD, OJE_FOCB, OJE_MBLUR;
extern char OJE_FOCID[128];
int gfx_obj_pos3(const char *id, double *p);
int gfx_oje(void);
void gfx_emu_cmd(const char *cmd, char *out, int cap); /* Emulator 편집 채널 (GIL 안 · emu.c) */
extern int EMU_CAM_ON, EMU_FREE;
extern Cam3 EMU_CAM;
extern const char *EMU_OUTLINE;
extern int EMU_EDIT, EMU_TOOL, EMU_SEQ;
/* 오버레이 · 다중 선택 · 발광 */
extern int EMU_OVL, EMU_MLREQ, EMU_EDITP, EMU_NMSEL, EMU_NGLOW;
extern const char *EMU_MSEL[32], *EMU_GLOW[32];
struct Obj;
int gfx_emu_glow(struct Obj **v, int *col, int cap);
int gfx_emu_pivot(double *p, double *R, double *s, double *rot, int *dim);
/* Emulator 카메라 아이콘 · 카메라 키프레임 */
int gfx_yun_cams(double (*eye)[3], double (*at)[3], int *mainIx, int cap);
int gfx_kef_cam_path(int a, double (*out)[3], int cap, double (*kf)[3], int kcap, int *nk);
/* (0.9.8 KefRame) 경로 꺾은선 · 키프레임 자리 (Emulator 그림) */
int gfx_kef_route_n(void);
int gfx_kef_route(int r, double (*out)[3], int cap, double (*kf)[3], int kcap, int *nk);
/* dim 2 = 2D · 3 = 3D · 4 = 3D 묶음 · 5 = 2D UI */
int gfx_emu_grp_pivots(double (*out)[3], int max); /* 피벗 도구 + 묶음 = 부분마다 피벗 */
/* 편집 모드 마우스 (0 down · 1 move · 2 up · 3/4 오른쪽 · 5/6 가운데 · 7 휠) */
void rd_emu_mouse(int kind, double x, double y, int fromSdl);
void emu_dirty(void);
void rd_emu_ovl(char *out, int cap);
void rd_emu_gizmo(char *out, int cap); /* 고리면 각 고리의 45° 점 */
/* 테두리를 그릴 오브젝트의 상자 (3D: 가운데 · 반 크기 · 돌림 / 2D: c = 가운데 · h = 반 크기 · R[0] = 각도) */
int gfx_emu_outline(double *c, double *h, double *R, int *dim);
void rd_to_units(int x, int y, double *ux, double *uy);
struct Obj *gfx_obj(const char *id);
Model3 *m3_cube(void);
Model3 *m3_sphere(int seg);
Model3 *m3_shape(const char *kind, const double *prm, int np, char *err, int en); /* oje.setShape */
Model3 *m3_lathe(const double (*pr)[2], int n, int seg);
double gfx_cam_val(int q);
Model3 *m3_text3d(const float *m, int W, int H, double sc, double d);
float *rd_text_mask(const char *text, double px, int *W, int *H);
Model3 *m3_extrude(const double (*P)[2], int np, const int *lo, const int *ln, int nl, double d);
Model3 *m3_blob(const double (*b)[4], int n, int res);
Model3 *m3_smooth(Model3 *base, int level); /* 0 = 부드러운 음영만 · 1 ~ 4 = Catmull-Clark (캐시) */
Model3 *m3_plane(void);
Model3 *m3_builtin(const char *kind); /* Terra 기본 모델 "pine" · "oak" · "bush" · "rock" (없으면 NULL) */
/* Fluwery 액체 표면 (marching tetrahedra) */
int m3_iso(const float *f, int nx, int ny, int nz, float iso, const double *org, double cs, double (*out)[3],
           int maxTri);
Model3 *m3_grid(int nx, int nz, double dx, double dz);
Model3 *m3_panel(const double (*pts)[2], int n);
Model3 *m3_load_obj(const char *path, char *err, int en);
void sk_rest(const Skel *S, double (*p)[10]);
void sk_lerp(double (*a)[10], const double (*b)[10], int n, double w, const unsigned char *mask);
void sk_sample(const Skel *S, int c, double t, double (*p)[10]);
void sk_global(const Skel *S, const double (*p)[10], double (*G)[16]);
void sk_pal(const Skel *S, const double (*G)[16], float (*pal)[12]);
double sk_rad(const Skel *S, const float (*pal)[12]);
void sk_skin(const Skel *S, const float (*pal)[12], Model3 *cm);
Model3 *sk_bind(Model3 *md);

/* 물체 하나의 뼈 자세 (gfx/g04b_anim.c) — cm = 지금 자세의 모델 껍데기 (둘레 구 · CPU 로 옮긴 꼭짓점) · gen = 자세 번호 */
typedef struct SkAnim {
    Model3 *md;
    Model3 cm;
    float (*pal)[12];
    unsigned gen, cgen;
    void *st;
} SkAnim;

#define SKA(m) ((m)->sa && (m)->sa->md == (m)->model ? (m)->sa : NULL)
void rd_grid_dirty(void); /* 붙박이 격자를 다시 (뼈 자세가 생긴 물체는 격자에서 뺌) */
int gfx_sk_joints(const SkAnim *A, float *out); /* 관절 (마디) 자리들 — 모델 축 · 돌려주는 값 = 마디 수 */
Model3 *gfx_sk_model(SkAnim *A, int verts); /* 지금 자세의 모델 (verts = 꼭짓점까지 옮김) */
Model3 *m3_load(const char *path, char *err, int en); /* 확장자로 고름: .obj · .gltf · .glb · .stl · .ply */
typedef struct Img Img;

typedef struct {
    Img *ref;
    const char *path;
    const char *tid;
    double x1, y1, x2, y2;
} TexUse;

typedef struct Anime {
    const char *id;
    const char **frames;
    int nframes;
    double dur, start;
    int k;
    const char *nextId;
    double nextSp;
    int hasNext;
    Node *n;
} Anime;

typedef struct BtnSt {
    long s;

    struct {
        int id;
        int on;
    } held[16];

    int nheld;
    double rel[64];
    int nrel;
} BtnSt;

/* rt = 실행 중 귀속 (main 의 dis.BelongObj) — 복제하지 않음 */
typedef struct Inst {
    const char *path;
    Env *env;
    Tk *tk;
    int rt;
} Inst;

typedef struct Obj {
    const char *id;
    int kind;
    double pos[2], scale[2], vel[2];
    char color[8];
    int alpha; /* -1 = 지정 안 함 (255) */
    int hasOv;
    char ovColor[8];
    int ovA;
    /* 색조 · 채도 · 명도 (setObjHue · setObjSat · setObjBright) · caM 비트 = 절댓값 · caTw 비트 = 서서히 바뀌는 중 ·
     * cc = 계산한 색 (render) */
    int caOn, caM, caTw;
    float ca[3];
    char cc[8];
    int hasGlow;
    char glowColor[8];
    double glowS;
    double angle;
    char *text;
    double size;
    int outline;
    char *fitT;
    double fitS, fitW;
    int fitOk;
    /* isFan = 부채꼴 (dis.setObjFan) · fan = 반지름 · 벌어진 각 · 가운데 방향 (도) */
    double (*pts)[2];
    int npts;
    double pbase[2];
    int isFan;
    double fan[3];
    int hasCol;
    double colOff[2], colSize[2], colE;
    int colGrav;
    /* colliders 질량 · 밀도 · 마찰 · 무게 중심 (콜라이더 가운데 기준 · 돌리기 전) · 각속도 (rad/s) · cRot = setCenter
     * 로 회전 물리 켬 */
    double cMass, cDens, cFric, cCom[2], angVel;
    int cMassSet, cFricSet, cRot;
    int hasTrig;
    double trigOff[2], trigSize[2];
    int trigHold;
    int isTrig;
    const char *trigId;
    int bm, lit;
    double litS; /* optix 2D: 섞기 방식 (0 전체 값 · 1 ~ 7 · 8 보통으로 고정) · 빛나는 오브젝트 · 그 세기 */
    const char *clo; /* 복제본이면 원본 id (복제본의 복제본도 처음 원본) */
    struct AfI *afi; /* opx.setObjAfI 잔상 */
    int anchored;
    const char *parent;
    int layer, hasLayer;
    const char **tags;
    int ntags;
    int off;
    /* oje.setStream: 월드 반경 밖이면 잠듦 (slp · 그리기 · 물리 멈춤 = off 를 대신 켬 · slpOff = 잠들 때 off 를 켠
     * 것이 이쪽) */
    int strm, slp, slpOff;
    int *scenes;
    int nscenes;
    int hasScenes; /* -1 = '*' */
    int hasTex;
    TexUse tex;
    double texRot; /* texRot = mag.rotateTexture 로 돌린 각도 (도 · 시계 반대 +) */
    Anime *an;
    int ui;
    int hasPiv;
    double piv[2]; /* dis.setObjPivot: 회전축 (오브젝트 가운데 기준 · 돌리기 전 px) */
    int hasNud;
    int nud[2];
    char lal[33]; /* lal = 줄마다 가로 정렬 (setTextNudge("id", 줄, 종류) · 0 = 가운데 · 'l' · 'c' · 'r') */
    int btn;
    double btnSeen[2], relSeen; /* [0] 왼쪽 · [1] 오른쪽 단추 */
    BtnSt *bst[2];
    int cam;
    double zoom;
    const char *follow;
    int spk;
    Inst **insts;
    int ninsts;
    long colN;
    const char *colWith;
    /* 2D 물리: 서 있는 콜라이더로 모아 둠 · 이 차례까지는 따로 둠 · 모을 때의 자리와 크기 */
    int pln;
    unsigned crest;
    uint64_t csig;
    struct Hits *hits; /* 닿은 상대 · 접점 목록 (collidedObjId · collidedPointX/Y/Z · 처음 닿을 때 한 번 잡음) */
    int dead; /* 지워졌거나 같은 id 로 다시 만들어짐 */
    void *rc; /* 그리기 캐시 (render.c) */
    M3 *m3; /* obJector: 3D 모델 (M3D) · 면 (F3D) */
    /* dis.setObjRenderable: 어디서나 그림 · 그리기 준비를 늘 해 둠 (화면 2배 범위 밖에서도 얼리지 않음) */
    int rAny;
    int frz; /* render.c: 화면 2배 범위 밖에 있은 프레임 수 (얼림 — 그리기 캐시를 놓음) */
    struct Terra *ter; /* Terra: 이 오브젝트가 지형 (빈 모델 · render.c 가 조각으로) */
    /* SteamFunk: 이 오브젝트가 기체 (2D = OK_NONE 오브젝트를 render.c 가 텍스쳐로 · 3D = 빈 모델을 층으로) */
    struct Gas *gas;
    struct VidO *vid; /* 동영상 (can.setVideoPlayer) — 이 사각형에 장면을 그림 */
    struct InBox *inb; /* Canvas 입력칸 (can.setInputBox) — 이 사각형이 글자를 받음 */
    struct Sld *sld; /* Canvas 슬라이더 (can.setSlider) — 이 사각형이 막대 */
    struct Tbl *tbl; /* 표 (dis.setGraph) — 이 사각형을 칸으로 나눔 */
    struct Soft *soft; /* wakppuBall: 말랑함 (머티리얼 다섯째 칸) — 3D 는 모델 오브젝트에만 */
    const char *srcFile;
    int srcLine; /* 만든 줄 (Emulator 「코드 열기」) */
} Obj;

/* wakppuBall: 오브젝트를 격자 파츠로 나눔 — 마디 (n+1)^dim 개 · 마디마다 원래 자리에서 벗어난 양 u · 속도 v (정규화
 *   단위: 오브젝트 크기 = 1)
 *   lo · ext = 3D 모델 꼭짓점의 상자 (모델 단위) · 2D 는 -0.5 · 1 */
#define SOFT_BONES 32

/* sb = 3단계 소프트바디 (wak.setSoftBody · 입자 · 충돌 모양도 바뀜) · squash = 찌그러지면 그대로 남음
 * (wak.setSquashable · 피구공) */
typedef struct Soft {
    int n, dim, nn, idle, na[3];
    double blend, k, damp;
    float *u, *v;
    Model3 *model;
    double lo[3], ext[3];
    struct SB *sb;
    int squash;
    int conn, rup;
    double lim, *vul, selfRes, cmin;
    int *comp, ncomp;
    int rigid, want;
    double el, yf;
    int ball;
    int deform, shaped, nb;
    float *r;
    double bq[SOFT_BONES][3], brad[SOFT_BONES][3];
    float bu[SOFT_BONES][3], bvb[SOFT_BONES][3], brr[SOFT_BONES][3];
    double dlife;
    int dnocol;
    unsigned char *cgone;
    int inv, mrig;
} Soft; /* inv = setSelfResist 0 (불변 강체 · 찢어지지도 찌그러지지도 않음) · mrig = 머티리얼이 정한 강체 (경향성 0) */

/* dlife = 떨어져 나온 조각이 사라지기까지 초 (wak.setDebrisLife · 0 = 남음) · dnocol = 조각에 콜라이더 없음
     * (wak.setDebrisCollide 0) · cgone = 조각마다 사라졌는지 (SB 가 가짐 · 그리기에서 뺌) */
/* deform = 가변체 (wak.setDeformable · 리깅: 격자 마디 = 자동 뼈대 · 충돌은 jook 강체 그대로 · 눌린 모양이 남음 r
     * = 소성으로 옮겨 간 쉬는 자리 · shaped = r 또는 뼈가 0 이 아님 (쉬고 있어도 그림) · 뼈 bq = 상자 안 자리 (0 ~ 1)
     * · brad = 축마다 반지름 (상자 단위) · bu = 지금 벗어난 양 · brr = 쉬는 자리 (moveBone · 소성)) */
/* rigid = 변형 경향성 0 (그냥 jook 강체) · want = setSoftBody 를 켬 · el = 탄성 (1 = 원래 모양으로 돌아옴 · 0 = 찌그러진 채 남음) · yf = 변형 마찰 (이만큼까지는 돌아옴 · 점토) */ /* comp = 조각 번호 (마디마다 · 갈라졌을 때만 · SB 가 가짐) · cmin = 압축 한계 */

/* 축마다 마디 수 (na = 칸 수 · 얇은 판은 두께 쪽이 성김) */
static inline int softN(const Soft *s, int a) { return a < s->dim ? s->na[a] + 1 : 1; }

void soft_at(const Soft *s, const double *q, double *d);
int soft_comp(const Soft *s, const double *q);
/* q = 상자 안 자리 (0 ~ 1) → d = 벗어난 양 (정규화 단위) */
void soft_at_c(const Soft *s, const double *q, int want, double *d);

/* 그 조각 (want) 의 마디만 섞음 · 그 칸에 없으면 가장 가까운 그 조각의 마디 */ /* 그 자리가 속한 조각 (갈라지지 않았으면 0) */

/* 그리기 목록 */
/* v2 = 2D 로 그릴 것만 (UI · 2D 모양 · 2D 기체 · 같은 레이어 순서) — 3D 장면의 나무 수만 그루를 2D 그리기 고리가 매
 * 프레임 훑지 않게 */
typedef struct {
    Obj **v;
    int n;
    int hasCam;
    double camX, camY, camZ;
    Obj **v2;
    int n2;
    unsigned gen;
} DrawList;

void gfx_draw_list(DrawList *dl);
/* 컴파일된 코드의 obj.id.Xpos · Ypos … (자리마다 오브젝트 기억) */
double gfx_okeep(Node *e, Env *env, int i, void **co, unsigned *cg);
unsigned gfx_obj_gen(void); /* 오브젝트 목록 세대 (만들기 · 지우기 · 목록을 바꾸는 명령마다 올라감) */
int gfx_live(Obj *o);
extern int GFX_SHOW_COL;
const char *gfx_bg_color(void);
int gfx_dis_on(void);
