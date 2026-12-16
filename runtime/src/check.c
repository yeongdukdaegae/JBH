/* 프로그램 만들기 · 실행 전 검사 — 편집기의 buildProgram() · check() 를 옮김 */
#include "jb.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ctype.h>

/* ---------- 이름 → Info ---------- */
typedef struct InfoMap { Info **v; int n, cap; } InfoMap;
static InfoMap *im_new(void) { return jb_calloc(sizeof(InfoMap)); }
static Info *im_get(InfoMap *m, const char *n) { for (int i = 0; i < m->n; i++) if (m->v[i]->name == n) return m->v[i]; return NULL; }
static void im_set(InfoMap *m, Info *i) {
    for (int q = 0; q < m->n; q++) if (m->v[q]->name == i->name) { m->v[q] = i; return; }
    if (m->n == m->cap) { m->cap = m->cap ? m->cap * 2 : 8; m->v = jb_realloc(m->v, sizeof(Info*) * m->cap); }
    m->v[m->n++] = i;
}
static Info *info_new(const char *name, int ty, const int *dims) {
    Info *i = jb_calloc(sizeof(Info)); i->name = name; i->ty = ty; i->runK = -1;
    if (dims) { i->dims[0] = dims[0]; i->dims[1] = dims[1]; i->hasDims = 1; }
    return i;
}

/* ---------- 내장 라이브러리 명령 ---------- */
#include "jdh_native.h"
/* 사용자 라이브러리 (JDH): 실행기와 함께 컴파일된 것 */
const JdhLib *py_lib_find(const char *id);   /* py.c — Use python (안쪽 "python" · 파일 "py:경로") */
const JdhLib *js_lib_find(const char *id);   /* js.c — Use js "경로" (안쪽 "js:경로") */
static const JdhLib *ext_find(const char *id) { for (int i = 0; i < JDH_NLIBS; i++) if (!strcmp(JDH_LIBS[i].id, id)) return &JDH_LIBS[i]; if (!id) return NULL; const JdhLib *p = py_lib_find(id); return p ? p : js_lib_find(id); }
static int ext_ty(int t) { return t == JDH_T_BUF ? TY_DATA : t == JDH_T_INT ? TY_INT : t == JDH_T_FLOAT ? TY_FLOAT : t == JDH_T_BIT ? TY_BIT : t == JDH_T_COLOR ? TY_COLOR : t == JDH_T_MAT12 ? TY_MAT12 : t == JDH_T_LIST ? TY_LIST : t == JDH_T_MAT ? TY_MATRIX : t == JDH_T_COMPOUND ? TY_COMPOUND : t == JDH_T_ANY ? TY_ANY : TY_STRING; }
#define DIS_ID "DisPlayer"
#define COL_ID "colliders"
#define CAN_ID "Canvas"
#define MAG_ID "Magellan"
#define SND_ID "soundMaster"
#define CAM_ID "SeongBin"
#define BOX_ID "jook"      /* obJector 의 3D 충돌 (0.9.2 · colliders 의 3D 판 · 뉴턴 역학) */
#define SFK_ID "SteamFunk"   /* 기체 (연기 · 증기 · 불꽃 · 격자 · DisPlayer · obJector 하위 · 이름은 사용자) */
#define GLM_ID "GLManager"   /* (0.9.7) glm.setGL(); = 프로젝트 전체의 3D 를 GPU (OpenGL) 로 · 안 되는 PC 는 원래 그리기 · 이름은 사용자 */
#define FLW_ID "Fluwery"     /* 액체 (0.9.3c · 0.10.1 부터 jook 하위 · PBF 입자 · 이름은 사용자) */
#define KEF_ID "KefRame"     /* 키프레임 · 애니메이션 · 뼈 (wakppuBall 의 하위 · Use KefRame call kef;) */
#define WAK_ID "wakppuBall"  /* 말랑함 (0.9.3c · DisPlayer · obJector 하위 · 머티리얼 다섯째 칸을 받게 함) */
#define YUN_ID "YunMint"    /* obJector 의 3D 카메라 (0.9.2 · SeongBin 대신 · 같은 이름 + 3D) */
#define OJE_ID "obJector"   /* 3D (0.9.2 · DisPlayer 의 형제 · 둘은 같이 못 씀 · 2D 는 UI 로만) */
#define STORE_ID "Store"   /* 저장 (Use Store call db; · store.c) */
#define LM_ID "Locmitt"   /* 같은 게임끼리 주고받기 (0.10.0 · Use Locmitt call lm; · locmitt.c · EXE · HTML · APK) */
#define OPX_ID "optix"      /* 빛 (0.10.1 · obJector 하위 · 이름은 사용자 · 옛 oje 빛은 레거시) */
#define TRA_ID "Terra"      /* 지형 (0.10.1 · jook 하위 (obJector → jook → Terra) · terra.c · 이름은 사용자) */
#define TRA_NEED "Terra 는 jook (obJector 하위) 의 하위 라이브러리라 이 파일에 'Use obJector call 별칭;' 과 'Use jook call 별칭;' 도 필요합니다"
#define FLW_NEED "Fluwery 는 jook (obJector 하위) 의 하위 라이브러리라 이 파일에 'Use obJector call 별칭;' 과 'Use jook call 별칭;' 도 필요합니다"
#define PJ_ID "PageJaw"   /* 웹페이지 만들기 (0.10.0a · Use PageJaw call pj; · page.c · 이름은 사용자) */
#define ZER_ID "Zerver"   /* 네트워크 · 서버 (엔진 1.8 · Use Zerver call zer;) — 실행은 jawbreaker 와 같은 길 (M_JAW · peer.c) */
typedef struct { const char *name; int n; int p[6]; } Spec;
enum { I_ = TY_INT, F_ = TY_FLOAT, S_ = TY_STRING, B_ = TY_BIT, M12 = TY_MAT12, M13 = TY_MAT13, CP = TY_COMPOUND, C_ = TY_COLOR, L_ = TY_LIST, A_ = TY_ANY, J_ = TY_JSON };
static const Spec DIS_FUNCS[] = {
    {"waitF",1,{I_}},{"setDisplay",0},{"setDisplayColor",1,{S_}},{"setVsync",1,{B_}},{"setFullscreen",1,{B_}},{"setFont",1,{S_}},{"setupObject",0},
    {"setObject",4,{M12,S_,M12,C_}},{"setObjScale",2,{S_,M12}},{"setObjPos",2,{S_,M12}},
    {"getVar",2,{S_,S_}},{"moveObj",1,{S_}},{"moveEase",3,{S_,M12,I_}},
    {"setText",6,{M12,S_,S_,F_,B_,C_}},{"nudgeObj",4,{S_,M12,F_,F_}},{"setTextNudge",2,{S_,S_}},{"setObjNudge",2,{S_,S_}},
    {"enableScreenScale",0},{"disableScreenScale",0},{"setResol",1,{I_}},{"setParent",0},{"setLink",2,{S_,S_}},{"removeObj",1,{S_}},{"cloneObj",2,{S_,S_}},
    {"escParent",1,{S_}},{"splitParent",1,{S_}},{"setObjLayer",2,{S_,I_}},{"ascendObjLayer",2,{S_,I_}},{"setTxtContent",2,{S_,S_}},{"tagObj",2,{S_,S_}},
    {"setObjCyl",4,{M12,S_,F_,C_}},{"setObjPlg",6,{M12,M12,M12,M12,S_,C_}},{"setObjAlpha",2,{S_,I_}},
    {"disableObj",1,{S_}},{"enableObj",1,{S_}},{"setObjRenderable",1,{S_}},{"setObjRenderableOut",1,{S_}},{"setObjColor",2,{S_,C_}},{"setObjOverlay",3,{S_,C_,I_}},{"setGlow",3,{S_,C_,F_}},
    {"rotateObj",3,{S_,F_,I_}},{"setRenderLimit",1,{I_}},{"setTilemap",2,{M12,S_}},{NULL}};
static const Spec CAN_FUNCS[] = {{"setUi",1,{S_}},{"setasButton",1,{S_}},{"bindInput",1,{S_}},{"setUpScene",0},{"nameScene",1,{S_}},{"setScene",1,{S_}},
    {"sendtoScene",1,{S_}},{"popupScene",1,{S_}},{"closeScene",0},{"obj.setExistableScene",2,{S_,S_}},{NULL}};
/* obJector 의 3D 명령 (나머지 이름은 DisPlayer 와 같은 명령 — 만든 2D 오브젝트는 모두 UI) · 실행은 M_DIS 와 같은 길 (gfx.c) */
static const Spec OJE_FUNCS[] = {{"setCube",4,{M13,M13,S_,C_}},{"setCamera",2,{M13,M13}},{"setFov",1,{F_}},{"orbitCamera",3,{F_,F_,F_}},{"orbitDrag",1,{B_}},
    {"setLight",2,{M13,F_}},{"setAmbient",1,{F_}},{"setObjLight",3,{S_,F_,C_}},{"setPoint",2,{S_,M13}},{"setModelPos",2,{S_,M13}},{"moveModel",3,{S_,M13,I_}},{"moveEase",3,{S_,M13,I_}},{"rotateModel",3,{S_,M13,I_}},{"setRotation",2,{S_,M13}},
    {"setModelScale",2,{S_,M13}},{"setModel",4,{M13,M13,S_,S_}},{"setSphere",4,{M13,M13,S_,C_}},{"setPlane",4,{M13,M13,S_,C_}},{"setMesh",6,{M13,M13,S_,CP,CP,C_}},{"setShape",6,{M13,M13,S_,S_,A_,C_}},{"setLathe",6,{M13,M13,S_,CP,I_,C_}},{"setBlob",6,{M13,M13,S_,CP,I_,C_}},{"setSurface",6,{M13,M13,S_,CP,CP,C_}},{"setSmooth",2,{S_,I_}},{"setFaceCurve",4,{S_,I_,F_,I_}},{"setRenderMode",1,{S_}},{"setRenderDistance",1,{I_}},{"setExRender",1,{I_}},{"setAntiAliasing",1,{B_}},
    {"setPanel",4,{A_,A_,S_,C_}},{"setPolyPanel",6,{M12,M12,M12,M12,S_,C_}},{NULL}};
static const Spec MAG_FUNCS[] = {{"importFile",1,{S_}},{"importFolder",1,{S_}},{"setObjTexture",4,{S_,S_,M12,M12}},
    {"setasTexture",3,{S_,M12,M12}},{"wearTexture",2,{S_,S_}},{"setasAnime",3,{L_,I_,S_}},
    {"obj.applyAnime",2,{S_,S_}},{"obj.runAnime",3,{S_,S_,F_}},{"obj.breakAnime",1,{S_}},{"rotateTexture",2,{S_,F_}},{NULL}};
static const Spec SND_FUNCS[] = {{"setSpeaker",1,{S_}},{"playSfx",3,{S_,S_,I_}},{"setVol",2,{S_,I_}},
    {"repeatingPlay",3,{S_,S_,I_}},{"repeatPart",4,{S_,S_,I_,I_}},{"repatPart",4,{S_,S_,I_,I_}},{"introPart",4,{S_,S_,I_,I_}},{"break",1,{S_}},{"setFadein",2,{S_,I_}},{"setFadeout",2,{S_,I_}},
    {"spk.belongto",2,{S_,S_}},{"spk.belongtoScene",2,{S_,S_}},{NULL}};
static const Spec CAM_FUNCS[] = {{"setUpCam",0},{"setCam",1,{S_}},{"setMainCamas",1,{S_}},
    {"cam.setZoom",2,{S_,F_}},{"cam.moveCamto",2,{S_,M12}},{"cam.follow",2,{S_,S_}},{"cam.followOut",1,{S_}},{NULL}};
static const Spec YUN_FUNCS[] = {{"setUpCam",0},{"setCam",1,{S_}},{"setMainCamas",1,{S_}},
    {"cam.setZoom",2,{S_,F_}},{"cam.moveCamto",2,{S_,M13}},{"cam.follow",2,{S_,S_}},{"cam.followOut",1,{S_}},{"cam.followObj",2,{S_,S_}},{"followObj",1,{S_}},{"followOut",0},
    {"cam.rotateCam",2,{S_,M13}},{"cam.lookAt",2,{S_,A_}},{"cam.setFov",2,{S_,F_}},{"cam.orbit",4,{S_,F_,F_,F_}},{NULL}};
static const Spec BOX_FUNCS[] = {{"setVelocity",2,{S_,M13}},{"setVelocityX",2,{S_,F_}},{"setVelocityY",2,{S_,F_}},{"setVelocityZ",2,{S_,F_}},{"setAnchorObj",2,{S_,B_}},{"setAnchor",2,{S_,B_}},
    {"setBox",5,{M13,M13,S_,F_,B_}},{"setBall",5,{M13,F_,S_,F_,B_}},{"setTrigger",4,{M13,M13,S_,B_}},{"setGravity",1,{F_}},{"setMass",2,{S_,F_}},{"setFriction",2,{S_,F_}},{"push",2,{S_,M13}},{"setBoxVisible",1,{B_}},
    {"setMaterial",4,{S_,F_,F_,F_}},{"obj.setObjMaterialAs",2,{S_,S_}},{"setObjMaterialAs",2,{S_,S_}},{"setCenter",2,{S_,M13}},{"setMassCenter",2,{S_,M13}},{"setSpin",2,{S_,M13}},{"enableColRot",1,{B_}},{"setArcadePhysics",0},{"setOccludedStatic",1,{B_}},{"groupizeObj",2,{S_,S_}},{"separateObj",1,{S_}},{"setPolygon",2,{S_,S_}},{"setPolyTrigger",3,{S_,S_,B_}},{NULL}};
static const Spec COL_FUNCS[] = {{"setVelocity",2,{S_,M12}},{"setVelocityX",2,{S_,F_}},{"setVelocityY",2,{S_,F_}},{"setAnchor",2,{S_,B_}},
    {"setCollider",5,{M12,M12,S_,F_,B_}},{"setColider",5,{M12,M12,S_,F_,B_}},
    {"setColliderVisible",1,{B_}},{"setGravity",1,{F_}},{"setTrigger",4,{M12,M12,S_,B_}},{"setLink",2,{S_,S_}},
    {"setMaterial",4,{S_,F_,F_,F_}},{"obj.setObjMaterialAs",2,{S_,S_}},{"setObjMaterialAs",2,{S_,S_}},{"setCenter",2,{S_,M12}},{"setMassCenter",2,{S_,M12}},{"setMass",2,{S_,F_}},{"push",2,{S_,M12}},{"setSpin",2,{S_,F_}},{NULL}};
static const Spec BUILTINS[] = {{"log",1,{A_}},{"print",1,{A_}},{"setVarHouse",1,{A_}},{"wait",1,{I_}},{"terminate",0},{"terminateThis",0},{"collectGarbage",0},{"sendto",1,{S_}},
    {"break",0},{"return",0},{"returnVal",1,{A_}},{"goTo",1,{I_}},{"label",1,{S_}},{"setup",1,{S_}},{"extends",1,{S_}},{"deBug",1,{S_}},{"termDebug",1,{S_}},{"breakRun",1,{S_}},{"transmittToOther",2,{S_,S_}},{"freezeRun",1,{S_}},{"reviveRun",1,{S_}},{"throw",1,{S_}},{"timeSetUtc",1,{F_}},{"setFps",1,{F_}},{"setMaxCore",1,{I_}},{"__runCore",1,{I_}},{"__runCores",1,{A_}},{"__runVCore",1,{I_}},{"setCoreShare",1,{A_}},{"copyText",1,{S_}},{"pasteText",0},{"textInput",1,{B_}},{"setInput",1,{S_}},
    {"keyClick",1,{S_}},{"keyPush",1,{S_}},{"keyRlse",1,{S_}},
    {"setJson",2,{S_,J_}},{"genJson",2,{S_,S_}},{"loadJson",2,{S_,S_}},{"exportFile",2,{S_,S_}},{"openFile",1,{S_}},{"copyFileData",1,{S_}},{"overWriteFile",2,{A_,S_}},
    {NULL}};
/* Zerver — 밖의 프로그램 · 서버와 주고받기 · 서버 열기 · 웹 API (예전 jaw.connect 등) */
static const Spec ZER_FUNCS[] = {{"connect",2,{S_,S_}},{"spawn",3,{S_,S_,J_}},{"emit",3,{S_,S_,A_}},{"ask",3,{S_,S_,J_}},{"receive",1,{S_}},{"disconnect",1,{S_}},
    {"reconnect",1,{S_}},{"receiveFor",2,{S_,A_}},{"handle",3,{S_,A_,A_}},
    {"host",2,{S_,I_}},{"start",1,{S_}},{"hostTls",4,{S_,I_,S_,S_}},{"limit",3,{S_,I_,I_}},{"route",2,{S_,S_}},{"serve",3,{S_,S_,S_}},{"cors",2,{S_,S_}},{"every",3,{S_,S_,I_}},{"after",3,{S_,S_,I_}},{"stopTimer",2,{S_,S_}},
    {"reply",3,{S_,I_,A_}},{"replyErr",3,{S_,I_,S_}},{"respond",4,{S_,I_,I_,A_}},{"setHeader",4,{S_,I_,S_,S_}},{"emitTo",4,{S_,I_,S_,A_}},{"setId",3,{S_,I_,S_}},{"kick",2,{S_,I_}},{"banIp",2,{S_,A_}},{"banId",2,{S_,A_}},{"unban",2,{S_,S_}},
    {"get",1,{S_}},{"request",4,{S_,S_,A_,S_}},{NULL}};
static const Spec LM_FUNCS[] = {{"host",1,{I_}},{"join",1,{S_}},{"offer",0},{"answer",1,{S_}},{"accept",1,{S_}},{"send",1,{A_}},{"sendTo",2,{I_,A_}},{"receive",0},{"leave",0},{"kick",1,{I_}},{NULL}};
#define LM_VAL_LIST "on, isHost, me, count, msgs, serial, netSerial, peers, direct, code"
int lm_value_key(const char *name);
static const Spec PJ_FUNCS[] = {{"addTitle",2,{S_,S_}},{"addText",2,{S_,S_}},{"addImage",3,{S_,S_,I_}},{"addLink",3,{S_,S_,S_}},{"addButton",2,{S_,S_}},{"addSpace",1,{I_}},{"addCanvas",2,{S_,M12}},
    {"setText",2,{S_,S_}},{"setColor",2,{S_,C_}},{"removeItem",1,{S_}},{"clearPage",0},{"setPageTitle",1,{S_}},{"setPageColor",2,{C_,C_}},{"scrollTo",1,{S_}},{NULL}};
static const Spec STORE_FUNCS[] = {{"set",3,{S_,S_,A_}},{"get",2,{S_,S_}},{"remove",2,{S_,S_}},{"keys",1,{S_}},{"append",2,{S_,A_}},{"items",1,{S_}},{"clear",1,{S_}},{"itemsRange",3,{S_,I_,I_}},{"keysRange",3,{S_,I_,I_}},{"itemAt",2,{S_,I_}},{"update",4,{S_,S_,S_,A_}},{"flush",1,{S_}},{NULL}};
/* jaw.deBug(…) save as ("id") 의 id 들 (프로젝트 전체 · 파일을 읽을 때 모음) — 식 id.bugLine … */
static const char *DBG_IDS[256]; static int NDBG;
static void dbg_add_id(const char *id) { for (int i = 0; i < NDBG; i++) if (DBG_IDS[i] == id) return; if (NDBG < 256) DBG_IDS[NDBG++] = id; }
static int dbg_has_id(const char *id) { const char *in = jb_in(id); for (int i = 0; i < NDBG; i++) if (DBG_IDS[i] == in) return 1; return 0; }
static const Spec *spec(const Spec *t, const char *n) { for (; t->name; t++) if (!strcmp(t->name, n)) return t; return NULL; }
static char *specList(const Spec *t, const char *pre, int objStyle) {
    size_t cap = 1024, L = 0; char *s = jb_alloc(cap); s[0] = 0;
    for (int i = 0; t[i].name; i++) {
        char b[256];
        const char *n = t[i].name;
        if (objStyle == 1 && !strncmp(n, "obj.", 4)) snprintf(b, sizeof b, "%s%sobj.id.%s", i ? ", " : "", pre, n + 4);
        else if (objStyle == 2 && !strncmp(n, "spk.", 4)) snprintf(b, sizeof b, "%s%sspk.id.%s", i ? ", " : "", pre, n + 4);
        else if (objStyle == 3 && !strncmp(n, "cam.", 4)) snprintf(b, sizeof b, "%s%scam.id.%s", i ? ", " : "", pre, n + 4);
        else snprintf(b, sizeof b, "%s%s%s", i ? ", " : "", pre, n);
        size_t bl = strlen(b); if (L + bl + 1 > cap) { cap = (L + bl + 1) * 2; s = jb_realloc(s, cap); }
        memcpy(s + L, b, bl + 1); L += bl;
    }
    return s;
}
int is_builtin_lib(const char *l) {
    return !strcmp(l, "jawbreaker") || !strcmp(l, ZER_ID) || !strcmp(l, STORE_ID) || !strcmp(l, LM_ID) || !strcmp(l, DIS_ID) || !strcmp(l, OJE_ID) || !strcmp(l, COL_ID) || !strcmp(l, CAN_ID) || !strcmp(l, MAG_ID) || !strcmp(l, SND_ID) || !strcmp(l, CAM_ID) || !strcmp(l, YUN_ID) || !strcmp(l, BOX_ID) || !strcmp(l, WAK_ID) || !strcmp(l, FLW_ID) || !strcmp(l, SFK_ID) || !strcmp(l, GLM_ID) || !strcmp(l, KEF_ID) || !strcmp(l, PJ_ID) || !strcmp(l, TRA_ID) || !strcmp(l, OPX_ID);
}
static int usesDis(Module *m) { for (int i = 0; m && i < m->nuses; i++) if (!strcmp(m->uses[i].lib, DIS_ID) || !strcmp(m->uses[i].lib, OJE_ID)) return 1; return 0; }   /* (0.10.1) "run.오브젝트" = 오브젝트가 있는 파일만 */
const char *mod_use(Module *m, const char *alias) { for (int i = 0; i < m->nuses; i++) if (m->uses[i].alias == alias || !strcmp(m->uses[i].alias, alias)) return m->uses[i].lib; return NULL; }
int mod_uses_lib(Module *m, const char *lib) { for (int i = 0; i < m->nuses; i++) if (!strcmp(m->uses[i].lib, lib)) return 1; return 0; }

/* ---------- 공통 ---------- */
static int HEX_ok(const char *v) {
    if (*v == '#') v++;
    size_t L = strlen(v); if (L != 3 && L != 6) return 0;
    for (size_t i = 0; i < L; i++) if (!isxdigit((unsigned char)v[i])) return 0;
    return 1;
}
int jb_hex_ok(const char *v) { return HEX_ok(v); }
static int assignable(int to, int from) {
    if (isRec(to) || isRec(from) || isFn(to) || isFn(from)) return to == from;   /* (0.10.1) 타입 · 함수 형식은 같은 것끼리만 (같은 서명 = 같은 번호) */
    if (to == TY_DATA || from == TY_DATA) return to == from;
    if (to == TY_MATRIX || from == TY_MATRIX || isL(to) || isL(from)) return to == from;
    if (to == TY_STRING) return from == TY_STRING;
    if (from == TY_STRING) return 0;
    if (to == TY_INT) return from == TY_INT || from == TY_BIT;
    if (to == TY_BIT) return from == TY_BIT || from == TY_INT;
    return 1;
}
int jb_assignable(int to, int from) { return assignable(to, from); }
static int isNum(int t) { return t == TY_INT || t == TY_FLOAT || t == TY_BIT; }
Module *lib_by_id(const char *id) { for (int i = 0; i < P.nlibs; i++) if (!strcmp(P.libs[i]->name, id)) return P.libs[i]; return NULL; }
Module *task_by_path(const char *path) { for (int i = 0; i < P.ntasks; i++) if (!strcmp(P.tasks[i]->file, path)) return P.tasks[i]; return NULL; }
static Node *mod_func(Module *m, const char *n) { for (int i = 0; i < m->nfuncs; i++) if (m->funcs[i]->name == n || !strcmp(m->funcs[i]->name, n)) return m->funcs[i]; return NULL; }
static Module *resolveFunc(const char *id, const char *n, Node **def) {
    for (Module *m = lib_by_id(id); m; m = m->parentId ? lib_by_id(m->parentId) : NULL) { Node *f = mod_func(m, n); if (f) { *def = f; return m; } }
    return NULL;
}
static Info *resolveVar(const char *id, const char *n) {
    for (Module *m = lib_by_id(id); m; m = m->parentId ? lib_by_id(m->parentId) : NULL) { if (m->globals) { Info *v = im_get(m->globals, n); if (v) return v; } }
    return NULL;
}
static Info *publicOf(const char *n) { for (int i = 0; i < P.npublics; i++) if (P.publics[i]->name == n) return P.publics[i]; return NULL; }
static Info *parentVarOf(const char *n) { for (int i = 0; i < P.nparentVars; i++) if (P.parentVars[i]->name == n) return P.parentVars[i]; return NULL; }
static Info **objVarsOf(const char *id, int *n) { for (int i = 0; i < P.nobjVars; i++) if (!strcmp(P.objVars[i].id, id)) { *n = P.objVars[i].n; return P.objVars[i].v; } *n = 0; return NULL; }
int jb_parse_nudge(const char *v, int *nx, int *ny);
int jb_ease_ok(const char *v);
int obj_prop_key(const char *p);
static int strieq(const char *a, const char *b) { for (; *a && *b; a++, b++) if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0; return !*a && !*b; }
/* getVar 이름: "coord" / "scale[1, 2]" */
int jb_parse_objvar(const char *v, int *key, int *idx) {
    const char *p = v; while (*p == ' ' || *p == '\t') p++;
    char w[64]; int n = 0; while (isalpha((unsigned char)*p) && n < 63) w[n++] = *p++; w[n] = 0;
    if (!n) return 0;
    while (*p == ' ' || *p == '\t') p++;
    idx[0] = idx[1] = 0;
    if (*p == '[') {
        p++; while (*p == ' ') p++;
        if (!isdigit((unsigned char)*p)) return 0; idx[0] = (int)strtol(p, (char**)&p, 10);
        while (*p == ' ') p++; if (*p != ',') return 0; p++; while (*p == ' ') p++;
        if (!isdigit((unsigned char)*p)) return 0; idx[1] = (int)strtol(p, (char**)&p, 10);
        while (*p == ' ') p++; if (*p != ']') return 0; p++;
        while (*p == ' ' || *p == '\t') p++;
    }
    if (*p) return 0;
    int k = obj_prop_key(w); if (!k || k == K_ISCOL || k == K_COLID || (k >= K_COLOID && k <= K_COLPZ)) return 0;
    *key = k; return 1;
}
static int STR_KEY(int k) { return k == K_COLOR || k == K_TEXT || k == K_TRIGID || k == K_COLID || k == K_COLOID; }

/* ---------- 검사기 ---------- */
typedef struct { int kind; Node *node; } CS;   /* 0 if · 1 loop */
static void call(Node *c, InfoMap **sc, int ns, CS *cs, int ncs);
static __thread Module *M;
static __thread int curLine, objCtx, runK, runN;
static __thread Node *curFn;
#define E(n, ...) jb_fail(M->file, (n)->line, __VA_ARGS__)
#include "exp.h"
/* .jb 의 func — 이 파일 → jaw.extends 부모 → … 차례로 (내 것이 먼저) */
static int dimsEq(Info *a, int ty, const int *d);
static Module *taskFunc(Module *m, const char *n, Node **def) {
    for (int k = 0; m && k < 64; m = m->ext, k++) { Node *f = mod_func(m, n); if (f) { *def = f; return m; } }
    return NULL;
}
static int sigEq(Node *a, Node *b) {
    if (a->nparams != b->nparams || a->retTy != b->retTy) return 0;
    if (a->retTy == TY_MATRIX && (a->retDims[0] != b->retDims[0] || a->retDims[1] != b->retDims[1])) return 0;
    for (int i = 0; i < a->nparams; i++) { Param *x = &a->params[i], *y = &b->params[i]; if (x->ty != y->ty || (x->ty == TY_MATRIX && (x->dims[0] != y->dims[0] || x->dims[1] != y->dims[1]))) return 0; }
    return 1;
}
/* 오브젝트의 메서드 — hero.iceTea() 는 hero 에 귀속된 파일들 (없으면 귀속된 모든 파일 · 복제 · 실행 중 귀속), <태그>.iceTea() 는 귀속된 모든 파일 — 같은 이름은 형식이 같아야 함 */
static Module *methodFn(Node *c, Node **def) {
    Belong *b = NULL;
    if (!c->tagCall) for (int i = 0; i < P.nbelongs; i++) if (!strcmp(P.belongs[i].id, c->lib)) b = &P.belongs[i];
    Module *first = NULL; Node *fd = NULL;
    for (int i = 0; i < P.ntasks; i++) {
        Module *m = P.tasks[i];
        if (b) { int in = 0; for (int k = 0; k < b->n; k++) if (!strcmp(b->files[k], m->file)) in = 1; if (!in) continue; }
        else if (!m->bound) continue;
        Node *d = NULL; Module *o = taskFunc(m, c->name, &d); if (!o) continue;
        if (!first) { first = o; fd = d; continue; }
        if (d != fd && !sigEq(d, fd)) E(c, "메서드 '%s' 의 형식이 파일마다 다릅니다 (%s:%d 와 %s:%d) — 같은 이름으로 부르려면 매개변수 · 돌려주는 형식을 같게 씁니다", c->name, fd->file, fd->line, d->file, d->line);
    }
    *def = fd; return first;
}
static void methErr(Node *c) {
    if (c->tagCall) E(c, "태그 '%s' 로 부를 메서드 '%s' 이(가) 귀속된 파일 어디에도 없습니다 (귀속된 .jb 파일에 func %s(…){ } 를 씁니다)", c->lib, c->name, c->name);
    E(c, "'%s' 은(는) 라이브러리 별칭이 아니고, 함수 '%s' 이(가) 있는 오브젝트 (귀속된 파일) 도 아닙니다 — 라이브러리면 파일 위쪽에 'Use 라이브러리id call %s;' · 오브젝트의 메서드면 그 오브젝트에 귀속된 .jb 파일에 func %s(…){ } 를 씁니다", c->lib, c->name, c->lib, c->name);
}
#define EL(l, ...) jb_fail(M->file, (l), __VA_ARGS__)

