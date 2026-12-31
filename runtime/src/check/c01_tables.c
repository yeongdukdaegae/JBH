/* 프로그램 만들기 · 실행 전 검사 — 편집기의 buildProgram() · check() 를 옮김 */
#include "../jb.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ctype.h>

/* ---------- 이름 → Info ---------- */
typedef struct InfoMap {
    Info **v;
    int n, cap;
} InfoMap;

static InfoMap *im_new(void) { return jb_calloc(sizeof(InfoMap)); }

static Info *im_get(InfoMap *m, const char *n) {
    for (int i = 0; i < m->n; i++)
        if (m->v[i]->name == n) return m->v[i];
    return NULL;
}

static void im_set(InfoMap *m, Info *i) {
    for (int q = 0; q < m->n; q++)
        if (m->v[q]->name == i->name) {
            m->v[q] = i;
            return;
        }
    if (m->n == m->cap) {
        m->cap = m->cap ? m->cap * 2 : 8;
        m->v = jb_realloc(m->v, sizeof(Info *) * m->cap);
    }
    m->v[m->n++] = i;
}

static Info *info_new(const char *name, int ty, const int *dims) {
    Info *i = jb_calloc(sizeof(Info));
    i->name = name;
    i->ty = ty;
    i->runK = -1;
    if (dims) {
        i->dims[0] = dims[0];
        i->dims[1] = dims[1];
        i->hasDims = 1;
    }
    return i;
}

/* ---------- 내장 라이브러리 명령 ---------- */
#include "../jdh_native.h"
/* 사용자 라이브러리 (JDH): 실행기와 함께 컴파일된 것 */
const JdhLib *py_lib_find(const char *id); /* py.c — Use python (안쪽 "python" · 파일 "py:경로") */
const JdhLib *js_lib_find(const char *id); /* js.c — Use js "경로" (안쪽 "js:경로") */

static const JdhLib *ext_find(const char *id) {
    for (int i = 0; i < JDH_NLIBS; i++)
        if (!strcmp(JDH_LIBS[i].id, id)) return &JDH_LIBS[i];
    if (!id) return NULL;
    const JdhLib *p = py_lib_find(id);
    return p ? p : js_lib_find(id);
}

static int ext_ty(int t) {
    return t == JDH_T_BUF        ? TY_DATA
           : t == JDH_T_INT      ? TY_INT
           : t == JDH_T_FLOAT    ? TY_FLOAT
           : t == JDH_T_BIT      ? TY_BIT
           : t == JDH_T_COLOR    ? TY_COLOR
           : t == JDH_T_MAT12    ? TY_MAT12
           : t == JDH_T_LIST     ? TY_LIST
           : t == JDH_T_MAT      ? TY_MATRIX
           : t == JDH_T_COMPOUND ? TY_COMPOUND
           : t == JDH_T_ANY      ? TY_ANY
                                 : TY_STRING;
}

#define DIS_ID "DisPlayer"
#define COL_ID "colliders"
#define CAN_ID "Canvas"
#define MAG_ID "Magellan"
#define SND_ID "soundMaster"
#define CAM_ID "SeongBin"
#define BOX_ID "jook" /* obJector 의 3D 충돌 (colliders 의 3D 판 · 뉴턴 역학) */
#define SFK_ID "SteamFunk" /* 기체 (연기 · 증기 · 불꽃 · 격자 · DisPlayer · obJector 하위) */
#define GLM_ID "GLManager" /* glm.setGL; = 프로젝트 전체의 3D 를 GPU (OpenGL) 로 · 안 되는 PC 는 원래 그리기 */
#define FLW_ID "Fluwery" /* 액체 (0.10.1 부터 jook 하위 · PBF 입자) */
#define KEF_ID "KefRame" /* 키프레임 · 애니메이션 · 뼈 (wakppuBall 의 하위 · Use KefRame call kef;) */
#define WAK_ID "wakppuBall" /* 말랑함 (DisPlayer · obJector 하위 · 머티리얼 다섯째 칸을 받게 함) */
#define YUN_ID "YunMint" /* obJector 의 3D 카메라 (SeongBin 대신 · 같은 이름 + 3D) */
#define OJE_ID "obJector" /* 3D (DisPlayer 의 형제 · 둘은 같이 못 씀 · 2D 는 UI 로만) */
#define STORE_ID "Store" /* 저장 (Use Store call db; · store.c) */
#define LM_ID "Locmitt" /* 같은 게임끼리 주고받기 (Use Locmitt call lm; · locmitt.c · EXE · HTML · APK) */
#define MOZ_ID "mozzarella" /* 악기 (soundMaster 하위 · Use mozzarella call moz;) */
#define OPX_ID "optix" /* 빛 (obJector 하위 · 옛 oje 빛은 레거시) */
#define TRA_ID "Terra" /* 지형 (0.10.1 · jook 하위 (obJector → jook → Terra) · terra.c) */
#define TRA_NEED \
    "Terra 는 jook (obJector 하위) 의 하위 라이브러리라 이 파일에 'Use obJector call 별칭;' 과 'Use jook call 별칭;' 도 필요합니다"