/* (0.10.1) 클로저: 익명 함수를 검사하는 동안 — 바깥 (run · 함수 · 바깥 익명 함수) 의 변수를 쓰면 붙잡음 (값 복사 · ref 면 함께 씀) */
typedef struct LamCtx { Node *f; InfoMap **outer; int nouter; InfoMap *caps; struct LamCtx *parent; } LamCtx;
static __thread LamCtx *LAM;
static void capRO(Node *at, Info *i);
static Info *lamCap(LamCtx *L, const char *n) {
    Info *c = im_get(L->caps, n); if (c) return c;
    Info *o = NULL; for (int i = L->nouter - 1; i >= 0 && !o; i--) o = im_get(L->outer[i], n);
    if (!o && L->parent) o = lamCap(L->parent, n);
    if (!o) return NULL;
    int isRef = 0; for (int q = 0; q < L->f->nref; q++) if (!strcmp(L->f->refN[q], n)) isRef = 1;
    if (isRef && o->cap == 1) jb_fail(M->file, curLine, "바깥 익명 함수가 값으로 복사한 변수 '%s' 는 ref 로 붙잡을 수 없습니다 — 바깥 익명 함수에서도 ref(%s) 로 붙잡습니다", n, n);
    if (isRef && o->param && o->ty == TY_STRING) jb_fail(M->file, curLine, "string 매개변수 '%s' 는 바꿀 수 없어 ref 로 붙잡을 수 없습니다 (값으로 붙잡으면 읽을 수 있습니다)", n);
    c = info_new(o->name, o->ty, o->hasDims ? o->dims : NULL); c->kind = VK_LOCAL; c->mod = M->name; c->cap = isRef ? 2 : 1; c->file = o->file; c->line = o->line; c->used = 1;
    im_set(L->caps, c);
    Node *f = L->f; f->capN = jb_realloc(f->capN, sizeof(char *) * (f->ncap + 1)); f->capRef = jb_realloc(f->capRef, f->ncap + 1);
    f->capN[f->ncap] = o->name; f->capRef[f->ncap] = (char)isRef; f->ncap++;
    return c;
}
static Info *look(const char *n, InfoMap **sc, int ns) {
    for (int i = ns - 1; i >= (LAM ? 1 : 0); i--) { Info *v = im_get(sc[i], n); if (v) return v; }
    if (LAM) { Info *c = lamCap(LAM, n); if (c) return c; Info *v = ns > 0 ? im_get(sc[0], n) : NULL; if (v) return v; }   /* (0.10.1) 익명 함수 안: 매개변수 · 안쪽 → 바깥 (붙잡음) → 파일 변수 */
    Info *v = M->isLib && M->parentId ? resolveVar(M->parentId, n) : NULL;
    Info *pv = v ? v : publicOf(n); if (pv) return pv;
    if (M->bound) {
        Info *i = parentVarOf(n);
        if (i && i->clash) jb_fail(M->file, curLine, "부모 변수 '%s' 의 형식이 파일마다 달라 정할 수 없습니다 (%s · %s)", n, i->file, i->clash);
        if (i) { i->used = 1; return i; }
    }
    return NULL;
}
static int ex(Node *e, InfoMap **sc, int ns);
static const char *tyTxt(int t, Node *e) {
    static __thread char b[4][64]; static __thread int k;
    if (t == TY_MATRIX && e && e->hasDims) { k = (k + 1) & 3; snprintf(b[k], 64, "matrix[%d, %d]", e->dims[0], e->dims[1]); return b[k]; }
    return ty_name(t);
}
static int isNumA(Node *e, int t, int w) { if (t == TY_ANY) { e->chk = w ? w : TY_FLOAT; return 1; } return isNum(t); }
static int fit(Node *e, int t, int to);
static int tyLitTy(Node *a, int *d, const char *who) {   /* (0.10.2) 전송 형식 */
    if (!a || a->k != N_STR || !a->tyLit) E(a, "%s 의 마지막 값은 형식입니다 (int · float · bit · string · matrix[행, 열] · list · compound)", who);
    a->tyOk = 1; const char *s = a->str;
    if (!strcmp(s, "int")) return TY_INT; if (!strcmp(s, "float") || !strcmp(s, "double")) return TY_FLOAT; if (!strcmp(s, "bit")) return TY_BIT;
    if (!strcmp(s, "string")) return TY_STRING; if (!strcmp(s, "list")) return TY_LIST; if (!strcmp(s, "compound")) return TY_COMPOUND;
    if (!strncmp(s, "matrix[", 7) && sscanf(s + 7, "%d, %d", &d[0], &d[1]) == 2) return TY_MATRIX;
    E(a, "%s 로 보낼 수 있는 형식은 int · float · bit · string · matrix[행, 열] · list · compound 입니다 (받은 형식: %s)", who, s); return 0;
}
static int fit(Node *e, int t, int to) {
    if (t == TY_ANY) { if (to == TY_MATRIX) return 0; e->chk = to; return 1; }
    if (to == TY_INT && t == TY_FLOAT && e && e->anyInt) return 1;
    return assignable(to, t);
}
static Info *listOf(const char *n, InfoMap **sc, int ns) { if (mod_use(M, n)) return NULL; Info *i = look(n, sc, ns); return i && isL(i->ty) ? i : NULL; }
static Node *lnode(const char *name, Info *info, int line) { Node *n = node_new(N_ID, line, M->file); n->name = name; n->info = info; n->ty = info->ty; return n; }
static Module *userFn(Node *c, Node **def) {
    if (!c->lib) return M->isLib ? resolveFunc(M->name, c->name, def) : taskFunc(M, c->name, def);
    const char *al = mod_use(M, c->lib);
    if (!al || is_builtin_lib(al)) return NULL;
    return resolveFunc(al, c->name, def);
}
/* (0.10.1) 함수 값: 이름 있는 func 만 (이 파일 · jaw.extends 부모 · 라이브러리면 부모 라이브러리까지) */
static Module *fnByName(const char *n, Node **def) { return M->isLib ? resolveFunc(M->name, n, def) : taskFunc(M, n, def); }
static int defSig(Node *d) {
    int pt[64], pd[64][2]; int np = d->nparams < 64 ? d->nparams : 64;
    for (int i = 0; i < np; i++) { pt[i] = d->params[i].ty; pd[i][0] = d->params[i].dims[0]; pd[i][1] = d->params[i].dims[1]; }
    return fn_sig(np, pt, (const int (*)[2])pd, d->retTy, d->retDims);
}
static int fnRefNode(Node *e, Module *m, Node *d) { e->k = N_FNREF; e->tmod = m; e->tdef = d; return e->ty = defSig(d); }
static void fnClash(Node *at, const char *n, int ty) {   /* 함수 형식 변수 · 매개변수는 함수와 이름이 같으면 안 됨 (n(…) 이 무엇을 부르는지 헷갈림) */
    Node *d; if (isFn(ty) && fnByName(n, &d)) E(at, "함수 형식 변수 '%s' 은(는) 함수 '%s' (%s:%d) 와 이름이 같습니다 — %s(…) 가 무엇을 부르는지 헷갈려서 다른 이름을 씁니다", n, n, d->file, d->line, n);
}
static __thread int zerH;   /* (0.10.1) 지금 검사하는 명령이 zer.handle */
static void noFn(Node *a, int t, const char *where) {
    if (!ty_has_fn(t)) return;
    if (isFn(t)) E(a, "함수 값은 %s 에 넣을 수 없습니다 — 함수는 데이터가 아니라 코드를 가리키는 값이라 저장 · 전송 · 변환하지 않습니다", where);
    E(a, "함수 필드가 있는 타입 %s 은(는) %s 에 넣을 수 없습니다 — 함수는 데이터가 아니라 코드를 가리키는 값이라 저장 · 전송 · 변환하지 않습니다", ty_name(t), where);
}
static void needMat(Node *e, int t, const int *dims, const char *what) {
    if (t == TY_ANY) { e->chk = TY_MATRIX; e->chkDims[0] = dims[0]; e->chkDims[1] = dims[1]; e->hasChkDims = 1; e->dims[0] = dims[0]; e->dims[1] = dims[1]; e->hasDims = 1; return; }
    if (t != TY_MATRIX || !e->hasDims || e->dims[0] != dims[0] || e->dims[1] != dims[1]) E(e, "%s 에는 matrix[%d, %d] 행렬이 필요합니다 (받은 값: %s)", what, dims[0], dims[1], tyTxt(t, e));
}
static void fnArgs(Node *c, Node *def, InfoMap **sc, int ns) {
    if (c->args.n != def->nparams) E(c, "'%s' 은(는) 값 %d개가 필요합니다 (받은 값: %d개)", c->name, def->nparams, c->args.n);
    for (int i = 0; i < c->args.n; i++) {
        Node *a = c->args.v[i]; Param *pp = &def->params[i]; int pt = pp->ty;
        if (isL(pt) && a->k == N_MAT) { a->asList = 1; a->comp = pt == TY_COMPOUND; }
        int t = ex(a, sc, ns);
        if (pt == TY_DATA) noFn(a, t, "data");
        if (pt == TY_DATA || t == TY_DATA) continue;   /* 함수의 data 매개변수 ↔ 무엇이든 */
        if (pt == TY_MATRIX) { char w[128]; snprintf(w, sizeof w, "'%s' 의 %d번째 값", c->name, i + 1); needMat(a, t, pp->dims, w); continue; }
        if (!fit(a, t, pt)) E(a, "'%s' 의 %d번째 값은 %s 형식이어야 합니다 (받은 형식: %s)", c->name, i + 1, ty_name(pt), tyTxt(t, a));
    }
}
/* (0.10.1) 함수 형식 변수로 부를 때의 값: 서명의 형식대로 */
static void fnvArgs(Node *c, FnSig *S, InfoMap **sc, int ns) {
    if (c->args.n != S->np) E(c, "'%s' (%s) 은(는) 값 %d개가 필요합니다 (받은 값: %d개)", c->name, S->txt, S->np, c->args.n);
    for (int i = 0; i < c->args.n; i++) {
        Node *a = c->args.v[i]; int pt = S->pt[i];
        if (isL(pt) && a->k == N_MAT) { a->asList = 1; a->comp = pt == TY_COMPOUND; }
        int t = ex(a, sc, ns);
        if (pt == TY_DATA) noFn(a, t, "data");
        if (pt == TY_DATA || t == TY_DATA) continue;
        if (pt == TY_MATRIX) { char w[128]; snprintf(w, sizeof w, "'%s' 의 %d번째 값", c->name, i + 1); needMat(a, t, S->pd[i], w); continue; }
        if (!fit(a, t, pt)) E(a, "'%s' 의 %d번째 값은 %s 형식이어야 합니다 (받은 형식: %s)", c->name, i + 1, ty_name(pt), tyTxt(t, a));
    }
}
static void fnFieldCall(Node *c, InfoMap **sc, int ns) {   /* b.onClick(…) — 타입 값의 함수 필드는 먼저 변수에 받음 */
    if (!c->lib || mod_use(M, c->lib)) return;
    Info *v = look(c->lib, sc, ns); if (!v || !isRec(v->ty)) return;
    int k = rec_field(v->ty, c->name);
    if (k >= 0 && isFn(JB_RECS[v->ty - TY_REC].f[k].ty)) E(c, "함수 필드 '%s.%s' 은(는) 먼저 변수에 받아서 부릅니다 — var %s call f = %s.%s; f(…);", c->lib, c->name, JB_SIGS[JB_RECS[v->ty - TY_REC].f[k].ty - TY_FN].txt, c->lib, c->name);
    E(c, "'%s' 은(는) %s 값이라 '.%s(…)' 로 부를 수 없습니다 (타입 값의 필드는 %s.%s 로 읽음)", c->lib, ty_name(v->ty), c->name, c->lib, c->name);
}
static int wantComp(Node *x, InfoMap **sc, int ns);
static int strish(Node *y, InfoMap **sc, int ns) {
    if (y->k == N_STR) return 1;
    if (y->k == N_BIN && y->op == '+') return strish(y->a, sc, ns) || strish(y->b, sc, ns);
    if (y->k == N_MAT) return wantComp(y, sc, ns);
    if (y->k == N_ID) { Info *i = look(y->name, sc, ns); return i && (i->ty == TY_STRING || isL(i->ty) || i->ty == TY_MATRIX); }
    if (y->k == N_CALL) { const char *sig; int r; return strf_n(y->name, &sig, &r) >= 0 && r == TY_STRING; }
    return 0;
}
static int wantComp(Node *x, InfoMap **sc, int ns) {
    if (x->k != N_MAT) return 0;
    if (x->empty) return 1;
    if (x->nrows != 1) return 0;
    for (int i = 0; i < x->args.n; i++) if (strish(x->args.v[i], sc, ns)) return 1;
    return 0;
}
static void compMark(Node *x, InfoMap **sc, int ns) { if (wantComp(x, sc, ns)) { x->asList = 1; x->comp = 1; } }
/* data.이름.… 의 이름: 선언된 data 변수 · 번호 인자: int */
static void dataVar(Node *e, InfoMap **sc, int ns) {
    Info *i = look(e->name, sc, ns);
    if (!i) E(e, "변수 '%s' 이(가) 선언되지 않았습니다 (var data call %s; 로 먼저 만드세요)", e->name, e->name);
    if (i->ty != TY_DATA) E(e, "getPart · setPart 는 data 변수에만 쓸 수 있습니다 ('%s' 은(는) %s)", e->name, ty_name(i->ty));
    e->info = i;
}
static void idxInt(Node *a, int t, const char *nm, int i) {
    if (t == TY_ANY) { a->chk = TY_INT; return; }
    if (t == TY_INT || t == TY_BIT || (t == TY_FLOAT && a->anyInt)) return;
    E(a, "'%s' 의 %d번째 값은 바이트 번호 (int) 입니다 (받은 형식: %s)", nm, i + 1, ty_name(t));
}
static void itemOk(Node *a, int t, int comp) {
    if (t == TY_DATA) E(a, "data 는 리스트 · compound 에 넣을 수 없습니다 — 다른 형식으로 바꿔서 넣으세요");
    noFn(a, t, "리스트 · compound");
    if (comp) return;
    if (t == TY_ANY) { a->chk = -1; return; }   /* -1 = scalar */
    if (t == TY_MATRIX || isL(t) || isRec(t)) E(a, "리스트 항목에는 숫자나 문자열만 넣을 수 있습니다 (받은 형식: %s) — 행렬 · 리스트까지 넣으려면 compound 를 쓰세요", tyTxt(t, a));
}
static void idxCheck(Node *e, InfoMap **sc, int ns, const int *dims) {
    Node *xs[2] = {e->b, e->c}; const char *w[2] = {"행", "열"};
    for (int q = 0; q < 2; q++) {
        Node *x = xs[q]; int n = dims ? dims[q] : 0;
        int t = ex(x, sc, ns);
        if (t == TY_ANY) { x->chk = TY_INT; continue; }
        if (t == TY_FLOAT && x->anyInt) continue;
        if (t != TY_INT && t != TY_BIT) E(x, "행렬의 %s 번호는 int 여야 합니다 (받은 형식: %s)", w[q], ty_name(t));
        if (n && x->k == N_NUM && (x->num < 1 || x->num > n)) E(x, "행렬의 %s 번호 %s 이(가) 범위(1~%d)를 벗어났습니다", w[q], x->raw, n);
    }
}
static void colorCheck(Node *a, int t, const char *what) {
    if (t == TY_ANY) { a->chk = TY_STRING; return; }
    if (t != TY_STRING && t != TY_INT && t != TY_BIT) E(a, "%s 은(는) 헥스코드여야 합니다 (예: \"#ff8800\" 또는 114514)", what);
    if (a->k == N_STR && !HEX_ok(a->str)) E(a, "색은 헥스코드여야 합니다 (예: \"#1e90ff\", \"#fff\") — 받은 값: \"%s\"", a->str);
    if (a->k == N_NUM) {
        const char *r = a->raw; size_t L = strlen(r); int dig = 1; for (size_t i = 0; i < L; i++) if (!isdigit((unsigned char)r[i])) dig = 0;
        if (!(dig && (L == 3 || L == 6))) E(a, "숫자로 쓴 색은 3자리나 6자리여야 합니다 (예: 114514 → #114514) — 받은 값: %s", r);
    }
}
/* 리스트 · 행렬 인자 (검사 때 알 수 있는 것만 · 나머지는 실행 때 run.c 의 ext_call) — 에디터와 같은 문구 */
static void ext_arg(Node *c, int i, Node *a, int t, const JdhPT *pt) {
    if (pt->t == JDH_T_LIST) {
        if (t != TY_ANY && !isL(t)) E(a, "'%s' 의 %d번째 값은 리스트여야 합니다 (받은 형식: %s)", c->name, i + 1, tyTxt(t, a));
        if (!pt->var && a->k == N_MAT && a->asList && a->args.n != pt->n) E(a, "'%s' 의 %d번째 값은 항목이 %d개인 리스트여야 합니다 (받은 것: %d개)", c->name, i + 1, pt->n, a->args.n);
        return;
    }
    if (t != TY_ANY && t != TY_MATRIX) E(a, "'%s' 의 %d번째 값은 행렬이어야 합니다 (받은 형식: %s)", c->name, i + 1, tyTxt(t, a));
    if (t == TY_MATRIX && a->hasDims && ((pt->r && a->dims[0] != pt->r) || (pt->c && a->dims[1] != pt->c))) {
        char want[64]; snprintf(want, sizeof want, "matrix[%s%.0d, %s%.0d]", pt->r ? "" : "...", pt->r, pt->c ? "" : "...", pt->c);
        E(a, "'%s' 의 %d번째 값은 %s 행렬이어야 합니다 (받은 값: matrix[%d, %d])", c->name, i + 1, want, a->dims[0], a->dims[1]);
    }
}
static void aliasErr(const char *name, Node *n) { E(n, "'%s' 은(는) 라이브러리 별칭이 아닙니다 (파일 위쪽에 'Use 라이브러리id call %s' 이 필요합니다)", name, name); }
static const Spec MAT5 = {"setMaterial",5,{S_,F_,F_,F_,L_}};
static const Spec RWIND2 = {"setWind",6,{M12,M12,M12,F_,I_,B_}}, RWIND3 = {"setWind",6,{M13,M13,M13,F_,I_,B_}};   /* 구역 바람: 지점1, 지점2, 방향, 강도, 지속 ms, 통과 */   /* 다섯째 칸 = wakppuBall 말랑함 [분할, 블렌딩, 강성, 감쇠] */
static const Spec OPX_FUNCS[] = {{"setLight",3,{M13,F_,C_}},{"clearLights",0,{0}},{"setRayTrace",1,{B_}},{"setPixeLight",1,{B_}},{"setRealTransp",2,{S_,B_}},{"setRealTransRate",1,{F_}},{"setObjMetal",3,{S_,F_,C_}},{NULL}};   /* optix (0.10.1) */
static const Spec OPX_SPOT = {"setLight",5,{M13,F_,C_,A_,F_}};
static const Spec TRA_FUNCS[] = {{"setTerrainLimit",1,{I_}},{"setTerrain",4,{M13,M13,S_,S_}},{"setTerrainNoise",6,{M13,M13,S_,M12,I_,F_}},{"setTerrainFlat",4,{M13,M13,S_,M12}},
    {"raise",4,{S_,M12,F_,F_}},{"flatten",4,{S_,M12,F_,F_}},{"smooth",4,{S_,M12,F_,F_}},{"setHeight",3,{S_,M12,F_}},
    {"addLayer",4,{S_,I_,S_,F_}},{"setLayerRule",4,{S_,I_,M12,M12}},{"setSplatMap",2,{S_,S_}},{"paint",5,{S_,I_,M12,F_,F_}},{"setTerrainColor",2,{S_,C_}},
    {"addScatter",5,{S_,S_,S_,I_,I_}},{"setScatterRule",5,{S_,S_,M12,M12,M12}},{"setScatterCollider",3,{S_,S_,I_}},{"plant",3,{S_,S_,M12}},{"clearScatter",2,{S_,S_}},
    {"addGrass",5,{S_,I_,S_,F_,M12}},{"setGrassWind",3,{S_,M12,F_}},{"setGrassRange",2,{S_,F_}},{"clearArea",3,{S_,M12,F_}},{"polyBrush",6,{S_,S_,S_,M12,F_,S_}},{"addCave",3,{S_,S_,F_}},{"caveTunnel",4,{S_,CP,F_,F_}},{"caveRoom",4,{S_,M13,M13,F_}},{"caveSystem",6,{S_,M13,M13,I_,M12,M12}},{"addRockCave",4,{S_,M13,M13,F_}},{"caveSpikes",4,{S_,I_,I_,M12}},{"saveCave",4,{S_,S_,M13,M13}},{"dropCave",3,{S_,M13,M13}},{"cavePiece",5,{S_,S_,M13,M13,F_}},{"caveCarve",4,{S_,S_,S_,F_}},{"setCaveTexture",4,{S_,S_,S_,F_}},{"loadCave",2,{S_,S_}},{"setGrassColor",3,{S_,I_,C_}},{"setGrassHeight",3,{S_,I_,M12}},{"tintGrass",5,{S_,M12,F_,C_,F_}},{"scaleGrass",4,{S_,M12,F_,F_}},{NULL}};   /* Terra (0.10.1 · 3D 만) */
static const Spec FLW_FUNCS[] = {{"setLiquid",4,{M13,M13,S_,C_}},{"pour",4,{S_,M13,M13,F_}},{"stopPour",1,{S_}},{"setFluidMate",3,{S_,F_,F_}},{"setSpacing",1,{F_}},{"setMode",2,{S_,S_}},{"setAutoSimplify",1,{F_}},{"setClarity",2,{S_,F_}},{NULL}};   /* Fluwery (3D 만) */
static const Spec GLM_FUNCS[] = {{"setGL",0,{0}},{NULL}};   /* GLManager (0.9.7) */
static const Spec FLW_AUTO2 = {"setAutoSimplify",2,{S_,F_}};   /* fl.setAutoSimplify("id", 거리) = 그 액체만 (값 1개 = 모든 액체) */
static const Spec SFK_FUNCS2[] = {{"setGas",4,{M12,M12,S_,C_}},{"setCell",1,{F_}},{"emit",5,{S_,M12,M12,F_,F_}},{"stopEmit",1,{S_}},{"puff",4,{S_,M12,F_,F_}},{"setGasFlow",4,{S_,F_,F_,F_}},{"setWind",2,{S_,M12}},{"setHotColor",2,{S_,C_}},{"setPush",2,{S_,F_}},{"setOpacity",2,{S_,F_}},{NULL}};
static const Spec SFK_FUNCS3[] = {{"setGas",4,{M13,M13,S_,C_}},{"setCell",1,{F_}},{"emit",5,{S_,M13,M13,F_,F_}},{"stopEmit",1,{S_}},{"puff",4,{S_,M13,F_,F_}},{"setGasFlow",4,{S_,F_,F_,F_}},{"setWind",2,{S_,M13}},{"setHotColor",2,{S_,C_}},{"setPush",2,{S_,F_}},{"setOpacity",2,{S_,F_}},{NULL}};   /* SteamFunk: 2D (DisPlayer · [x, y] 화소) · 3D (obJector · [x, y, z]) */
static const Spec WAK_FUNCS2[] = {{"poke",3,{S_,M12,F_}},{"setDeformable",2,{S_,B_}},{"addBone",3,{S_,M12,F_}},{"moveBone",3,{S_,I_,M12}},{"clearBones",1,{S_}},{NULL}};   /* 가변체 (리깅) 는 2D · 3D 모두 */
static const Spec WAK_FUNCS3[] = {{"poke",3,{S_,M13,F_}},{"setDeformable",2,{S_,B_}},{"addBone",3,{S_,M13,F_}},{"moveBone",3,{S_,I_,M13}},{"clearBones",1,{S_}},{"setSoftBody",2,{S_,B_}},{"setSquashable",2,{S_,B_}},{"setMembrane",5,{M13,M12,S_,F_,C_}},{"setAdvMate",3,{S_,B_,L_}},{"setVunerable",3,{M13,F_,S_}},{"setVulnerable",3,{M13,F_,S_}},{"setSelfResist",2,{S_,F_}},{"setDebrisLife",2,{S_,F_}},{"setDebrisCollide",2,{S_,B_}},{NULL}};   /* 3단계 (소프트바디 · 고무막) 는 3D 만 */
/* KefRame (키프레임 · 애니메이션 · 뼈 · wakppuBall 하위): 경로 키프레임 (포인트 → 키프레임 → 경로) · 시간 동기 애니메이션 (ms) · 뼈 · 포즈 · 벡터
 *   2D = [x, y] · 3D = [x, y, z] · 값의 개수가 바뀌는 명령 (outObjKef · setBone · stopAnim · moveasKef · setPointMovement) 은 아래 argCheck 에서 */
static const Spec KEF_FUNCS3[] = {{"setKeyFrame",1,{S_}},{"setObjKef",3,{L_,S_,S_}},{"outObjKef",1,{S_}},{"setObjAnchored",1,{S_}},{"outObjAnchored",1,{S_}},
    {"setMiddlePoint",3,{L_,M13,S_}},{"setCurve",2,{L_,F_}},{"telePortObj",2,{S_,S_}},{"moveasKef",4,{S_,S_,F_,I_}},
    {"setAnim",2,{S_,S_}},{"setPoint",3,{S_,S_,I_}},{"setPointMovement",6,{S_,L_,I_,M13,M13,I_}},{"playAnim",2,{S_,S_}},{"stopAnim",1,{S_}},{"setSpeed",2,{F_,S_}},
    {"copyAnimTo",2,{S_,S_}},{"setPose",3,{S_,S_,I_}},{"loadPose",2,{S_,S_}},{"setAnimAnchor",3,{S_,S_,S_}},{"setClearMotion",1,{S_}},{"offClearMotion",1,{S_}},{"setBone",3,{S_,S_,F_}},
    {"setVector",2,{M13,S_}},{"setVectorBy",2,{L_,S_}},{"setVectorOf",3,{S_,S_,S_}},{"outVector",1,{S_}},{NULL}};
static const Spec KEF_FUNCS2[] = {{"setKeyFrame",1,{S_}},{"setObjKef",3,{L_,S_,S_}},{"outObjKef",1,{S_}},{"setObjAnchored",1,{S_}},{"outObjAnchored",1,{S_}},
    {"setMiddlePoint",3,{L_,M12,S_}},{"setCurve",2,{L_,F_}},{"telePortObj",2,{S_,S_}},{"moveasKef",4,{S_,S_,F_,I_}},
    {"setAnim",2,{S_,S_}},{"setPoint",3,{S_,S_,I_}},{"setPointMovement",6,{S_,L_,I_,M12,M12,I_}},{"playAnim",2,{S_,S_}},{"stopAnim",1,{S_}},{"setSpeed",2,{F_,S_}},
    {"copyAnimTo",2,{S_,S_}},{"setPose",3,{S_,S_,I_}},{"loadPose",2,{S_,S_}},{"setAnimAnchor",3,{S_,S_,S_}},{"setClearMotion",1,{S_}},{"offClearMotion",1,{S_}},{"setBone",3,{S_,S_,F_}},
    {"setVector",2,{M12,S_}},{"setVectorBy",2,{L_,S_}},{"setVectorOf",3,{S_,S_,S_}},{"outVector",1,{S_}},{NULL}};
static int usesDisp(Module *m) { return mod_uses_lib(m, DIS_ID) || mod_uses_lib(m, OJE_ID); }   /* DisPlayer 또는 obJector (형제) */
static void needDis(Node *e, const char *what) { if (!usesDisp(M)) E(e, "%s", what); }
static const Spec *matSpec(Node *c, const Spec *sp) {
    if (!sp || strcmp(c->name, "setMaterial") || c->args.n != 5) return sp;
    if (!mod_uses_lib(M, WAK_ID)) E(c, "setMaterial 의 다섯째 칸 [분할, 블렌딩, 강성, 감쇠] 은 wakppuBall 이 있어야 씁니다 — 이 파일 위쪽에 'Use wakppuBall call wak;' 을 쓰십시오");
    return &MAT5;
}