#define FLW_NEED \
    "Fluwery 는 jook (obJector 하위) 의 하위 라이브러리라 이 파일에 'Use obJector call 별칭;' 과 'Use jook call 별칭;' 도 필요합니다"
#define PJ_ID "PageJaw" /* 웹페이지 만들기 (Use PageJaw call pj; · page.c) */
#define ZER_ID \
    "Zerver" /* 네트워크 · 서버 (엔진 1.8 · Use Zerver call zer;) — 실행은 jawbreaker 와 같은 길 (M_JAW · peer.c) */

typedef struct {
    const char *name;
    int n;
    int p[10];
} Spec;

enum {
    I_ = TY_INT,
    F_ = TY_FLOAT,
    S_ = TY_STRING,
    B_ = TY_BIT,
    M12 = TY_MAT12,
    M13 = TY_MAT13,
    CP = TY_COMPOUND,
    C_ = TY_COLOR,
    L_ = TY_LIST,
    A_ = TY_ANY,
    J_ = TY_JSON
};

static const Spec DIS_FUNCS[] = {{"waitF", 1, {I_}},
                                 {"setDisplay", 0},
                                 {"setDisplayColor", 1, {S_}},
                                 {"setVsync", 1, {B_}},
                                 {"setBright", 1, {F_}},
                                 {"setContrast", 1, {F_}},
                                 {"setSaturation", 1, {F_}},
                                 {"setWarmth", 1, {F_}},
                                 {"setGamma", 1, {F_}},
                                 {"setTint", 2, {C_, F_}},
                                 {"setVignette", 2, {F_, F_}},
                                 {"resetColor", 0},
                                 {"setFullscreen", 1, {B_}},
                                 {"setFont", 1, {S_}},
                                 {"setupObject", 0},
                                 {"setObject", 4, {M12, S_, M12, C_}},
                                 {"setObjScale", 2, {S_, M12}},
                                 {"setObjPos", 2, {S_, M12}},
                                 {"getVar", 2, {S_, S_}},
                                 {"moveObj", 1, {S_}},
                                 {"moveEase", 3, {S_, M12, I_}},
                                 {"setText", 6, {M12, S_, S_, F_, B_, C_}},
                                 {"nudgeObj", 4, {S_, M12, F_, F_}},
                                 {"setTextNudge", 3, {S_, I_, S_}},
                                 {"setObjNudge", 2, {S_, S_}},
                                 {"setObjPivot", 2, {S_, M12}},
                                 {"enableScreenScale", 0},
                                 {"disableScreenScale", 0},
                                 {"setResol", 1, {I_}},
                                 {"setParent", 0},
                                 {"setParentOf", 1, {S_}},
                                 {"setChildOf", 1, {S_}},
                                 {"setVector", 3, {S_, S_, S_}},
                                 {"setLine", 3, {S_, F_, C_}},
                                 {"setLink", 2, {S_, S_}},
                                 {"removeObj", 1, {S_}},
                                 {"cloneObj", 2, {S_, S_}},
                                 {"escParent", 1, {S_}},
                                 {"splitParent", 1, {S_}},
                                 {"setObjLayer", 2, {S_, I_}},
                                 {"ascendObjLayer", 2, {S_, I_}},
                                 {"setTxtContent", 2, {S_, S_}},
                                 {"tagObj", 2, {S_, S_}},
                                 {"setObjCyl", 4, {M12, S_, F_, C_}},
                                 {"saveAsSvg", 2, {S_, S_}},
                                 {"setObjFan", 6, {M12, S_, F_, F_, F_, C_}},
                                 {"setFanAngle", 2, {S_, F_}},
                                 {"setFanPivot", 2, {S_, F_}},
                                 {"setGraph", 10, {M12, M12, S_, M12, L_, F_, M12, C_, C_, C_}},
                                 {"setGraphGrid", 2, {S_, M12}},
                                 {"setGraphRatio", 2, {S_, L_}},
                                 {"setGraphLine", 2, {S_, F_}},
                                 {"setGraphHighlight", 2, {S_, M12}},
                                 {"setGraphColor", 4, {S_, C_, C_, C_}},
                                 {"setGraphText", 3, {S_, M12, S_}},
                                 {"setGphCont", 3, {S_, A_, M12}},
                                 {"setObjPlg", 6, {M12, M12, M12, M12, S_, C_}},
                                 {"setObjAlpha", 2, {S_, F_}},
                                 {"disableObj", 1, {S_}},
                                 {"enableObj", 1, {S_}},
                                 {"setObjRenderable", 1, {S_}},
                                 {"setObjRenderableOut", 1, {S_}},
                                 {"setObjColor", 2, {S_, C_}},
                                 {"setObjOverlay", 3, {S_, C_, I_}},
                                 {"setObjHue", 2, {S_, F_}},
                                 {"setObjSat", 2, {S_, F_}},
                                 {"setObjBright", 2, {S_, F_}},
                                 {"setGlow", 3, {S_, C_, F_}},
                                 {"rotateObj", 3, {S_, F_, I_}},
                                 {"setRenderLimit", 1, {I_}},
                                 {"setTilemap", 2, {M12, S_}},
                                 {"setParticle", 8, {M12, S_, M12, B_, B_, I_, F_, C_}},
                                 {"setFog", 9, {A_, M12, F_, C_, F_, F_, I_, I_, S_}},
                                 {"setFogTexture", 2, {S_, S_}},
                                 {"setFogRise", 2, {S_, F_}},
                                 {"setFogWind", 1, {M12}},
                                 {"offFog", 1, {S_}},
                                 {"clearFog", 0},
                                 {"setVideoPlayer", 6, {M12, S_, S_, I_, I_, I_}},
                                 {"videoOff", 1, {S_}},
                                 {"videoPause", 2, {S_, B_}},
                                 {"videoSeek", 2, {S_, I_}},
                                 {"videoVol", 2, {S_, I_}},
                                 {"videoLoop", 2, {S_, B_}},
                                 {NULL}};