static void lambdaCheck(Node *e, InfoMap **sc, int ns);
static int ex(Node *e, InfoMap **sc, int ns) {
    switch (e->k) {
    case N_FNREF: return e->ty;   /* (0.10.1) 다시 검사할 때 */
    case N_LAMBDA: lambdaCheck(e, sc, ns); return e->ty;
    case N_NUM:
        if (!e->isFloat && e->num > 2147483647) E(e, "int 범위(최대 2147483647)를 넘는 숫자입니다");
        return e->ty = e->isFloat ? TY_FLOAT : TY_INT;
    case N_STR: if (e->tyLit && !e->tyOk) E(e, "형식 '%s' 은(는) 값 자리에 쓸 수 없습니다 — jaw.transmittToOther(\"id\", 값, 형식) · jaw.TmCn(\"id\", 형식) 의 마지막 값에만 씁니다", e->str); return e->ty = TY_STRING;
    case N_BOOL: return e->ty = TY_BIT;
    case N_DPART: {   /* data.이름.getPart(시작, 끝) → data (0 부터 · 끝은 빠짐) */
        dataVar(e, sc, ns);
        if (e->str) {   /* (0.10.2) data.이름.f64(번호) · i32 · u8 · size() — 몇 번째 값 (바이트 = 번호 × 크기) */
            int sz = !strcmp(e->str, "size");
            if (e->args.n != (sz ? 0 : 1)) E(e, "'%s' 은(는) 값 %d개가 필요합니다 (받은 값: %d개)", e->str, sz ? 0 : 1, e->args.n);
            if (!sz) idxInt(e->args.v[0], ex(e->args.v[0], sc, ns), e->str, 0);
            return e->ty = !strcmp(e->str, "f64") ? TY_FLOAT : TY_INT;
        }
        if (e->args.n != 2) E(e, "'getPart' 은(는) 값 2개가 필요합니다 (받은 값: %d개)", e->args.n);
        for (int i = 0; i < 2; i++) idxInt(e->args.v[i], ex(e->args.v[i], sc, ns), "getPart", i);
        return e->ty = TY_DATA;
    }
    case N_ID: {
        curLine = e->line;
        Info *i = look(e->name, sc, ns);
        if (!i) {
            Node *fd; Module *fm = fnByName(e->name, &fd); if (fm) return fnRefNode(e, fm, fd);   /* (0.10.1) 함수 이름 = 함수 값 */
            if (mod_use(M, e->name)) E(e, "'%s' 은(는) 라이브러리 별칭입니다 — '%s.명령어' 형태로 쓰세요", e->name, e->name);
            E(e, "변수 '%s' 이(가) 선언되지 않았습니다 (var 형식 call %s; 으로 먼저 만드세요)", e->name, e->name);
        }
        e->info = i; if (i->hasDims) { e->dims[0] = i->dims[0]; e->dims[1] = i->dims[1]; e->hasDims = 1; }
        return e->ty = i->ty;
    }
    case N_MAT: {
        if (e->asList) {
            if (e->nrows != 1) E(e, "리스트는 [a, b, c] 처럼 한 줄로 씁니다 ('|' 는 쓸 수 없음)");
            for (int q = 0; q < e->args.n; q++) { Node *x = e->args.v[q]; if (e->comp) compMark(x, sc, ns); itemOk(x, ex(x, sc, ns), e->comp); }
            return e->ty = e->comp ? TY_COMPOUND : TY_LIST;
        }
        if (e->empty) E(e, "빈 행렬은 쓸 수 없습니다");
        for (int q = 0; q < e->args.n; q++) {
            Node *x = e->args.v[q]; int t = ex(x, sc, ns);
            if (!isNumA(x, t, 0)) E(x, "행렬에는 숫자(float)만 넣을 수 있습니다 (받은 형식: %s)", tyTxt(t, x));
        }
        e->dims[0] = e->nrows; e->dims[1] = e->rowLen[0]; e->hasDims = 1;
        return e->ty = TY_MATRIX;
    }
    case N_IDX: {
        int t = ex(e->a, sc, ns);
        if (t == TY_ANY && e->c) { idxCheck(e, sc, ns, NULL); e->anyBase = 1; return e->ty = TY_FLOAT; }
        if (isL(t) || t == TY_ANY) {
            if (e->c) E(e, "리스트 항목은 [번호] 하나로 씁니다 (예: list[2])");
            if (t == TY_ANY) e->anyBase = 1;
            int it = ex(e->b, sc, ns);
            if (it == TY_STRING && (t == TY_COMPOUND || t == TY_ANY)) { e->strKey = 1; return e->ty = TY_ANY; }   /* c["이름"] — [이름, 값] 짝 */
            if (it == TY_STRING) E(e->b, "이름으로 꺼내기 (\"이름\") 는 compound 에만 씁니다 — list 는 [번호]");
            if (it == TY_ANY) e->b->chk = TY_INT;
            else if (it != TY_INT && it != TY_BIT && !(it == TY_FLOAT && e->b->anyInt)) E(e->b, "리스트 번호는 int 여야 합니다 (받은 형식: %s)", tyTxt(it, e->b));
            return e->ty = TY_ANY;
        }
        if (t != TY_MATRIX) E(e, "[행, 열] 은 행렬에만 쓸 수 있습니다 (받은 형식: %s)", ty_name(t));
        if (!e->c) E(e, "행렬 성분은 [행, 열] 두 번호로 씁니다 (예: m[1, 2])");
        idxCheck(e, sc, ns, e->a->hasDims ? e->a->dims : NULL); return e->ty = TY_FLOAT;
    }
    case N_OBJPROP:
        if (e->colLib) {
            const char *al = mod_use(M, e->colLib); if (!al) aliasErr(e->colLib, e);
            if (e->key == K_ANIFR) { if (strcmp(al, MAG_ID)) E(e, "'%s.obj.….%s' 는 Magellan 라이브러리 값입니다 ('%s' 은(는) %s)", e->colLib, e->prop, e->colLib, al); }
            else if (e->key == K_WSQ || e->key == K_WSB || e->key == K_WPC || e->key == K_WDF) { if (strcmp(al, WAK_ID)) E(e, "'%s.obj.….%s' 는 wakppuBall 라이브러리 값입니다 ('%s' 은(는) %s)", e->colLib, e->prop, e->colLib, al); }
            else if ((e->key >= K_ROTX && e->key <= K_ROTZ) || e->key == K_COLPZ) { if (strcmp(al, BOX_ID)) E(e, "'%s.obj.….%s' 는 jook 라이브러리 값입니다 ('%s' 은(는) %s)", e->colLib, e->prop, e->colLib, al); }
            else if (strcmp(al, COL_ID) && strcmp(al, BOX_ID)) E(e, "'%s.obj.….%s' 는 colliders · jook 라이브러리 값입니다 ('%s' 은(는) %s)", e->colLib, e->prop, e->colLib, al);
        }
        if (!e->id && !M->bound) E(e, "obj.%s 처럼 id 없이 쓰려면 이 파일이 dis.BelongObj 로 오브젝트에 귀속되어 있어야 합니다 (아니면 obj.id.%s)", e->prop, e->prop);
        if (STR_KEY(e->key)) return e->ty = TY_STRING;
        if (e->key == K_ISTRIG || e->key == K_ISCOL || e->key == K_WSQ || e->key == K_WSB || e->key == K_WDF) return e->ty = TY_BIT;
        if (e->key == K_ANIFR || e->key == K_WPC) return e->ty = TY_INT;
        if (e->key == K_ZPOS || e->key == K_ZSCALE || e->key == K_ZVEL || (e->key >= K_ANGLE && e->key <= K_ROTZ) || (e->key >= K_COLPX && e->key <= K_COLPZ)) return e->ty = TY_FLOAT;   /* collidedPointX/Y/Z = 접점 (가운데 기준) */   /* obJector 의 3D 모델 · 돌아간 각도 (읽기 전용) */
        e->dims[0] = 1; e->dims[1] = 2; e->hasDims = 1; return e->ty = TY_MATRIX;
    case N_OBJKEEP:
        if (!objCtx && !M->bound) E(e, "obj.%s 은(는) dis.setObjPos / setObjScale / setObject / col.setVelocity 의 값 안이나, dis.BelongObj 로 오브젝트에 귀속된 파일에서만 쓸 수 있습니다", e->name);
        return e->ty = TY_FLOAT;
    case N_OBJVAR: {
        int nv; Info **vm = objVarsOf(e->id, &nv); Info *i = NULL;
        for (int q = 0; q < nv; q++) if (vm[q]->name == e->name) i = vm[q];
        if (!i) {
            if (vm) {
                char b[1024] = ""; for (int q = 0; q < nv; q++) { if (q) strncat(b, ", ", sizeof b - strlen(b) - 1); strncat(b, vm[q]->name, sizeof b - strlen(b) - 1); }
                E(e, "오브젝트 '%s' 에 귀속된 파일에 변수 '%s' 이(가) 없습니다 (있는 변수: %s)", e->id, e->name, nv ? b : "없음");
            }
            Info *pv = parentVarOf(e->name);   /* 귀속 선언이 없는 id (dis.cloneObj 로 만든 것 · 실행 중 귀속) — 귀속된 파일들의 같은 이름 변수 (형식이 하나일 때) */
            if (pv && !pv->clash) { e->info = pv; if (pv->hasDims) { e->dims[0] = pv->dims[0]; e->dims[1] = pv->dims[1]; e->hasDims = 1; } return e->ty = pv->ty; }
            if (pv) E(e, "귀속된 파일들에서 변수 '%s' 의 형식이 서로 달라 오브젝트 '%s' 의 것을 정할 수 없습니다 — 그 오브젝트에 귀속 선언 (dis.BelongObj(\"%s\")) 이 있는 파일을 씁니다", e->name, e->id, e->id);
            E(e, "'%s' 은(는) 오브젝트 속성이 아닙니다 (Position, Scale, Velocity, Color, Text, Xpos, Ypos, Xscale, Yscale, Xvel, Yvel, IsTrigged, TriggedId) — 귀속된 파일의 변수라면 dis.BelongObj 로 '%s' 에 파일을 귀속시키세요", e->name, e->id);
        }
        e->info = i; if (i->hasDims) { e->dims[0] = i->dims[0]; e->dims[1] = i->dims[1]; e->hasDims = 1; }
        return e->ty = i->ty;
    }
    case N_CANOBJ: {
        const char *al = mod_use(M, e->lib); if (!al) aliasErr(e->lib, e);
        if (e->btn == 't') {   /* (0.9.6b) jook.obj.id.isTouched */
            if (strcmp(al, BOX_ID)) E(e, "'%s.obj.….isTouched' 는 jook 라이브러리 값입니다 ('%s' 은(는) %s)", e->lib, e->lib, al);
            if (jbExpBlocked(al, "isTouched")) E(e, "'%s.obj.….isTouched' 은(는) 시범적 기능입니다 — 설정 「중요 설정」 에서 「시범적 기능」 을 켜고 저장 및 재시작하거나, 이 줄을 지우십시오", e->lib);
            if (!mod_uses_lib(M, OJE_ID)) E(e, "jook 은 obJector 의 3D 충돌이라 이 파일에 'Use obJector call 별칭;' 도 필요합니다");
            if (!e->id && !M->bound) E(e, "%s.obj.isTouched 처럼 id 없이 쓰려면 이 파일이 dis.BelongObj 로 오브젝트에 귀속되어 있어야 합니다 (아니면 %s.obj.id.isTouched)", e->lib, e->lib);
            return e->ty = TY_BIT;
        }
        if (strcmp(al, CAN_ID)) E(e, "'%s.obj.….isMouseTouched' 는 Canvas 라이브러리 값입니다 ('%s' 은(는) %s)", e->lib, e->lib, al);
        needDis(e, "Canvas 는 DisPlayer · obJector 의 하위 라이브러리라 이 파일에 'Use DisPlayer call 별칭;' 또는 'Use obJector call 별칭;' 도 필요합니다");
        if (!e->id && !M->bound) E(e, "%s.obj.isMouseTouched 처럼 id 없이 쓰려면 이 파일이 dis.BelongObj 로 오브젝트에 귀속되어 있어야 합니다 (아니면 %s.obj.id.isMouseTouched)", e->lib, e->lib);
        return e->ty = TY_BIT;
    }
    case N_MEMBER: {
        if (!mod_use(M, e->lib)) {   /* (0.10.1) 변수.필드 — 그 변수가 Type 으로 만든 값이면 */
            Info *vi = look(e->lib, sc, ns);
            if (vi && isRec(vi->ty)) { Node *b = node_new(N_ID, e->line, e->file); b->name = e->lib; e->k = N_FIELD; e->a = b; e->lib = NULL; return ex(e, sc, ns); }
            if (vi && !isL(vi->ty) && !dbg_has_id(e->lib)) E(e, "'%s.%s' — '.필드' 는 Type 으로 만든 값에만 씁니다 ('%s' 은(는) %s)", e->lib, e->name, e->lib, tyTxt(vi->ty, NULL));
        }
        Info *li = listOf(e->lib, sc, ns);
        if (li) {
            if (strcmp(e->name, "length")) E(e, "리스트 '%s' 에서 읽을 수 있는 값은 %s.length (항목 개수) 와 %s.find(값) 입니다", e->lib, e->lib, e->lib);
            e->lnode = lnode(e->lib, li, e->line); return e->ty = TY_INT;
        }
        const char *al = mod_use(M, e->lib);
        if (al && e->name && jbExpBlocked(al, e->name)) E(e, "'%s.%s' 은(는) 시범적 기능입니다 — 설정 「중요 설정」 에서 「시범적 기능」 을 켜고 저장 및 재시작하거나, 이 줄을 지우십시오", e->lib, e->name);
        if (!al && dbg_has_id(e->lib)) {   /* jaw.deBug(…) save as ("id") 의 값: id.bugOn · bugMsg · bugLine · bugFile · running */
            static const char *DV[] = {"bugOn", "bugMsg", "bugLine", "bugFile", "running"}; int k = -1;
            for (int q = 0; q < 5; q++) if (!strcmp(e->name, DV[q])) k = q;
            if (k < 0) E(e, "디버그 '%s' 의 값은 %s.bugOn · bugMsg · bugLine · bugFile · running 입니다 (받은 이름: %s)", e->lib, e->lib, e->name);
            e->target = M_JAW; e->key = 100 + k; return e->ty = k == 1 || k == 3 ? TY_STRING : k == 2 ? TY_INT : TY_BIT;
        }
        if (!al && !look(e->lib, sc, ns)) { Node *d = NULL; Module *o = methodFn(e, &d); if (o) { fnRefNode(e, o, d); e->fnObj = e->lib; return e->ty; } }   /* (0.10.1) hero.heal = 오브젝트의 메서드 값 */
        if (!al) aliasErr(e->lib, e);
        if (!strcmp(al, "jawbreaker")) {   /* jaw.nowYear … (지금 시각) — 편집기의 JAW_VARS 와 같게 */
            int k = jaw_now_key(e->name);
            if (!strcmp(e->name, "inputText")) { e->target = M_JAW; e->key = 10; return e->ty = TY_STRING; }   /* jaw.textInput 의 글자 (textin.c) */
            if (!strcmp(e->name, "inputDone")) { e->target = M_JAW; e->key = 11; return e->ty = TY_BIT; }
            if (!strcmp(e->name, "Lang")) { e->target = M_JAW; e->key = 13; return e->ty = TY_STRING; }
            if (!strcmp(e->name, "maxCore")) { e->target = M_JAW; e->key = 18; return e->ty = TY_INT; }   /* (0.10.1) 지금 쓰는 코어 수 (jaw.setMaxCore) */   /* (0.10.0) 게임을 켠 사람의 언어 (run.c jaw_lang) */
            if (k < 0) E(e, "jawbreaker 에 값 '%s' 이(가) 없습니다 (사용 가능: %s, inputText, inputDone, Lang, maxCore · 명령어는 %s.%s(...) 로 호출)", e->name, JAW_NOW_LIST, e->lib, e->name);
            e->target = M_JAW; e->key = k; return e->ty = k == 8 || k == 9 ? TY_FLOAT : TY_INT;
        }
        if (!strcmp(al, LM_ID)) {   /* lm.on · isHost · me · count · msgs · serial · peers */
            int k = lm_value_key(e->name);
            if (k < 0) E(e, "Locmitt 에 값 '%s' 이(가) 없습니다 (사용 가능: %s · 명령어는 %s.%s(...) 로 호출)", e->name, LM_VAL_LIST, e->lib, e->name);
            e->target = M_JAW; e->key = 200 + k; return e->ty = k <= 1 ? TY_BIT : k == 5 || k == 8 || k == 9 ? TY_STRING : k == 6 ? TY_COMPOUND : TY_INT;
        }
        if (!strcmp(al, PJ_ID)) {   /* (0.10.0a) pj.viewingX · viewingY — 지금 보는 자리 (처음 0, 0 · 한 화면 = 1) */
            int pc = !strcmp(e->name, "pcdX") ? 16 : !strcmp(e->name, "pcdY") ? 17 : 0;   /* pcdX · pcdY = 페이지 좌표 (정수 px · 페이지 맨 위 · 왼쪽 = 0) */
            if (pc) { e->target = M_JAW; e->key = pc; return e->ty = TY_INT; }
            if (strcmp(e->name, "viewingX") && strcmp(e->name, "viewingY")) E(e, "PageJaw 에 값 '%s' 이(가) 없습니다 (사용 가능: viewingX, viewingY, pcdX, pcdY · 단추는 %s.isClicked(\"id\"))", e->name, e->lib);
            e->target = M_JAW; e->key = e->name[7] == 'X' ? 14 : 15; return e->ty = TY_FLOAT;
        }
        if (!strcmp(al, COL_ID)) E(e, "colliders 라이브러리에는 변수가 없습니다 (명령어는 %s.%s(...) 로 호출)", e->lib, e->name);
        if (!strcmp(al, MAG_ID)) E(e, "Magellan 라이브러리에는 변수가 없습니다 (명령어는 %s.%s(...) 로 호출)", e->lib, e->name);
        if (!strcmp(al, BOX_ID) && !strcmp(e->name, "isColRotEnabled")) { e->target = M_JAW; e->key = 12; return e->ty = TY_BIT; }   /* jook 회전 물리가 켜졌는지 */
        if (!strcmp(al, SND_ID) || !strcmp(al, CAM_ID) || !strcmp(al, YUN_ID) || !strcmp(al, BOX_ID)) E(e, "라이브러리 '%s' (부모 포함) 에 변수 '%s' 이(가) 없습니다", al, e->name);
        if (!strcmp(al, CAN_ID)) {
            needDis(e, "Canvas 는 DisPlayer · obJector 의 하위 라이브러리라 이 파일에 'Use DisPlayer call 별칭;' 또는 'Use obJector call 별칭;' 도 필요합니다");
            const char *n = e->name;
            int t = !strcmp(n, "ScreenClicked") ? TY_BIT : !strcmp(n, "MouseX") || !strcmp(n, "MouseY") || !strcmp(n, "Wheel") || !strcmp(n, "Touch1X") || !strcmp(n, "Touch1Y") || !strcmp(n, "Touch2X") || !strcmp(n, "Touch2Y") ? TY_FLOAT : !strcmp(n, "TouchCount") ? TY_INT : !strcmp(n, "SceneName") ? TY_STRING : 0;
            if (!t) E(e, "Canvas 에 변수 '%s' 이(가) 없습니다 (사용 가능: ScreenClicked, MouseX, MouseY, Wheel, TouchCount, Touch1X, Touch1Y, Touch2X, Touch2Y, SceneName)", e->name);
            e->target = M_CAN; return e->ty = t;
        }
        if (!strcmp(al, DIS_ID) || !strcmp(al, OJE_ID)) {
            if (strcmp(e->name, "displayX") && strcmp(e->name, "displayY") && strcmp(e->name, "idWidthmode")) E(e, "DisPlayer 에 변수 '%s' 이(가) 없습니다 (사용 가능: displayX, displayY, idWidthmode)", e->name);
            e->target = M_DIS; return e->ty = !strcmp(e->name, "idWidthmode") ? TY_BIT : TY_INT;
        }
        { const JdhLib *xl = ext_find(al);
          if (xl) {
            for (int q = 0; q < xl->nvals; q++) if (!strcmp(xl->vals[q].name, e->name)) { e->target = M_EXT; e->ext = &xl->vals[q]; e->extLib = xl->id; return e->ty = ext_ty(xl->vals[q].ty); }
            E(e, "라이브러리 '%s' 에 값 '%s' 이(가) 없습니다", xl->id, e->name);
          } }
        Info *i = resolveVar(al, e->name);
        if (!i) { Node *fd; Module *fm = resolveFunc(al, e->name, &fd); if (fm) return fnRefNode(e, fm, fd); }   /* (0.10.1) g.add = 라이브러리 함수 값 */
        if (!i) E(e, "라이브러리 '%s' (부모 포함) 에 변수 '%s' 이(가) 없습니다", al, e->name);
        e->target = M_USER; e->info = i; if (i->hasDims) { e->dims[0] = i->dims[0]; e->dims[1] = i->dims[1]; e->hasDims = 1; }
        return e->ty = i->ty;
    }
    case N_FIELD: {   /* (0.10.1) 값.필드 */
        curLine = e->line;
        int t = ex(e->a, sc, ns);
        if (t == TY_ANY) E(e, "'.%s' — 리스트 · compound 항목의 타입은 실행해야 알 수 있습니다 — 먼저 'var 타입이름 call x = 항목;' 으로 받고 x.%s 를 씁니다", e->name, e->name);
        if (!isRec(t)) E(e, "'.%s' 은(는) Type 으로 만든 값의 필드에만 씁니다 (받은 형식: %s)", e->name, tyTxt(t, e->a));
        int k = rec_field(t, e->name); RecType *R = &JB_RECS[t - TY_REC];
        if (k < 0) {
            char b[512] = ""; for (int q = 0; q < R->nf && strlen(b) < 400; q++) { if (q) strcat(b, ", "); strcat(b, R->f[q].name); }
            E(e, "타입 %s 에는 필드 '%s' 이(가) 없습니다 (필드: %s)", R->name, e->name, b);
        }
        RecField *f = &R->f[k]; e->fld = k;
        if (f->hasDims) { e->dims[0] = f->dims[0]; e->dims[1] = f->dims[1]; e->hasDims = 1; }
        return e->ty = f->ty;
    }
    case N_CALL: {
        { Info *fv = e->lib ? NULL : look(e->name, sc, ns);
          if (fv && isFn(fv->ty)) {   /* (0.10.1) 함수 형식 변수로 부르기 — f(3) */
              FnSig *S = &JB_SIGS[fv->ty - TY_FN];
              if (!S->ret) E(e, "'%s' 은(는) 값을 돌려주지 않는 함수 (%s) 라 식 안에서 쓸 수 없습니다 — 문장으로 %s(…); 처럼 부릅니다", e->name, S->txt, e->name);
              fnvArgs(e, S, sc, ns); e->target = M_FNV; e->info = fv;
              if (S->ret == TY_MATRIX) { e->dims[0] = S->rd[0]; e->dims[1] = S->rd[1]; e->hasDims = 1; }
              return e->ty = S->ret;
          }
          fnFieldCall(e, sc, ns); }
        if (!e->lib && rec_find(e->name)) {   /* (0.10.1) 타입이름(필드 값, …) — 앞에서부터 · 빠진 필드는 기본값 · 타입이름(compound) = 이름으로 */
            int r = rec_find(e->name); RecType *R = &JB_RECS[r - TY_REC]; e->recCtor = r;
            if (e->args.n > R->nf) E(e, "타입 %s 의 필드는 %d개입니다 (받은 값: %d개)", R->name, R->nf, e->args.n);
            if (e->args.n == 1 && R->nf && !isL(R->f[0].ty) && e->args.v[0]->k != N_MAT) {
                int t = ex(e->args.v[0], sc, ns);
                if (t == TY_COMPOUND || t == TY_ANY) { e->strKey = 1; return e->ty = r; }   /* compound 의 [이름, 값] 짝 (fromJson · Store) → 이름으로 */
            }
            for (int q = 0; q < e->args.n; q++) {
                Node *a = e->args.v[q]; RecField *f = &R->f[q];
                if (isL(f->ty) && a->k == N_MAT) { a->asList = 1; a->comp = f->ty == TY_COMPOUND; }
                int t = ex(a, sc, ns);
                if (f->ty == TY_DATA || t == TY_DATA) E(a, "타입의 필드에는 data 를 쓸 수 없습니다");
                char w[160]; snprintf(w, sizeof w, "%s 의 필드 %s", R->name, f->name);
                if (f->ty == TY_MATRIX) needMat(a, t, f->dims, w);
                else if (!fit(a, t, f->ty)) E(a, "%s 은(는) %s 형식입니다 (받은 형식: %s)", w, ty_name(f->ty), tyTxt(t, a));
            }
            return e->ty = r;
        }
        int mn = math_n(e->name);
        Info *li = e->lib ? listOf(e->lib, sc, ns) : NULL;
        if (li) {
            if (strcmp(e->name, "find")) E(e, "'%s.%s(...)' 은(는) 값을 돌려주지 않습니다 — 식 안에서는 %s.find(값) 과 %s.length 를 씁니다", e->lib, e->name, e->lib, e->lib);
            if (e->args.n != 1) E(e, "'find' 은(는) 값 1개가 필요합니다 (받은 값: %d개)", e->args.n);
            int ft = ex(e->args.v[0], sc, ns); if (ft != TY_ANY) itemOk(e->args.v[0], ft, li->ty == TY_COMPOUND);
            e->lnode = lnode(e->lib, li, e->line); e->lfind = 1; return e->ty = TY_INT;
        }
        if (e->lib && mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), CAN_ID) && !strcmp(e->name, "isKeyInput"))
            E(e, "isKeyInput 은 jawbreaker 로 옮겼습니다 — jaw.isKeyInput(\"키\") 로 쓰세요 (Use jawbreaker call jaw;)");
        Node *ufd = NULL; Module *uf = userFn(e, &ufd);
        int jaw = e->lib ? (mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), "jawbreaker")) : !uf;
        if (!strcmp(e->name, "isKeyInput") && jaw) {
            if (e->args.n != 1) E(e, "'isKeyInput' 은(는) 값 1개가 필요합니다 (받은 값: %d개)", e->args.n);
            int kt = ex(e->args.v[0], sc, ns);
            if (!fit(e->args.v[0], kt, TY_STRING)) E(e->args.v[0], "isKeyInput 에는 키 이름(문자열)을 넣습니다 (예: \"a\", \"space\", \"up\") — 받은 형식: %s", tyTxt(kt, e->args.v[0]));
            e->canKey = 1; return e->ty = TY_BIT;
        }
        if (!strcmp(e->name, "fileExists") && jaw) {
            if (e->args.n != 1) E(e, "'fileExists' 은(는) 값 1개가 필요합니다 (받은 값: %d개)", e->args.n);
            int pt = ex(e->args.v[0], sc, ns);
            if (!fit(e->args.v[0], pt, TY_STRING)) E(e->args.v[0], "fileExists 에는 경로(문자열)를 넣습니다 (예: \"save/s.json\") — 받은 형식: %s", tyTxt(pt, e->args.v[0]));
            e->fileEx = 1; return e->ty = TY_BIT;
        }
        int zer = e->lib && mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), ZER_ID);
        if ((!strcmp(e->name, "peerOn") || !strcmp(e->name, "peerMsgs")) && jaw) E(e, "'%s' 은(는) Zerver 로 옮겼습니다 — 파일 위쪽에 'Use Zerver call zer;' 을 쓰고 zer.%s(…) 로 쓰십시오", e->name, e->name);
        int pjv = e->lib && mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), PJ_ID);
        if (pjv && !strcmp(e->name, "isClicked")) {   /* pj.isClicked("id") → bit (읽으면 지움) */
            if (e->args.n != 1) E(e, "'isClicked' 은(는) 값 1개 (\"단추 id\") 가 필요합니다 (받은 값: %d개)", e->args.n);
            int pt = ex(e->args.v[0], sc, ns); if (!fit(e->args.v[0], pt, TY_STRING)) E(e->args.v[0], "isClicked 에는 단추 id (문자열) 를 넣습니다 — 받은 형식: %s", tyTxt(pt, e->args.v[0]));
            e->pageQ = 1; return e->ty = TY_BIT;
        }
        int sto = e->lib && mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), STORE_ID);
        if (sto && (!strcmp(e->name, "has") || !strcmp(e->name, "count") || !strcmp(e->name, "length"))) {   /* db.has("모음", "키") · db.count("모음") · db.length("모음") */
            int want = !strcmp(e->name, "has") ? 2 : 1;
            if (e->args.n != want) E(e, "'%s' 은(는) 값 %d개가 필요합니다 (받은 값: %d개)", e->name, want, e->args.n);
            for (int i = 0; i < want; i++) { int pt = ex(e->args.v[i], sc, ns); if (!fit(e->args.v[i], pt, TY_STRING)) E(e->args.v[i], "%s 의 %d번째 값은 문자열 (모음 · 키 이름) 입니다 — 받은 형식: %s", e->name, i + 1, tyTxt(pt, e->args.v[i])); }
            e->storeQ = 1; return e->ty = !strcmp(e->name, "has") ? TY_BIT : TY_INT;
        }
        int wakv = e->lib && mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), WAK_ID);
        if (wakv && (!strcmp(e->name, "getVunerable") || !strcmp(e->name, "getVulnerable"))) {   /* wak.getVunerable([x, y, z], "id") → int */
            if (!mod_uses_lib(M, OJE_ID)) E(e, "getVunerable 은 3D (obJector) 에서만 씁니다");
            if (e->args.n != 2) E(e, "'%s' 은(는) 값 2개 ([x, y, z], \"id\") 가 필요합니다 (받은 값: %d개)", e->name, e->args.n);
            int p0 = ex(e->args.v[0], sc, ns), p1 = ex(e->args.v[1], sc, ns);
            if (p0 != TY_ANY && p0 != TY_MAT13 && p0 != TY_MATRIX) E(e->args.v[0], "%s 의 첫째 값은 격자 점 [x, y, z] 입니다 — 받은 형식: %s", e->name, tyTxt(p0, e->args.v[0]));
            if (!fit(e->args.v[1], p1, TY_STRING)) E(e->args.v[1], "%s 의 둘째 값은 id (문자열) 입니다 — 받은 형식: %s", e->name, tyTxt(p1, e->args.v[1]));
            e->wakQ = 1; return e->ty = TY_FLOAT;
        }
        int kefv = e->lib && mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), KEF_ID);
        if (e->name && !strcmp(e->name, "vec.")) {   /* kef.vec.id.X → float */
            if (!kefv) E(e, "'%s.vec.….%s' 는 KefRame 라이브러리 값입니다", e->lib, e->args.v[1]->str);
            e->kefQ = 2; return e->ty = TY_FLOAT;
        }
        if (kefv && !strcmp(e->name, "event")) {   /* kef.event("id") → string: 쌓인 이벤트 (도착한 포인트 · 키프레임 id) 를 하나 꺼냄 · 없으면 "" */
            if (e->args.n != 1) E(e, "'event' 은(는) 값 1개 (\"오브젝트 id\") 가 필요합니다 (받은 값: %d개)", e->args.n);
            int p0 = ex(e->args.v[0], sc, ns); if (!fit(e->args.v[0], p0, TY_STRING)) E(e->args.v[0], "event 의 값은 오브젝트 id (문자열) 입니다 — 받은 형식: %s", tyTxt(p0, e->args.v[0]));
            e->kefQ = 1; return e->ty = TY_STRING;
        }
        int sfv = e->lib && mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), SFK_ID);
        if (sfv && (!strcmp(e->name, "density") || !strcmp(e->name, "total"))) {   /* sf.density("id", 자리) → float · sf.total("id") → float */
            int den = !strcmp(e->name, "density"), want = den ? 2 : 1;
            if (e->args.n != want) E(e, den ? "'density' 은(는) 값 2개 (\"id\", 자리) 가 필요합니다 (받은 값: %d개)" : "'total' 은(는) 값 1개 (\"id\") 가 필요합니다 (받은 값: %d개)", e->args.n);
            int p0 = ex(e->args.v[0], sc, ns); if (!fit(e->args.v[0], p0, TY_STRING)) E(e->args.v[0], "%s 의 첫째 값은 기체 id (문자열) 입니다 — 받은 형식: %s", e->name, tyTxt(p0, e->args.v[0]));
            if (den) { int o3 = mod_uses_lib(M, OJE_ID), p1 = ex(e->args.v[1], sc, ns), w = o3 ? TY_MAT13 : TY_MAT12;
                if (p1 != TY_ANY && p1 != w && p1 != TY_MATRIX) E(e->args.v[1], "density 의 둘째 값은 자리 %s 입니다 — 받은 형식: %s", o3 ? "[x, y, z]" : "[x, y]", tyTxt(p1, e->args.v[1])); }
            e->sfQ = 1; return e->ty = TY_FLOAT;
        }
        int trv = e->lib && mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), TRA_ID);
        if ((trv || (e->lib && mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), FLW_ID))) && (!mod_uses_lib(M, OJE_ID) || !mod_uses_lib(M, BOX_ID))) E(e, "%s", trv ? TRA_NEED : FLW_NEED);   /* 값 (heightAt · count …) 도 */
        if (trv && !strcmp(e->name, "scatterCount")) {   /* (0.10.1) tra.scatterCount("id", "종류") → 심은 수 */
            if (e->args.n != 2) E(e, "'scatterCount' 은(는) 값 2개 (\"id\", \"종류\") 가 필요합니다 (받은 값: %d개)", e->args.n);
            for (int a = 0; a < 2; a++) { int pa = ex(e->args.v[a], sc, ns); if (!fit(e->args.v[a], pa, TY_STRING)) E(e->args.v[a], "scatterCount 의 값은 문자열 (지형 id · 종류) 입니다 — 받은 형식: %s", tyTxt(pa, e->args.v[a])); }
            e->traQ = 1; return e->ty = TY_INT;
        }
        if (e->name && !strncmp(e->name, "cave.", 5)) {   /* (0.10.1) tra.cave.id.rooms → [[x, y, z], …] · roomSizes → [[rx, ry, rz], …] · roomCount → int */
            if (!trv) E(e, "'%s.cave.…' 은(는) Terra 의 것입니다 (Use Terra call %s;)", e->lib ? e->lib : "?", e->lib ? e->lib : "tra");
            e->traQ = 1; return e->ty = !strcmp(e->name, "cave.roomCount") ? TY_INT : TY_LIST;
        }
        if (trv && !strcmp(e->name, "caveAt")) {   /* (0.10.1) tra.caveAt("동굴", [x, y, z]) → 1 = 동굴 (파낸 공기) 안 */
            if (e->args.n != 2) E(e, "'caveAt' 은(는) 값 2개 (\"동굴\", [x, y, z]) 가 필요합니다 (받은 값: %d개)", e->args.n);
            int p0 = ex(e->args.v[0], sc, ns); if (!fit(e->args.v[0], p0, TY_STRING)) E(e->args.v[0], "caveAt 의 첫째 값은 동굴 id (문자열) 입니다 — 받은 형식: %s", tyTxt(p0, e->args.v[0]));
            int p1 = ex(e->args.v[1], sc, ns); if (p1 != TY_ANY && p1 != TY_MAT13 && p1 != TY_MATRIX) E(e->args.v[1], "caveAt 의 둘째 값은 자리 [x, y, z] 입니다 — 받은 형식: %s", tyTxt(p1, e->args.v[1]));
            e->traQ = 1; return e->ty = TY_INT;
        }
        if (trv && (!strcmp(e->name, "heightAt") || !strcmp(e->name, "slopeAt"))) {   /* (0.10.1) tra.heightAt("id", [x, z]) → 세계 y · slopeAt → 경사 (도) */
            if (e->args.n != 2) E(e, "'%s' 은(는) 값 2개 (\"id\", [x, z]) 가 필요합니다 (받은 값: %d개)", e->name, e->args.n);
            int p0 = ex(e->args.v[0], sc, ns); if (!fit(e->args.v[0], p0, TY_STRING)) E(e->args.v[0], "%s 의 첫째 값은 지형 id (문자열) 입니다 — 받은 형식: %s", e->name, tyTxt(p0, e->args.v[0]));
            int p1 = ex(e->args.v[1], sc, ns); if (p1 != TY_ANY && p1 != TY_MAT12 && p1 != TY_MATRIX) E(e->args.v[1], "%s 의 둘째 값은 자리 [x, z] 입니다 — 받은 형식: %s", e->name, tyTxt(p1, e->args.v[1]));
            e->traQ = 1; return e->ty = TY_FLOAT;
        }
        int flv = e->lib && mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), FLW_ID);
        if (flv && (!strcmp(e->name, "count") || !strcmp(e->name, "mode"))) {   /* fl.count("id") → int (액체 입자 수) · fl.mode("id") → string (지금 쓰는 방식) */
            if (e->args.n != 1) E(e, "'%s' 은(는) 값 1개 (\"id\") 가 필요합니다 (받은 값: %d개)", e->name, e->args.n);
            int p0 = ex(e->args.v[0], sc, ns); if (!fit(e->args.v[0], p0, TY_STRING)) E(e->args.v[0], "%s 의 값은 액체 id (문자열) 입니다 — 받은 형식: %s", e->name, tyTxt(p0, e->args.v[0]));
            e->flQ = 1; return e->ty = !strcmp(e->name, "mode") ? TY_STRING : TY_INT;
        }
        int zq = !strcmp(e->name, "peerOn") || !strcmp(e->name, "peerMsgs") || !strcmp(e->name, "clients") || !strcmp(e->name, "ping") || !strcmp(e->name, "stats") || !strcmp(e->name, "conns") || !strcmp(e->name, "bans") || !strcmp(e->name, "idOf");
        if (zq && zer) {   /* zer.peerOn("p") · zer.peerMsgs("p") · 서버 데이터 zer.clients · ping("srv"[, 연결번호]) · stats · conns */
            int ping = !strcmp(e->name, "ping");
            if (ping && e->args.n != 1 && e->args.n != 2) E(e, "'ping' 은(는) 값 1개 (평균) 나 2개 (\"이름\", 연결번호) 가 필요합니다 (받은 값: %d개)", e->args.n);
            int idq = !strcmp(e->name, "idOf");
            if (idq && e->args.n != 2) E(e, "'idOf' 은(는) 값 2개 (\"서버 이름\", 연결번호) 가 필요합니다 (받은 값: %d개)", e->args.n);
            if (!ping && !idq && e->args.n != 1) E(e, "'%s' 은(는) 값 1개가 필요합니다 (받은 값: %d개)", e->name, e->args.n);
            int pt = ex(e->args.v[0], sc, ns);
            if (!fit(e->args.v[0], pt, TY_STRING)) E(e->args.v[0], "%s 에는 연결 이름(문자열)을 넣습니다 (예: \"p\") — 받은 형식: %s", e->name, tyTxt(pt, e->args.v[0]));
            if (e->args.n == 2) { int p2 = ex(e->args.v[1], sc, ns); if (!fit(e->args.v[1], p2, TY_INT)) E(e->args.v[1], "%s 의 둘째 값은 연결번호 (int · receive 로 받은 m[2]) 입니다 — 받은 형식: %s", e->name, tyTxt(p2, e->args.v[1])); }
            e->peerQ = 1; return e->ty = !strcmp(e->name, "peerOn") ? TY_BIT : idq ? TY_STRING : (!strcmp(e->name, "stats") || !strcmp(e->name, "conns") || !strcmp(e->name, "bans")) ? TY_COMPOUND : TY_INT;
        }
        if (zer && (!strcmp(e->name, "getHeader") || !strcmp(e->name, "getCookie"))) {   /* (0.10.1) zer.getHeader(m[4][3], "이름") · zer.getCookie(m[4][3], "이름") → string */
            if (e->args.n != 2) E(e, "'%s' 은(는) 값 2개 (머리 글자 m[4][3], \"이름\") 가 필요합니다 (받은 값: %d개)", e->name, e->args.n);
            for (int i = 0; i < 2; i++) { int t = ex(e->args.v[i], sc, ns); if (!fit(e->args.v[i], t, TY_STRING)) E(e->args.v[i], "%s 의 %s 값은 문자열입니다 — 받은 형식: %s", e->name, i ? "둘째" : "첫째", tyTxt(t, e->args.v[i])); }
            e->peerQ = 1; return e->ty = TY_STRING;
        }
        if (jaw && !strcmp(e->name, "share")) {   /* (0.10.2) jaw.share(바이트 수) → 공유 버퍼 data */
            if (e->args.n != 1) E(e, "'share' 은(는) 값 1개 (바이트 수) 가 필요합니다 (받은 값: %d개)", e->args.n);
            idxInt(e->args.v[0], ex(e->args.v[0], sc, ns), "share", 0);
            if (e->args.v[0]->k == N_NUM && !(e->args.v[0]->num >= 1 && e->args.v[0]->num <= 1073741824)) E(e->args.v[0], "share 의 크기는 1 ~ 1073741824 바이트 (1GB) 입니다");
            e->isStrf = 1; return e->ty = TY_DATA;
        }
        if (jaw && (!strcmp(e->name, "isTmed") || !strcmp(e->name, "TmCn"))) {   /* (0.10.2) 전송 받기: jaw.isTmed("id") → bit (새로 온 것이 있음) · jaw.TmCn("id"[, 형식]) → 그 형식 (빼면 string · 가장 최근 내용 · 읽음으로 표시) */
            if (e->name[0] == 'T' && e->args.n == 2) {
                int t = ex(e->args.v[0], sc, ns); if (!fit(e->args.v[0], t, TY_STRING)) E(e->args.v[0], "TmCn 의 첫 값은 문자열 (전송 id) 입니다 — 받은 형식: %s", tyTxt(t, e->args.v[0]));
                int d[2] = {0, 0}; int w = tyLitTy(e->args.v[1], d, "TmCn");
                if (w == TY_MATRIX) { e->dims[0] = d[0]; e->dims[1] = d[1]; e->hasDims = 1; }
                e->isStrf = 1; return e->ty = w;
            }
            if (e->args.n != 1) E(e, "'%s' 은(는) 값 1개 (\"전송 id\") 가 필요합니다 (받은 값: %d개)", e->name, e->args.n);
            { int t = ex(e->args.v[0], sc, ns); if (!fit(e->args.v[0], t, TY_STRING)) E(e->args.v[0], "%s 의 값은 문자열 (전송 id) 입니다 — 받은 형식: %s", e->name, tyTxt(t, e->args.v[0])); }
            e->isStrf = 1; return e->ty = e->name[0] == 'i' ? TY_BIT : TY_STRING;
        }
        if (jaw && !strcmp(e->name, "runState")) {   /* (0.10.1) jaw.runState("id" · "id.오브젝트") → int */
            if (e->args.n != 1) E(e, "'runState' 은(는) 값 1개 (\"id\" · 오브젝트 코드는 \"id.오브젝트 id\") 가 필요합니다 (받은 값: %d개)", e->args.n);
            { int t = ex(e->args.v[0], sc, ns); if (!fit(e->args.v[0], t, TY_STRING)) E(e->args.v[0], "runState 의 값은 문자열입니다 — 받은 형식: %s", tyTxt(t, e->args.v[0])); }
            if (e->args.v[0]->k == N_STR && e->args.v[0]->str) { char id[160]; snprintf(id, sizeof id, "%s", e->args.v[0]->str); { char *d = strchr(id, '.'); if (d) { *d = 0; if (!usesDis(M)) E(e->args.v[0], "\"run.오브젝트\" 꼴은 오브젝트 코드의 run 을 고릅니다 — 이 파일에 Use DisPlayer (또는 obJector) 가 있어야 합니다"); } } int ok = 0;
                for (int i = 0; i < P.ntasks && !ok; i++) { Module *tm = P.tasks[i]; for (int j = 0; j < tm->ast.n && !ok; j++) if (tm->ast.v[j]->k == N_RUN && !strcmp(rt_run_id(tm->ast.v[j], tm), id)) ok = 1; }
                if (!ok) E(e->args.v[0], "\"%s\" 라는 id 의 run 이 없습니다 — run call 이름 { } 으로 이름을 붙이거나 jaw.runId() 로 자동 id 를 보십시오", id); }
            e->isStrf = 1; return e->ty = TY_INT;
        }
        const char *sig; int sr; int sn = strf_n(e->name, &sig, &sr);
        if (sn >= 0 && jaw) {
            if (e->args.n != sn) E(e, "'%s' 은(는) 값 %d개가 필요합니다 (받은 값: %d개)", e->name, sn, e->args.n);
            for (int i = 0; i < e->args.n; i++) {
                Node *a = e->args.v[i]; int t = ex(a, sc, ns);
                if (sig[i] == 's') { if (!fit(a, t, TY_STRING)) E(a, "'%s' 의 %d번째 값은 문자열이어야 합니다 (받은 형식: %s)", e->name, i + 1, tyTxt(t, a)); }
                else if (sig[i] == 'l') { if (!isL(t)) E(a, "'%s' 의 %d번째 값은 리스트나 compound 여야 합니다 (받은 형식: %s)", e->name, i + 1, tyTxt(t, a)); }
                else if (sig[i] == 'a') { char w0[96]; snprintf(w0, sizeof w0, "'%s'", e->name); noFn(a, t, w0); }
                else if (!isNumA(a, t, 0)) E(a, "'%s' 의 %d번째 값은 숫자(번호)여야 합니다 (받은 형식: %s)", e->name, i + 1, tyTxt(t, a));
            }
            if (!strcmp(e->name, "splitStr") && !e->splitOK) E(e, "splitStr 은 리스트 변수에 바로 넣을 때만 씁니다 (예: var list call a = splitStr(s, \",\"); 또는 a = splitStr(s, \",\");)");
            e->isStrf = 1; return e->ty = sr;
        }
        if (mn >= 0 && (!e->lib || (mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), "jawbreaker"))) && !(!e->lib && uf)) {
            if (e->args.n != mn) E(e, "'%s' 은(는) 값 %d개가 필요합니다 (받은 값: %d개)", e->name, mn, e->args.n);
            int anyF = 0, t0 = TY_INT;
            for (int i = 0; i < e->args.n; i++) {
                Node *a = e->args.v[i]; int t = ex(a, sc, ns);
                if (!isNumA(a, t, 0)) E(a, "'%s' 에는 숫자만 넣을 수 있습니다 (받은 형식: %s)", e->name, tyTxt(t, a));
                if (t == TY_ANY) t = TY_FLOAT;
                if (t == TY_FLOAT) anyF = 1;
                if (!i) t0 = t;
            }
            e->isMath = 1;
            const char *r = math_r(e->name);
            if (!strcmp(r, "same")) return e->ty = t0 == TY_FLOAT ? TY_FLOAT : TY_INT;
            if (!strcmp(r, "num")) return e->ty = anyF ? TY_FLOAT : TY_INT;
            return e->ty = !strcmp(r, "int") ? TY_INT : TY_FLOAT;
        }
        if (uf) {
            if (!ufd->retTy) E(e, "함수 '%s' 은(는) 값을 돌려주지 않아서 식 안에서 쓸 수 없습니다 — 'func 형식 %s(...)' 로 만들고 returnVal(값); 으로 돌려주세요", e->name, e->name);
            fnArgs(e, ufd, sc, ns);
            e->target = M_USER; e->tmod = uf; e->tdef = ufd;
            if (ufd->retTy == TY_MATRIX) { e->dims[0] = ufd->retDims[0]; e->dims[1] = ufd->retDims[1]; e->hasDims = 1; }
            return e->ty = ufd->retTy;
        }
        if (e->lib && !mod_use(M, e->lib)) {   /* 오브젝트의 메서드 — 값을 돌려주는 것: hero.getHp() */
            Node *d = NULL; Module *o = methodFn(e, &d); if (!o) methErr(e);
            if (!d->retTy) E(e, "메서드 '%s' 은(는) 값을 돌려주지 않아서 식 안에서 쓸 수 없습니다 — 'func 형식 %s(...)' 로 만들고 returnVal(값); 으로 돌려줍니다", e->name, e->name);
            fnArgs(e, d, sc, ns);
            e->target = M_METH; e->tmod = o; e->tdef = d;
            if (d->retTy == TY_MATRIX) { e->dims[0] = d->retDims[0]; e->dims[1] = d->retDims[1]; e->hasDims = 1; }
            return e->ty = d->retTy;
        }
        if (e->lib && ext_find(mod_use(M, e->lib))) {   /* 라이브러리 명령어: "returns" 가 있으면 값을 돌려줌 */
            const JdhLib *xl = ext_find(mod_use(M, e->lib)); const JdhCmd *xc = NULL;
            for (int q = 0; q < xl->ncmds; q++) if (!strcmp(xl->cmds[q].name, e->name)) xc = &xl->cmds[q];
            if (xc && !xc->rt && xc->py) E(e, "'%s.%s(...)' 은(는) 파이썬에서 -> None 이라 값을 돌려주지 않습니다 (식 안에서 쓰려면 돌려주는 형식을 적거나 지웁니다)", e->lib, e->name);
            if (xc && !xc->rt) E(e, "'%s.%s(...)' 은(는) 값을 돌려주지 않는 명령어라 식 안에서 쓸 수 없습니다 (돌려주려면 선언에 \"returns\" 를 적습니다)", e->lib, e->name);
            call(e, sc, ns, NULL, 0);
            return e->ty = ext_ty(xc->rt);
        }
        E(e, "'%s' 은(는) 값을 돌려주지 않아서 식 안에서 쓸 수 없습니다 (식 안에서는 수학 함수와 'func 형식 이름(...)' 로 만든 함수만 쓸 수 있음)", e->name);
        return 0;
    }
    case N_UN: {
        int t = ex(e->a, sc, ns);
        if (t == TY_ANY || e->a->anyInt) e->anyInt = 1;
        if (t == TY_ANY) { e->a->chk = TY_FLOAT; t = TY_FLOAT; }
        const char *o = e->op == '!' ? "!" : "-";
        if (isL(t)) E(e, "리스트에는 '%s' 를 쓸 수 없습니다", o);
        if (t == TY_STRING) E(e, "문자열에는 '%s' 를 쓸 수 없습니다", o);
        if (t == TY_MATRIX) E(e, "행렬에는 '%s' 를 쓸 수 없습니다", o);
        if (t == TY_DATA) E(e, "data 에는 '%s' 를 쓸 수 없습니다 — 다른 형식의 변수에 옮겨서 쓰세요 (문자열과 + 로 이어 붙이면 16진수)", o);
        return e->ty = e->op == '!' ? TY_BIT : (t == TY_FLOAT ? TY_FLOAT : TY_INT);
    }
    case N_BIN: {
        int a = ex(e->a, sc, ns), b = ex(e->b, sc, ns), op = e->op;
        const char *os = op == 'l' ? "<=" : op == 'g' ? ">=" : op == 'e' ? "==" : op == 'n' ? "!=" : op == '&' ? "&&" : op == '|' ? "||" : NULL;
        char ob[3] = {(char)op, 0, 0}; if (!os) os = ob;
        if (a == TY_DATA || b == TY_DATA) {   /* data 는 계산하지 않음 — 문자열과 + 로 이으면 16진수 글자 */
            if (op == '+' && (a == TY_STRING || b == TY_STRING)) return e->ty = TY_STRING;
            E(e, "data 에는 '%s' 를 쓸 수 없습니다 — 다른 형식의 변수에 옮겨서 쓰세요 (문자열과 + 로 이어 붙이면 16진수)", os);
        }
        if (isRec(a) || isRec(b) || isFn(a) || isFn(b)) {   /* (0.10.1) 타입 · 함수 값: == · != (같은 형식끼리) 와 문자열 + 만 */
            if (op == '+' && (a == TY_STRING || b == TY_STRING)) return e->ty = TY_STRING;
            if ((op == 'e' || op == 'n') && (a == b || a == TY_ANY || b == TY_ANY)) return e->ty = TY_BIT;
            if (op == 'e' || op == 'n') E(e, "%s 와 %s 는 비교할 수 없습니다 (같은 형식끼리만)", ty_name(a), ty_name(b));
            E(e, "%s 에는 '%s' 를 쓸 수 없습니다 (== · != 와 문자열과 + 로 이어 붙이기만 됨)", ty_name(isRec(a) || isFn(a) ? a : b), os);
        }
        if ((isL(a) || isL(b)) && !(op == '+' && (a == TY_STRING || b == TY_STRING)) && !((op == 'e' || op == 'n') && (a == TY_ANY || b == TY_ANY)))
            E(e, "리스트에는 '%s' 를 쓸 수 없습니다 (항목 list[번호] 는 계산할 수 있고, 문자열과 + 로 이어 붙일 수는 있음)", os);
        if (a == TY_ANY || b == TY_ANY) {
            if (op == '+') {
                if (a == TY_STRING || b == TY_STRING) return e->ty = TY_STRING;
                if (a == TY_MATRIX || b == TY_MATRIX) E(e, "행렬에는 '+' 를 쓸 수 없습니다");
                return e->ty = TY_ANY;
            }
            if (op == 'e' || op == 'n') return e->ty = TY_BIT;
            int w = op == '%' ? TY_INT : TY_FLOAT;
            if ((a == TY_ANY || a == TY_INT || a == TY_BIT) && (b == TY_ANY || b == TY_INT || b == TY_BIT)) e->anyInt = 1;
            if (a == TY_ANY) { e->a->chk = w; a = w; }
            if (b == TY_ANY) { e->b->chk = w; b = w; }
        }
        if ((a == TY_MATRIX || b == TY_MATRIX) && !(op == '+' && (a == TY_STRING || b == TY_STRING)))
            E(e, "행렬에는 '%s' 를 쓸 수 없습니다 (성분 m[행, 열] 은 계산할 수 있고, 문자열과 + 로 이어 붙일 수는 있음)", os);
#define INTISH(x, t) ((t) != TY_FLOAT || (x)->anyInt)
        if (op == '+') {
            if (a == TY_STRING || b == TY_STRING) return e->ty = TY_STRING;
            if (INTISH(e->a, a) && INTISH(e->b, b)) e->anyInt = 1;
            return e->ty = (a == TY_FLOAT || b == TY_FLOAT) ? TY_FLOAT : TY_INT;
        }
        if (op == '-' || op == '*' || op == '/') {
            if (a == TY_STRING || b == TY_STRING) E(e, "문자열에는 '%s' 를 쓸 수 없습니다 (문자열 연결은 + 만 가능)", os);
            if (INTISH(e->a, a) && INTISH(e->b, b)) e->anyInt = 1;
            return e->ty = (a == TY_FLOAT || b == TY_FLOAT) ? TY_FLOAT : TY_INT;
        }
        if (op == '%') {
            if (a == TY_STRING || b == TY_STRING) E(e, "문자열에는 '%%' 를 쓸 수 없습니다");
            if (INTISH(e->a, a) && INTISH(e->b, b)) e->anyInt = 1;
            return e->ty = (a == TY_FLOAT || b == TY_FLOAT) ? TY_FLOAT : TY_INT;
        }
        if (op == 'e' || op == 'n') {
            if ((a == TY_STRING) != (b == TY_STRING)) E(e, "문자열과 숫자는 비교할 수 없습니다 (%s %s %s)", ty_name(a), os, ty_name(b));
            return e->ty = TY_BIT;
        }
        if (a == TY_STRING || b == TY_STRING) E(e, "문자열에는 '%s' 를 쓸 수 없습니다", os);
        return e->ty = TY_BIT;
    }
    }
    return 0;
}