static const Spec CAN_FUNCS[] = {{"lockMouse", 1, {B_}},
                                 {"setSlider", 7, {M12, M12, S_, F_, F_, F_, C_}},
                                 {"setSliderStep", 2, {S_, F_}},
                                 {"setSliderVal", 2, {S_, F_}},
                                 {"setPIPScene", 3, {S_, M12, M12}},
                                 {"offPIPScene", 1, {S_}},
                                 {"setText", 6, {M12, S_, S_, F_, B_, C_}},
                                 {"setUi", 1, {S_}},
                                 {"setInputBox", 5, {M12, M12, S_, S_, C_}},
                                 {"setInputMode", 2, {S_, S_}},
                                 {"setInputMax", 2, {S_, I_}},
                                 {"setInputText", 2, {S_, S_}},
                                 {"focusInput", 1, {S_}},
                                 {"setVideoPlayer", 6, {M12, S_, S_, I_, I_, I_}},
                                 {"videoOff", 1, {S_}},
                                 {"videoPause", 2, {S_, B_}},
                                 {"videoSeek", 2, {S_, I_}},
                                 {"videoVol", 2, {S_, I_}},
                                 {"videoLoop", 2, {S_, B_}},
                                 {"setasButton", 1, {S_}},
                                 {"bindInput", 1, {S_}},
                                 {"setUpScene", 0},
                                 {"nameScene", 1, {S_}},
                                 {"setScene", 1, {S_}},
                                 {"sendtoScene", 1, {S_}},
                                 {"popupScene", 1, {S_}},
                                 {"closeScene", 0},
                                 {"obj.setExistableScene", 2, {S_, S_}},
                                 {NULL}};
/* obJector 의 3D 명령 (나머지 이름은 DisPlayer 와 같은 명령 — 만든 2D 오브젝트는 모두 UI) · 실행은 M_DIS 와 같은 길
 * (gfx.c) */
static const Spec OJE_FUNCS[] = {{"playModelAnim", 3, {S_, S_, B_}},
                                 {"stopModelAnim", 1, {S_}},
                                 {"setModelAnimSpeed", 2, {S_, F_}},
                                 {"setAnimLayer", 3, {S_, S_, S_}},
                                 {"setBoneChild", 2, {S_, S_}},
                                 {"setBoneLook", 3, {S_, S_, M13}},
                                 {"setBoneIK", 3, {S_, S_, A_}},
                                 {"setIKBend", 3, {S_, S_, M13}},
                                 {"setFootIK", 3, {S_, L_, F_}},
                                 {"setStream", 2, {S_, B_}},
                                 {"setFog", 9, {A_, M13, F_, C_, F_, F_, I_, I_, S_}},
                                 {"setFogTexture", 2, {S_, S_}},
                                 {"setFogRise", 2, {S_, F_}},
                                 {"setFogWind", 1, {M13}},
                                 {"offFog", 1, {S_}},
                                 {"clearFog", 0},
                                 {"setParentOf", 1, {S_}},
                                 {"setChildOf", 1, {S_}},
                                 {"setVector", 3, {S_, S_, S_}},
                                 {"setLine", 3, {S_, F_, C_}},
                                 {"setLink", 2, {S_, S_}},
                                 {"escParent", 1, {S_}},
                                 {"splitParent", 1, {S_}},
                                 {"setParticle", 8, {M13, S_, M13, B_, B_, I_, F_, C_}},
                                 {"setCube", 4, {M13, M13, S_, C_}},
                                 {"setCamera", 2, {M13, M13}},
                                 {"setFov", 1, {F_}},
                                 {"orbitCamera", 3, {F_, F_, F_}},
                                 {"orbitDrag", 1, {B_}},
                                 {"setLight", 2, {M13, F_}},
                                 {"setAmbient", 1, {F_}},
                                 {"setObjLight", 3, {S_, F_, C_}},
                                 {"setPoint", 2, {S_, M13}},
                                 {"setModelPos", 2, {S_, M13}},
                                 {"moveModel", 3, {S_, M13, I_}},
                                 {"moveEase", 3, {S_, M13, I_}},
                                 {"rotateModel", 3, {S_, M13, I_}},
                                 {"setRotation", 2, {S_, M13}},
                                 {"setShader", 1, {S_}},
                                 {"setModelScale", 2, {S_, M13}},
                                 {"setModel", 4, {M13, M13, S_, S_}},
                                 {"setSphere", 4, {M13, M13, S_, C_}},
                                 {"setPlane", 4, {M13, M13, S_, C_}},
                                 {"setMesh", 6, {M13, M13, S_, CP, CP, C_}},
                                 {"setShape", 6, {M13, M13, S_, S_, A_, C_}},
                                 {"setLathe", 6, {M13, M13, S_, CP, I_, C_}},
                                 {"setExtrude", 7, {M13, M13, S_, CP, CP, F_, C_}},
                                 {"orbitTarget", 1, {M13}},
                                 {"orbitLimit", 4, {F_, F_, F_, F_}},
                                 {"setBlob", 6, {M13, M13, S_, CP, I_, C_}},
                                 {"setSurface", 6, {M13, M13, S_, CP, CP, C_}},
                                 {"setSmooth", 2, {S_, I_}},
                                 {"setFaceCurve", 4, {S_, I_, F_, I_}},
                                 {"setRenderMode", 1, {S_}},
                                 {"setRenderDistance", 1, {I_}},
                                 {"setExRender", 1, {I_}},
                                 {"setAntiAliasing", 1, {I_}},
                                 {"setFocus", 2, {A_, F_}},
                                 {"setMotionBlur", 1, {F_}},
                                 {"setPanel", 4, {A_, A_, S_, C_}},
                                 {"setPolyPanel", 6, {M12, M12, M12, M12, S_, C_}},
                                 {NULL}};
static const Spec MAG_FUNCS[] = {{"importFile", 1, {S_}},
                                 {"importFolder", 1, {S_}},
                                 {"setObjTexture", 4, {S_, S_, M12, M12}},
                                 {"setasTexture", 3, {S_, M12, M12}},
                                 {"wearTexture", 2, {S_, S_}},
                                 {"setasAnime", 3, {L_, I_, S_}},
                                 {"obj.applyAnime", 2, {S_, S_}},
                                 {"obj.runAnime", 3, {S_, S_, F_}},
                                 {"obj.breakAnime", 1, {S_}},
                                 {"rotateTexture", 2, {S_, F_}},
                                 {NULL}};
static const Spec SND_FUNCS[] = {{"setSpeaker", 1, {S_}},
                                 {"playSfx", 3, {S_, S_, I_}},
                                 {"setVol", 2, {S_, I_}},
                                 {"repeatingPlay", 3, {S_, S_, I_}},
                                 {"repeatPart", 4, {S_, S_, I_, I_}},
                                 {"repatPart", 4, {S_, S_, I_, I_}},
                                 {"introPart", 4, {S_, S_, I_, I_}},
                                 {"break", 1, {S_}},
                                 {"setFadein", 2, {S_, I_}},
                                 {"setFadeout", 2, {S_, I_}},
                                 {"spk.belongto", 2, {S_, S_}},
                                 {"spk.belongtoScene", 2, {S_, S_}},
                                 {NULL}};
static const Spec MOZ_FUNCS[] = {
    {"playNote", 6, {S_, F_, I_, I_, F_, F_}}, {"setAsVInst", 4, {S_, I_, F_, I_}}, {NULL}};
static const Spec CAM_FUNCS[] = {{"setUpCam", 0},
                                 {"setCam", 1, {S_}},
                                 {"setMainCamas", 1, {S_}},
                                 {"cam.setZoom", 2, {S_, F_}},
                                 {"cam.moveCamto", 2, {S_, M12}},
                                 {"cam.follow", 2, {S_, S_}},
                                 {"cam.followOut", 1, {S_}},
                                 {NULL}};