/* goTo 가 닿을 수 있는 블록들: 지금 블록 → 바깥 블록 (run · func 몸통까지) */
typedef struct { NodeList *v[256]; int n; } LS;
static int findReach(NodeList *l, LS *st, Node *target, LS *out) {
    LS st2 = *st; if (st2.n < 256) st2.v[st2.n++] = l;
    for (int i = 0; i < l->n; i++) {
        Node *x = l->v[i];
        if (x == target) { *out = st2; return 1; }
        if (x->k == N_LOOP) { if (findReach(&x->body, &st2, target, out)) return 1; }
        else if (x->k == N_RUN || x->k == N_FUNC) { LS z = {{0}, 0}; if (findReach(&x->body, &z, target, out)) return 1; }
        if (x->k == N_IF) { if (findReach(&x->then, &st2, target, out)) return 1; if (findReach(&x->els, &st2, target, out)) return 1; }
    }
    return 0;
}
static void allLines(NodeList *l) {
    for (int i = 0; i < l->n; i++) {
        Node *x = l->v[i];
        M->stmtLines = jb_realloc(M->stmtLines, sizeof(int) * (M->nstmt + 1)); M->stmtLines[M->nstmt++] = x->line;
        allLines(&x->body); allLines(&x->then); allLines(&x->els);
    }
}
static void walkLabels(NodeList *l) {
    for (int i = 0; i < l->n; i++) {
        Node *x = l->v[i];
        if (x->k == N_CALL && !strcmp(x->name, "label") && x->args.n == 1 && x->args.v[0]->k == N_STR && (!x->lib || (mod_use(M, x->lib) && !strcmp(mod_use(M, x->lib), "jawbreaker")))) {
            for (int q = 0; q < M->nlabels; q++) if (!strcmp(M->labels[q].name, x->args.v[0]->str))
                E(x, "label(\"%s\") 이(가) 두 번 있습니다 (%d번째 줄 · %d번째 줄) — 한 파일 안에서 라벨 이름은 하나씩", x->args.v[0]->str, M->labels[q].line, x->line);
            if (M->nlabels < 512) { M->labels[M->nlabels].name = x->args.v[0]->str; M->labels[M->nlabels].line = x->line; M->nlabels++; }
        }
        walkLabels(&x->body); walkLabels(&x->then); walkLabels(&x->els);
    }
}
static struct { const char *name; int line; } labelSeen[512]; static int nLabelSeen; static Module *labelSeenMod;