static const Spec YUN_FUNCS[] = {{"setUpCam", 0},
                                 {"setCam", 1, {S_}},
                                 {"setMainCamas", 1, {S_}},
                                 {"cam.setZoom", 2, {S_, F_}},
                                 {"cam.moveCamto", 2, {S_, M13}},
                                 {"cam.follow", 2, {S_, S_}},
                                 {"cam.followOut", 1, {S_}},
                                 {"cam.followObj", 2, {S_, S_}},
                                 {"followObj", 1, {S_}},
                                 {"followOut", 0},
                                 {"cam.rotateCam", 2, {S_, M13}},
                                 {"cam.lookAt", 2, {S_, A_}},
                                 {"cam.setFov", 2, {S_, F_}},
                                 {"cam.orbit", 4, {S_, F_, F_, F_}},
                                 {NULL}};
static const Spec BOX_FUNCS[] = {{"setVelocity", 2, {S_, M13}},
                                 {"setVelocityX", 2, {S_, F_}},
                                 {"setVelocityY", 2, {S_, F_}},
                                 {"setVelocityZ", 2, {S_, F_}},
                                 {"setAnchorObj", 2, {S_, B_}},
                                 {"setAnchor", 2, {S_, B_}},
                                 {"setFloat", 2, {S_, F_}},
                                 {"setBox", 5, {M13, M13, S_, F_, B_}},
                                 {"setBall", 5, {M13, F_, S_, F_, B_}},
                                 {"setTrigger", 4, {M13, M13, S_, B_}},
                                 {"setGravity", 1, {F_}},
                                 {"setMass", 2, {S_, F_}},
                                 {"setFriction", 2, {S_, F_}},
                                 {"push", 2, {S_, M13}},
                                 {"setBoxVisible", 1, {B_}},
                                 {"setMaterial", 4, {S_, F_, F_, F_}},
                                 {"obj.setObjMaterialAs", 2, {S_, S_}},
                                 {"setObjMaterialAs", 2, {S_, S_}},
                                 {"setCenter", 2, {S_, M13}},
                                 {"setMassCenter", 2, {S_, M13}},
                                 {"setSpin", 2, {S_, M13}},
                                 {"enableColRot", 1, {B_}},
                                 {"setArcadePhysics", 0},
                                 {"setOccludedStatic", 1, {B_}},
                                 {"groupizeObj", 2, {S_, S_}},
                                 {"separateObj", 1, {S_}},
                                 {"setPolygon", 2, {S_, S_}},
                                 {"setPolyTrigger", 3, {S_, S_, B_}},
                                 {NULL}};
static const Spec COL_FUNCS[] = {{"setVelocity", 2, {S_, M12}},
                                 {"setVelocityX", 2, {S_, F_}},
                                 {"setVelocityY", 2, {S_, F_}},
                                 {"setAnchor", 2, {S_, B_}},
                                 {"setCollider", 5, {M12, M12, S_, F_, B_}},
                                 {"setColider", 5, {M12, M12, S_, F_, B_}},
                                 {"setColliderVisible", 1, {B_}},
                                 {"setGravity", 1, {F_}},
                                 {"setTrigger", 4, {M12, M12, S_, B_}},
                                 {"setLink", 2, {S_, S_}},
                                 {"setMaterial", 4, {S_, F_, F_, F_}},
                                 {"obj.setObjMaterialAs", 2, {S_, S_}},
                                 {"setObjMaterialAs", 2, {S_, S_}},
                                 {"setCenter", 2, {S_, M12}},
                                 {"setMassCenter", 2, {S_, M12}},
                                 {"setMass", 2, {S_, F_}},
                                 {"push", 2, {S_, M12}},
                                 {"setSpin", 2, {S_, F_}},
                                 {NULL}};
static const Spec BUILTINS[] = {{"log", 1, {A_}},
                                {"print", 1, {A_}},
                                {"setVarHouse", 1, {A_}},
                                {"wait", 1, {I_}},
                                {"terminate", 0},
                                {"terminateThis", 0},
                                {"collectGarbage", 0},
                                {"sendto", 1, {S_}},
                                {"break", 0},
                                {"return", 0},
                                {"returnVal", 1, {A_}},
                                {"__leave", 0},
                                {"goTo", 1, {I_}},
                                {"label", 1, {S_}},
                                {"setup", 1, {S_}},
                                {"extends", 1, {S_}},
                                {"deBug", 1, {S_}},
                                {"termDebug", 1, {S_}},
                                {"breakRun", 1, {S_}},
                                {"transmittToOther", 2, {S_, S_}},
                                {"setClass", 1, {S_}},
                                {"hookClass", 1, {S_}},
                                {"runClass", 1, {S_}},
                                {"runLoaded", 1, {S_}},
                                {"belongToClass", 1, {S_}},
                                {"freezeRun", 1, {S_}},
                                {"reviveRun", 1, {S_}},
                                {"throw", 1, {S_}},
                                {"timeSetUtc", 1, {F_}},
                                {"setFps", 1, {F_}},
                                {"setMaxCore", 1, {I_}},
                                {"__runCore", 1, {I_}},
                                {"__runCores", 1, {A_}},
                                {"__runVCore", 1, {I_}},
                                {"setCoreShare", 1, {A_}},
                                {"copyText", 1, {S_}},
                                {"setAlert", 1, {S_}},
                                {"padRumble", 2, {F_, I_}},
                                {"clearAlert", 0},
                                {"getInputPermit", 0},
                                {"compClick", 1, {S_}},
                                {"compHold", 1, {S_}},
                                {"compReleaseKey", 1, {S_}},
                                {"moveCs", 1, {M12}},
                                {"pasteText", 0},
                                {"textInput", 1, {B_}},
                                {"setInput", 1, {S_}},
                                {"keyClick", 1, {S_}},
                                {"keyPush", 1, {S_}},
                                {"keyRlse", 1, {S_}},
                                {"setJson", 2, {S_, J_}},
                                {"genJson", 2, {S_, S_}},
                                {"loadJson", 2, {S_, S_}},
                                {"exportFile", 2, {S_, S_}},
                                {"openFile", 1, {S_}},
                                {"copyFileData", 1, {S_}},
                                {"overWriteFile", 2, {A_, S_}},
                                {"openExFile", 2, {S_, S_}},
                                {"updateExFile", 1, {A_}},
                                {"saveExFile", 2, {A_, S_}},
                                {NULL}};
/* Zerver — 밖의 프로그램 · 서버와 주고받기 · 서버 열기 · 웹 API (예전 jaw.connect 등) */
static const Spec ZER_FUNCS[] = {{"connect", 2, {S_, S_}},
                                 {"spawn", 3, {S_, S_, J_}},
                                 {"emit", 3, {S_, S_, A_}},
                                 {"ask", 3, {S_, S_, J_}},
                                 {"receive", 1, {S_}},
                                 {"disconnect", 1, {S_}},
                                 {"reconnect", 1, {S_}},
                                 {"receiveFor", 2, {S_, A_}},
                                 {"handle", 3, {S_, A_, A_}},
                                 {"host", 2, {S_, I_}},
                                 {"start", 1, {S_}},
                                 {"hostTls", 4, {S_, I_, S_, S_}},
                                 {"limit", 3, {S_, I_, I_}},
                                 {"route", 2, {S_, S_}},
                                 {"serve", 3, {S_, S_, S_}},
                                 {"cors", 2, {S_, S_}},
                                 {"every", 3, {S_, S_, I_}},
                                 {"after", 3, {S_, S_, I_}},
                                 {"stopTimer", 2, {S_, S_}},
                                 {"reply", 3, {S_, I_, A_}},
                                 {"replyErr", 3, {S_, I_, S_}},
                                 {"respond", 4, {S_, I_, I_, A_}},
                                 {"setHeader", 4, {S_, I_, S_, S_}},
                                 {"emitTo", 4, {S_, I_, S_, A_}},
                                 {"setId", 3, {S_, I_, S_}},
                                 {"kick", 2, {S_, I_}},
                                 {"banIp", 2, {S_, A_}},
                                 {"banId", 2, {S_, A_}},
                                 {"unban", 2, {S_, S_}},
                                 {"get", 1, {S_}},
                                 {"request", 4, {S_, S_, A_, S_}},
                                 {NULL}};
static const Spec LM_FUNCS[] = {{"host", 1, {I_}},
                                {"join", 1, {S_}},
                                {"offer", 0},
                                {"answer", 1, {S_}},
                                {"accept", 1, {S_}},
                                {"send", 1, {A_}},
                                {"sendTo", 2, {I_, A_}},
                                {"receive", 0},
                                {"leave", 0},
                                {"kick", 1, {I_}},
                                {NULL}};
#define LM_VAL_LIST "on, isHost, me, count, msgs, serial, netSerial, peers, direct, code"
int lm_value_key(const char *name);
static const Spec PJ_FUNCS[] = {
    {"addTitle", 2, {S_, S_}},     {"addText", 2, {S_, S_}},   {"addImage", 3, {S_, S_, I_}},
    {"addLink", 3, {S_, S_, S_}},  {"addButton", 2, {S_, S_}}, {"addSpace", 1, {I_}},
    {"addCanvas", 2, {S_, M12}},   {"setText", 2, {S_, S_}},   {"setColor", 2, {S_, C_}},
    {"removeItem", 1, {S_}},       {"clearPage", 0},           {"setPageTitle", 1, {S_}},
    {"setPageColor", 2, {C_, C_}}, {"scrollTo", 1, {S_}},      {NULL}};