static void call(Node *c, InfoMap **sc, int ns, CS *cs, int ncs) {
    if (c->name && !strcmp(c->name, "setCoreShare") && c->lib && mod_use(M, c->lib) && !strcmp(mod_use(M, c->lib), "jawbreaker") && (runK >= 0 || curFn))   /* (0.10.1) 변수 자리에서만 */
        E(c, "%s.setCoreShare 는 변수처럼 Use 와 run 사이 (파일 최상위) 에만 씁니다 — run{ } · 함수 안에서는 쓸 수 없습니다", c->lib);
    if (c->name && !strcmp(c->name, "setMaxCore") && c->lib && mod_use(M, c->lib) && !strcmp(mod_use(M, c->lib), "jawbreaker") && (runK >= 0 || curFn))   /* (0.10.1) 변수 자리 (Use 와 run 사이) 에서만 */
        E(c, "%s.setMaxCore 는 변수처럼 Use 와 run 사이 (파일 최상위) 에만 씁니다 — run{ } · 함수 안에서는 쓸 수 없습니다", c->lib);
    const Spec *sp = NULL; int params[64]; int np = 0;
    int ismath = math_n(c->name) >= 0, isstrf; { const char *sg; int r; isstrf = strf_n(c->name, &sg, &r) >= 0; }
    Node *dd;
    int libJaw = !c->lib || (mod_use(M, c->lib) && !strcmp(mod_use(M, c->lib), "jawbreaker"));
    if (ismath && libJaw && !(!c->lib && M->isLib && resolveFunc(M->name, c->name, &dd)))
        E(c, "'%s' 은(는) 값을 돌려주는 함수라 식 안에서 씁니다 (예: var float call y = %s(%s);)", c->name, c->name, math_n(c->name) ? "30" : "");
    if (isstrf && libJaw && !(!c->lib && M->isLib && resolveFunc(M->name, c->name, &dd)))
        E(c, "'%s' 은(는) 값을 돌려주는 함수라 식 안에서 씁니다 (예: var int call n = strLen(\"abc\");)", c->name);
#define SETSPEC(t, mod) do { np = (t)->n; memcpy(params, (t)->p, sizeof(int) * np); c->target = (mod); } while (0)
    { Info *fv = c->lib ? NULL : look(c->name, sc, ns);
      if (fv && isFn(fv->ty)) { fnvArgs(c, &JB_SIGS[fv->ty - TY_FN], sc, ns); c->target = M_FNV; c->info = fv; return; }   /* (0.10.1) f(3); */
      fnFieldCall(c, sc, ns); }
    if (!c->lib) {
        Node *def = NULL; Module *f = M->isLib ? resolveFunc(M->name, c->name, &def) : taskFunc(M, c->name, &def);
        if (f) { np = def->nparams; for (int i = 0; i < np && i < 64; i++) params[i] = def->params[i].ty; c->target = M_USER; c->tmod = f; c->tdef = def; }
        else if ((sp = spec(BUILTINS, c->name))) SETSPEC(sp, M_JAW);
        else E(c, "함수 '%s' 을(를) 찾을 수 없습니다", c->name);
    } else {
        Info *li = listOf(c->lib, sc, ns); if (li && strcmp(c->name, "find")) capRO(c, li);   /* (0.10.1) 값으로 붙잡은 리스트는 add · insert · remove · clear 못 함 */
        if (li) {
            if (!strcmp(c->name, "find")) E(c, "%s.find(값) 은(는) 번호를 돌려주는 값이라 식 안에서 씁니다 (예: var int call k = %s.find(3);)", c->lib, c->lib);
            const char *ps = !strcmp(c->name, "add") ? "v" : !strcmp(c->name, "insert") ? "iv" : !strcmp(c->name, "remove") ? "i" : !strcmp(c->name, "clear") ? "" : NULL;
            if (!ps) E(c, "리스트 명령어는 add, insert, remove, clear 입니다 (값: find, length) — 받은 이름: %s", c->name);
            if (c->args.n != (int)strlen(ps)) E(c, "'%s' 은(는) 값 %d개가 필요합니다 (받은 값: %d개)", c->name, (int)strlen(ps), c->args.n);
            for (int i = 0; i < c->args.n; i++) {
                Node *a = c->args.v[i];
                if (ps[i] == 'v' && li->ty == TY_COMPOUND) compMark(a, sc, ns);
                int t = ex(a, sc, ns);
                if (ps[i] == 'v') itemOk(a, t, li->ty == TY_COMPOUND);
                else if (t == TY_ANY) a->chk = TY_INT;
                else if (t != TY_INT && t != TY_BIT && !(t == TY_FLOAT && a->anyInt)) E(a, "리스트 번호는 int 여야 합니다 (받은 형식: %s)", tyTxt(t, a));
            }
            c->target = M_LIST; c->lnode = lnode(c->lib, li, c->line);
            return;
        }
        if (c->tagCall || !mod_use(M, c->lib)) {   /* 오브젝트의 메서드: hero.iceTea(…) · <태그>.iceTea(…) */
            Node *d = NULL; Module *o = methodFn(c, &d); if (!o) methErr(c);
            np = d->nparams; for (int i = 0; i < np && i < 64; i++) params[i] = d->params[i].ty;
            c->target = M_METH; c->tmod = o; c->tdef = d;
            goto argCheck;
        }
        const char *al = mod_use(M, c->lib);
        if (jbExpBlocked(al, c->name)) E(c, "'%s%s%s' 은(는) 시범적 기능입니다 — 설정 「중요 설정」 에서 「시범적 기능」 을 켜고 저장 및 재시작하거나, 이 줄을 지우십시오", c->lib, ".", c->name);
        if (((!strcmp(al, DIS_ID) || !strcmp(al, OJE_ID)) && !strcmp(c->name, "BelongObj")) || (!strcmp(al, CAN_ID) && !strcmp(c->name, "BelongScene"))) {
            if (!strcmp(al, CAN_ID)) needDis(c, "Canvas 는 DisPlayer · obJector 의 하위 라이브러리라 이 파일에 'Use DisPlayer call 별칭;' 또는 'Use obJector call 별칭;' 도 필요합니다");
            if (!c->belongOk) E(c, "%s 은(는) .jb 파일의 run{ } 바로 안에 씁니다 (if · loop · 함수 안은 안 됨) — 그 파일 전체가 귀속됩니다", c->name);
            c->target = M_BELONG; return;
        }
        if (!strcmp(al, CAN_ID)) {
            needDis(c, "Canvas 는 DisPlayer · obJector 의 하위 라이브러리라 이 파일에 'Use DisPlayer call 별칭;' 또는 'Use obJector call 별칭;' 도 필요합니다");
            char key[128]; snprintf(key, sizeof key, "%s%s", c->canObj ? "obj." : "", c->name);
            sp = spec(CAN_FUNCS, key);
            if (!sp) {
                if (!strcmp(c->name, "setExistableScene")) E(c, "setExistableScene 은 %s.obj.setExistableScene(\"장면\", \"id\"); 로 씁니다", c->lib);
                char pre[64]; snprintf(pre, sizeof pre, "%s.", c->lib);
                E(c, "Canvas 에 '%s%s' 명령어가 없습니다 (사용 가능: %s · 값: ScreenClicked, MouseX, MouseY, Wheel, TouchCount, Touch1X, Touch1Y, Touch2X, Touch2Y, SceneName)", c->canObj ? "obj." : "", c->name, specList(CAN_FUNCS, pre, 0));
            }
            SETSPEC(sp, M_CAN);
        } else if (!strcmp(al, SND_ID)) {
            if (!mod_uses_lib(M, MAG_ID) || !usesDisp(M)) E(c, "soundMaster 는 Magellan(DisPlayer · obJector 하위)의 하위 라이브러리라 이 파일에 'Use DisPlayer call 별칭;' (또는 obJector) 과 'Use Magellan call 별칭;' 도 필요합니다");
            char key[128]; snprintf(key, sizeof key, "%s%s", c->sub && !strcmp(c->sub, "spk") ? "spk." : "", c->name);
            sp = spec(SND_FUNCS, key);
            if (!sp) {
                if (!strcmp(c->name, "belongto") || !strcmp(c->name, "belongSpeakerto")) E(c, "스피커 귀속은 %s.spk.스피커id.belongto(\"오브젝트 id\"); 로 씁니다", c->lib);
                char pre[64]; snprintf(pre, sizeof pre, "%s.", c->lib);
                E(c, "soundMaster 에 '%s%s%s' 명령어가 없습니다 (사용 가능: %s)", c->sub ? c->sub : "", c->sub ? ".id." : "", c->name, specList(SND_FUNCS, pre, 2));
            }
            SETSPEC(sp, M_SND);
        } else if (!strcmp(al, CAM_ID)) {
            if (!mod_uses_lib(M, CAN_ID) || !usesDisp(M)) E(c, "SeongBin 은 Canvas(DisPlayer · obJector 하위)의 하위 라이브러리라 이 파일에 'Use DisPlayer call 별칭;' (또는 obJector) 과 'Use Canvas call 별칭;' 도 필요합니다");
            char key[128]; snprintf(key, sizeof key, "%s%s", c->sub && !strcmp(c->sub, "cam") ? "cam." : "", c->name);
            sp = spec(CAM_FUNCS, key);
            if (!sp) {
                char k2[128]; snprintf(k2, sizeof k2, "cam.%s", c->name);
                if (!c->sub && spec(CAM_FUNCS, k2)) E(c, "%s 은(는) 카메라마다 씁니다 — %s.cam.카메라id.%s(…);", c->name, c->lib, c->name);
                char pre[64]; snprintf(pre, sizeof pre, "%s.", c->lib);
                E(c, "SeongBin 에 '%s%s%s' 명령어가 없습니다 (사용 가능: %s)", c->sub ? c->sub : "", c->sub ? ".id." : "", c->name, specList(CAM_FUNCS, pre, 3));
            }
            SETSPEC(sp, M_CAM);
        } else if (!strcmp(al, KEF_ID)) {
            if (!mod_uses_lib(M, WAK_ID) || !usesDisp(M)) E(c, "KefRame 은 wakppuBall (DisPlayer · obJector 하위) 의 하위 라이브러리라 이 파일에 'Use DisPlayer call 별칭;' (또는 obJector) 과 'Use wakppuBall call 별칭;' 도 필요합니다");
            const Spec *T = mod_uses_lib(M, OJE_ID) ? KEF_FUNCS3 : KEF_FUNCS2;
            sp = spec(T, c->name);
            if (!sp) { char pre[64]; snprintf(pre, sizeof pre, "%s.", c->lib); E(c, "KefRame 에 '%s' 명령어가 없습니다 (사용 가능: %s · 값: %sevent(\"id\"))", c->name, specList(T, pre, 0), pre); }
            SETSPEC(sp, M_KEF);
        } else if (!strcmp(al, WAK_ID)) {
            needDis(c, "wakppuBall 은 DisPlayer · obJector 의 하위 라이브러리라 이 파일에 'Use DisPlayer call 별칭;' 또는 'Use obJector call 별칭;' 도 필요합니다");
            const Spec *T = mod_uses_lib(M, OJE_ID) ? WAK_FUNCS3 : WAK_FUNCS2;
            sp = spec(T, c->name);
            if (!sp) { char pre[64]; snprintf(pre, sizeof pre, "%s.", c->lib); E(c, "wakppuBall 에 '%s' 명령어가 없습니다 (사용 가능: %s · 말랑함은 머티리얼 다섯째 칸으로: setMaterial(\"id\", 마찰, 밀도, 반발, [분할, 블렌딩, 강성, 감쇠]))", c->name, specList(T, pre, 0)); }
            SETSPEC(sp, M_WAK);
        } else if (!strcmp(al, SFK_ID)) {
            needDis(c, "SteamFunk 는 DisPlayer · obJector 의 하위 라이브러리라 이 파일에 'Use DisPlayer call 별칭;' 또는 'Use obJector call 별칭;' 도 필요합니다");
            const Spec *T = mod_uses_lib(M, OJE_ID) ? SFK_FUNCS3 : SFK_FUNCS2;
            sp = spec(T, c->name); if (sp && !strcmp(c->name, "setWind") && c->args.n == 6) sp = T == SFK_FUNCS3 ? &RWIND3 : &RWIND2;
            if (!sp) { char pre[64]; snprintf(pre, sizeof pre, "%s.", c->lib); E(c, "SteamFunk 에 '%s' 명령어가 없습니다 (사용 가능: %s · 값: %sdensity(\"id\", 자리) · %stotal(\"id\"))", c->name, specList(T, pre, 0), pre, pre); }
            SETSPEC(sp, M_SFK);
        } else if (!strcmp(al, GLM_ID)) {
            sp = spec(GLM_FUNCS, c->name);
            if (!sp) { char pre[64]; snprintf(pre, sizeof pre, "%s.", c->lib); E(c, "GLManager 에 '%s' 명령어가 없습니다 (사용 가능: %s)", c->name, specList(GLM_FUNCS, pre, 0)); }
            P.gl = 1;   /* 어느 파일에서든 glm.setGL(); 이 있으면 프로젝트 전체 (창을 만들기 전에 정해야 해서 검사 때) */
            SETSPEC(sp, M_GLM);
        } else if (!strcmp(al, OPX_ID)) {
            if (!mod_uses_lib(M, OJE_ID)) E(c, "optix 는 obJector (3D) 의 빛이라 이 파일에 'Use obJector call 별칭;' 도 필요합니다");
            sp = spec(OPX_FUNCS, c->name);
            if (!sp) { char pre[64]; snprintf(pre, sizeof pre, "%s.", c->lib); E(c, "optix 에 '%s' 명령어가 없습니다 (사용 가능: %s)", c->name, specList(OPX_FUNCS, pre, 0)); }
            if (!strcmp(c->name, "setLight") && c->args.n == 5) sp = &OPX_SPOT;
            if (!strcmp(c->name, "setLight") && c->args.n != 3 && c->args.n != 5) E(c, "'setLight' 은(는) 값 3개 (점광: [x, y, z], 세기, \"#색\") 또는 5개 (방향광: … , 방향 [dx, dy, dz] 또는 \"모델 id\", 원뿔 각) 가 필요합니다 (받은 값: %d개)", c->args.n);
            SETSPEC(sp, M_OPX);
        } else if (!strcmp(al, TRA_ID)) {
            if (!mod_uses_lib(M, OJE_ID) || !mod_uses_lib(M, BOX_ID)) E(c, "%s", TRA_NEED);   /* (0.10.1) obJector → jook → Terra */
            sp = spec(TRA_FUNCS, c->name);
            if (!sp) { char pre[64]; snprintf(pre, sizeof pre, "%s.", c->lib); E(c, "Terra 에 '%s' 명령어가 없습니다 (사용 가능: %s · 값: %sheightAt(\"id\", [x, z]) · %sslopeAt(\"id\", [x, z]) · %sscatterCount(\"id\", \"종류\"))", c->name, specList(TRA_FUNCS, pre, 0), pre, pre, pre); }
            SETSPEC(sp, M_TRA);
        } else if (!strcmp(al, FLW_ID)) {
            if (!mod_uses_lib(M, OJE_ID) || !mod_uses_lib(M, BOX_ID)) E(c, "%s", FLW_NEED);   /* (0.10.1) obJector → jook → Fluwery */
            sp = spec(FLW_FUNCS, c->name); if (sp && !strcmp(c->name, "setAutoSimplify") && c->args.n == 2) sp = &FLW_AUTO2;
            if (!sp) { char pre[64]; snprintf(pre, sizeof pre, "%s.", c->lib); E(c, "Fluwery 에 '%s' 명령어가 없습니다 (사용 가능: %s · 값: %scount(\"id\") · %smode(\"id\"))", c->name, specList(FLW_FUNCS, pre, 0), pre, pre); }
            if (!strcmp(c->name, "setMode") && c->args.n == 2 && c->args.v[1] && c->args.v[1]->k == N_STR) {   /* 글자 그대로면 검사 때 */
                const char *m = c->args.v[1]->str; if (strcmp(m, "height") && strcmp(m, "particle") && strcmp(m, "visual")) E(c->args.v[1], "액체 방식은 \"height\" · \"particle\" · \"visual\" 중 하나입니다 (받은 값: \"%s\")", m);
            }
            SETSPEC(sp, M_FLW);
        } else if (!strcmp(al, YUN_ID)) {
            if (!mod_uses_lib(M, OJE_ID)) E(c, "YunMint 는 obJector 의 3D 카메라라 이 파일에 'Use obJector call 별칭;' 도 필요합니다");
            char key[128]; snprintf(key, sizeof key, "%s%s", c->sub && !strcmp(c->sub, "cam") ? "cam." : "", c->name);
            sp = spec(YUN_FUNCS, key);
            if (!sp) {
                char k2[128]; snprintf(k2, sizeof k2, "cam.%s", c->name);
                if (!c->sub && spec(YUN_FUNCS, k2)) E(c, "%s 은(는) 카메라마다 씁니다 — %s.cam.카메라id.%s(…);", c->name, c->lib, c->name);
                char pre[64]; snprintf(pre, sizeof pre, "%s.", c->lib);
                E(c, "YunMint 에 '%s%s%s' 명령어가 없습니다 (사용 가능: %s)", c->sub ? c->sub : "", c->sub ? ".id." : "", c->name, specList(YUN_FUNCS, pre, 3));
            }
            SETSPEC(sp, M_YUN);
        } else if (!strcmp(al, BOX_ID)) {
            if (!mod_uses_lib(M, OJE_ID)) E(c, "jook 은 obJector 의 3D 충돌이라 이 파일에 'Use obJector call 별칭;' 도 필요합니다");
            char key[128]; snprintf(key, sizeof key, "%s%s", c->canObj ? "obj." : "", c->name);
            sp = matSpec(c, spec(BOX_FUNCS, key));
            if (!sp) { char pre[64]; snprintf(pre, sizeof pre, "%s.", c->lib); E(c, "jook 에 '%s%s' 명령어가 없습니다 (사용 가능: %s · 값: obj.id.Xvel · Yvel · Zvel · isCollided · collidedObj · collidedObjId · collidedPointX · Y · Z · IsTrigged · TriggedId)", c->canObj ? "obj." : "", c->name, specList(BOX_FUNCS, pre, 1)); }
            if (c->canObj && !c->objId) {
                if (!M->bound) E(c, "%s.obj.%s(…) 처럼 id 없이 쓰려면 이 파일이 dis.BelongObj 로 오브젝트에 귀속되어 있어야 합니다 (아니면 %s.obj.id.%s(…))", c->lib, c->name, c->lib, c->name);
                Node *s0 = node_new(N_STR, c->line, c->file); s0->str = jb_strdup("");
                nl_push(&c->args, NULL); memmove(&c->args.v[1], &c->args.v[0], sizeof(Node*) * (c->args.n - 1)); c->args.v[0] = s0;
                c->objId = 1;
            }
            SETSPEC(sp, M_BOX);
        } else if (!strcmp(al, MAG_ID)) {
            needDis(c, "Magellan 은 DisPlayer · obJector 의 하위 라이브러리라 이 파일에 'Use DisPlayer call 별칭;' 또는 'Use obJector call 별칭;' 도 필요합니다");
            char key[128]; snprintf(key, sizeof key, "%s%s", c->canObj ? "obj." : "", c->name);
            sp = spec(MAG_FUNCS, key);
            if (!sp) E(c, "Magellan 에 '%s%s' 명령어가 없습니다 (사용 가능: %s)", c->canObj ? "obj." : "", c->name, specList(MAG_FUNCS, "", 1));
            if (c->canObj && !c->objId) {
                if (!M->bound) E(c, "%s.obj.%s(…) 처럼 id 없이 쓰려면 이 파일이 dis.BelongObj 로 오브젝트에 귀속되어 있어야 합니다 (아니면 %s.obj.id.%s(…))", c->lib, c->name, c->lib, c->name);
                Node *s0 = node_new(N_STR, c->line, c->file); s0->str = jb_strdup("");
                nl_push(&c->args, NULL); memmove(&c->args.v[1], &c->args.v[0], sizeof(Node*) * (c->args.n - 1)); c->args.v[0] = s0;
                c->objId = 1;
            }
            SETSPEC(sp, M_MAG);
        } else if (!strcmp(al, PJ_ID)) {
            sp = spec(PJ_FUNCS, c->name);
            if (!sp) { char pre[64]; snprintf(pre, sizeof pre, "%s.", c->lib); E(c, "PageJaw 에 '%s' 명령어가 없습니다 (사용 가능: %s · 값: %sisClicked(\"id\"))", c->name, specList(PJ_FUNCS, pre, 0), pre); }
            SETSPEC(sp, M_JAW); c->page = 1;
        } else if (!strcmp(al, STORE_ID)) {
            sp = spec(STORE_FUNCS, c->name);
            if (!sp) { char pre[64]; snprintf(pre, sizeof pre, "%s.", c->lib); E(c, "Store 에 '%s' 명령어가 없습니다 (사용 가능: %s · 값: %shas(\"모음\", \"키\") · %scount(\"모음\") · %slength(\"모음\"))", c->name, specList(STORE_FUNCS, pre, 0), pre, pre, pre); }
            SETSPEC(sp, M_JAW); c->store = 1;
        } else if (!strcmp(al, LM_ID)) {
            sp = spec(LM_FUNCS, c->name);
            if (!sp) { char pre[64]; snprintf(pre, sizeof pre, "%s.", c->lib); E(c, "Locmitt 에 '%s' 명령어가 없습니다 (사용 가능: %s · 값: %s)", c->name, specList(LM_FUNCS, pre, 0), LM_VAL_LIST); }
            SETSPEC(sp, M_JAW); c->lm = 1;
        } else if (!strcmp(al, ZER_ID)) {
            sp = spec(ZER_FUNCS, c->name);
            if (!sp) { char pre[64]; snprintf(pre, sizeof pre, "%s.", c->lib); E(c, "Zerver 에 '%s' 명령어가 없습니다 (사용 가능: %s · 값: %speerOn(\"이름\") · %speerMsgs(\"이름\"))", c->name, specList(ZER_FUNCS, pre, 0), pre, pre); }
            SETSPEC(sp, M_JAW);
            zerH = !strcmp(c->name, "handle");
        } else if (!strcmp(al, "jawbreaker")) {
            if (spec(ZER_FUNCS, c->name)) E(c, "'%s' 은(는) Zerver 로 옮겼습니다 — 파일 위쪽에 'Use Zerver call zer;' 을 쓰고 zer.%s(…) 로 쓰십시오", c->name, c->name);
            sp = spec(BUILTINS, c->name);
            if (!sp) E(c, "jawbreaker 라이브러리에 '%s' 명령어가 없습니다 (사용 가능: %s)", c->name, specList(BUILTINS, "", 0));
            SETSPEC(sp, M_JAW);
            if ((!strcmp(c->name, "breakRun") || !strcmp(c->name, "freezeRun") || !strcmp(c->name, "reviveRun")) && c->args.n == 1 && c->args.v[0] && c->args.v[0]->k == N_STR && c->args.v[0]->str) {   /* (0.10.1) 글자로 쓴 id 는 검사 때 확인 */
                char id[160]; snprintf(id, sizeof id, "%s", c->args.v[0]->str); { char *d = strchr(id, '.'); if (d) { *d = 0; if (!usesDis(M)) E(c->args.v[0], "\"run.오브젝트\" 꼴은 오브젝트 코드의 run 을 고릅니다 — 이 파일에 Use DisPlayer (또는 obJector) 가 있어야 합니다"); } } int ok = 0;   /* "run.오브젝트" 는 run 부분만 */
                for (int i = 0; i < P.ntasks && !ok; i++) { Module *tm = P.tasks[i]; for (int j = 0; j < tm->ast.n && !ok; j++) if (tm->ast.v[j]->k == N_RUN && !strcmp(rt_run_id(tm->ast.v[j], tm), id)) ok = 1; }
                if (!ok) E(c->args.v[0], "\"%s\" 라는 id 의 run 이 없습니다 — run call 이름 { } 으로 이름을 붙이거나 jaw.runId() 로 자동 id 를 보십시오", id);
            }
        } else if (!strcmp(al, OJE_ID)) {   /* obJector: 3D 명령 + DisPlayer 와 같은 이름의 명령 (2D 는 UI) */
            static const Spec OJE_ROT = {"rotateObj",3,{S_,A_,I_}};   /* 3D 모델: [x, y, z] 축마다 (rotateModel 과 같은 뜻) · UI (2D) 는 각도 — 실행 때 오브젝트로 가름 */
            static const Spec OJE_ROT4 = {"rotateObj",4,{S_,S_,F_,I_}};   /* (0.9.3) oje.rotateObj("id", "축", 각도, 이징) for ms; — 3D 모델 · 축 하나 · 이징 0 ~ 6 (moveEase 와 같음 · 0 = 없음) */
            static const Spec OJE_GLOW = {"setLight",3,{S_,F_,C_}};   /* (0.9.3) oje.setLight("id", 세기, 색) = 자체 발광 (2 인자는 빛 방향) */
            sp = spec(OJE_FUNCS, c->name); if (sp && !strcmp(c->name, "setLight") && c->args.n == 3) sp = &OJE_GLOW; if (!sp && !strcmp(c->name, "rotateObj")) sp = c->args.n == 4 ? &OJE_ROT4 : &OJE_ROT; if (!sp) sp = spec(DIS_FUNCS, c->name);
            if (sp && !strcmp(c->name, "setTilemap")) sp = NULL;
            if (sp && !strcmp(c->name, "setPoint") && c->args.n == 2 && c->args.v[0] && c->args.v[0]->k == N_MAT) { Node *t = c->args.v[0]; c->args.v[0] = c->args.v[1]; c->args.v[1] = t; }   /* (KefRame) oje.setPoint([x, y, z], "id") 순서도 됨 */
            if (!sp) E(c, "obJector 에 '%s' 명령어가 없습니다 (3D: %s · 그 밖에 DisPlayer 와 같은 명령)", c->name, specList(OJE_FUNCS, "", 0));
            SETSPEC(sp, M_DIS); c->oje = 1;
        } else if (!strcmp(al, DIS_ID)) {
            static const Spec DIS_PT = {"setPoint",2,{S_,M12}};   /* (KefRame) dis.setPoint([x, y], "id") = 보이지 않는 2D 포인트 (("id", [x, y]) 도 됨) */
            sp = spec(DIS_FUNCS, c->name);
            if (!sp && !strcmp(c->name, "setPoint")) { sp = &DIS_PT; if (c->args.n == 2 && c->args.v[0] && c->args.v[0]->k == N_MAT) { Node *t = c->args.v[0]; c->args.v[0] = c->args.v[1]; c->args.v[1] = t; } }
            if (!sp) E(c, "DisPlayer 에 '%s' 명령어가 없습니다 (사용 가능: %s)", c->name, specList(DIS_FUNCS, "", 0));
            SETSPEC(sp, M_DIS);
        } else if (!strcmp(al, COL_ID)) {
            if (mod_uses_lib(M, OJE_ID)) E(c, "colliders 는 DisPlayer 전용입니다 — obJector (3D) 와는 쓸 수 없습니다");
            needDis(c, "colliders 는 DisPlayer 의 하위 라이브러리라 이 파일에 'Use DisPlayer call 별칭;' 도 필요합니다");
            if (!strcmp(c->name, "setColliderof")) E(c, "setColliderof 는 setLink 로 바뀌었습니다 — dis.setLink(\"id1\", \"id2\"); (둘이 묶여 같이 움직임)");
            char key[128]; snprintf(key, sizeof key, "%s%s", c->canObj ? "obj." : "", c->name);
            sp = matSpec(c, spec(COL_FUNCS, key));
            if (!sp) { char pre[64]; snprintf(pre, sizeof pre, "%s.", c->lib); E(c, "colliders 에 '%s%s' 명령어가 없습니다 (사용 가능: %s)", c->canObj ? "obj." : "", c->name, specList(COL_FUNCS, pre, 1)); }
            if (c->canObj && !c->objId) {
                if (!M->bound) E(c, "%s.obj.%s(…) 처럼 id 없이 쓰려면 이 파일이 dis.BelongObj 로 오브젝트에 귀속되어 있어야 합니다 (아니면 %s.obj.id.%s(…))", c->lib, c->name, c->lib, c->name);
                Node *s0 = node_new(N_STR, c->line, c->file); s0->str = jb_strdup("");
                nl_push(&c->args, NULL); memmove(&c->args.v[1], &c->args.v[0], sizeof(Node*) * (c->args.n - 1)); c->args.v[0] = s0;
                c->objId = 1;
            }
            SETSPEC(sp, M_COL);
        } else if (ext_find(al)) {
            const JdhLib *xl = ext_find(al); const JdhCmd *xc = NULL;
            for (int q = 0; q < xl->ncmds; q++) if (!strcmp(xl->cmds[q].name, c->name)) xc = &xl->cmds[q];
            if (!xc && !strncmp(xl->id, "js:", 3)) E(c, "%s 에 맨 위 단계의 function %s(...) 이(가) 없습니다 (이름이 _ 로 시작하면 부를 수 없음)", xl->id + 3, c->name);
            if (!xc && !strncmp(xl->id, "py:", 3)) E(c, "%s 에 맨 위 단계의 def %s(...) 이(가) 없습니다 (이름이 _ 로 시작하면 부를 수 없음)", xl->id + 3, c->name);
            if (!xc) E(c, "라이브러리 '%s' 에 '%s' 명령어가 없습니다", xl->id, c->name);
            np = xc->np; for (int i = 0; i < np; i++) params[i] = ext_ty(xc->p[i].t);
            if (xc->py) {   /* 기본값이 있는 매개변수 · *args — 받은 개수만큼 (넘는 것은 아무 값) */
                int n = c->args.n;
                if (n < xc->npmin || (!xc->varg && n > np)) {
                    if (xc->varg) E(c, "'%s' 은(는) 값 %d개 이상이 필요합니다 (받은 값: %d개)", c->name, xc->npmin, n);
                    if (xc->npmin != np) E(c, "'%s' 은(는) 값 %d ~ %d개가 필요합니다 (받은 값: %d개)", c->name, xc->npmin, np, n);
                }
                else { if (n > 64) E(c, "'%s' 에 값이 너무 많습니다 (64개까지)", c->name); for (int i = np; i < n; i++) params[i] = TY_ANY; np = n; }
            }
            c->target = M_EXT; c->ext = xc; c->extLib = xl->id;
        } else {
            Node *def = NULL; Module *f = resolveFunc(al, c->name, &def);
            if (!f) E(c, "라이브러리 '%s' (부모 포함) 에 함수 '%s' 이(가) 없습니다", al, c->name);
            np = def->nparams; for (int i = 0; i < np && i < 64; i++) params[i] = def->params[i].ty;
            c->target = M_USER; c->tmod = f; c->tdef = def;
        }
    }
argCheck:;
    int T_ = c->target;
#define IS(mod, nm) (T_ == (mod) && !strcmp(c->name, nm))
    if (IS(M_JAW, "setVarHouse") && c->args.n == 1) { int t = ex(c->args.v[0], sc, ns); if (t != TY_ANY && t != TY_DATA) E(c->args.v[0], "setVarHouse 에는 공유 버퍼 (var data call 이름 = jaw.share(바이트 수);) 를 넣습니다 — 받은 형식: %s", tyTxt(t, c->args.v[0])); }
    if (IS(M_JAW, "transmittToOther") && c->args.n == 3) {   /* (0.10.2) jaw.transmittToOther("id", 값, 형식); — 내용 = 변수 · 식 (그 형식이어야 함) */
        int d[2] = {0, 0}; int w = tyLitTy(c->args.v[2], d, "transmittToOther"); Node *v = c->args.v[1]; int t = ex(v, sc, ns);
        if (w == TY_MATRIX) { if (t != TY_ANY && (t != TY_MATRIX || (v->hasDims && (v->dims[0] != d[0] || v->dims[1] != d[1])))) E(v, "transmittToOther: 내용은 %s 이어야 합니다 (받은 형식: %s)", c->args.v[2]->str, tyTxt(t, v)); }
        else if (!fit(v, t, w)) E(v, "transmittToOther: 내용은 %s 이어야 합니다 (받은 형식: %s)", c->args.v[2]->str, tyTxt(t, v));
        np = 3; params[0] = TY_STRING; params[1] = TY_ANY; params[2] = TY_ANY;
    }
    if (IS(M_JAW, "extends") && !c->extOk) E(c, "jaw.extends(\"부모.jb\"); 는 .jb 파일의 run{ } 맨 위 (첫 줄) 에 파일마다 한 번 씁니다");
    if (IS(M_JAW, "return") && c->args.n == 1) {
        if (!curFn) E(c, "returnVal(값) 은 값을 돌려주는 함수(func 형식 이름(...) { }) 안에서만 씁니다");
        if (!curFn->retTy && !*curFn->name) E(c, "이 익명 함수는 값을 돌려주지 않습니다 — func(…) 형식 { } 처럼 ) 뒤에 돌려줄 형식을 쓰세요");
        if (!curFn->retTy) E(c, "함수 '%s' 은(는) 값을 돌려주지 않습니다 — 'func 형식 %s(...)' 처럼 돌려줄 형식을 쓰세요", curFn->name, curFn->name);
        Node *a = c->args.v[0];
        if (isL(curFn->retTy) && a->k == N_MAT) { a->asList = 1; a->comp = curFn->retTy == TY_COMPOUND; }
        int t = ex(a, sc, ns);
        char who[128]; if (*curFn->name) snprintf(who, sizeof who, "함수 '%s'", curFn->name); else snprintf(who, sizeof who, "익명 함수");
        if (curFn->retTy == TY_MATRIX) { char w[160]; snprintf(w, sizeof w, "%s 이(가) 돌려줄 값", who); needMat(a, t, curFn->retDims, w); }
        else if (!fit(a, t, curFn->retTy)) E(a, "%s 값을 돌려줄 수 없습니다 (%s 은(는) %s 를 돌려줌)", tyTxt(t, a), who, ty_name(curFn->retTy));
        c->ret = 1; c->retTy = curFn->retTy; c->retDims[0] = curFn->retDims[0]; c->retDims[1] = curFn->retDims[1]; return;
    }
    if (IS(M_SND, "break") && c->args.n == 2) { np = 2; params[0] = TY_STRING; params[1] = TY_BIT; }
    if (IS(M_SND, "break") && c->args.n > 2) E(c, "sou.break 는 (\"스피커\") 또는 (\"스피커\", 페이드 무시 bit) 입니다 (받은 값: %d개)", c->args.n);
    if (IS(M_DIS, "setPolyPanel") && c->args.n == 5) { np = 5; params[0] = params[1] = params[2] = TY_MAT12; params[3] = TY_STRING; params[4] = TY_COLOR; }
    if (IS(M_DIS, "setPolyPanel") && c->args.n != 5 && c->args.n != 6) E(c, "setPolyPanel 은 꼭짓점 3개 또는 4개 ([x, y]) 다음에 \"id\" · 색을 씁니다 (예: oje.setPolyPanel([0, 0], [2, 0], [1, 2], \"tri\", \"#ffffff\");)");
    if (IS(M_DIS, "setObjPlg") && c->args.n == 5) { np = 5; params[0] = params[1] = params[2] = TY_MAT12; params[3] = TY_STRING; params[4] = TY_COLOR; }
    if (IS(M_DIS, "setObjPlg") && c->args.n != 5 && c->args.n != 6) E(c, "setObjPlg 는 꼭짓점 3개 또는 4개 다음에 \"id\" · 색을 씁니다 (예: dis.setObjPlg([0, 0], [100, 0], [50, 80], \"tri\", \"#ffffff\");)");
    if (IS(M_JAW, "label") && c->args.n == 1) {
        Node *a = c->args.v[0];
        if (a->k != N_STR) E(a, "label 이름은 따옴표 안의 문자열 상수여야 합니다 (예: label(\"메뉴\");)");
        for (const char *p = a->str; *p; p++) if (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r' || *p == '"' || *p == '\f' || *p == '\v') E(a, "label 이름은 빈칸 없이 한 단어로 씁니다 (받은 값: \"%s\")", a->str);
        if (!*a->str) E(a, "label 이름은 빈칸 없이 한 단어로 씁니다 (받은 값: \"%s\")", a->str);
        if (labelSeenMod != M) { labelSeenMod = M; nLabelSeen = 0; }
        for (int q = 0; q < nLabelSeen; q++) if (!strcmp(labelSeen[q].name, a->str) && labelSeen[q].line != c->line)
            E(a, "label(\"%s\") 이(가) 두 번 있습니다 (%d번째 줄 · %d번째 줄) — 한 파일 안에서 라벨 이름은 하나씩", a->str, labelSeen[q].line, c->line);
        if (nLabelSeen < 512) { labelSeen[nLabelSeen].name = a->str; labelSeen[nLabelSeen].line = c->line; nLabelSeen++; }
    }
    if (IS(M_JAW, "goTo") && c->args.n == 1 && c->args.v[0]->k == N_STR) {
        if (!M->labelsBuilt) { M->labelsBuilt = 1; walkLabels(&M->ast); }
        Node *a = c->args.v[0]; int ln = -1;
        for (int q = 0; q < M->nlabels; q++) if (!strcmp(M->labels[q].name, a->str)) ln = M->labels[q].line;
        if (ln < 0) E(a, "goTo(\"%s\"): 이 파일에 label(\"%s\"); 이(가) 없습니다", a->str, a->str);
        c->gotoLabel = a->str;
        Node *nn = node_new(N_NUM, a->line, a->file); nn->num = ln; snprintf(nn->raw, sizeof nn->raw, "%d", ln);
        c->args.v[0] = nn;
    }
    if (T_ == M_KEF) {   /* KefRame: 값의 개수가 바뀌는 명령 */
        int o3 = mod_uses_lib(M, OJE_ID), MV = o3 ? TY_MAT13 : TY_MAT12; const char *xyz = o3 ? "[x, y, z]" : "[x, y]";
        if (IS(M_KEF, "outObjKef") && c->args.n == 3) { np = 3; params[0] = TY_LIST; params[1] = params[2] = TY_STRING; }   /* (["k1", …], "objid", "routeid") 도 됨 */
        if (IS(M_KEF, "setBone") && c->args.n == 2) { np = 2; params[0] = params[1] = TY_STRING; }   /* 강도를 빼면 1 (안 구부러짐) */
        if (IS(M_KEF, "stopAnim") && c->args.n == 2) { np = 2; params[0] = params[1] = TY_STRING; }
        if (IS(M_KEF, "moveasKef") && c->args.n == 5) { np = 5; params[0] = params[1] = TY_STRING; params[2] = TY_FLOAT; params[3] = TY_INT; params[4] = TY_STRING; }
        if (IS(M_KEF, "setPointMovement")) {
            Node *ta = c->args.n >= 3 ? c->args.v[2] : NULL; int ty = ta && ta->k == N_NUM ? (int)ta->num : 0;
            if (c->args.n == 7) { np = 7; params[0] = TY_STRING; params[1] = TY_LIST; params[2] = TY_INT; params[3] = TY_STRING; params[4] = TY_FLOAT; params[5] = TY_BIT; params[6] = TY_INT;
                if (ta && ta->k == N_NUM && ty != 2) E(ta, "setPointMovement 의 값 7개 꼴은 type 2 (회전: \"축\", 각도, 라디안 bit) 입니다 (받은 type: %d)", ty); }
            else if (c->args.n == 6) {
                if (ta && ta->k == N_NUM && ty == 2) E(ta, "type 2 (회전) 는 \"축\", 각도, 라디안 bit 를 씁니다 — %s.setPointMovement(\"파트\", [\"p1\", \"p2\"], 2, \"X\", 90, false, 이징);", c->lib);
                if (ta && ta->k == N_NUM && (ty < 1 || ty > 4)) E(ta, "setPointMovement 의 type 은 1 (위치) · 2 (회전) · 3 (크기) · 4 (피벗) 입니다 (받은 값: %d)", ty); }
            else E(c, "setPointMovement 는 (\"파트\", [\"p1\", \"p2\"], type, 시작 %s, 끝 %s, 이징) 또는 type 2 회전 (\"파트\", [\"p1\", \"p2\"], 2, \"축\", 각도, 라디안 bit, 이징) 입니다 (받은 값: %d개)", xyz, xyz, c->args.n);
            (void)MV;
        }
        if (IS(M_KEF, "setPose") && (!c->asName || !c->asQ)) E(c, "setPose 는 포즈 id 를 as (\"id\") 로 정합니다 (예: %s.setPose(\"hero\", \"wave\", 400) as (\"handUp\");)", c->lib);
        if (IS(M_KEF, "setPose") && !*c->asName) EL(c->asLine, "포즈 id 가 비어 있습니다");
        if (IS(M_KEF, "setCurve") && c->args.n == 2 && c->args.v[1]->k == N_NUM && c->args.v[1]->num == 0) E(c->args.v[1], "setCurve 의 type 0 은 쓸 수 없습니다 (1 = 원 · 2 이상 = n차 곡선 · -1 = 유리곡선 · 소수 = 무리곡선)");
    }
    if (IS(M_BOX, "groupizeObj")) {   /* (0.9.6b) jook.groupizeObj("a", "b", …) as ("묶음") */
        if (c->args.n < 2) E(c, "groupizeObj 는 묶을 id 를 2개 이상 씁니다 (예: jook.groupizeObj(\"body\", \"wheel\") as (\"car\");)");
        if (c->args.n > 64) E(c, "groupizeObj 는 한 번에 64개까지 묶습니다 (더 많으면 하위 묶음을 만들어 묶습니다)");
        np = c->args.n; for (int i = 0; i < np; i++) params[i] = TY_STRING;
        if (!c->asName || !c->asQ) E(c, "groupizeObj 는 묶음 id 를 as (\"id\") 로 정합니다 (예: jook.groupizeObj(\"body\", \"wheel\") as (\"car\");)");
        if (!*c->asName) EL(c->asLine, "묶음 id 가 비어 있습니다");
    }
    if (c->args.n != np) E(c, "'%s' 은(는) 값 %d개가 필요합니다 (받은 값: %d개)", c->name, np, c->args.n);
    int isObjSet = (T_ == M_DIS || T_ == M_COL) && (!strcmp(c->name,"setObject")||!strcmp(c->name,"setObjScale")||!strcmp(c->name,"setObjPos")||!strcmp(c->name,"moveObj")||!strcmp(c->name,"moveEase")||
        !strcmp(c->name,"setText")||!strcmp(c->name,"setVelocity")||!strcmp(c->name,"setVelocityX")||!strcmp(c->name,"setVelocityY")||!strcmp(c->name,"setObjCyl")||!strcmp(c->name,"setObjPlg"));
    int zh = zerH; zerH = 0;   /* 안쪽 (익명 함수 몸통) 의 명령이 덮어쓰지 않게 */
    for (int i = 0; i < c->args.n; i++) {
        Node *a = c->args.v[i]; int pt = params[i];
        objCtx = isObjSet;
        if (pt == TY_JSON && a->k == N_MAT) { a->asList = 1; a->comp = 1; }
        if (isL(pt) && a->k == N_MAT) { a->asList = 1; a->comp = pt == TY_COMPOUND; }
        if (pt == TY_ANY && T_ == M_EXT && a->k == N_MAT) { a->asList = 1; a->comp = 1; }   /* 파이썬의 아무 값: [ ] = 리스트 */
        if (zh && i == 1 && a->k == N_MAT) a->asList = 1;   /* zer.handle 의 키 [키, …] = 글자 리스트 */
        int t = ex(a, sc, ns);
        objCtx = 0;
        if (zh && i == 2) {   /* (0.10.1) zer.handle 의 처리 함수: func(compound) 또는 func(compound) string */
            FnSig *S = isFn(t) ? &JB_SIGS[t - TY_FN] : NULL;
            if (!S || S->np != 1 || S->pt[0] != TY_COMPOUND || (S->ret && S->ret != TY_STRING)) E(a, "zer.handle 의 3번째 값은 func(compound) 또는 func(compound) string 함수입니다 (받은 값: %s) — 받은 것 m 을 받고, 글자를 돌려주면 그것으로 답함", tyTxt(t, a));
            continue;
        }
        if (ty_has_fn(t) && (T_ != M_USER || pt == TY_DATA) && !(T_ == M_JAW && (!strcmp(c->name, "print") || !strcmp(c->name, "log")))) { char w0[160]; snprintf(w0, sizeof w0, "'%s'", c->name); noFn(a, t, w0); }
        char w[160]; snprintf(w, sizeof w, "'%s' 의 %d번째 값", c->name, i + 1);
        if (pt == TY_JSON) continue;
        if (c->oje && i < 2 && !strcmp(c->name, "setPanel")) {   /* [x, y] (XY 판 · Z 는 0) 또는 [x, y, z] (두 점이 마주 보는 꼭짓점인 직사각형) */
            if (t == TY_ANY) continue;
            if (t != TY_MATRIX || (a->hasDims && !(a->dims[0] == 1 && (a->dims[1] == 2 || a->dims[1] == 3)))) E(a, "setPanel 의 %d번째 값은 꼭짓점 [x, y, z] (또는 [x, y]) 입니다 (받은 값: %s)", i + 1, tyTxt(t, a));
            continue;
        }
        if (T_ == M_EXT && (pt == TY_LIST || pt == TY_MATRIX)) { ext_arg(c, i, a, t, &((const JdhCmd *)c->ext)->p[i]); continue; }
        if (pt == TY_MAT12) { int d[2] = {1, 2}; needMat(a, t, d, w); continue; }
        if (pt == TY_MAT13) { int d[2] = {1, 3}; needMat(a, t, d, w); continue; }
        if (pt == TY_MATRIX && c->tdef) { needMat(a, t, c->tdef->params[i].dims, w); continue; }
        if (c->tdef && (pt == TY_DATA || t == TY_DATA)) continue;   /* 함수의 data 매개변수 ↔ 무엇이든 */
        if (pt == TY_COLOR) { char w2[180]; snprintf(w2, sizeof w2, "%s(색)", w); colorCheck(a, t, w2); continue; }
        if (pt != TY_ANY && !fit(a, t, pt)) E(a, "'%s' 의 %d번째 값은 %s 형식이어야 합니다 (받은 형식: %s)", c->name, i + 1, ty_name(pt), tyTxt(t, a));
    }
    if (IS(M_JAW, "loadJson")) {
        Node *a = c->args.v[1];
        if (a->k != N_STR) E(a, "loadJson 의 두 번째 값은 compound 변수 이름을 \"따옴표\" 로 씁니다 (예: jaw.loadJson(\"save.json\", \"sav\");)");
        const char *nm = jb_in(a->str);
        Info *i = look(nm, sc, ns);
        if (!i) E(a, "변수 '%s' 이(가) 선언되지 않았습니다 (var compound call %s; 로 먼저 만드세요)", a->str, a->str);
        if (i->ty != TY_COMPOUND) E(a, "loadJson 은 compound 변수에만 넣을 수 있습니다 ('%s' 은(는) %s)", a->str, ty_name(i->ty));
        c->jinfo = i; c->jname = nm;
    }
    if (IS(M_DIS, "setParent")) {
        if (!c->relChild) E(c, "setParent 는 'dis.setParent() (\"자식\") as (\"부모\");' 형태로 씁니다");
        Node *xs[2] = {c->relChild, c->relParent};
        for (int q = 0; q < 2; q++) { int t = ex(xs[q], sc, ns); if (!fit(xs[q], t, TY_STRING)) E(xs[q], "setParent 의 ( ) 안에는 오브젝트 id (문자열)를 씁니다 (받은 형식: %s)", tyTxt(t, xs[q])); }
    }
    if (T_ == M_COL && (!strcmp(c->name, "setCollider") || !strcmp(c->name, "setColider")) && c->args.v[3]->k == N_NUM && (c->args.v[3]->num < 0 || c->args.v[3]->num > 1))
        E(c->args.v[3], "탄성계수는 0 ~ 1 사이입니다 (받은 값: %s)", c->args.v[3]->raw);
    int isMove = IS(M_DIS, "moveObj");
    if (c->oje && IS(M_DIS, "rotateObj") && c->args.n == 4) {
        Node *ax = c->args.v[1], *e = c->args.v[3];
        if (ax->k == N_STR && !(strlen(ax->str) == 1 && strchr("xyzXYZ", ax->str[0]))) E(ax, "rotateObj 의 축은 \"x\" · \"y\" · \"z\" 입니다 (받은 값: \"%s\")", ax->str);
        if (e->k == N_NUM && !(e->num >= 0 && e->num <= 6 && e->num == (int)e->num)) E(e, "rotateObj 의 이징 종류는 0 ~ 6 입니다 (0 이징 없음 · 1 ease in-out · 2 ease in · 3 ease out · 4 sin in-out · 5 sin in · 6 sin out — 받은 값: %s)", e->raw);
        if (c->toExpr) E(c->toExpr, "rotateObj 뒤에는 to 를 쓸 수 없습니다 — %s.rotateObj(\"id\", \"y\", 90, 종류) for ms; 로 씁니다", c->lib);
    }
    if (IS(M_DIS, "moveEase")) {
        Node *e = c->args.v[2];
        if (e->k == N_NUM && !(e->num >= 0 && e->num <= 6 && e->num == (int)e->num)) E(e, "moveEase 의 이징 종류는 0 ~ 6 입니다 (0 이징 없음 · 1 ease in-out · 2 ease in · 3 ease out · 4 sin in-out · 5 sin in · 6 sin out — 받은 값: %s)", e->raw);
        if (c->toExpr) E(c->toExpr, "moveEase 뒤에는 to 를 쓸 수 없습니다 — %s.moveEase(\"id\", [x, y], 종류) for ms; 로 씁니다", c->lib);
    }
    if (IS(M_CAN, "bindInput")) {
        if (!c->toExpr) E(c, "bindInput 은 %s.bindInput(\"버튼 id\") to (\"키\"); 로 씁니다", c->lib);
        if (c->forExpr) E(c->forExpr, "bindInput 뒤에는 for 를 쓸 수 없습니다");
        int kt = ex(c->toExpr, sc, ns);
        if (!fit(c->toExpr, kt, TY_STRING)) E(c->toExpr, "bindInput 의 to 에는 키 이름(문자열)을 넣습니다 (예: to (\"space\")) — 받은 형식: %s", tyTxt(kt, c->toExpr));
    } else if (c->toExpr && !isMove) E(c, "'to' 는 dis.moveObj(...) · can.bindInput(...) 뒤에서만 쓸 수 있습니다");
    if (c->forExpr && !isMove) {
        int tw = T_ == M_DIS && ((c->oje && !strcmp(c->name,"rotateObj") && c->args.n == 4)||!strcmp(c->name,"moveEase")||!strcmp(c->name,"setObjPos")||!strcmp(c->name,"setObjScale")||!strcmp(c->name,"setObjAlpha")||!strcmp(c->name,"setObjColor")||!strcmp(c->name,"setObjOverlay"));
        if (!tw && !IS(M_KEF, "loadPose") && !IS(M_CAM, "moveCamto") && !IS(M_YUN, "moveCamto") && !IS(M_YUN, "rotateCam")) E(c->forExpr, "'for' 는 moveObj · moveEase · setObjPos · setObjScale · setObjAlpha · setObjColor · setObjOverlay 뒤에서만 쓸 수 있습니다 (예: dis.setObjAlpha(\"id\", 0) for 500;)");
        int ft = ex(c->forExpr, sc, ns);
        if (ft == TY_ANY) c->forExpr->chk = TY_INT;
        else if (ft != TY_INT && ft != TY_BIT) E(c->forExpr, "for 다음은 걸리는 시간 ms(int)입니다 (받은 형식: %s)", tyTxt(ft, c->forExpr));
    }
    if (c->easeExpr) {
        if (!(isMove || IS(M_DIS, "setObjPos"))) E(c->easeExpr, "'ease' 는 dis.moveObj · dis.setObjPos 뒤에서만 쓸 수 있습니다 (예: dis.moveObj(\"id\") to [100, 0] for 500 ease (\"sinleft\");)");
        if (!c->forExpr) E(c->easeExpr, "'ease' 는 'for ms' 와 함께 씁니다 (예: dis.moveObj(\"id\") to [100, 0] for 500 ease (\"sin\");)");
        int et = ex(c->easeExpr, sc, ns);
        if (et != TY_STRING && et != TY_ANY) E(c->easeExpr, "ease 다음은 이름(문자열)입니다 — \"linear\" · \"sin\" · \"sinleft\" · \"sinright\" (받은 형식: %s)", tyTxt(et, c->easeExpr));
        if (c->easeExpr->k == N_STR && !jb_ease_ok(c->easeExpr->str)) E(c->easeExpr, "ease 이름은 \"linear\" · \"sin\" · \"sinleft\" · \"sinright\" 중 하나입니다 (받은 값: \"%s\")", c->easeExpr->str);
    }
    if (isMove) {
        if (!c->toExpr) E(c, "moveObj 는 갈 위치를 'to' 로 정해야 합니다 (예: dis.moveObj(\"yaju\") to [100, 200] for 500;)");
        objCtx = 1; int t = ex(c->toExpr, sc, ns); objCtx = 0;
        int d[2] = {1, 2}; needMat(c->toExpr, t, d, "moveObj 의 to (위치 [x, y])");
        if (c->forExpr) { int ft = ex(c->forExpr, sc, ns); if (ft != TY_INT && ft != TY_BIT) E(c->forExpr, "for 다음은 걸리는 시간 ms(int)입니다 (받은 형식: %s)", tyTxt(ft, c->forExpr)); }
    }
    int isImport = IS(M_MAG, "importFile");
    if (c->saveAs && !isImport && !IS(M_MAG, "setasTexture") && !IS(M_JAW, "deBug")) E(c, "'save as' 는 mag.importFile(...) · mag.setasTexture(...) · jaw.deBug(...) 뒤에서만 쓸 수 있습니다");
    if (IS(M_JAW, "deBug") && (!c->saveAs || c->saveAs->k != N_STR)) E(c, "deBug 는 save as (\"id\") 로 이름을 정합니다 (예: jaw.deBug(\"tools/a.jb\") save as (\"a\");)");
    if (IS(M_MAG, "setasTexture")) {
        if (!c->saveAs) E(c, "setasTexture 는 텍스쳐 id 를 'save as' 로 정해야 합니다 (예: %s.setasTexture(\"hero\", [0, 0], [32, 32]) save as (\"walk1\");)", c->lib);
        int st = ex(c->saveAs, sc, ns);
        if (st != TY_STRING && st != TY_ANY) E(c->saveAs, "save as 다음은 id 문자열입니다 (받은 형식: %s)", tyTxt(st, c->saveAs));
        if (st == TY_ANY) c->saveAs->chk = TY_STRING;
    }
    if (IS(M_MAG, "setasAnime") && c->args.v[0]->k == N_MAT) for (int q = 0; q < c->args.v[0]->args.n; q++) {
        Node *x = c->args.v[0]->args.v[q];
        if (x->ty == TY_ANY) x->chk = TY_STRING;
        else if (x->ty != TY_STRING) E(x, "애니메이션의 프레임은 텍스쳐 id 문자열입니다 (받은 형식: %s)", tyTxt(x->ty, x));
    }
    if (IS(M_MAG, "importFolder")) {
        Node *a = c->args.v[0];
        if (a->k != N_STR) E(a, "importFolder 경로는 따옴표 안의 문자열 상수여야 합니다 (예: %s.importFolder(\"assets/sounds\");)", c->lib);
        char *raw = jb_strdup(a->str); size_t L = strlen(raw); while (L && raw[L-1] == '/') raw[--L] = 0;
        char *n = (!*raw || !strcmp(raw, ".")) ? jb_strdup("") : path_resolve(raw, M->file);
        if (!n) E(a, "경로가 프로젝트 폴더 밖을 가리킵니다: %s", a->str);
        char *pre = *n ? jb_fmt("%s/", n) : jb_strdup("");
        size_t pl = strlen(pre);
        int cap = 16; c->folderNames = jb_alloc(sizeof(char*) * cap); c->folderPaths = jb_alloc(sizeof(char*) * cap);
        extern int jb_is_img(const char *), jb_is_aud(const char *), jb_is_ttf(const char *), jb_is_tl(const char *), jb_is_obj(const char *);
        for (int i = 0; i < P.nfiles; i++) {   /* P.files 는 경로 순으로 정렬돼 있음 */
            const char *f = P.files[i].path;
            if (strncmp(f, pre, pl)) continue;
            if (!jb_is_img(f) && !jb_is_aud(f) && !jb_is_ttf(f) && !jb_is_tl(f) && !jb_is_obj(f)) continue;
            const char *b = strrchr(f, '/'); b = b ? b + 1 : f;
            const char *dot = strrchr(b, '.'); char *nm = jb_strndup(b, dot ? (size_t)(dot - b) : strlen(b));
            for (int q = 0; q < c->nfolder; q++) if (!strcmp(c->folderNames[q], nm))
                E(a, "importFolder: 이름 '%s' 이(가) 겹칩니다 — %s · %s (파일 이름을 바꾸거나 importFile 로 따로 이름을 붙이세요)", nm, c->folderPaths[q], f);
            if (c->nfolder == cap) { cap *= 2; c->folderNames = jb_realloc(c->folderNames, sizeof(char*) * cap); c->folderPaths = jb_realloc(c->folderPaths, sizeof(char*) * cap); }
            c->folderNames[c->nfolder] = jb_in(nm); c->folderPaths[c->nfolder] = f; c->nfolder++; free(nm);
        }
        if (!c->nfolder) E(a, "'%s' 폴더에 불러올 파일이 없습니다 (이미지 · 소리 · 글꼴 · 타일맵 · 3D 모델)", *n ? n : "(프로젝트 최상위)");
    }
    if (isImport) {
        if (!c->saveAs) E(c, "importFile 은 저장할 id 를 'save as' 로 정해야 합니다 (예: %s.importFile(\"img/hero.png\") save as (\"hero\");)", c->lib);
        Node *a = c->args.v[0];
        if (a->k != N_STR) E(a, "importFile 경로는 따옴표 안의 문자열 상수여야 합니다 (예: %s.importFile(\"img/hero.png\") save as (\"hero\");)", c->lib);
        char *n = path_resolve(a->str, M->file);
        if (!n) E(a, "경로가 프로젝트 폴더 밖을 가리킵니다: %s", a->str);
        if (!proj_file(n)) E(a, "프로젝트에 '%s' 파일이 없습니다 (이미지는 불러오기 · 끌어다 놓기로 프로젝트에 넣으세요)", n);
        extern int jb_is_img(const char *), jb_is_aud(const char *), jb_is_ttf(const char *), jb_is_tl(const char *), jb_is_obj(const char *);
        if (!jb_is_img(n) && !jb_is_aud(n) && !jb_is_ttf(n) && !jb_is_tl(n) && !jb_is_obj(n)) E(a, "importFile 은 이미지(.png · .jpg · .gif · .webp · .bmp) · 소리(.wav · .mp3 · .ogg · .m4a) · 글꼴(.ttf · .otf) · 타일맵(.tl) · 3D 모델(.obj · .gltf · .glb · .stl · .ply) 파일만 불러옵니다: %s", n);
        c->imgPath = n;
        int st = ex(c->saveAs, sc, ns);
        if (st != TY_STRING && st != TY_ANY) E(c->saveAs, "save as 다음은 id 문자열입니다 (받은 형식: %s)", tyTxt(st, c->saveAs));
        if (st == TY_ANY) c->saveAs->chk = TY_STRING;
    }
    int isStore = c->store && (!strcmp(c->name, "get") || !strcmp(c->name, "keys") || !strcmp(c->name, "items") || !strcmp(c->name, "itemsRange") || !strcmp(c->name, "keysRange") || !strcmp(c->name, "itemAt"));
    int isLm = c->lm && (!strcmp(c->name, "receive") || !strcmp(c->name, "offer") || !strcmp(c->name, "answer"));
    if (isLm) {   /* lm.receive() as ("m") (compound) · lm.offer() as ("코드") · lm.answer("코드") as ("답신") (string) */
        int rcv = !strcmp(c->name, "receive");
        if (!c->asName || !c->asQ) E(c, "%s 은(는) 받을 변수를 as (\"이름\") 으로 정합니다 (예: %s.%s as (\"%s\");)", c->name, c->lib, rcv ? "receive()" : !strcmp(c->name, "offer") ? "offer()" : "answer(\"코드\")", rcv ? "m" : !strcmp(c->name, "offer") ? "code" : "reply");
        c->asName = jb_in(c->asName); Info *i = look(c->asName, sc, ns);
        if (!i) EL(c->asLine, "변수 '%s' 이(가) 선언되지 않았습니다", c->asName);
        if (rcv && i->ty != TY_COMPOUND) EL(c->asLine, "lm.receive 는 compound 변수에 [종류, 보낸 번호, 값] 으로 넣습니다 ('%s' 은(는) %s)", c->asName, ty_name(i->ty));
        if (!rcv && i->ty != TY_STRING) EL(c->asLine, "lm.%s 의 코드는 string 변수에 넣습니다 ('%s' 은(는) %s)", c->name, c->asName, ty_name(i->ty));
        c->asInfo = i;
    } else if (c->lm && c->asName) E(c, "Locmitt 의 %s 는 as 없이 씁니다 (as 는 receive · offer · answer 뒤에)", c->name);
    if (IS(M_JAW, "pasteText")) {   /* jaw.pasteText() as ("s"); */
        if (!c->asName || !c->asQ) E(c, "pasteText 는 받을 string 변수를 as (\"이름\") 으로 정합니다 (예: jaw.pasteText() as (\"s\");)");
        c->asName = jb_in(c->asName); Info *i = look(c->asName, sc, ns);
        if (!i) EL(c->asLine, "변수 '%s' 이(가) 선언되지 않았습니다", c->asName);
        if (i->ty != TY_STRING) EL(c->asLine, "pasteText 는 string 변수에 넣습니다 ('%s' 은(는) %s)", c->asName, ty_name(i->ty));
        c->asInfo = i;
    }
    int isCopy = IS(M_JAW, "copyFileData"), isPeer = !c->store && !c->lm && (IS(M_JAW, "ask") || IS(M_JAW, "receive") || IS(M_JAW, "receiveFor")), isWeb = !c->store && !c->lm && (IS(M_JAW, "get") || IS(M_JAW, "request"));
    if (isStore) {   /* db.get("모음", "키") as ("v") · db.keys("모음") as ("k") · db.list("모음") as ("c") */
        if (!c->asName || !c->asQ) E(c, "%s 은(는) 받을 변수를 as (\"이름\") 으로 정합니다 (예: %s.%s as (\"v\");)", c->name, c->lib, !strcmp(c->name, "get") ? "get(\"users\", \"lee\")" : !strcmp(c->name, "keys") ? "keys(\"users\")" : "items(\"log\")");
        c->asName = jb_in(c->asName); Info *i = look(c->asName, sc, ns);
        if (!i) EL(c->asLine, "변수 '%s' 이(가) 선언되지 않았습니다", c->asName);
        if (strcmp(c->name, "get") && strcmp(c->name, "itemAt") && i->ty != TY_COMPOUND) EL(c->asLine, "%s 는 compound 변수에 넣습니다 ('%s' 은(는) %s)", c->name, c->asName, ty_name(i->ty));
        if (i->ty == TY_MATRIX || i->ty == TY_DATA) EL(c->asLine, "저장된 값은 int · float · string · bit · list · compound 변수에 넣습니다 ('%s' 은(는) %s)", c->asName, ty_name(i->ty));
        c->asInfo = i;
    } else if (c->store && c->asName) E(c, "Store 의 %s 는 as 없이 씁니다 (as 는 get · keys · items · itemsRange · keysRange · itemAt 뒤에)", c->name);
    if (c->asName && !IS(M_DIS, "getVar") && !IS(M_BOX, "groupizeObj") && !IS(M_KEF, "setPose") && !isCopy && !isPeer && !isWeb && !isStore && !isLm && !IS(M_JAW, "pasteText")) E(c, "'as' 는 dis.getVar(...) · jaw.copyFileData(...) · jaw.pasteText() · zer.ask · receive · get · request 뒤에서만 쓸 수 있습니다");
    if (isWeb) {   /* zer.get("주소") as ("v") · zer.request(방법, 주소, 본문, 머리) as ("v") — string = 본문 · int = 상태 · compound = [상태, 본문 (JSON 이면 값)] */
        if (!c->asName || !c->asQ) E(c, "%s 은(는) 답을 받을 변수를 as (\"이름\") 으로 정합니다 (예: zer.get(\"https://…\") as (\"v\");)", c->name);
        c->asName = jb_in(c->asName); Info *i = look(c->asName, sc, ns);
        if (!i) EL(c->asLine, "변수 '%s' 이(가) 선언되지 않았습니다", c->asName);
        if (i->ty != TY_STRING && i->ty != TY_INT && i->ty != TY_COMPOUND) EL(c->asLine, "%s 의 답은 string (본문) · int (상태) · compound ([상태, 본문]) 변수에 넣습니다 ('%s' 은(는) %s)", c->name, c->asName, ty_name(i->ty));
        c->asInfo = i;
    }
    if (isPeer) {   /* jaw.ask(…) as ("변수") · jaw.receive("이름") as ("compound 변수") — 에디터와 같은 문구 */
        if (!c->asName || !c->asQ) E(c, "%s 은(는) 받을 변수를 as (\"이름\") 으로 정합니다 (예: zer.%s as (\"v\");)", c->name, !strcmp(c->name, "ask") ? "ask(\"p\", \"score\", [3, 4])" : "receive(\"p\")");
        c->asName = jb_in(c->asName); Info *i = look(c->asName, sc, ns);
        if (!i) EL(c->asLine, "변수 '%s' 이(가) 선언되지 않았습니다", c->asName);
        if (strcmp(c->name, "ask") && i->ty != TY_COMPOUND) EL(c->asLine, "receive 는 compound 변수에 [이름, 값] 으로 넣습니다 ('%s' 은(는) %s)", c->asName, ty_name(i->ty));
        if (i->ty == TY_MATRIX || i->ty == TY_DATA) EL(c->asLine, "ask 의 답은 int · float · string · bit · list · compound 변수에 넣습니다 ('%s' 은(는) %s)", c->asName, ty_name(i->ty));
        c->asInfo = i;
    }
    if (isCopy) {   /* jaw.copyFileData("경로") as ("data 변수"); */
        if (!c->asName || !c->asQ) E(c, "copyFileData 는 받을 data 변수를 as (\"이름\") 으로 정합니다 (예: jaw.copyFileData(\"doc/a.txt\") as (\"doc\");)");
        c->asName = jb_in(c->asName); Info *i = look(c->asName, sc, ns);
        if (!i) EL(c->asLine, "변수 '%s' 이(가) 선언되지 않았습니다 (var data call %s; 로 먼저 만드세요)", c->asName, c->asName);
        if (i->ty != TY_DATA) EL(c->asLine, "copyFileData 는 data 변수에만 넣을 수 있습니다 ('%s' 은(는) %s)", c->asName, ty_name(i->ty));
        c->asInfo = i;
    }
    if (IS(M_DIS, "getVar")) {
        if (!c->asName) E(c, "getVar 는 받을 변수를 'as' 로 정해야 합니다 (예: dis.getVar(\"yaju\", \"scale[1, 2]\") as s;)");
        Info *info = look(c->asName, sc, ns);
        if (!info) EL(c->asLine, "변수 '%s' 이(가) 선언되지 않았습니다 (getVar 로 받을 변수를 먼저 만드세요)", c->asName);
        c->asInfo = info;
        Node *nameArg = c->args.v[1];
        if (nameArg->k == N_STR) {
            int key, idx[2];
            if (!jb_parse_objvar(nameArg->str, &key, idx)) E(nameArg, "getVar 이름은 coord(position) · scale · color · text 중 하나입니다 (성분은 \"scale[1, 2]\") — 받은 값: \"%s\"", nameArg->str);
            const char *kn = key == K_POS ? "pos" : key == K_SCALE ? "scale" : key == K_COLOR ? "color" : key == K_TEXT ? "text" : key == K_VEL ? "vel" : key == K_ISTRIG ? "istrig" : "trigid";
            if (idx[0]) {
                if (STR_KEY(key) || key == K_ISTRIG) E(nameArg, "%s 에는 [행, 열] 성분이 없습니다", kn);
                if (idx[0] != 1 || idx[1] < 1 || idx[1] > 2) E(nameArg, "%s 는 (1, 2) 행렬이라 성분은 [1, 1] 또는 [1, 2] 입니다", key == K_POS ? "coord" : "scale");
                if (!assignable(info->ty, TY_FLOAT)) EL(c->asLine, "행렬 성분(float)은 %s 변수 '%s' 에 넣을 수 없습니다 (float 변수가 필요)", ty_name(info->ty), c->asName);
            } else if (key == K_ISTRIG) {
                if (!assignable(info->ty, TY_BIT)) EL(c->asLine, "istrigged(bit)는 %s 변수 '%s' 에 넣을 수 없습니다", ty_name(info->ty), c->asName);
            } else if (STR_KEY(key)) {
                if (info->ty != TY_STRING) EL(c->asLine, "%s(string)는 %s 변수 '%s' 에 넣을 수 없습니다 (string 변수가 필요)", kn, ty_name(info->ty), c->asName);
            } else if (info->ty != TY_MATRIX || !info->hasDims || info->dims[0] != 1 || info->dims[1] != 2)
                EL(c->asLine, "%s 는 matrix[1, 2] 라서 %s 변수 '%s' 에 넣을 수 없습니다", key == K_POS ? "coord" : "scale", ty_name(info->ty), c->asName);
        }
    }
    if (IS(M_JAW, "deBug") && !c->taskPath) E(c, "deBug 경로는 따옴표 안의 문자열 상수여야 합니다 (예: jaw.deBug(\"tools/a.jb\") save as (\"a\");)");
    if (IS(M_JAW, "sendto") || IS(M_JAW, "setup")) {
        if (M->isLib) E(c, "%s 는 코드 파일(.jb) 의 run{ } 안에서만 쓸 수 있습니다", c->name);
        if (!c->taskPath) E(c, "%s 경로는 따옴표 안의 문자열 상수여야 합니다 (예: jaw.%s(\"tools/a.jb\");)", c->name, c->name);
    }
    if (IS(M_JAW, "goTo") && c->args.v[0] && c->args.v[0]->k == N_NUM) {
        double ln = c->args.v[0]->num;
        if (ln != floor(ln) || ln < 1) E(c->args.v[0], "goTo 의 줄 번호는 1 이상의 정수입니다 (받은 값: %s)", c->args.v[0]->raw);
        if (!M->stmtBuilt) { M->stmtBuilt = 1; for (int i = 0; i < M->ast.n; i++) { Node *x = M->ast.v[i]; M->stmtLines = jb_realloc(M->stmtLines, sizeof(int) * (M->nstmt + 1)); M->stmtLines[M->nstmt++] = x->line; allLines(&x->body); } }
        int has = 0; for (int q = 0; q < M->nstmt; q++) if (M->stmtLines[q] == (int)ln) has = 1;
        if (!has) E(c->args.v[0], "goTo(%d): %d번째 줄에 문장이 없습니다 (그 줄에서 시작하는 문장으로만 갈 수 있음)", (int)ln, (int)ln);
        LS st = {{0}, 0}, out = {{0}, 0}; int found = 0;
        for (int i = 0; i < M->ast.n && !found; i++) { Node *x = M->ast.v[i]; if (x->k == N_RUN || x->k == N_FUNC) found = findReach(&x->body, &st, c, &out); }
        if (found) {
            int ok = 0;
            for (int q = 0; q < out.n && !ok; q++) for (int k = 0; k < out.v[q]->n; k++) if (out.v[q]->v[k]->line == (int)ln) { ok = 1; break; }
            if (!ok) {
                if (c->gotoLabel) E(c->args.v[0], "goTo(\"%s\" → %d): %d번째 줄은 지금 있는 블록이나 그 바깥 블록의 문장이 아닙니다 (안쪽 블록 · 다른 함수 · 다른 run 으로는 못 감)", c->gotoLabel, (int)ln, (int)ln);
                E(c->args.v[0], "goTo(%d): %d번째 줄은 지금 있는 블록이나 그 바깥 블록의 문장이 아닙니다 (안쪽 블록 · 다른 함수 · 다른 run 으로는 못 감)", (int)ln, (int)ln);
            }
        }
    }
    if (IS(M_JAW, "break") || IS(M_JAW, "return")) {
        Node *tg = NULL;
        for (int i = ncs - 1; i >= 0; i--) if (cs[i].kind == 1) { tg = cs[i].node; break; }
        if (!tg && ncs) tg = cs[ncs - 1].node;
        if (!tg) E(c, "%s() 는 반복문(loop)이나 조건문(if) 안에서만 쓸 수 있습니다", c->name);
        c->jump = tg; c->jumpIsBreak = !strcmp(c->name, "break"); if (tg->k == N_IF) tg->jumpTarget = 1;
    }
    if (IS(M_DIS, "setObjAlpha") && c->args.v[1]->k == N_NUM && (c->args.v[1]->num < 0 || c->args.v[1]->num > 255))
        E(c->args.v[1], "투명도는 0 (안 보임) ~ 255 (불투명) 입니다 (받은 값: %s)", c->args.v[1]->raw);
    if (IS(M_DIS, "setObjCyl") && c->args.v[2]->k == N_NUM && c->args.v[2]->num < 0)
        E(c->args.v[2], "반지름은 0 이상이어야 합니다 (받은 값: %s)", c->args.v[2]->raw);
    if (IS(M_DIS, "tagObj") && c->args.v[1]->k == N_STR && (!*c->args.v[1]->str || strchr(c->args.v[1]->str, '<') || strchr(c->args.v[1]->str, '>')))
        E(c->args.v[1], "태그 이름은 비어 있거나 < > 가 들어갈 수 없습니다 (붙일 때는 \"enemy\", 부를 때는 \"<enemy>\") — 받은 값: \"%s\"", c->args.v[1]->str);
    if ((IS(M_DIS, "setTextNudge") || IS(M_DIS, "setObjNudge")) && c->args.v[1]->k == N_STR) { int a, b; if (!jb_parse_nudge(c->args.v[1]->str, &a, &b))
        E(c->args.v[1], "기준점은 \"center\" · \"left\" · \"right\" · \"top\" · \"bottom\" 또는 \"top left\" 처럼 둘을 합친 것입니다 (받은 값: \"%s\")", c->args.v[1]->str); }
    if (IS(M_DIS, "setFont") && c->args.v[0]->k == N_STR) {
        Node *a = c->args.v[0]; char *n = path_resolve(a->str, M->file); int mag = mod_uses_lib(M, MAG_ID);
        extern int jb_is_ttf(const char *);
        if (n && proj_file(n)) { if (!jb_is_ttf(n)) E(a, "setFont 은 .ttf · .otf 글꼴 파일만 씁니다: %s", n); c->fontPath = n; }
        else if (!mag) {
            if (jb_is_ttf(a->str)) E(a, "프로젝트에 '%s' 파일이 없습니다 (글꼴은 불러오기 · 끌어다 놓기로 프로젝트에 넣으세요)", n && *n ? n : a->str);
            E(a, "setFont 에는 .ttf 경로를 씁니다 (Magellan 을 쓰면 mag.importFile 로 붙인 이름도) — 받은 값: \"%s\"", a->str);
        }
    }
    if (IS(M_DIS, "setTilemap")) {
        if (!mod_uses_lib(M, COL_ID)) E(c, "setTilemap 은 콜라이더도 깔아서 이 파일에 'Use colliders call 별칭;' 이 필요합니다");
        Node *a = c->args.v[1]; extern int jb_is_tl(const char *);
        if (a->k == N_STR && jb_is_tl(a->str)) {
            char *n = path_resolve(a->str, M->file);
            if (!n || !proj_file(n)) E(a, "프로젝트에 '%s' 파일이 없습니다 (타일맵 에디터에서 저장한 .tl 을 프로젝트에 넣으세요)", n && *n ? n : a->str);
            c->tlPath = n;
        }
    }
    if (IS(M_DIS, "setDisplayColor") && c->args.v[0]->k == N_STR && !HEX_ok(c->args.v[0]->str))
        E(c->args.v[0], "색은 헥스코드여야 합니다 (예: \"#1e90ff\", \"#fff\") — 받은 값: \"%s\"", c->args.v[0]->str);
#undef IS
}

/* (0.10.1) 필드에 넣을 때: 맨 앞이 변수여야 함 (함수가 돌려준 값 · 리스트 항목의 필드는 넣어도 남지 않음) */
static void capRO(Node *at, Info *i) {   /* (0.10.1) 값으로 붙잡은 바깥 변수는 읽기만 */
    if (i && i->cap == 1) E(at, "바깥 변수 '%s' 는 이 익명 함수에 값으로 복사되어 읽기만 합니다 — 바꾸려면 ref(%s) 로 붙잡습니다 (예: func() int ref(%s) { … })", i->name, i->name, i->name);
}
static void capROroot(Node *x) { Node *r = x; while (r && (r->k == N_FIELD || r->k == N_IDX)) r = r->a; if (r && r->k == N_ID) capRO(x, r->info); }
static void fieldRoot(Node *x) {
    Node *r = x; while (r->k == N_FIELD || r->k == N_IDX) r = r->a;
    if (r->k != N_ID) E(x, "필드에 넣으려면 맨 앞이 변수여야 합니다 (함수가 돌려준 값 · 리스트 항목은 먼저 변수에 받습니다)");
    for (Node *q = x; q != r; q = q->a) if (q->k == N_IDX && q->a->ty == TY_ANY) E(x, "리스트 · compound 항목의 필드에는 바로 넣을 수 없습니다 — 'var 타입이름 call x = 항목;' 으로 받아 고친 뒤 다시 넣습니다");
}
static void constOnly(Node *e) {   /* 타입 필드의 기본값: 숫자 · 글자 · bit · [ ] · 계산 · 다른 타입 만들기 */
    if (!e) return;
    switch (e->k) {
    case N_NUM: case N_STR: case N_BOOL: return;
    case N_BIN: constOnly(e->a); constOnly(e->b); return;
    case N_UN: constOnly(e->a); return;
    case N_MAT: for (int i = 0; i < e->args.n; i++) constOnly(e->args.v[i]); return;
    case N_CALL: if (!e->lib && rec_find(e->name)) { for (int i = 0; i < e->args.n; i++) constOnly(e->args.v[i]); return; } break;
    case N_ID: { Node *d; if (fnByName(e->name, &d)) return; break; }   /* (0.10.1) 함수 형식 필드의 기본값 = 함수 이름 */
    case N_MEMBER: { const char *al = mod_use(M, e->lib); Node *d; if (al && !is_builtin_lib(al) && resolveFunc(al, e->name, &d)) return; break; }
    }
    E(e, "타입 필드의 기본값에는 숫자 · 글자 · bit · [ ] · 계산 · 다른 타입 만들기 · 함수 이름 (함수 형식 필드) 만 씁니다 (변수 · 명령어는 run{ } 안에서 넣습니다)");
}
static void body(NodeList *l, InfoMap **sc, int ns, CS *cs, int ncs);
static void stmt(Node *s, InfoMap **sc, int ns, CS *cs, int ncs, Node *chainHead) {
    switch (s->k) {
    case N_USE: case N_LIB: return;
    case N_VAR: {
        if (s->tyName && !s->ty) E(s, "타입 '%s' 이(가) 없습니다 (Type %s{ … } 로 만듭니다)", s->tyName, s->tyName);
        if (s->house) {   /* (0.10.2) 크기가 정해진 숫자 형식만 (버퍼 안 자리가 고정) */
            if (M->isLib || runK < 0 || curFn) E(s, "house 변수 '%s' 은(는) run{ } 안에서만 선언할 수 있습니다 (func · 익명 함수 · 라이브러리 안에서는 못 씀)", s->name);
            if (!(s->ty == TY_INT || s->ty == TY_FLOAT || s->ty == TY_BIT || (s->ty == TY_MATRIX && s->hasDims && s->dims[0] > 0 && s->dims[1] > 0)))
                E(s, "house 변수는 int · float · bit · matrix[행, 열] (크기를 적은 것) 만 됩니다 — '%s' 은(는) %s (글자 · 리스트처럼 크기가 바뀌는 값은 버퍼에 자리를 고정할 수 없습니다)", s->name, ty_name(s->ty));
        }
        if (s->priv && (M->isLib || runK < 0 || curFn)) E(s, "private 변수 '%s' 은(는) run{ } 안에서만 선언할 수 있습니다 (func · 익명 함수 · 라이브러리 안에서는 못 씀)", s->name);
        InfoMap *cur = sc[ns - 1];
        Info *old_ = im_get(cur, s->name);
        if (old_ && !(old_->inh && ns == 1)) E(s, "'%s' 은(는) 이미 같은 범위에 선언되어 있습니다", s->name);
        if (old_ && !dimsEq(old_, s->ty, s->dims)) E(s, "'%s' 은(는) 부모 파일 (jaw.extends) 에서 %s 형식으로 물려받은 변수입니다 — 다시 선언하려면 같은 형식으로 씁니다", s->name, ty_name(old_->ty));
        if (isFn(s->ty)) {   /* (0.10.1) 함수 형식 변수: 선언할 때 함수를 넣음 (빈 함수 값이 없게) */
            if (s->pub) E(s, "함수 형식은 public 변수로 쓸 수 없습니다 (public 은 선언할 때 값을 넣을 수 없어서) — 파일 변수로 쓰거나 함수에 매개변수로 넘깁니다");
            if (!s->expr) E(s, "함수 형식 변수 '%s' 은(는) 선언할 때 함수를 넣습니다 (예: var %s call %s = 함수이름;)", s->name, ty_name(s->ty), s->name);
            fnClash(s, s->name, s->ty);
        }
        if (s->pub) { s->info = publicOf(s->name); im_set(cur, s->info); return; }
        if (s->expr) {
            if (isL(s->ty) && s->expr->k == N_MAT) { s->expr->asList = 1; s->expr->comp = s->ty == TY_COMPOUND; }
            if (s->ty == TY_LIST && s->expr->k == N_CALL) s->expr->splitOK = 1;
            int t = ex(s->expr, sc, ns);
            if (s->ty == TY_DATA) noFn(s->expr, t, "data");
            if (s->ty == TY_DATA || t == TY_DATA) {}   /* data ↔ 무엇이든 (실행할 때 바꿈 · 안 맞으면 건너뜀) */
            else if (s->ty == TY_MATRIX) { char w[128]; snprintf(w, sizeof w, "행렬 변수 '%s'", s->name); needMat(s->expr, t, s->dims, w); }
            else if (!fit(s->expr, t, s->ty)) E(s, "%s 값을 %s 변수 '%s' 에 넣을 수 없습니다", tyTxt(t, s->expr), ty_name(s->ty), s->name);
        }
        Info *i = info_new(s->name, s->ty, s->hasDims ? s->dims : NULL);
        i->kind = ns == 1 ? (M->isLib ? VK_GLOBAL : VK_TVAR) : (!M->isLib && runK >= 0 && ns == 2) ? VK_RVAR : VK_LOCAL;
        i->mod = M->name; i->runK = runK; i->file = M->file; i->line = s->line;
        s->info = i; im_set(cur, i); return;
    }
    case N_DSET: {   /* data.이름.setPart(시작, 끝, 값); */
        curLine = s->line; dataVar(s, sc, ns);
        if (s->str) {   /* (0.10.2) data.이름.setF64(번호, 값) · setI32 · setU8 */
            if (s->args.n != 2) E(s, "'%s' 은(는) 값 2개 (번호, 값) 가 필요합니다 (받은 값: %d개)", s->str, s->args.n);
            idxInt(s->args.v[0], ex(s->args.v[0], sc, ns), s->str, 0);
            int t = ex(s->args.v[1], sc, ns), w = !strcmp(s->str, "setF64") ? TY_FLOAT : TY_INT;
            if (!fit(s->args.v[1], t, w)) E(s->args.v[1], "'%s' 의 둘째 값은 %s 입니다 (받은 형식: %s)", s->str, w == TY_FLOAT ? "float" : "int", tyTxt(t, s->args.v[1]));
            return;
        }
        if (s->args.n != 3) E(s, "'setPart' 은(는) 값 3개가 필요합니다 (받은 값: %d개)", s->args.n);
        for (int i = 0; i < 2; i++) idxInt(s->args.v[i], ex(s->args.v[i], sc, ns), "setPart", i);
        ex(s->args.v[2], sc, ns); return;
    }
    case N_ASSIGN: {
        curLine = s->line;
        Info *i = look(s->name, sc, ns);
        if (!i) E(s, "변수 '%s' 이(가) 선언되지 않았습니다 (var 로 먼저 만드세요)", s->name);
        capRO(s, i);
        if (i->param && i->ty == TY_STRING) E(s, "string 매개변수 '%s' 의 값은 바꿀 수 없습니다", s->name);
        if (isL(i->ty) && s->expr->k == N_MAT) { s->expr->asList = 1; s->expr->comp = i->ty == TY_COMPOUND; }
        if (i->ty == TY_LIST && s->expr->k == N_CALL) s->expr->splitOK = 1;
        int t = ex(s->expr, sc, ns);
        if (i->ty == TY_DATA) noFn(s->expr, t, "data");
        if (i->ty == TY_DATA || t == TY_DATA) {}   /* data ↔ 무엇이든 */
        else if (i->ty == TY_MATRIX) { char w[128]; snprintf(w, sizeof w, "행렬 변수 '%s'", s->name); needMat(s->expr, t, i->dims, w); }
        else if (!fit(s->expr, t, i->ty)) E(s, "%s 값을 %s 변수 '%s' 에 넣을 수 없습니다", tyTxt(t, s->expr), ty_name(i->ty), s->name);
        s->info = i; s->ty = i->ty; return;
    }
    case N_EASSIGN: {
        int bt = ex(s->a, sc, ns); capROroot(s->a);
        if (s->a->k == N_FIELD) fieldRoot(s->a);
        if (bt == TY_ANY && s->c) {
            idxCheck(s, sc, ns, NULL); int t = ex(s->expr, sc, ns);
            if (!isNumA(s->expr, t, 0)) E(s->expr, "행렬 성분에는 숫자(float)만 넣을 수 있습니다 (받은 형식: %s)", tyTxt(t, s->expr));
            s->anyMat = 1; return;
        }
        if (isL(bt) || bt == TY_ANY) {
            if (s->c) E(s, "리스트 항목은 [번호] 하나로 씁니다 (예: list[2] = 값;)");
            int it = ex(s->b, sc, ns);
            if (it == TY_STRING && (bt == TY_COMPOUND || bt == TY_ANY)) s->strKey = 1;   /* c["이름"] = 값; — 있으면 바꾸고 없으면 [이름, 값] 을 덧붙임 */
            else if (it == TY_STRING) E(s->b, "이름으로 넣기 (\"이름\") 는 compound 에만 씁니다 — list 는 [번호]");
            else if (it == TY_ANY) s->b->chk = TY_INT;
            else if (it != TY_INT && it != TY_BIT && !(it == TY_FLOAT && s->b->anyInt)) E(s->b, "리스트 번호는 int 여야 합니다 (받은 형식: %s)", tyTxt(it, s->b));
            if (bt == TY_COMPOUND || bt == TY_ANY) compMark(s->expr, sc, ns);
            int vt = ex(s->expr, sc, ns);
            if (bt == TY_ANY) s->anyBase = 1; else itemOk(s->expr, vt, bt == TY_COMPOUND);
            s->isList = 1; return;
        }
        if (bt == TY_MATRIX && !s->c) E(s, "행렬 성분은 [행, 열] 두 번호로 씁니다 (예: m[1, 2] = 값;)");
        if (bt != TY_MATRIX) E(s, "[행, 열] 은 행렬에만 쓸 수 있습니다 ('%s' 은(는) %s)", s->a->name ? s->a->name : s->a->prop ? s->a->prop : "?", ty_name(bt));
        idxCheck(s, sc, ns, s->a->hasDims ? s->a->dims : NULL);
        int t = ex(s->expr, sc, ns);
        if (!isNumA(s->expr, t, 0)) E(s->expr, "행렬 성분에는 숫자(float)만 넣을 수 있습니다 (받은 형식: %s)", tyTxt(t, s->expr));
        return;
    }
    case N_FASSIGN: {   /* (0.10.1) 값.필드 = 식; */
        curLine = s->line;
        int t = ex(s->a, sc, ns);
        if (s->a->k != N_FIELD) E(s, "'=' 앞에는 변수 · 필드가 옵니다 (예: hero.hp = 10;)");
        fieldRoot(s->a); capROroot(s->a);
        if (isL(t) && s->expr->k == N_MAT) { s->expr->asList = 1; s->expr->comp = t == TY_COMPOUND; }
        int vt = ex(s->expr, sc, ns);
        char w[160]; snprintf(w, sizeof w, "필드 '%s'", s->a->name);
        if (t == TY_MATRIX) needMat(s->expr, vt, s->a->dims, w);
        else if (!fit(s->expr, vt, t)) E(s, "%s 값을 %s %s 에 넣을 수 없습니다", tyTxt(vt, s->expr), ty_name(t), w);
        s->ty = t; return;
    }
    case N_TYPE: {   /* 필드의 기본값: 상수 · 다른 타입 만들기만 (변수 · 함수 없이) */
        for (int q = 0; q < s->fields.n; q++) {
            Node *f = s->fields.v[q]; if (!f->expr) continue;
            constOnly(f->expr);
            if (isL(f->ty) && f->expr->k == N_MAT) { f->expr->asList = 1; f->expr->comp = f->ty == TY_COMPOUND; }
            InfoMap *none = im_new(); InfoMap *sc1[1] = {none};
            int t = ex(f->expr, sc1, 1);
            char w[160]; snprintf(w, sizeof w, "%s 의 필드 %s", s->name, f->name);
            if (f->ty == TY_MATRIX) needMat(f->expr, t, f->dims, w);
            else if (!fit(f->expr, t, f->ty)) E(f, "%s 값을 %s %s 의 기본값으로 쓸 수 없습니다", tyTxt(t, f->expr), ty_name(f->ty), w);
        }
        return;
    }
    case N_OASSIGN: {
        Node *tg = s->a;
        if (tg->k == N_OBJVAR) {
            int i = ex(tg, sc, ns);
            if (isL(i) && s->expr->k == N_MAT) { s->expr->asList = 1; s->expr->comp = i == TY_COMPOUND; }
            if (i == TY_LIST && s->expr->k == N_CALL) s->expr->splitOK = 1;
            int t = ex(s->expr, sc, ns);
            char w[160]; snprintf(w, sizeof w, "obj.%s.%s", tg->id, tg->name);
            if (i == TY_MATRIX) needMat(s->expr, t, tg->dims, w);
            else if (!fit(s->expr, t, i)) E(s, "%s 값을 %s 변수 obj.%s.%s 에 넣을 수 없습니다", tyTxt(t, s->expr), ty_name(i), tg->id, tg->name);
            return;
        }
        ex(tg, sc, ns);
        int t = ex(s->expr, sc, ns);
        char on[160]; if (tg->id) snprintf(on, sizeof on, "obj.%s.%s", tg->id, tg->prop); else snprintf(on, sizeof on, "obj.%s", tg->prop);
        if (tg->key == K_TRIGID || tg->key == K_ISCOL || tg->key == K_COLID || tg->key == K_ANGLE || tg->key == K_WPC || (tg->key >= K_COLOID && tg->key <= K_COLPZ)) E(s, "%s 은(는) 읽기 전용입니다", on);
        if (tg->key == K_ZPOS || tg->key == K_ZSCALE || tg->key == K_ZVEL || (tg->key >= K_ROTX && tg->key <= K_ROTZ)) { if (!fit(s->expr, t, TY_FLOAT)) E(s->expr, "%s 에는 수를 넣습니다 (받은 형식: %s)", on, tyTxt(t, s->expr)); return; }
        if (tg->key == K_ISTRIG || tg->key == K_WSQ || tg->key == K_WSB || tg->key == K_WDF) { if (!fit(s->expr, t, TY_BIT)) E(s->expr, "%s 에는 bit(0 · 1)를 넣습니다 (받은 형식: %s)", on, tyTxt(t, s->expr)); }
        else if (tg->key == K_COLOR) colorCheck(s->expr, t, on);
        else if (tg->key == K_TEXT) { if (!fit(s->expr, t, TY_STRING)) E(s->expr, "%s 에는 문자열이 필요합니다 (숫자는 \"\" + 값 으로)", on); }
        else { int d[2] = {1, 2}; needMat(s->expr, t, d, on); }
        return;
    }
    case N_IF: {
        Node *head = chainHead ? chainHead : s;
        int t = ex(s->expr, sc, ns);
        if (t == TY_ANY) s->expr->chk = TY_FLOAT;
        if (t == TY_STRING || t == TY_MATRIX || isL(t)) E(s->expr, "조건에는 %s을 쓸 수 없습니다", t == TY_STRING ? "문자열" : isL(t) ? "리스트" : "행렬");
        CS *ncs2 = jb_alloc(sizeof(CS) * (ncs + 1)); if (ncs) memcpy(ncs2, cs, sizeof(CS) * ncs); ncs2[ncs].kind = 0; ncs2[ncs].node = head;
        InfoMap **sc2 = jb_alloc(sizeof(InfoMap*) * (ns + 1)); memcpy(sc2, sc, sizeof(InfoMap*) * ns);
        sc2[ns] = im_new(); body(&s->then, sc2, ns + 1, ncs2, ncs + 1);
        if (s->hasEls) {
            if (s->elseIf) stmt(s->els.v[0], sc, ns, cs, ncs, head);
            else { sc2[ns] = im_new(); body(&s->els, sc2, ns + 1, ncs2, ncs + 1); }
        }
        free(ncs2); free(sc2);
        return;
    }
    case N_LOOP: {
        if (s->a) {   /* loop [for (횟수)] */
            int t = ex(s->a, sc, ns);
            if (t == TY_ANY) s->a->chk = TY_INT;
            else if (!isNum(t)) E(s->a, "loop [for (횟수)] 의 횟수는 숫자여야 합니다 (받은 형식: %s)", tyTxt(t, s->a));
        }
        if (s->ms) {
            int t = ex(s->ms, sc, ns);
            if (t == TY_ANY) s->ms->chk = TY_INT;
            else if (!isNum(t)) E(s->ms, "loop for 의 시간(ms)은 숫자여야 합니다 (받은 형식: %s)", tyTxt(t, s->ms));
        }
        if (s->expr) {
            int t = ex(s->expr, sc, ns);
            if (t == TY_ANY) s->expr->chk = TY_FLOAT;
            if (t == TY_STRING || t == TY_MATRIX || isL(t)) E(s->expr, "조건에는 %s을 쓸 수 없습니다", t == TY_STRING ? "문자열" : isL(t) ? "리스트" : "행렬");
        }
        CS *ncs2 = jb_alloc(sizeof(CS) * (ncs + 1)); if (ncs) memcpy(ncs2, cs, sizeof(CS) * ncs); ncs2[ncs].kind = 1; ncs2[ncs].node = s;
        InfoMap **sc2 = jb_alloc(sizeof(InfoMap*) * (ns + 1)); memcpy(sc2, sc, sizeof(InfoMap*) * ns); sc2[ns] = im_new();
        body(&s->body, sc2, ns + 1, ncs2, ncs + 1);
        free(ncs2); free(sc2); return;
    }
    case N_RUN: {
        runK = runN++;
        InfoMap **sc2 = jb_alloc(sizeof(InfoMap*) * (ns + 1)); memcpy(sc2, sc, sizeof(InfoMap*) * ns); sc2[ns] = im_new();
        body(&s->body, sc2, ns + 1, NULL, 0);
        free(sc2); runK = -1; return;
    }
    case N_CALL: call(s, sc, ns, cs, ncs); if (s->asInfo && ty_has_fn(s->asInfo->ty)) EL(s->asLine ? s->asLine : s->line, "함수 값 (또는 함수 필드가 있는 타입) 은 as 로 받을 수 없습니다 — 저장 · 전송 · 파일에서 오는 값은 데이터라서"); return;
    }
}
static void body(NodeList *l, InfoMap **sc, int ns, CS *cs, int ncs) { for (int i = 0; i < l->n; i++) stmt(l->v[i], sc, ns, cs, ncs, NULL); }

/* (0.10.1) 익명 함수: 매개변수 + 파일 변수만 보고 검사 (바깥 run · 함수의 변수는 못 씀 — 클로저 없음) → 함수 값 (N_FNREF) */
static void recTy(const char *file, int line, const char *nm, int *ty);
static void recWalk(NodeList *l, const char *file);
static void lambdaCheck(Node *e, InfoMap **sc, int ns) {
    Node *f = e->a;
    if (f->tyName && !f->retTy) recTy(M->file, f->line, f->tyName, &f->retTy);
    for (int q = 0; q < f->nparams; q++) if (f->params[q].tyName && !f->params[q].ty) recTy(M->file, f->line, f->params[q].tyName, &f->params[q].ty);
    recWalk(&f->body, M->file);
    InfoMap *fs = im_new();
    for (int q = 0; q < f->nparams; q++) {
        Param *p = &f->params[q];
        if (im_get(fs, p->name)) E(e, "매개변수 '%s' 이(가) 중복되었습니다", p->name);
        fnClash(e, p->name, p->ty);
        Info *in = info_new(p->name, p->ty, p->ty == TY_MATRIX ? p->dims : NULL); in->kind = VK_LOCAL; in->mod = M->name; in->param = 1;
        p->info = in; im_set(fs, in);
    }
    Node *pFn = curFn; int pRun = runK, pObj = objCtx;
    LamCtx L; memset(&L, 0, sizeof L); L.f = f; L.caps = im_new(); L.parent = LAM;
    L.outer = jb_alloc(sizeof(InfoMap *) * (ns + 1)); for (int i = 1; i < ns; i++) L.outer[L.nouter++] = sc[i];   /* 바깥 범위 (파일 변수 sc[0] 은 빼고 — 원래 함께 씀) */
    f->ncap = 0;
    LamCtx *pL = LAM; LAM = &L;
    curLine = f->line;
    for (int q = 0; q < f->nref; q++) {   /* ref(이름): 바깥 (run · 함수) 의 변수여야 함 */
        if (im_get(fs, f->refN[q])) E(e, "ref(%s): 매개변수는 ref 로 붙잡지 않습니다", f->refN[q]);
        if (!lamCap(&L, f->refN[q])) {
            if (ns > 0 && im_get(sc[0], f->refN[q])) E(e, "ref(%s): 파일 변수 (맨 위 var) 는 원래 함께 씀 — ref 가 필요 없습니다", f->refN[q]);
            E(e, "ref(%s): 바깥 (run · 함수) 에 그런 변수가 없습니다", f->refN[q]);
        }
    }
    curFn = f; runK = -1; objCtx = 0;
    InfoMap *sc2[2] = {sc[0], fs};
    body(&f->body, sc2, 2, NULL, 0);
    LAM = pL; curFn = pFn; runK = pRun; objCtx = pObj;
    free(L.outer);
    fnRefNode(e, M, f);
}
void jb_check(Module *mod) {
    M = mod; runK = -1; runN = 0; curFn = NULL; objCtx = 0;
    mod->globals = im_new();
    int runs = 0;
    for (int i = 0; i < mod->ast.n; i++) {
        Node *s = mod->ast.v[i];
        if (s->k == N_FUNC && !mod->funcsDone) {
            if (mod_func(mod, s->name)) E(s, "함수 '%s' 이(가) 중복 정의되었습니다", s->name);
            mod->funcs = jb_realloc(mod->funcs, sizeof(Node*) * (mod->nfuncs + 1)); mod->funcs[mod->nfuncs++] = s;
        } else if (s->k == N_RUN) runs++;
    }
    mod->funcsDone = 1;
    if (!mod->isLib && runs == 0 && !mod->bound && !mod->sceneBound) jb_fail(mod->file, 1, "run{ } 블록이 없습니다 — 실행할 코드는 run{ ... } 안에 써야 합니다");
    InfoMap *gs = mod->globals;
    if (mod->ext && mod->ext->globals) for (int i = 0; i < mod->ext->globals->n; i++) {   /* jaw.extends: 부모 파일의 변수를 물려받음 (내가 같은 형식으로 다시 선언하면 내 값) */
        Info *pi = mod->ext->globals->v[i]; Info *c = info_new(pi->name, pi->ty, pi->hasDims ? pi->dims : NULL);
        c->kind = pi->kind; c->mod = pi->mod; c->runK = -1; c->file = pi->file; c->line = pi->line; c->inh = 1; im_set(gs, c);
    }
    for (int i = 0; i < mod->ast.n; i++) {
        Node *s = mod->ast.v[i];
        if (s->k == N_FUNC) {
            InfoMap *fs = im_new();
            for (int q = 0; q < s->nparams; q++) {
                Param *p = &s->params[q];
                if (im_get(fs, p->name)) E(s, "매개변수 '%s' 이(가) 중복되었습니다", p->name);
                fnClash(s, p->name, p->ty);
                Info *in = info_new(p->name, p->ty, p->ty == TY_MATRIX ? p->dims : NULL); in->kind = VK_LOCAL; in->mod = mod->name; in->param = 1;
                p->info = in; im_set(fs, in);
            }
            curFn = s;
            InfoMap *sc[2] = {gs, fs};
            body(&s->body, sc, 2, NULL, 0);
            curFn = NULL;
        } else { InfoMap *sc[1] = {gs}; stmt(s, sc, 1, NULL, 0, NULL); }
    }
}

/* ---------- 프로그램 만들기 ---------- */
static Module *loading[256]; static int nloading;
static NodeList parseFile(const char *path, int isLib) {
    SrcFile *f = proj_file(path);
    int nt; Tok *t = jb_lex(f->text, f->path, &nt);
    return jb_parse(t, nt, f->path, isLib);
}
static const char *scanLibId(SrcFile *f) {
    /* 맨 앞 세 토큰이 Lib id 이름 이면 그 이름 · 아니면 파일 이름 (렉서 오류는 무시) */
    const char *s = f->text; int line = 1;
    (void)line;
    /* 간단한 앞부분 렉스: 공백 · 주석 건너뛰기 */
    const char *w[3]; size_t wl[3]; int nw = 0;
    while (*s && nw < 3) {
        if (*s == '\n' || *s == ' ' || *s == '\t' || *s == '\r') { s++; continue; }
        if ((unsigned char)s[0] == 0xEF && (unsigned char)s[1] == 0xBB && (unsigned char)s[2] == 0xBF) { s += 3; continue; }
        if (s[0] == '/' && s[1] == '/') { while (*s && *s != '\n') s++; continue; }
        if (s[0] == '/' && s[1] == '*') { const char *e = strstr(s + 2, "*/"); if (!e) break; s = e + 2; continue; }
        const unsigned char c = (unsigned char)*s;
        if (c == '_' || isalpha(c) || c >= 0x80) { const char *b = s; while (*s && ((unsigned char)*s == '_' || isalnum((unsigned char)*s) || (unsigned char)*s >= 0x80)) s++; w[nw] = b; wl[nw] = s - b; nw++; continue; }
        break;
    }
    if (nw == 3 && wl[0] == 3 && !strncmp(w[0], "Lib", 3) && wl[1] == 2 && !strncmp(w[1], "id", 2)) {
        /* 세 번째 낱말이 키워드 · 형식이면 id 가 아님 */
        return jb_intern(w[2], wl[2]);
    }
    const char *b = strrchr(f->path, '/'); b = b ? b + 1 : f->path;
    size_t L = strlen(b); if (L > 4 && !strcmp(b + L - 4, ".jbl")) L -= 4;
    return jb_intern(b, L);
}
static void bindUses(Module *mod);
static Module *loadLib(const char *id, const char *fromFile, int fromLine) {
    Module *have = lib_by_id(id); if (have) return have;
    const char *paths[16]; int np = 0;
    for (int i = 0; i < P.nfiles; i++) {
        const char *f = P.files[i].path; size_t L = strlen(f);
        if (strncmp(f, "lib/", 4) || L < 9 || strcmp(f + L - 4, ".jbl")) continue;
        if (!strcmp(scanLibId(&P.files[i]), id) && np < 16) paths[np++] = f;
    }
    if (!np && !strncmp(id, "src_", 4) && strlen(id) > 7 && !strcmp(id + strlen(id) - 3, "_cs")) jb_fail(fromFile, fromLine, "C# 소스가 컴파일되지 않았습니다 — jdh (JawBreaker Dev. 의 ▶ · jdh run · jdh build exe) 로 실행하면 같이 컴파일합니다 (.NET SDK 필요)");
    if (!np && !strncmp(id, "src_", 4)) jb_fail(fromFile, fromLine, "C · C++ 소스가 컴파일되지 않았습니다 — jdh (JawBreaker Dev. 의 ▶ · jdh run · jdh build) 로 실행하면 같이 컴파일합니다");
        if (!np) { static const char *BI[] = {"jawbreaker", ZER_ID, STORE_ID, LM_ID, DIS_ID, OJE_ID, COL_ID, CAN_ID, MAG_ID, SND_ID, CAM_ID, YUN_ID, BOX_ID, WAK_ID, FLW_ID, SFK_ID, GLM_ID, KEF_ID, PJ_ID, TRA_ID, OPX_ID};   /* (0.9.10) 대소문자만 틀린 기본 라이브러리 (Use objector) */
            for (size_t q = 0; q < sizeof BI / sizeof *BI; q++) if (!strcasecmp(id, BI[q])) jb_fail(fromFile, fromLine, "라이브러리 id '%s' 은(는) 없습니다 — 대소문자가 다릅니다: 'Use %s call …;' 로 씁니다", id, BI[q]); }
        if (!np) jb_fail(fromFile, fromLine, "라이브러리 id '%s' 을(를) 찾을 수 없습니다 (lib/ 폴더의 .jbl 파일 맨 위에 'Lib id %s;' 가 있어야 합니다)", id, id);
    if (np > 1) { char b[1024] = ""; for (int q = 0; q < np; q++) { if (q) strcat(b, ", "); strncat(b, paths[q], 200); } jb_fail(fromFile, fromLine, "라이브러리 id '%s' 이(가) 여러 파일에 중복되었습니다: %s", id, b); }
    for (int q = 0; q < nloading; q++) if (!strcmp(loading[q]->name, id)) {
        char b[2048] = ""; for (int k = 0; k < nloading; k++) { strncat(b, loading[k]->name, 100); strcat(b, " → "); } strncat(b, id, 100);
        jb_fail(fromFile, fromLine, "라이브러리가 서로를 순환 참조합니다: %s", b);
    }
    Module *mod = jb_calloc(sizeof(Module)); mod->name = jb_in(id); mod->file = paths[0]; mod->isLib = 1;
    loading[nloading++] = mod;
    mod->ast = parseFile(paths[0], 1);
    Node *h = mod->ast.n && mod->ast.v[0]->k == N_LIB ? mod->ast.v[0] : NULL;
    if (h && h->parent && strcmp(h->parent, "jawbreaker")) { mod->parentId = h->parent; loadLib(h->parent, paths[0], h->line); }
    bindUses(mod);
    nloading--;
    P.libs = jb_realloc(P.libs, sizeof(Module*) * (P.nlibs + 1)); P.libs[P.nlibs++] = mod;
    return mod;
}
static void bindUses(Module *mod) {
    for (int i = 0; i < mod->ast.n; i++) {
        Node *s = mod->ast.v[i]; if (s->k != N_USE) continue;
        if (mod_use(mod, s->alias)) jb_fail(mod->file, s->line, "별칭 '%s' 이(가) 중복되었습니다", s->alias);
        if (jbExpBlocked(s->libId, NULL)) jb_fail(mod->file, s->line, "라이브러리 '%s' 은(는) 시범적 기능입니다 — 설정 「중요 설정」 에서 「시범적 기능」 을 켜고 저장 및 재시작하거나, 이 Use 줄과 그 라이브러리를 쓰는 코드를 지우십시오", s->libId);
        if (!is_builtin_lib(s->libId) && !ext_find(s->libId)) loadLib(s->libId, mod->file, s->line);
        if (mod->nuses >= 64) jb_fail(mod->file, s->line, "Use 가 너무 많습니다");
        mod->uses[mod->nuses].alias = s->alias; mod->uses[mod->nuses].lib = s->libId; mod->nuses++;
    }
}
static void walkCalls(NodeList *l, void (*fn)(Node *, void *), void *ud) {
    for (int i = 0; i < l->n; i++) {
        Node *s = l->v[i];
        if (s->k == N_CALL) fn(s, ud);
        else if (s->k == N_RUN || s->k == N_LOOP) walkCalls(&s->body, fn, ud);
        else if (s->k == N_IF) { walkCalls(&s->then, fn, ud); walkCalls(&s->els, fn, ud); }
    }
}
typedef struct { Module *m; Node **v; int n; } Found;
static void findTask(Node *c, void *ud) {
    Found *f = ud;
    if (strcmp(c->name, "sendto") && strcmp(c->name, "setup") && strcmp(c->name, "deBug")) return;
    if (c->lib && (!mod_use(f->m, c->lib) || strcmp(mod_use(f->m, c->lib), "jawbreaker"))) return;
    if (c->args.n != 1) return;
    if (c->args.v[0]->k != N_STR) jb_fail(f->m->file, c->line, "%s 경로는 따옴표 안의 문자열 상수여야 합니다 (예: jaw.%s(\"tools/a.jb\");)", c->name, c->name);
    f->v = jb_realloc(f->v, sizeof(Node*) * (f->n + 1)); f->v[f->n++] = c;
}
/* (0.10.2) .py · .c · .cpp 를 흐름으로 실행 — 그 파일 안의 setUpJaw("…") · sendJaw("…") 글자 상수를 따라가 .jb 를 미리 읽어 검사 */
static const char **FSEEN; static int NFSEEN;
static Module *loadTask(const char *path);
static void foreignScan(const char *path) {
    for (int i = 0; i < NFSEEN; i++) if (!strcmp(FSEEN[i], path)) return;
    FSEEN = jb_realloc(FSEEN, sizeof(char *) * (NFSEEN + 1)); FSEEN[NFSEEN++] = jb_in(path);
    const char *t = proj_text(path); if (!t) return;
    int line = 1;
    for (const char *q = t; *q; q++) {
        if (*q == '\n') { line++; continue; }
        int k = !strncmp(q, "setUpJaw", 8) ? 8 : !strncmp(q, "sendJaw", 7) ? 7 : 0;
        if (!k || (q > t && (isalnum((unsigned char)q[-1]) || q[-1] == '_'))) continue;
        const char *e = q + k; while (*e == ' ' || *e == '\t') e++;
        if (*e != '(') continue; e++; while (*e == ' ' || *e == '\t') e++;
        if (*e != '"' && *e != '\'') continue;
        char qc = *e++; const char *s0 = e; while (*e && *e != qc && *e != '\n') e++; if (*e != qc) continue;
        char *raw = jb_fmt("%.*s", (int)(e - s0), s0), *n = path_resolve(raw, "");
        if (!n || !proj_file(n)) jb_fail(path, line, "%.*s: 프로젝트에 '%s' 파일이 없습니다", k, q, raw);
        const char *p = proj_file(n)->path; size_t L = strlen(p);
        if (rt_foreign_kind(p)) foreignScan(p);
        else if (L > 3 && !strcmp(p + L - 3, ".jb")) loadTask(p);
        else jb_fail(path, line, "%.*s 는 .jb · .py · .js · .c · .cpp 파일만 실행할 수 있습니다: %s", k, q, p);
        free(raw); free(n);
    }
}
static Module *loadTask(const char *path) {
    Module *have = task_by_path(path); if (have) return have;
    Module *mod = jb_calloc(sizeof(Module)); mod->name = jb_in(jb_fmt("@%s", path)); mod->file = proj_file(path)->path; mod->isLib = 0;
    P.tasks = jb_realloc(P.tasks, sizeof(Module*) * (P.ntasks + 1)); P.tasks[P.ntasks++] = mod;
    mod->ast = parseFile(path, 0);
    bindUses(mod);
    for (int i = 0; i < mod->ast.n; i++) {
        Node *r = mod->ast.v[i]; if (r->k != N_RUN) continue;
        for (int q = 0; q < r->body.n; q++) {
            Node *c = r->body.v[q];
            if (c->k != N_CALL || !c->lib || (strcmp(c->name, "BelongObj") && strcmp(c->name, "BelongScene"))) continue;
            int scene = !strcmp(c->name, "BelongScene");
            const char *al = mod_use(mod, c->lib);
            if (!al) jb_fail(path, c->line, "'%s' 은(는) 라이브러리 별칭이 아닙니다 (파일 위쪽에 'Use %s call %s;' 이 필요합니다)", c->lib, scene ? "Canvas" : "DisPlayer", c->lib);
            if (scene ? strcmp(al, CAN_ID) : (strcmp(al, DIS_ID) && strcmp(al, OJE_ID))) continue;
            char ex_[128]; snprintf(ex_, sizeof ex_, "%s.%s(\"%s\");", c->lib, c->name, scene ? "title" : "player");
            if (c->args.n != 1 || c->args.v[0]->k != N_STR) jb_fail(path, c->line, "%s 에는 %s을(를) 따옴표 안의 문자열 하나로 씁니다 (예: %s)", c->name, scene ? "장면 이름" : "오브젝트 id", ex_);
            const char *id = c->args.v[0]->str;
            if (!*id) jb_fail(path, c->line, "%s 의 %s 이(가) 비어 있습니다 — 귀속시킬 %s을(를) 써야 합니다 (예: %s)", c->name, scene ? "장면 이름" : "id", scene ? "장면" : "오브젝트", ex_);
            if (scene && !strcmp(id, "*")) jb_fail(path, c->line, "'*' 은(는) 장면 이름으로 쓸 수 없습니다");
            if (!scene && (strchr(id, '<') || strchr(id, '>'))) jb_fail(path, c->line, "BelongObj 에는 태그(\"<태그>\")가 아니라 오브젝트 id 를 씁니다");
            if (!strcmp(path, P.main) && scene) jb_fail(path, c->line, "처음 실행하는 파일(%s)은 장면에 귀속시킬 수 없습니다 — 장면 코드는 다른 .jb 파일에 두세요", path);
            c->belongOk = 1;
            if (mod->nbelong < 16) { mod->belong[mod->nbelong].scene = scene; mod->belong[mod->nbelong].id = jb_in(id); mod->nbelong++; }
        }
    }
    {   /* (0.10.2) run belongObj("id") { } — 이 run 하나만 귀속 (scene 2) · 파일 전체 귀속 (dis.BelongObj) 과 함께 쓰지 않음 */
        int fileB = 0; for (int q = 0; q < mod->nbelong; q++) if (mod->belong[q].scene == 0) fileB = 1;
        for (int i = 0; i < mod->ast.n; i++) { Node *r = mod->ast.v[i]; if (r->k != N_RUN || !r->str) continue;
            if (fileB) jb_fail(path, r->line, "이 파일은 dis.BelongObj 로 파일 전체가 귀속되어 있어 run belongObj 를 함께 쓸 수 없습니다 — 둘 중 하나만 쓰세요");
            if (mod->nbelong < 16) { mod->belong[mod->nbelong].scene = 2; mod->belong[mod->nbelong].id = jb_in(r->str); mod->nbelong++; } }
    }
    for (int i = 0; i < mod->ast.n; i++) {   /* jaw.extends("부모.jb"); — run{ } 맨 위 · 파일마다 하나 (자리가 틀리면 검사에서 알림) */
        Node *r = mod->ast.v[i]; if (r->k != N_RUN || !r->body.n) continue;
        for (int q = 1; q < r->body.n; q++) { Node *x = r->body.v[q]; if (x->k == N_CALL && x->lib && !strcmp(x->name, "extends") && mod_use(mod, x->lib) && !strcmp(mod_use(mod, x->lib), "jawbreaker"))
            jb_fail(path, x->line, "jaw.extends(\"부모.jb\"); 는 run{ } 맨 위 (첫 줄) 에 씁니다"); }
        Node *c = r->body.v[0];
        if (c->k != N_CALL || !c->lib || strcmp(c->name, "extends")) continue;
        const char *al = mod_use(mod, c->lib); if (!al || strcmp(al, "jawbreaker")) continue;
        if (c->args.n != 1 || c->args.v[0]->k != N_STR) jb_fail(path, c->line, "jaw.extends 의 경로는 따옴표 안의 문자열 상수로 씁니다 (예: jaw.extends(\"enemy.jb\");)");
        if (mod->ext) jb_fail(path, c->line, "jaw.extends 는 파일마다 한 번만 씁니다 (부모 파일은 하나)");
        const char *raw = c->args.v[0]->str; char *n = path_resolve(raw, path);
        if (!n) jb_fail(path, c->line, "경로가 프로젝트 폴더 밖을 가리킵니다: %s", raw);
        if (!proj_file(n)) jb_fail(path, c->line, "프로젝트에 '%s' 파일이 없습니다", n);
        size_t L = strlen(n); if (L < 3 || strcmp(n + L - 3, ".jb")) jb_fail(path, c->line, "jaw.extends 는 .jb 코드 파일만 물려받습니다: %s", n);
        if (!strcmp(proj_file(n)->path, mod->file)) jb_fail(path, c->line, "자기 자신을 jaw.extends 할 수 없습니다");
        c->extOk = 1; c->taskPath = proj_file(n)->path; mod->extLine = c->line;
        mod->ext = loadTask(n);
    }
    Found f = {mod, NULL, 0};
    walkCalls(&mod->ast, findTask, &f);
    for (int i = 0; i < f.n; i++) {
        Node *c = f.v[i]; const char *raw = c->args.v[0]->str; char *n = path_resolve(raw, path);
        if (!n) jb_fail(path, c->line, "경로가 프로젝트 폴더 밖을 가리킵니다: %s", raw);
        if (!proj_file(n)) jb_fail(path, c->line, "프로젝트에 '%s' 파일이 없습니다", n);
        size_t L = strlen(n);
        if (rt_foreign_kind(n) && strcmp(c->name, "deBug")) { c->taskPath = proj_file(n)->path; foreignScan(c->taskPath); continue; }   /* (0.10.2) 파이썬 · C 파일 = 그 언어의 흐름 */
        if (L < 3 || strcmp(n + L - 3, ".jb")) jb_fail(path, c->line, "%s 는 .jb (· .py · .js · .c · .cpp) 파일만 실행할 수 있습니다: %s", c->name, n);
        c->taskPath = proj_file(n)->path;
        if (!strcmp(c->name, "deBug")) {   /* jaw.deBug("파일.jb") save as ("id"); — id 는 식 id.bugLine … 에 쓰므로 이름 꼴의 글자 상수 */
            if (!c->saveAs || c->saveAs->k != N_STR) jb_fail(path, c->line, "deBug 는 save as (\"id\") 로 이름을 정합니다 (예: jaw.deBug(\"tools/a.jb\") save as (\"a\");)");
            const char *id = c->saveAs->str; int ok = (id[0] == '_' || (id[0] >= 'A' && id[0] <= 'Z') || (id[0] >= 'a' && id[0] <= 'z'));
            for (const char *q = id; *q && ok; q++) ok = *q == '_' || (*q >= '0' && *q <= '9') || (*q >= 'A' && *q <= 'Z') || (*q >= 'a' && *q <= 'z');
            if (!ok) jb_fail(path, c->line, "deBug 의 id 는 영문 · 숫자 · _ 로 된 이름이어야 합니다 (id.bugLine 처럼 씀 · 받은 값: \"%s\")", id);
            dbg_add_id(jb_in(id));
        }
        loadTask(n);
    }
    free(f.v);
    return mod;
}
static char *stripComments(const char *s) {
    size_t L = strlen(s); char *o = jb_alloc(L + 1); size_t n = 0;
    for (size_t i = 0; i < L;) {
        if (s[i] == '/' && s[i+1] == '/') { while (i < L && s[i] != '\n') i++; continue; }
        if (s[i] == '/' && s[i+1] == '*') { const char *e = strstr(s + i + 2, "*/"); i = e ? (size_t)(e - s) + 2 : L; continue; }
        o[n++] = s[i++];
    }
    o[n] = 0; return o;
}
static int hasBelongDecl(const char *src) {   /* /\.\s*Belong(?:Obj|Scene)\s*\(/ */
    char *s = stripComments(src); int r = 0;
    for (char *p = s; *p && !r; p++) {
        if (*p != '.') continue;
        char *q = p + 1; while (*q == ' ' || *q == '\t' || *q == '\n' || *q == '\r') q++;
        if (!strncmp(q, "Belong", 6)) {
            q += 6;
            if (!strncmp(q, "Obj", 3)) q += 3; else if (!strncmp(q, "Scene", 5)) q += 5; else continue;
            while (*q == ' ' || *q == '\t' || *q == '\n' || *q == '\r') q++;
            if (*q == '(') r = 1;
        }
    }
    free(s); return r;
}
static Belong *belongAdd(Belong **arr, int *n, const char *id, const char *file) {
    Belong *b = NULL;
    for (int i = 0; i < *n; i++) if (!strcmp((*arr)[i].id, id)) b = &(*arr)[i];
    if (!b) { *arr = jb_realloc(*arr, sizeof(Belong) * (*n + 1)); b = &(*arr)[(*n)++]; b->id = id; b->files = NULL; b->n = 0; }
    for (int i = 0; i < b->n; i++) if (!strcmp(b->files[i], file)) return b;
    b->files = jb_realloc(b->files, sizeof(char*) * (b->n + 1)); b->files[b->n++] = file;
    return b;
}
static int dimsEq(Info *a, int ty, const int *d) { return a->ty == ty && (ty != TY_MATRIX || (a->dims[0] == d[0] && a->dims[1] == d[1])); }
/* ---------- (0.10.1) 사용자 정의 타입: 모든 파일의 Type 을 모으고 형식 이름을 번호로 ---------- */
/* (0.10.1) 함수 형식 글자 "func(int, matrix[1, 2], Vec) float" (parse.c 가 만듦) → TY_FN + 번호 */
static int fnTyText(const char *file, int line, const char **pp, int *dims) {
    const char *p = *pp; while (*p == ' ') p++;
    char w[128]; int n = 0; while (*p && (isalnum((unsigned char)*p) || *p == '_' || (unsigned char)*p >= 0x80) && n < 127) w[n++] = *p++; w[n] = 0;
    int ty;
    if (!strcmp(w, "func") && *p == '(') {
        p++; int pt[64], pd[64][2], np = 0;
        while (*p == ' ') p++;
        if (*p != ')') for (;;) {
            if (np >= 64) jb_fail(file, line, "함수 형식의 매개변수가 너무 많습니다 (64개까지)");
            pd[np][0] = pd[np][1] = 0; pt[np] = fnTyText(file, line, &p, pd[np]); np++;
            while (*p == ' ') p++;
            if (*p == ',') { p++; continue; }
            break;
        }
        if (*p == ')') p++;
        while (*p == ' ') p++;
        int rt = 0, rd[2] = {0, 0};
        if (*p && *p != ',' && *p != ')') rt = fnTyText(file, line, &p, rd);
        ty = fn_sig(np, pt, (const int (*)[2])pd, rt, rd);
    } else if (!strcmp(w, "matrix") && *p == '[') {
        ty = TY_MATRIX; dims[0] = (int)strtol(p + 1, (char **)&p, 10); while (*p == ',' || *p == ' ') p++; dims[1] = (int)strtol(p, (char **)&p, 10); if (*p == ']') p++;
    } else {
        static const char *B[] = {"int", "float", "string", "bit", "list", "compound", "data"}; static const int BT[] = {TY_INT, TY_FLOAT, TY_STRING, TY_BIT, TY_LIST, TY_COMPOUND, TY_DATA};
        ty = 0; for (int i = 0; i < 7; i++) if (!strcmp(w, B[i])) ty = BT[i];
        if (!ty) { ty = rec_find(w); if (!ty) jb_fail(file, line, "타입 '%s' 이(가) 없습니다 (Type %s{ … } 로 만듭니다)", w, w); }
    }
    *pp = p; return ty;
}
static void recTy(const char *file, int line, const char *nm, int *ty) {
    if (!strncmp(nm, "func(", 5)) { const char *p = nm; int d[2]; *ty = fnTyText(file, line, &p, d); return; }
    int r = rec_find(nm); if (!r) jb_fail(file, line, "타입 '%s' 이(가) 없습니다 (Type %s{ … } 로 만듭니다)", nm, nm);
    *ty = r;
}
static void recWalk(NodeList *l, const char *file) {
    for (int i = 0; i < l->n; i++) {
        Node *s = l->v[i]; if (!s) continue;
        if (s->k == N_VAR && s->tyName && !s->ty) recTy(file, s->line, s->tyName, &s->ty);
        if (s->k == N_FUNC) {
            if (s->tyName && !s->retTy) recTy(file, s->line, s->tyName, &s->retTy);
            for (int q = 0; q < s->nparams; q++) if (s->params[q].tyName && !s->params[q].ty) recTy(file, s->line, s->params[q].tyName, &s->params[q].ty);
            if (rec_find(s->name)) jb_fail(file, s->line, "함수 '%s' 은(는) 타입 이름과 같습니다 — %s(…) 는 타입을 만드는 데 씁니다 (함수 이름을 바꾸세요)", s->name, s->name);
        }
        recWalk(&s->body, file); recWalk(&s->then, file); recWalk(&s->els, file);
    }
}
static void recCycle(int ti) {
    RecType *R = &JB_RECS[ti];
    if (R->state == 2) return;
    if (R->state == 1) jb_fail(R->file, R->line, "타입 '%s' 이(가) 자기 자신을 필드로 가집니다 (돌고 돎) — 여러 개를 담으려면 compound 필드를 씁니다", R->name);
    R->state = 1;
    for (int q = 0; q < R->nf; q++) if (isRec(R->f[q].ty)) recCycle(R->f[q].ty - TY_REC);
    R->state = 2;
}
static void recCollect(void) {
    JB_NREC = 0;
    Module **ms = jb_alloc(sizeof(Module *) * (P.nlibs + P.ntasks + 1)); int nm = 0;
    for (int i = 0; i < P.nlibs; i++) ms[nm++] = P.libs[i];
    for (int i = 0; i < P.ntasks; i++) ms[nm++] = P.tasks[i];
    for (int m = 0; m < nm; m++) for (int i = 0; i < ms[m]->ast.n; i++) {
        Node *s = ms[m]->ast.v[i]; if (s->k != N_TYPE) continue;
        int dup = rec_find(s->name); if (dup) jb_fail(ms[m]->file, s->line, "타입 '%s' 이(가) 이미 있습니다 (%s:%d) — 타입 이름은 프로젝트 전체에서 하나입니다", s->name, JB_RECS[dup - TY_REC].file, JB_RECS[dup - TY_REC].line);
        if (!s->fields.n) jb_fail(ms[m]->file, s->line, "타입 '%s' 에 필드가 없습니다 (예: Type %s{ var int call hp = 100; })", s->name, s->name);
        JB_RECS = jb_realloc(JB_RECS, sizeof(RecType) * (JB_NREC + 1));
        RecType *R = &JB_RECS[JB_NREC++]; memset(R, 0, sizeof *R); R->name = s->name; R->file = ms[m]->file; R->line = s->line;
        R->f = jb_calloc(sizeof(RecField) * s->fields.n);
        for (int q = 0; q < s->fields.n; q++) {
            Node *f = s->fields.v[q];
            for (int k = 0; k < R->nf; k++) if (!strcmp(R->f[k].name, f->name)) jb_fail(ms[m]->file, f->line, "타입 '%s' 에 필드 '%s' 이(가) 두 번 있습니다", s->name, f->name);
            if (f->ty == TY_DATA) jb_fail(ms[m]->file, f->line, "타입의 필드에는 data 를 쓸 수 없습니다");
            if (f->tyName && !strncmp(f->tyName, "func(", 5) && !f->expr) jb_fail(ms[m]->file, f->line, "함수 형식 필드 '%s' 에는 기본값 (함수 이름) 이 필요합니다 (예: var %s call %s = 함수이름;)", f->name, f->tyName, f->name);
            RecField *rf = &R->f[R->nf++]; rf->name = f->name; rf->tyName = f->tyName; rf->ty = f->ty; rf->def = f->expr; rf->line = f->line;
            if (f->hasDims) { rf->dims[0] = f->dims[0]; rf->dims[1] = f->dims[1]; rf->hasDims = 1; }
        }
    }
    for (int i = 0; i < JB_NREC; i++) for (int q = 0; q < JB_RECS[i].nf; q++) {   /* 필드의 타입 이름 */
        RecField *f = &JB_RECS[i].f[q]; if (f->tyName && !f->ty) recTy(JB_RECS[i].file, f->line, f->tyName, &f->ty);
    }
    for (int m = 0; m < nm; m++) for (int i = 0; i < ms[m]->ast.n; i++) {   /* 필드 노드 (검사기 N_TYPE) 도 같은 형식으로 */
        Node *s = ms[m]->ast.v[i]; if (s->k != N_TYPE) continue;
        RecType *R = &JB_RECS[rec_find(s->name) - TY_REC];
        for (int q = 0; q < s->fields.n; q++) s->fields.v[q]->ty = R->f[q].ty;
    }
    for (int i = 0; i < JB_NREC; i++) recCycle(i);
    for (int m = 0; m < nm; m++) recWalk(&ms[m]->ast, ms[m]->file);
    free(ms);
}
/* (0.10.2) JawHelper 의 jawCall — 짧은 JB 코드 (Use · var · run{ 명령 }) 하나를 실행 중에 검사 (오류는 jb_fail) */
Module *jb_snippet(const char *src) {
    Module *saveM = M; int sr = runK, sn = runN; Node *sf = curFn; int so = objCtx;
    Module *mod = jb_calloc(sizeof(Module)); mod->name = jb_in("@JawHelper"); mod->file = "JawHelper"; mod->isLib = 0;
    int nt; Tok *t = jb_lex(src, mod->file, &nt); mod->ast = jb_parse(t, nt, mod->file, 0);
    bindUses(mod); jb_check(mod);
    M = saveM; runK = sr; runN = sn; curFn = sf; objCtx = so;
    return mod;
}
const char *JB_CHECK_REL;   /* main.c 의 checkSrcOverride 가 정함 */
void jb_build(void) {
    if (!proj_file(P.main)) jb_fail("", 1, "실행할 .jb 파일이 없습니다: %s", P.main);
    if (rt_foreign_kind(P.main)) foreignScan(P.main); else loadTask(P.main);   /* (0.10.2) 시작 파일이 .py · .c 일 수 있음 */
    for (int i = 0; i < P.nfiles; i++) {
        const char *f = P.files[i].path; size_t L = strlen(f);
        if (L < 3 || strcmp(f + L - 3, ".jb") || task_by_path(f)) continue;
        if (hasBelongDecl(P.files[i].text)) loadTask(f);
    }
    if (JB_CHECK_REL) {   /* (0.10.0) Dev. 의 실시간 검사: 고치는 파일이 main 에서 닿지 않아도 (sendto · setup 없이) 검사 — .jb = 코드 파일처럼 · .jbl = 문법만 */
        size_t L = strlen(JB_CHECK_REL); SrcFile *sf = proj_file(JB_CHECK_REL);
        if (sf && L > 3 && !strcmp(JB_CHECK_REL + L - 3, ".jb") && !task_by_path(sf->path)) loadTask(sf->path);
        else if (sf && L > 4 && !strcmp(JB_CHECK_REL + L - 4, ".jbl")) (void)parseFile(sf->path, 1);
    }
    for (int i = 0; i < P.ntasks; i++) {   /* jaw.extends 가 돌고 도는지 */
        Module *m = P.tasks[i]; int k = 0;
        for (Module *a = m->ext; a && k < 64; a = a->ext, k++) if (a == m) jb_fail(m->file, m->extLine, "jaw.extends 가 돌고 돕니다 (부모를 따라가면 이 파일 '%s' 로 돌아옴)", m->file);
    }
    for (int i = 0; i < P.ntasks; i++) {   /* (0.10.1) run call 이름 — 한 파일 안에서는 겹치지 않게 (다른 파일끼리는 같은 이름 = 함께 멈춤 · 얼림) */
        Module *m = P.tasks[i];
        for (int a = 0; a < m->ast.n; a++) { Node *x = m->ast.v[a]; if (x->k != N_RUN || !x->name) continue;
            for (int b = 0; b < a; b++) { Node *y = m->ast.v[b]; if (y->k == N_RUN && y->name && !strcmp(y->name, x->name)) jb_fail(m->file, x->line, "run 이름 '%s' 은(는) 이 파일 %d번째 줄에서 이미 썼습니다", x->name, y->line); } }
    }
    recCollect();   /* (0.10.1) Type — public 변수 · 함수 표보다 먼저 */
    for (int i = 0; i < P.ntasks; i++) {   /* .jb 의 func — 메서드를 다른 파일에서 찾으므로 검사 전에 모두 모음 */
        Module *m = P.tasks[i];
        for (int q = 0; q < m->ast.n; q++) {
            Node *s = m->ast.v[q]; if (s->k != N_FUNC) continue;
            if (mod_func(m, s->name)) jb_fail(m->file, s->line, "함수 '%s' 이(가) 중복 정의되었습니다", s->name);
            m->funcs = jb_realloc(m->funcs, sizeof(Node*) * (m->nfuncs + 1)); m->funcs[m->nfuncs++] = s;
        }
        m->funcsDone = 1;
    }
    /* public 변수 */
    typedef struct { NodeList ast; const char *file; } Decl;
    Decl *ds = NULL; int nd = 0;
    for (int i = 0; i < P.nlibs; i++) { ds = jb_realloc(ds, sizeof(Decl) * (nd + 1)); ds[nd].ast = P.libs[i]->ast; ds[nd].file = P.libs[i]->file; nd++; }
    for (int i = 0; i < P.ntasks; i++) { ds = jb_realloc(ds, sizeof(Decl) * (nd + 1)); ds[nd].ast = P.tasks[i]->ast; ds[nd].file = P.tasks[i]->file; nd++; }
    for (int i = 0; i < P.nfiles; i++) {
        const char *f = P.files[i].path; size_t L = strlen(f);
        int isjb = L >= 3 && !strcmp(f + L - 3, ".jb"), isjbl = L >= 4 && !strcmp(f + L - 4, ".jbl");
        if (!isjb && !isjbl) continue;
        int loaded = 0; for (int q = 0; q < nd; q++) if (!strcmp(ds[q].file, f)) loaded = 1;
        if (loaded) continue;
        if (isjbl && strncmp(f, "lib/", 4)) continue;
        extern int jb_try_parse(const char *path, int isLib, NodeList *out);
        NodeList ast; if (!jb_try_parse(f, isjbl, &ast)) continue;
        ds = jb_realloc(ds, sizeof(Decl) * (nd + 1)); ds[nd].ast = ast; ds[nd].file = f; nd++;
    }
    for (int q = 0; q < nd; q++) for (int i = 0; i < ds[q].ast.n; i++) {
        Node *s = ds[q].ast.v[i]; if (s->k != N_VAR || !s->pub) continue;
        Info *ex_ = publicOf(s->name);
        if (ex_ && !dimsEq(ex_, s->ty, s->dims)) {
            char a[64], b[64];
            if (ex_->ty == TY_MATRIX) snprintf(a, sizeof a, "matrix[%d, %d]", ex_->dims[0], ex_->dims[1]); else snprintf(a, sizeof a, "%s", ty_name(ex_->ty));
            if (s->ty == TY_MATRIX) snprintf(b, sizeof b, "matrix[%d, %d]", s->dims[0], s->dims[1]); else snprintf(b, sizeof b, "%s", ty_name(s->ty));
            jb_fail(ds[q].file, s->line, "public 변수 '%s' 의 형식이 다릅니다 (%s:%d 에서는 %s, 여기서는 %s)", s->name, ex_->file, ex_->line, a, b);
        }
        if (!ex_) {
            Info *in = info_new(s->name, s->ty, s->hasDims ? s->dims : NULL); in->kind = VK_PUBLIC; in->mod = "public"; in->file = ds[q].file; in->line = s->line;
            P.publics = jb_realloc(P.publics, sizeof(Info*) * (P.npublics + 1)); P.publics[P.npublics++] = in;
        }
    }
    free(ds);
    /* 귀속 */
    typedef struct { const char *file; const char *ids[16]; int n; } Bound;
    Bound *bd = jb_calloc(sizeof(Bound) * (P.ntasks + 1));
    for (int i = 0; i < P.ntasks; i++) {
        Module *m = P.tasks[i]; bd[i].file = m->file;
        for (int q = 0; q < m->nbelong; q++) {
            if (m->belong[q].scene == 1) { belongAdd(&P.sceneBelongs, &P.nsceneBelongs, m->belong[q].id, m->file); m->sceneBound = 1; continue; }
            int dup = 0; for (int k = 0; k < bd[i].n; k++) if (!strcmp(bd[i].ids[k], m->belong[q].id)) dup = 1;
            if (!dup && bd[i].n < 16) bd[i].ids[bd[i].n++] = m->belong[q].id;
            if (!strcmp(m->file, P.main) && m->belong[q].scene != 2) continue;   /* (0.10.2) run belongObj 는 처음 파일에서도 오브젝트마다 */
            belongAdd(&P.belongs, &P.nbelongs, m->belong[q].id, m->file);
        }
    }
    for (int i = 0; i < P.ntasks; i++) {
        Module *m = P.tasks[i]; m->bound = bd[i].n > 0;
        /* 파일 최상위 var + run{ } 바로 안의 var */
        typedef struct { Node *s; int runK; } OV; OV *ov = NULL; int nov = 0;
        for (Module *a = m; a; a = a->ext)   /* 내 것 + jaw.extends 로 물려받은 파일 변수 */
            for (int q = 0; q < a->ast.n; q++) { Node *s = a->ast.v[q]; if (s->k == N_VAR && !s->pub) { ov = jb_realloc(ov, sizeof(OV) * (nov + 1)); ov[nov].s = s; ov[nov].runK = -1; nov++; } }
        int rk = 0;
        for (int q = 0; q < m->ast.n; q++) { Node *r = m->ast.v[q]; if (r->k != N_RUN) continue;
            for (int k = 0; k < r->body.n; k++) { Node *s = r->body.v[k]; if (s->k == N_VAR && !s->pub && !s->priv) {   /* (0.10.1) private 은 obj.id 로 못 읽음 */ ov = jb_realloc(ov, sizeof(OV) * (nov + 1)); ov[nov].s = s; ov[nov].runK = rk; nov++; } }
            rk++; }
        for (int q = 0; q < nov; q++) {
            Node *s = ov[q].s;
            for (int k = 0; k < bd[i].n; k++) {
                const char *id = bd[i].ids[k]; int oi = -1;
                for (int z = 0; z < P.nobjVars; z++) if (!strcmp(P.objVars[z].id, id)) oi = z;
                if (oi < 0) { P.objVars = jb_realloc(P.objVars, sizeof(*P.objVars) * (P.nobjVars + 1)); oi = P.nobjVars++; P.objVars[oi].id = id; P.objVars[oi].v = NULL; P.objVars[oi].n = 0; }
                Info *ex_ = NULL; for (int z = 0; z < P.objVars[oi].n; z++) if (P.objVars[oi].v[z]->name == s->name) ex_ = P.objVars[oi].v[z];
                if (ex_ && !dimsEq(ex_, s->ty, s->dims)) jb_fail(m->file, s->line, "오브젝트 '%s' 에 귀속된 파일들에서 변수 '%s' 의 형식이 다릅니다 (%s 과 여기)", id, s->name, ex_->file);
                if (!ex_) {
                    Info *in = info_new(s->name, s->ty, s->hasDims ? s->dims : NULL); in->file = m->file; in->runK = ov[q].runK; in->kind = VK_LOCAL;
                    P.objVars[oi].v = jb_realloc(P.objVars[oi].v, sizeof(Info*) * (P.objVars[oi].n + 1)); P.objVars[oi].v[P.objVars[oi].n++] = in;
                }
            }
        }
        free(ov);
    }
    for (int z = 0; z < P.nobjVars; z++) for (int q = 0; q < P.objVars[z].n; q++) {
        Info *i = P.objVars[z].v[q], *ex_ = parentVarOf(i->name);
        if (!ex_) {
            Info *in = info_new(i->name, i->ty, i->hasDims ? i->dims : NULL); in->kind = VK_PVAR; in->file = i->file;
            P.parentVars = jb_realloc(P.parentVars, sizeof(Info*) * (P.nparentVars + 1)); P.parentVars[P.nparentVars++] = in;
        } else if (!dimsEq(ex_, i->ty, i->dims)) ex_->clash = i->file;
    }
    free(bd);
    for (int i = 0; i < P.ntasks; i++) if (P.tasks[i]->bound) for (Module *a = P.tasks[i]->ext; a; a = a->ext) a->bound = 1;   /* 귀속된 파일의 부모도 그 오브젝트 기준 (obj.Xpos · "" id) */
    {   /* DisPlayer 와 obJector: 같은 장면에서만 못 씀 (실행 중 Brothers Burst · gfx.c sceneKind) — 다른 장면이면 한 프로젝트에 같이 있어도 됨 */
        int o = 0;
        for (int i = 0; i < P.ntasks + P.nlibs && !o; i++) o = mod_uses_lib(i < P.ntasks ? P.tasks[i] : P.libs[i - P.ntasks], OJE_ID);
        P.oje = o;
    }
    for (int i = 0; i < P.nlibs; i++) jb_check(P.libs[i]);
    for (int i = 0; i < P.ntasks; i++) {   /* 부모 (jaw.extends) 를 먼저 — 변수를 물려받으므로 */
        Module *ch[64]; int n = 0;
        for (Module *a = P.tasks[i]; a && n < 64 && !a->checked; a = a->ext) ch[n++] = a;
        while (n--) { ch[n]->checked = 1; jb_check(ch[n]); }
    }
}