static const Spec STORE_FUNCS[] = {{"set", 3, {S_, S_, A_}},
                                   {"get", 2, {S_, S_}},
                                   {"remove", 2, {S_, S_}},
                                   {"keys", 1, {S_}},
                                   {"append", 2, {S_, A_}},
                                   {"items", 1, {S_}},
                                   {"clear", 1, {S_}},
                                   {"itemsRange", 3, {S_, I_, I_}},
                                   {"keysRange", 3, {S_, I_, I_}},
                                   {"itemAt", 2, {S_, I_}},
                                   {"update", 4, {S_, S_, S_, A_}},
                                   {"flush", 1, {S_}},
                                   {NULL}};
/* jaw.deBug(…) save as ("id") 의 id 들 (프로젝트 전체 · 파일을 읽을 때 모음) — 식 id.bugLine … */
static const char *DBG_IDS[256];
static int NDBG;

static void dbg_add_id(const char *id) {
    for (int i = 0; i < NDBG; i++)
        if (DBG_IDS[i] == id) return;
    if (NDBG < 256) DBG_IDS[NDBG++] = id;
}

static int dbg_has_id(const char *id) {
    const char *in = jb_in(id);
    for (int i = 0; i < NDBG; i++)
        if (DBG_IDS[i] == in) return 1;
    return 0;
}

static const Spec *spec(const Spec *t, const char *n) {
    for (; t->name; t++)
        if (!strcmp(t->name, n)) return t;
    return NULL;
}

static char *specList(const Spec *t, const char *pre, int objStyle) {
    size_t cap = 1024, L = 0;
    char *s = jb_alloc(cap);
    s[0] = 0;
    for (int i = 0; t[i].name; i++) {
        char b[256];
        const char *n = t[i].name;
        if (objStyle == 1 && !strncmp(n, "obj.", 4)) snprintf(b, sizeof b, "%s%sobj.id.%s", i ? ", " : "", pre, n + 4);
        else if (objStyle == 2 && !strncmp(n, "spk.", 4))
            snprintf(b, sizeof b, "%s%sspk.id.%s", i ? ", " : "", pre, n + 4);
        else if (objStyle == 3 && !strncmp(n, "cam.", 4))
            snprintf(b, sizeof b, "%s%scam.id.%s", i ? ", " : "", pre, n + 4);
        else snprintf(b, sizeof b, "%s%s%s", i ? ", " : "", pre, n);
        size_t bl = strlen(b);
        if (L + bl + 1 > cap) {
            cap = (L + bl + 1) * 2;
            s = jb_realloc(s, cap);
        }
        memcpy(s + L, b, bl + 1);
        L += bl;
    }
    return s;
}

int is_builtin_lib(const char *l) {
    return !strcmp(l, "jawbreaker") || !strcmp(l, ZER_ID) || !strcmp(l, STORE_ID) || !strcmp(l, LM_ID) ||
           !strcmp(l, DIS_ID) || !strcmp(l, OJE_ID) || !strcmp(l, COL_ID) || !strcmp(l, CAN_ID) || !strcmp(l, MAG_ID) ||
           !strcmp(l, SND_ID) || !strcmp(l, CAM_ID) || !strcmp(l, YUN_ID) || !strcmp(l, BOX_ID) || !strcmp(l, WAK_ID) ||
           !strcmp(l, FLW_ID) || !strcmp(l, SFK_ID) || !strcmp(l, GLM_ID) || !strcmp(l, KEF_ID) || !strcmp(l, PJ_ID) ||
           !strcmp(l, TRA_ID) || !strcmp(l, OPX_ID) || !strcmp(l, MOZ_ID);
}

static int usesDis(Module *m) {
    for (int i = 0; m && i < m->nuses; i++)
        if (!strcmp(m->uses[i].lib, DIS_ID) || !strcmp(m->uses[i].lib, OJE_ID)) return 1;
    return 0;
} /* "run.오브젝트" = 오브젝트가 있는 파일만 */

const char *mod_use(Module *m, const char *alias) {
    for (int i = 0; i < m->nuses; i++)
        if (m->uses[i].alias == alias || !strcmp(m->uses[i].alias, alias)) return m->uses[i].lib;
    return NULL;
}

int mod_uses_lib(Module *m, const char *lib) {
    for (int i = 0; i < m->nuses; i++)
        if (!strcmp(m->uses[i].lib, lib)) return 1;
    return 0;
}

/* ---------- 공통 ---------- */
static int HEX_ok(const char *v) {
    if (*v == '#') v++;
    size_t L = strlen(v);
    if (L != 3 && L != 6) return 0;
    for (size_t i = 0; i < L; i++)
        if (!isxdigit((unsigned char)v[i])) return 0;
    return 1;
}

int jb_hex_ok(const char *v) { return HEX_ok(v); }

static int assignable(int to, int from) {
    /* 타입 · 함수 형식은 같은 것끼리만 (같은 서명 = 같은 번호) */
    if (isRec(to) || isRec(from) || isFn(to) || isFn(from)) return to == from;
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

Module *lib_by_id(const char *id) {
    for (int i = 0; i < P.nlibs; i++)
        if (!strcmp(P.libs[i]->name, id)) return P.libs[i];
    return NULL;
}

Module *loaded_run(const char *n, Node **def) {
    for (int i = 0; i < P.ntasks; i++) {
        Module *m = P.tasks[i];
        if (!m->hasStart) continue;
        for (int q = 0; q < m->ast.n; q++) {
            Node *s = m->ast.v[q];
            if (s->k == N_FUNC && s->atStart && !strcmp(s->name, n)) {
                *def = s;
                return m;
            }
        }
    }
    return NULL;
}

Module *task_by_path(const char *path) {
    for (int i = 0; i < P.ntasks; i++)
        if (!strcmp(P.tasks[i]->file, path)) return P.tasks[i];
    return NULL;
}

static Node *mod_func(Module *m, const char *n) {
    for (int i = 0; i < m->nfuncs; i++)
        if (m->funcs[i]->name == n || !strcmp(m->funcs[i]->name, n)) return m->funcs[i];
    return NULL;
}

static Module *resolveFunc(const char *id, const char *n, Node **def) {
    for (Module *m = lib_by_id(id); m; m = m->parentId ? lib_by_id(m->parentId) : NULL) {
        Node *f = mod_func(m, n);
        if (f) {
            *def = f;
            return m;
        }
    }
    return NULL;
}

static Info *resolveVar(const char *id, const char *n) {
    for (Module *m = lib_by_id(id); m; m = m->parentId ? lib_by_id(m->parentId) : NULL) {
        if (m->globals) {
            Info *v = im_get(m->globals, n);
            if (v) return v;
        }
    }
    return NULL;
}

static Info *publicOf(const char *n) {
    for (int i = 0; i < P.npublics; i++)
        if (P.publics[i]->name == n) return P.publics[i];
    return NULL;
}

static Info *parentVarOf(const char *n) {
    for (int i = 0; i < P.nparentVars; i++)
        if (P.parentVars[i]->name == n) return P.parentVars[i];
    return NULL;
}

static Info **objVarsOf(const char *id, int *n) {
    for (int i = 0; i < P.nobjVars; i++)
        if (!strcmp(P.objVars[i].id, id)) {
            *n = P.objVars[i].n;
            return P.objVars[i].v;
        }
    *n = 0;
    return NULL;
}

static int animVar(Node *e) { /* obj.id.anim · animEnd — 전부터 그 이름의 변수를 쓰던 파일은 변수로 */
    int n;
    Info **v = objVarsOf(e->id, &n);
    const char *nm = jb_in(e->prop);
    for (int i = 0; i < n; i++)
        if (v[i]->name == nm) {
            e->k = N_OBJVAR;
            e->name = nm;
            return 1;
        }
    return 0;
}

int jb_parse_nudge(const char *v, int *nx, int *ny);
int jb_ease_ok(const char *v);
int obj_prop_key(const char *p);

static int strieq(const char *a, const char *b) {
    for (; *a && *b; a++, b++)
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
    return !*a && !*b;
}

/* getVar 이름: "coord" / "scale[1, 2]" */
int jb_parse_objvar(const char *v, int *key, int *idx) {
    const char *p = v;
    while (*p == ' ' || *p == '\t') p++;
    char w[64];
    int n = 0;
    while (isalpha((unsigned char)*p) && n < 63) w[n++] = *p++;
    w[n] = 0;
    if (!n) return 0;
    while (*p == ' ' || *p == '\t') p++;
    idx[0] = idx[1] = 0;
    if (*p == '[') {
        p++;
        while (*p == ' ') p++;
        if (!isdigit((unsigned char)*p)) return 0;
        idx[0] = (int)strtol(p, (char **)&p, 10);
        while (*p == ' ') p++;
        if (*p != ',') return 0;
        p++;
        while (*p == ' ') p++;
        if (!isdigit((unsigned char)*p)) return 0;
        idx[1] = (int)strtol(p, (char **)&p, 10);
        while (*p == ' ') p++;
        if (*p != ']') return 0;
        p++;
        while (*p == ' ' || *p == '\t') p++;
    }
    if (*p) return 0;
    int k = obj_prop_key(w);
    if (!k || k == K_ANIM || k == K_ANIMEND || k == K_ISCOL || k == K_COLID || (k >= K_COLOID && k <= K_COLPZ))
        return 0;
    *key = k;
    return 1;
}

static int STR_KEY(int k) {
    return k == K_COLOR || k == K_TEXT || k == K_TRIGID || k == K_COLID || k == K_COLOID || k == K_ANIM;
}
