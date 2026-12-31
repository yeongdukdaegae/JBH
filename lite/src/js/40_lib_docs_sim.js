//   Use obJector call oje;
//   · It cannot be used together with DisPlayer (the brothers fight — only one of them per program) · colliders cannot be used either
//   · 2D exists only as UI: 2D objects made with oje.setText · setObject · setObjCyl · setObjPlg are fixed to the screen (drawn over the 3D scene)
//   · Commands with the same names as DisPlayer work as they are (setDisplay · setupObject · waitF · setDisplayColor · setResol · setObjColor · setObjAlpha · removeObj · cloneObj · tagObj · disableObj · BelongObj …)
//   · Sub-libraries: Canvas (clicking 3D · buttons) · Magellan (face textures · naming .obj files) · YunMint (3D camera · instead of SeongBin) · soundMaster (3D positioned sound)
//   · EXE · HTML · APK · web edition (Lite)
//
// ── Coordinates ─────────────────────────
//   Y is up (same as most .obj files) · X right · Z toward you (out of the screen) · units are free (match them with sizes · camera distance)
//   Rotation [x, y, z] (degrees) — applied in the order Z → X → Y
//
// ── Start ───────────────────────────────
//   oje.setDisplay();  oje.setupObject();         turn on the display · objects as with DisPlayer
//
// ── Making models ───────────────────────
//   oje.setCube([x, y, z], [width, height, depth], "id", color);
//                                a box — each face is an object "id_1" ~ "id_6" (its own color · transparency · texture)
//                                · when first made: 1 = top · 2 = the x+ side · the sides go counterclockwise seen from above: 3 (z-) · 4 (x-) · 5 (z+) · 6 = bottom
//                                · faces turn with the model (1 is not always on top) · the same id again changes position · size
//                                  (if the color is the same as before, per-face colors · textures stay · if different, every face takes that color)
//                                · textures: mag.setObjTexture("id_1", "image", [0, 0], [64, 64]); — sides: image top is up · top face: toward z- · bottom face: toward z+
//   oje.setSphere([x, y, z], [diameter x, y, z], "id", color);   a sphere (one face "id_1" · textures wrap by latitude/longitude)
//   oje.setPlane([x, y, z], [width, 0, depth], "id", color);     a floor plate (faces up · face "id_1")
//   oje.setPanel([x, y, z], [x, y, z], "id", color);     a panel (the two points = opposite corners of a rectangle · two-sided — face "id_1" front · "id_2" back)
//                                · front (id_1) = the side from which point 1 is bottom-left and point 2 top-right · textures sit upright on that side (upside down if point 1 is higher)
//                                · different y = a standing panel (width = (x1, z1) → (x2, z2)) · same y = a lying panel · two [x, y] = the old form (on XY · Z is 0)
//   oje.setPolyPanel([x, y], [x, y], [x, y](, [x, y]), "id", color);   a standing panel with 3 or 4 corners (same form as dis.setObjPlg · on XY · two-sided)
//   oje.setMesh([x, y, z], [size x, y, z], "id", vertices, faces, color);
//                                your own shape — vertices = [[x, y, z], …] · faces = [[three or four numbers], …] (counterclockwise seen from outside · numbers from 1)
//                                · one "id_k" per face · e.g. an octahedron
//                                  var compound call v = [[1, 0, 0], [-1, 0, 0], [0, 1, 0], [0, -1, 0], [0, 0, 1], [0, 0, -1]];
//                                  var compound call f = [[1, 3, 5], [3, 2, 5], [2, 4, 5], [4, 1, 5], [3, 1, 6], [2, 3, 6], [4, 2, 6], [1, 4, 6]];
//                                  oje.setMesh([0, 0, 0], [1, 1, 1], "oct", v, f, "#ffd166");
//   oje.setModel([x, y, z], [size x, y, z], "id", "model");
//                                an .obj file — "model" = the name from mag.importFile("ship.obj") save as ("ship"); or a path in the project ("models/ship.obj")
//                                · one face "id_1" … per material of the .mtl (Kd = color · map_Kd = texture · put the image in the project too) · no materials = one "id_1"
//                                · v · vt · f (polygons become triangles) · negative indices · vn is not read (flat shading per face) · size 1 = the file's own size
//
// ── Moving ──────────────────────────────
//   oje.setModelPos("id", [x, y, z]);           jump there
//   oje.moveModel("id", [x, y, z], ms);         straight over ms (does not wait)
//   oje.moveEase("id", [x, y, z], type) for ms; move with a chosen speed curve (does not wait · no for = 1000ms)
//                                types 0 ~ 6 as in dis.moveEase · UI (2D) objects use [x, y] only and wait until done
//   oje.setRotation("id", [x, y, z]);           set the rotation
//   oje.rotateModel("id", [x, y, z], ms);       rotate more from the current angle (over ms · 0 = at once · calling again while turning adds to the target)
//   oje.setModelScale("id", [x, y, z]);         size
//   obj.id.Xpos · obj.id.Ypos · obj.id.Zpos     position (read · write) · obj.id.Xscale · Yscale · Zscale size · obj.id.Color
//   · tags · removeObj · cloneObj (faces too) · disableObj · BelongObj (attached code) · methods all work like 2D objects · a face alone cannot be removed or cloned
//   oje.rotateObj("id", [x, y, z], ms);         for a 3D model (a face = its model) the same as rotateModel — per x · y · z axis · UI (2D) takes one angle like dis
//   oje.rotateObj("id", "axis", angle, ease) for ms;   turn a 3D model further around one axis "x" · "y" · "z" · ease = 0 ~ 6 like moveEase · without for = 1000ms
//                                · does not wait (the next line runs while it turns)
//
// ── Camera · light ──────────────────────
//   oje.orbitCamera(azimuth, elevation, distance);   a camera around the look-at point (default [0, 0, 0]) — azimuth = turn seen from above · elevation = looking down (-89 ~ 89)
//   oje.orbitDrag(1);                           press and drag on the screen to orbit (Blender-style turntable · the object follows the mouse) · 0 = off
//   oje.setCamera([eye x, y, z], [look-at x, y, z]);   set the camera position and look-at point directly
//   oje.setFov(degrees);                        vertical field of view (default 50 · 5 ~ 170)
//   oje.setLight([x, y, z], 1);                 direction the light comes from (default [-0.4, 1, 0.6] = upper left front)
//   oje.setAmbient(0.35);                       ambient light (0 ~ 1) — brightness of faces turned away from the light
//   oje.setLight("id", 1, "#ffd166");         the object's own glow (model · face id_k) — bright in that color even without light (strength 0 = off · textured faces up to their original brightness)
//   oje.setObjLight("id", 1, "#ffffff");      the object becomes a light source — lights nearby 3D faces in that color (point light · follows it · half at 4 units · does not light itself · strength 0 = off · up to 16)
//   oje.setFog([x, y, z] or "object id", [dx, dy, dz], spread angle, "#color", radius, density, emit interval ms, life ms, "fog id");   point fog — keeps puffing fog blobs from that spot (chimney smoke · steam · dry ice · morning mist)
//     · [dx, dy, dz] = puff direction (length = speed in units/s · [0, 0, 0] = stays) · spread angle 0 – 360 degrees (360 = all around) · radius = blob size (grows up to 1.4×) · density 0 – 1
//     · an object id makes it follow that object · blobs touching the ground flow along it · lit by optix lights · the screen is covered in fog colour when the camera is inside · calling again with the same fog id changes it
//   oje.setFogTexture("fog id", "texture name");   blob picture (a name made with mag.setasTexture · "" = built-in cloud blob)
//   oje.setFogRise("fog id", strength);   + rises (smoke · steam) · − sinks and spreads over the ground (dry ice · morning mist) · 0 = neither
//   oje.setFogWind([x, y, z]);   wind pushing all 3D fog (units/s)
//   oje.offFog("fog id");   stop puffing (blobs already out fade over their life)        oje.clearFog();   remove all 3D fog at once
//   oje.setPoint("id", [x, y, z]);             an invisible point marker — call again to move it · works with setModelPos · moveModel · YunMint follow · lookAt · setObjLight
//   oje.setRenderMode("range");                what to draw — "all" = everything (default) · "range" = only polygons within setRenderDistance of the eye · "watchable" = only polygons on screen (distance too)
//   oje.setRenderDistance(100);                 draw distance (units · starts at 100 · 0 = no limit) — skip far things in wide or endless maps
//   YunMint: yun.cam.name.follow("model id") · setZoom · moveCamto([x, y, z]) · rotateCam([x, y, z]) · lookAt · setFov · orbit (see the YunMint manual) — SeongBin cannot be used with obJector
//
// ── Clicking ────────────────────────────
//   can.obj.id.isMouseTouched · can.setasButton("id") · IsButtonClicked … — model ids and face ids ("box_2") alike · decided by the frontmost visible face
//
// ── Limits ──────────────────────────────
//   · no depth buffer: triangles are drawn in depth order — faces that pierce each other may be drawn in the wrong order
//   · textures fake perspective by splitting triangles · repeating UVs (above 1) are moved into one tile per triangle
//   · no shadows · reflections · smooth shading (normals) · very many triangles (tens of thousands) are slow
//
// ── Example: a box you drag to turn ─────
//   Use obJector call oje;  Use Magellan call mag;
//   run{
//       oje.setDisplay(); oje.setupObject(); oje.setDisplayColor("#3d3d3d");
//       oje.setCube([0, 0, 0], [2, 2, 2], "box", "#e08040");
//       oje.setObjColor("box_2", "#4080e0");
//       oje.orbitCamera(35, 25, 7);  oje.orbitDrag(1);
//       oje.setText([0, 0], "drag to turn", "help", 24, false, "#ffffff");  oje.nudgeObj("help", [true, true], 16, 16);
//       loop{ oje.rotateModel("box", [0, 1, 0], 0); oje.waitF(1); }
//   }`;
const YUN_SRC = `// YunMint — obJector 의 3D 카메라 (읽기 전용 설명서 · 0.9.2)
// obJector 에서 SeongBin 대신 씁니다 (SeongBin 은 DisPlayer 전용 — obJector 와 같이 쓰면 검사 오류). 같은 파일에 Use obJector 가 있어야 합니다.
// 명령 이름은 SeongBin 과 같고, 3D 용이 더 있습니다. 좌표는 obJector 와 같이 Y 가 위.
//
// ── 사용 ───────────────────────────────
//   Use obJector call oje;
//   Use YunMint call yun;
//
// ── 명령어 ─────────────────────────────
//   yun.setUpCam();                     카메라 기능 켜기 — 지금 카메라 (oje.setCamera · orbitCamera 로 놓은 것) 가 기본 카메라 default 가 됨
//   yun.setCam("이름");                 카메라 만들기 — 지금 메인 카메라와 같은 자리 · 방향 · 시야각 (배율 1)
//   yun.setMainCamas("이름");           화면에 보이는 메인 카메라를 바꿈 ("default" = 처음 카메라)
//                                       · oje.setCamera · orbitCamera · orbitDrag 는 늘 메인 카메라를 움직임 · 빛 · 주변광 · 끌기 켜기는 카메라를 바꿔도 그대로
//   yun.cam.이름.setZoom(배율);         배율 (1 = 그대로 · 2 = 두 배 가까이 · 0 보다 커야 함)
//   yun.cam.이름.moveCamto([x, y, z]) for ms;
//                                       ms 동안 카메라 (눈) 를 [x, y, z] 로 옮김 — 보는 방향은 그대로 · 기다리지 않음 · for 가 없으면 바로 · 따라가기는 풀림
//   yun.cam.이름.rotateCam([x, y, z]) for ms;
//                                       제자리에서 더 돌림 (도 · 1인칭) — x + = 위를 봄 · y + = 왼쪽으로 돎 · z + = 왼쪽으로 기울임 (위아래는 ±89.9 까지)
//                                       · 도는 중에 또 부르면 그 목표에서 더
//   yun.cam.이름.lookAt("모델 id");     그 모델 (또는 [x, y, z]) 을 봄 — 눈은 그대로 · 따라가기는 풀림
//   yun.cam.이름.follow("모델 id");     그 모델을 따라감 — 매 프레임 그 모델을 가운데에 두고 같은 거리 · 같은 방향 (면 id 면 그 모델 · UI 는 안 됨)
//   yun.cam.이름.followOut();           따라가기 그만
//   yun.cam.이름.setFov(도);            시야각 (5 ~ 170 · 처음 50)
//   yun.cam.이름.orbit(좌우, 위아래, 거리);
//                                       보는 곳을 가운데로 둘레를 돎 (oje.orbitCamera 와 같은 뜻 · 그 카메라에)
//
// ── 예 ─────────────────────────────────
//   run{
//       oje.setDisplay();
//       oje.setupObject();
//       oje.setCube([0, 0, 0], [2, 2, 2], "box", "#e08040");
//       yun.setUpCam();
//       yun.setCam("side");
//       yun.cam.side.orbit(90, 20, 8);
//       yun.cam.side.follow("box");
//       yun.setMainCamas("side");
//       loop{
//           if [jaw.isKeyInput("left")]{ yun.cam.side.rotateCam([0, 2, 0]); }
//           if [jaw.isKeyInput("up")]{ oje.moveModel("box", [0, 0, -6], 2000); }
//           oje.waitF(1);
//       }
//   }
//
// · 카메라는 오브젝트가 아닙니다 (SeongBin 과 다름 · cam.이름.Xpos 같은 값은 없음).
// · C 변환: obJector 와 같이 쓸 수 없음.`;
const YUN_SRC_EN = `// YunMint — obJector's 3D camera (read-only reference · 0.9.2)
// Used with obJector instead of SeongBin (SeongBin is DisPlayer-only — using it with obJector is a check error). The same file must have Use obJector.
// The command names are the same as SeongBin, plus a few 3D ones. Coordinates are Y-up like obJector.
//
// ── Use ────────────────────────────────
//   Use obJector call oje;
//   Use YunMint call yun;
//
// ── Commands ───────────────────────────
//   yun.setUpCam();                     turn cameras on — the current camera (set by oje.setCamera · orbitCamera) becomes the default camera
//   yun.setCam("name");                 make a camera — same position · direction · field of view as the current main camera (zoom 1)
//   yun.setMainCamas("name");           change the main camera shown on screen ("default" = the first camera)
//                                       · oje.setCamera · orbitCamera · orbitDrag always move the main camera · light · ambient · drag stay when the camera changes
//   yun.cam.name.setZoom(zoom);         zoom (1 = as is · 2 = twice as close · must be above 0)
//   yun.cam.name.moveCamto([x, y, z]) for ms;
//                                       move the camera (eye) to [x, y, z] over ms — keeps its direction · does not wait · without for = at once · stops following
//   yun.cam.name.rotateCam([x, y, z]) for ms;
//                                       turn further in place (degrees · first person) — x + = look up · y + = turn left · z + = tilt left (up/down up to ±89.9)
//                                       · calling it again while turning adds to that target
//   yun.cam.name.lookAt("model id");    look at that model (or [x, y, z]) — the eye stays · stops following
//   yun.cam.name.follow("model id");    follow that model — every frame it stays in the center at the same distance · direction (a face id = its model · not UI)
//   yun.cam.name.followOut();           stop following
//   yun.cam.name.setFov(degrees);       field of view (5 ~ 170 · starts at 50)
//   yun.cam.name.orbit(yaw, pitch, distance);
//                                       orbit around the point it looks at (same meaning as oje.orbitCamera · for that camera)
//
// ── Example ────────────────────────────
//   run{
//       oje.setDisplay();
//       oje.setupObject();
//       oje.setCube([0, 0, 0], [2, 2, 2], "box", "#e08040");
//       yun.setUpCam();
//       yun.setCam("side");
//       yun.cam.side.orbit(90, 20, 8);
//       yun.cam.side.follow("box");
//       yun.setMainCamas("side");
//       loop{
//           if [jaw.isKeyInput("left")]{ yun.cam.side.rotateCam([0, 2, 0]); }
//           if [jaw.isKeyInput("up")]{ oje.moveModel("box", [0, 0, -6], 2000); }
//           oje.waitF(1);
//       }
//   }
//
// · Cameras are not objects (unlike SeongBin · no values like cam.name.Xpos).
// · C conversion: cannot be used with obJector.`;
const BOX_SRC = `// jook — obJector 의 3D 충돌 (읽기 전용 설명서 · 0.9.2)
// colliders 의 3D 판입니다 (colliders 는 DisPlayer 전용). 같은 파일에 Use obJector 가 있어야 합니다.
// 뉴턴 역학: 질량 · 속도 · 충격량 · 탄성 충돌 · 중력. 좌표는 obJector 와 같이 Y 가 위 · 단위는 3D 단위 (속도 = 단위/초).
//
// ── 사용 ───────────────────────────────
//   Use obJector call oje;
//   Use jook call jook;
//
// ── 몸 (충돌 모양) ─────────────────────
//   jook.setBox([x, y, z], [가로, 높이, 깊이], "id", 탄성계수, 중력);
//                                    상자 (축에 맞춤 · jook.enableColRot(true) 면 모델의 돌림을 따름) · [x, y, z] = 상자 가운데
//                                    · id 가 3D 모델 (면 id 면 그 모델) 이면 거기에 붙음 — 지금 간격대로 모델과 같이 움직임
//                                    · 없으면 보이지 않는 상자 (벽 · 바닥) 를 만듦 — 움직이지 않음 (질량 무한)
//                                    · 탄성계수 0 ~ 1 (0 = 튀지 않음 · 1 = 그대로 튐) · 두 몸 중 큰 값 · 중력 true = 아래 (-Y) 로 빨라짐
//   jook.setBall([x, y, z], 반지름, "id", 탄성계수, 중력);
//                                    공 — 나머지는 setBox 와 같음
//   jook.setTrigger([x, y, z], [가로, 높이, 깊이], "id", hold);
//                                    부딪히지 않는 판정 상자 — 다른 몸이 겹치면 obj.id.IsTrigged = 1 · obj.id.TriggedId = 그 id
//                                    · hold false = 겹친 동안만 1 · true = obj.id.IsTrigged = 0; 으로 풀 때까지 1
//
// ── 움직임 ─────────────────────────────
//   jook.setVelocity("id", [x, y, z]); 속도 · jook.setVelocityX / Y / Z("id", 값) 은 한 축만
//   jook.push("id", [x, y, z]);       충격량 (질량 × 속도) — 속도가 충격량 / 질량 만큼 바뀜 (무거우면 덜 움직임)
//   jook.setMass("id", 질량);         질량 (처음 = 부피 · 상자 가로 × 높이 × 깊이 · 공 4/3 π r³)
//   jook.setFriction("id", 마찰계수);  마찰 (처음 0.5 · 0 = 얼음처럼 미끄러움) · 두 몸의 값은 기하 평균 √(a × b)
//   jook.setAnchor("id", true);       묶어두기 — 움직이지 않고 질량 무한 (벽처럼) · false = 풀기
//   jook.setGravity(배율);            중력 배율 — 1 = 9.8 단위/초² (처음) · 0 = 무중력 · 음수 = 위로
//   jook.setBoxVisible(true);         몸 테두리 보이기 (초록 · 트리거는 노랑)
//
// ── 머티리얼 · 무게 중심 (회전 물리) ──
//   jook.enableColRot(true);         회전 물리 켜기 (모든 몸 · 처음 false = 돌지 않음) · 값 jook.isColRotEnabled (bit)
//                                    · 켜면 상자가 모델의 돌림을 따르고, 맞으면 돌고, 무게 중심이 받침 밖이면 넘어짐
//   jook.setMaterial("머티리얼", 마찰, 밀도, 반발계수);   colliders 와 같은 표 (같은 이름이면 바꿈)
//   jook.obj.id.setObjMaterialAs("머티리얼");
//                                    마찰 · 밀도 · 반발계수 (= 탄성계수) 를 옮김 · 질량 = 밀도 × 부피 · id 가 변수면 jook.setObjMaterialAs(id, "머티리얼");
//   jook.setCenter("id", [x, y, z]); 무게 중심 (몸 가운데 기준 · 모델을 돌리기 전 좌표 · 처음 [0, 0, 0] = 가운데)
//                                    · setMassCenter 도 같은 명령
//   jook.setSpin("id", [x, y, z]);   각속도 (도/초 · 세계 축) · [0, 0, 0] = 멈춤
//   jook.obj.id.angle.X · Y · Z      회전 각도 (도 · 처음 0 · 읽기 · 넣기 — jook.obj.c1.angle.Y = 45; · Z → X → Y 차례 · 귀속된 파일에서는 jook.obj.angle.X)
//   · 회전하는 몸끼리: 상자 = 면을 잘라 접점을 찾음 (모서리끼리만 닿을 때는 근사) · 공 = 가장 가까운 점 · 한 단계의 접점을 모아 여러 번 풀어 쌓인 상자도 섬
//
// ── 값 ─────────────────────────────────
//   obj.id.Xvel · obj.id.Yvel · obj.id.Zvel   속도 (읽기 · 넣기)
//   obj.id.isCollided                 bit — 지난 프레임에 다른 몸과 닿았으면 1
//   obj.id.collidedObj                마지막으로 닿은 몸의 id
//   obj.id.IsTrigged · obj.id.TriggedId     트리거
//
// ── 부딪힘 ─────────────────────────────
//   · 겹치면 질량의 역수 비율로 밀어 떼어 놓고, 다가오던 속도에 충격량 (1 + 탄성계수) 을 줌 — 운동량은 그대로
//   · 같은 질량 · 탄성 1 이면 속도를 주고받음 · 아주 느리게 닿으면 (놓여 있음) 튀지 않음
//   · 마찰 (쿨롱): 닿은 면을 따라 미끄러지는 속도를 줄임 (마찰계수 × 누르는 힘까지) · jook.enableColRot(true) 면 돎 · 화면 프레임마다 1/240 초 단위로 나눠 계산 (빠른 몸이 얇은 벽을 뚫지 않게)
//
// ── 예 ─────────────────────────────────
//   run{
//       oje.setDisplay();
//       oje.setupObject();
//       jook.setBox([0, -0.5, 0], [30, 1, 30], "ground", 0, false);
//       oje.setSphere([0, 5, 0], [1, 1, 1], "ball", "#b69cff");
//       jook.setBall([0, 5, 0], 0.5, "ball", 0.6, true);
//       loop{
//           if [jaw.isKeyInput("space") && obj.ball.isCollided]{ jook.push("ball", [0, 3, 0]); }
//           oje.waitF(1);
//       }
//   }`;
const BOX_SRC_EN = `// jook — obJector's 3D collisions (read-only reference · 0.9.2)
// The 3D version of colliders (colliders is DisPlayer-only). The same file must have Use obJector.
// Newtonian mechanics: mass · velocity · impulse · elastic collisions · gravity. Y is up like obJector · units are 3D units (velocity = units/s).
//
// ── Use ────────────────────────────────
//   Use obJector call oje;
//   Use jook call jook;
//
// ── Bodies (collision shapes) ──────────
//   jook.setBox([x, y, z], [width, height, depth], "id", elasticity, gravity);
//                                    a box (axis-aligned · with jook.enableColRot(true) it follows the model's rotation) · [x, y, z] = box center
//                                    · if id is a 3D model (a face id = its model) it is attached and moves with the model at the current offset
//                                    · otherwise an invisible box (wall · floor) is made — it never moves (infinite mass)
//                                    · elasticity 0 ~ 1 (0 = no bounce · 1 = full bounce) · the larger of the two is used · gravity true = speeds up downward (-Y)
//   jook.setBall([x, y, z], radius, "id", elasticity, gravity);
//                                    a ball — otherwise like setBox
//   jook.setTrigger([x, y, z], [width, height, depth], "id", hold);
//                                    a box that does not collide — when another body overlaps, obj.id.IsTrigged = 1 · obj.id.TriggedId = its id
//                                    · hold false = 1 only while overlapping · true = 1 until obj.id.IsTrigged = 0;
//
// ── Motion ─────────────────────────────
//   jook.setVelocity("id", [x, y, z]); velocity · jook.setVelocityX / Y / Z("id", value) for one axis
//   jook.push("id", [x, y, z]);       impulse (mass × velocity) — velocity changes by impulse / mass (heavy bodies move less)
//   jook.setMass("id", mass);         mass (default = volume · box width × height × depth · ball 4/3 π r³)
//   jook.setFriction("id", friction); friction (default 0.5 · 0 = slippery like ice) · two bodies use the geometric mean √(a × b)
//   jook.setAnchor("id", true);       anchor — does not move and has infinite mass (like a wall) · false = release
//   jook.setGravity(scale);           gravity scale — 1 = 9.8 units/s² (default) · 0 = none · negative = upward
//   jook.setBoxVisible(true);         show body outlines (green · triggers yellow)
//
// ── Materials · center of mass (rotation physics) ──
//   jook.enableColRot(true);         turns rotation physics on (all bodies · default false = no rotation) · value jook.isColRotEnabled (bit)
//                                    · when on, boxes follow the model's rotation, spin when hit and tip over when the center of mass leaves the support
//   jook.setMaterial("material", friction, density, restitution);   the same table as colliders (same name = replace)
//   jook.obj.id.setObjMaterialAs("material");
//                                    copies friction · density · restitution (= elasticity) · mass = density × volume · when id is a variable: jook.setObjMaterialAs(id, "material");
//   jook.setCenter("id", [x, y, z]); center of mass (from the body center · unrotated model coordinates · default [0, 0, 0] = center)
//                                    · setMassCenter is the same command
//   jook.setSpin("id", [x, y, z]);   angular velocity (deg/s · world axes) · [0, 0, 0] = stop
//   jook.obj.id.angle.X · Y · Z      rotation angle (deg · default 0 · read and write — jook.obj.c1.angle.Y = 45; · order Z → X → Y · in a bound file jook.obj.angle.X)
//   · rotating bodies: boxes find contacts by clipping faces (edge-only contacts are approximate) · balls use the closest point · all contacts of a step are solved together several times so stacks stand
//
// ── Values ─────────────────────────────
//   obj.id.Xvel · obj.id.Yvel · obj.id.Zvel   velocity (read · write)
//   obj.id.isCollided                 bit — 1 if it touched another body last frame
//   obj.id.collidedObj                id of the last body it touched
//   obj.id.IsTrigged · obj.id.TriggedId     triggers
//
// ── Collisions ─────────────────────────
//   · overlapping bodies are pushed apart in inverse-mass ratio and the approaching velocity gets an impulse (1 + elasticity) — momentum is conserved
//   · equal masses with elasticity 1 swap velocities · very slow contacts (resting) do not bounce
//   · friction (Coulomb): slows sliding along the touching surface (up to friction × pressing force) · bodies spin when jook.enableColRot(true) · each screen frame is split into 1/240 s steps (so fast bodies do not pass through thin walls)
//
// ── Example ────────────────────────────
//   run{
//       oje.setDisplay();
//       oje.setupObject();
//       jook.setBox([0, -0.5, 0], [30, 1, 30], "ground", 0, false);
//       oje.setSphere([0, 5, 0], [1, 1, 1], "ball", "#b69cff");
//       jook.setBall([0, 5, 0], 0.5, "ball", 0.6, true);
//       loop{
//           if [jaw.isKeyInput("space") && obj.ball.isCollided]{ jook.push("ball", [0, 3, 0]); }
//           oje.waitF(1);
//       }
//   }`;
const FLW_SRC = `// Fluwery — obJector 의 액체 (읽기 전용 설명서 · 0.9.3c)
// 입자 (PBF = 위치 기반 유체) 가 서로 밀어내며 출렁이고, 표면은 매끈한 3D 모델로 그려집니다.
// jook 의 하위 라이브러리입니다 (obJector → jook → Fluwery · 3D 만) — 같은 파일에 Use obJector 와 Use jook 이 있어야 합니다. 벽 · 바닥 · 물건은 jook 몸이고 액체와 서로 밉니다.
//
// ── 사용 ───────────────────────────────
//   Use obJector call oje;
//   Use jook call jook;
//   Use Fluwery call fl;
//
// ── 액체 ───────────────────────────────
//   fl.setLiquid([x, y, z], [가로, 높이, 깊이], "id", 색);
//                                    상자를 입자로 가득 채운 액체 · [x, y, z] = 상자 가운데 · 같은 id 로 다시 = 처음부터 다시 채움
//                                    · 입자 수 = 상자 부피 ÷ 간격³ (한 액체에 16000 개까지 · 넘으면 그 줄 오류)
//   fl.pour("id", [x, y, z], [vx, vy, vz], 초당);
//                                    수도꼭지 — 그 자리에서 그 속도로 초당 몇 개씩 입자를 더 부음 (액체 id 가 있어야 함)
//   fl.stopPour("id");               붓기 멈춤
//   fl.setSpacing(간격);             이후 setLiquid 의 입자 간격 (0.01 ~ 1 · 처음 0.12) — 작을수록 곱지만 무거움
//   fl.count("id")                   값 · 입자 수 (int · 없으면 0)
//   oje.removeObj("id");             액체 지우기
//
// ── 머티리얼 ───────────────────────────
//   fl.setFluidMate("mat", 점성, 표면장력);
//                                    jook.setMaterial 로 만든 머티리얼에 액체 성질을 더함 (둘 다 0 ~ 1)
//                                    · 점성 0 = 물 · 1 = 꿀처럼 끈적 · 표면장력이 크면 방울로 뭉침 (수은)
//   jook.setObjMaterialAs("id", "mat"); 액체에 입힘 — 밀도 = 그 머티리얼의 밀도 (물 1)
//                                    · 밀도가 액체보다 작은 jook 몸은 뜨고 크면 가라앉음 (부력 = 잠긴 부피 × 액체 밀도)
//
// ── 알아 둘 것 ─────────────────────────
//   · 중력은 jook.setGravity 를 따릅니다. 1/60 초씩 계산합니다 (화면이 느려도 같은 결과에 가깝게).
//   · 벽은 jook.setBox + jook.setAnchor(id, true) 로 묶어 두십시오 — 안 묶으면 물이 벽을 밀어냅니다.
//   · 액체는 오브젝트 (obj.id.Xpos 등) 이지만 입자 하나하나는 오브젝트가 아닙니다.
//
// ── 예 ─────────────────────────────────
//   jook.setMaterial("water", 0.1, 1, 0);
//   fl.setFluidMate("water", 0.1, 0.3);
//   fl.setLiquid([0, 0.3, 0], [2, 0.5, 2], "pool", "#3a8cff");
//   jook.setObjMaterialAs("pool", "water");
//   fl.pour("pool", [0, 2, 0], [0, -1, 0], 150);
//   예제: examples/fluwery
`;
const FLW_SRC_EN = `// Fluwery — liquids for obJector (read-only manual · 0.9.3c)
// Particles (PBF = position-based fluids) push each other and slosh; the surface is drawn as a smooth 3D model.
// A sub-library of jook (obJector → jook → Fluwery · 3D only) — the same file needs Use obJector and Use jook. Walls · floors · objects are jook bodies and push against the liquid.
//
// ── Use ────────────────────────────────
//   Use obJector call oje;
//   Use jook call jook;
//   Use Fluwery call fl;
//
// ── Liquid ─────────────────────────────
//   fl.setLiquid([x, y, z], [width, height, depth], "id", color);
//                                    a box filled with particles · [x, y, z] = box centre · same id again = refill from the start
//                                    · particles = box volume ÷ spacing³ (up to 16000 per liquid · more is an error on that line)
//   fl.pour("id", [x, y, z], [vx, vy, vz], perSecond);
//                                    a tap — adds that many particles per second at that spot with that velocity (the liquid id must exist)
//   fl.stopPour("id");               stop pouring
//   fl.setSpacing(spacing);          particle spacing for later setLiquid calls (0.01 ~ 1 · default 0.12) — smaller = finer but heavier
//   fl.count("id")                   value · number of particles (int · 0 if none)
//   oje.removeObj("id");             remove the liquid
//
// ── Materials ──────────────────────────
//   fl.setFluidMate("mat", viscosity, tension);
//                                    adds liquid properties to a material made with jook.setMaterial (both 0 ~ 1)
//                                    · viscosity 0 = water · 1 = sticky like honey · high surface tension pulls it into drops (mercury)
//   jook.setObjMaterialAs("id", "mat"); puts it on the liquid — density = that material's density (water 1)
//                                    · jook bodies lighter than the liquid float, heavier ones sink (buoyancy = submerged volume × liquid density)
//
// ── Notes ──────────────────────────────
//   · Gravity follows jook.setGravity. Steps are 1/60 s (results stay close even on a slow screen).
//   · Anchor walls with jook.setBox + jook.setAnchor(id, true) — otherwise the water pushes them away.
//   · The liquid is an object (obj.id.Xpos …) but single particles are not objects.
//
// ── Example ────────────────────────────
//   jook.setMaterial("water", 0.1, 1, 0);
//   fl.setFluidMate("water", 0.1, 0.3);
//   fl.setLiquid([0, 0.3, 0], [2, 0.5, 2], "pool", "#3a8cff");
//   jook.setObjMaterialAs("pool", "water");
//   fl.pour("pool", [0, 2, 0], [0, -1, 0], 150);
//   Example project: examples/fluwery
`;
const SFK_SRC = `// SteamFunk — 기체 · 연기 (읽기 전용 설명서 · Lite 0.9.4)
// 공간을 칸 (격자) 으로 나눠 연기의 짙기 · 온도 · 바람을 계산합니다 (stable fluids). 뜨거운 연기는 올라가고, 소용돌이치며, 물건을 돌아 흐르고, 흩어집니다.
// DisPlayer (2D) 와 obJector (3D) 둘 다 됩니다 — 같은 파일에 Use DisPlayer 또는 Use obJector 가 있어야 합니다.
// 2D 는 colliders, 3D 는 jook 몸이 연기를 막고 (돌아 흐름) · 움직이는 몸은 연기를 밀고 · 연기 (바람 · 터뜨림) 도 몸을 밉니다.
//
// ── 사용 ───────────────────────────────
//   Use DisPlayer call dis;   (또는 Use obJector call oje;)
//   Use SteamFunk call sf;
//
// ── 기체 ───────────────────────────────
//   sf.setGas([x, y], [가로, 세로], "id", 색);              2D · 연기가 돌 상자 (화면 단위 · 가운데)
//   sf.setGas([x, y, z], [가로, 높이, 깊이], "id", 색);     3D · 같은 id 로 다시 = 비우고 다시 만듦
//                                    · 상자 밖으로 나간 연기는 사라짐 (열린 공간) · 칸 수 = 크기 ÷ 칸 크기 (2D 256² · 3D 48³ 까지)
//   sf.setCell(크기);                이후 setGas 의 칸 크기 (2D 2 ~ 64 화소 · 처음 8 / 3D 0.02 ~ 4 · 처음 0.25) — 작을수록 곱지만 무거움
//   sf.emit("id", 자리, 속도, 양, 열);  굴뚝 — 그 자리에서 그 속도로 계속 뿜음 (양 0 ~ 100 = 초당 짙기 · 열 0 ~ 1 = 뜨거울수록 빨리 오르고 뜨거운 색)
//   sf.stopEmit("id");               뿜기 멈춤
//   sf.puff("id", 자리, 양, 힘);       한 번 터뜨림 — 연기 덩어리가 확 퍼지며 둘레의 몸을 밀어냄 (양 0 ~ 100 · 힘 0 ~ 1000)
//
// ── 성질 ───────────────────────────────
//   sf.setGasFlow("id", 부력, 흩어짐, 소용돌이);
//                                    부력 −1 ~ 1 (처음 0.3 · 음수 = 무거운 기체가 가라앉음) · 흩어짐 0 ~ 1 (처음 0.15 · 클수록 빨리 옅어짐)
//                                    · 소용돌이 0 ~ 1 (처음 0.4 · 클수록 잘게 말림)
//   sf.setWind("id", [vx, vy(, vz)]);  바람 — 연기가 이 속도로 천천히 따라감
//   sf.setHotColor("id", 색);        뜨거운 연기의 색 (열이 식으면 setGas 의 색으로)
//   sf.setPush("id", 세기);          연기가 몸을 미는 세기 (0 ~ 10 · 처음 1 · 0 = 밀지 않음 · 몸이 연기를 막는 것은 그대로)
//   sf.setOpacity("id", 짙기);       보이는 짙기 (0 ~ 10 · 처음 1.5)
//
// ── 값 ─────────────────────────────────
//   sf.density("id", 자리)           그 자리의 연기 짙기 (float · 0 = 없음 · 상자 밖 0)
//   sf.total("id")                   연기 전체 양 (float · 없으면 0)
//   oje.removeObj("id") / dis.removeObj("id");   기체 지우기
//
// ── 알아 둘 것 ─────────────────────────
//   · 상자의 끝은 열려 있어 연기가 빠져나갑니다 — 바닥 · 벽은 상자 안에 걸치게 두십시오 (무거운 가스가 바닥 아래로 빠지지 않게).
//   · 1/60 초씩 계산합니다 (한 프레임에 3번까지 · 화면이 아주 느리면 연기만 느려짐).
//   · 몸의 무게 (머티리얼 밀도 · col.setMass) 가 가벼울수록 연기에 잘 밀립니다.
//   · 기체는 오브젝트 (obj.id.Xpos 등) 이지만 칸 하나하나는 오브젝트가 아닙니다. 3D 에서는 반투명 판을 겹쳐 그립니다.
//
// ── 예 ─────────────────────────────────
//   sf.setGas([0, 1.5, 0], [4, 3, 3], "smoke", "#9aa0a8");
//   sf.setHotColor("smoke", "#ff9a3d");
//   sf.emit("smoke", [0, 0.2, 0], [0, 1.5, 0], 8, 0.8);
//   sf.puff("smoke", [1, 0.3, 0], 5, 4);
//   예제: examples/steamfunk
`;
const SFK_SRC_EN = `// SteamFunk — gas · smoke (read-only manual · Lite 0.9.4)
// Space is split into cells (a grid) and the smoke's density · temperature · wind are computed (stable fluids). Hot smoke rises, swirls, flows around objects and fades.
// Works with both DisPlayer (2D) and obJector (3D) — the same file needs Use DisPlayer or Use obJector.
// colliders (2D) and jook bodies (3D) block the smoke (it flows around them) · moving bodies push the smoke · smoke (wind · puffs) pushes bodies too.
//
// ── Use ────────────────────────────────
//   Use DisPlayer call dis;   (or Use obJector call oje;)
//   Use SteamFunk call sf;
//
// ── Gas ────────────────────────────────
//   sf.setGas([x, y], [width, height], "id", color);           2D · the box the smoke lives in (screen units · centre)
//   sf.setGas([x, y, z], [width, height, depth], "id", color); 3D · same id again = cleared and made again
//                                    · smoke leaving the box disappears (open space) · cells = size ÷ cell size (up to 256² in 2D · 48³ in 3D)
//   sf.setCell(size);                cell size for later setGas (2D 2 – 64 px · default 8 / 3D 0.02 – 4 · default 0.25) — smaller is finer but heavier
//   sf.emit("id", pos, vel, amount, heat);  chimney — keeps blowing from that spot at that velocity (amount 0 – 100 = density per second · heat 0 – 1 = hotter rises faster, hot colour)
//   sf.stopEmit("id");               stop blowing
//   sf.puff("id", pos, amount, power);  one burst — a cloud bursts outward and pushes nearby bodies away (amount 0 – 100 · power 0 – 1000)
//
// ── Behaviour ──────────────────────────
//   sf.setGasFlow("id", buoyancy, fade, swirl);
//                                    buoyancy −1 – 1 (default 0.3 · negative = heavy gas sinks) · fade 0 – 1 (default 0.15 · larger thins out faster)
//                                    · swirl 0 – 1 (default 0.4 · larger curls finer)
//   sf.setWind("id", [vx, vy(, vz)]);  wind — the smoke slowly follows this velocity
//   sf.setHotColor("id", color);     colour of hot smoke (fades to the setGas colour as it cools)
//   sf.setPush("id", strength);      how strongly smoke pushes bodies (0 – 10 · default 1 · 0 = no push · bodies still block smoke)
//   sf.setOpacity("id", thickness);  visible thickness (0 – 10 · default 1.5)
//
// ── Values ─────────────────────────────
//   sf.density("id", pos)            smoke density at that spot (float · 0 = none · 0 outside the box)
//   sf.total("id")                   total amount of smoke (float · 0 if none)
//   oje.removeObj("id") / dis.removeObj("id");   remove the gas
//
// ── Good to know ───────────────────────
//   · The box edges are open and smoke leaves through them — let floors · walls overlap the box (so heavy gas does not drain through the floor).
//   · Computed in 1/60 s steps (up to 3 per frame · if the screen is very slow only the smoke slows down).
//   · Lighter bodies (material density · col.setMass) are pushed more by the smoke.
//   · The gas is an object (obj.id.Xpos etc.) but its cells are not objects. In 3D it is drawn as stacked translucent slices.
//
// ── Example ────────────────────────────
//   sf.setGas([0, 1.5, 0], [4, 3, 3], "smoke", "#9aa0a8");
//   sf.setHotColor("smoke", "#ff9a3d");
//   sf.emit("smoke", [0, 0.2, 0], [0, 1.5, 0], 8, 0.8);
//   sf.puff("smoke", [1, 0.3, 0], 5, 4);
//   Example: examples/steamfunk
`;
const WAK_SRC = `// wakppuBall — 말랑함 (읽기 전용 설명서 · 0.9.3c)
// DisPlayer · obJector 의 하위 라이브러리입니다. 같은 파일에 Use DisPlayer (2D · colliders 몸) 또는 Use obJector (3D · jook 몸) 가 있어야 합니다.
// 말랑함은 머티리얼에 넣습니다 — 이 라이브러리를 Use 한 파일에서만 setMaterial 이 다섯째 칸을 받습니다 (없으면 검사 오류).
//
// ── 사용 ───────────────────────────────
//   Use DisPlayer call dis;   (또는 Use obJector call oje;)
//   Use colliders call col;   (3D 는 Use jook call jook;)
//   Use wakppuBall call wak;
//
// ── 머티리얼 다섯째 칸 ─────────────────
//   col.setMaterial("젤리", 마찰, 밀도, 반발계수, [분할, 블렌딩, 강성, 감쇠]);   (3D 는 jook.setMaterial)
//   col.obj.id.setObjMaterialAs("젤리");      그 오브젝트가 말랑해짐 (3D 는 jook.obj.id.setObjMaterialAs · 면 id 면 그 모델)
//     분할   1 ~ 8 의 정수 — 블렌더 격자 (lattice) 처럼 오브젝트를 분할 × 분할 (3D 는 × 분할) 칸의 파츠로 나눔 · 1 = 말랑함 없음
//     블렌딩 0 ~ 1 — 0 = 각 점이 가장 가까운 파츠만 따라감 (각진 덩어리) · 1 = 이웃 파츠를 부드럽게 섞음
//     강성   0 ~ 1 — 파츠끼리 · 파츠와 원래 모양을 잇는 용수철의 세기 (0 = 느리게 크게 출렁 · 1 = 빠르고 작게)
//     감쇠   0 ~ 1 — 출렁임이 멎는 빠르기 (1 = 출렁이지 않고 바로 돌아옴)
//   · 부딪히면 다가오던 빠르기만큼 닿은 방향으로 눌리고 옆으로 퍼졌다가 (부피를 지키듯이) 용수철처럼 출렁이며 원래 모양으로 돌아옵니다 · 닿은 자리 둘레가 더 움푹
//   · 그리기에만 — 충돌 모양은 단단한 상자 · 공 그대로입니다 · 놓여 있는 느린 닿음은 찌그러지지 않습니다 (3단계 setSoftBody 는 충돌 모양도 바뀜)
//   · 2D: 사각형 · 원 · 다각형 (텍스쳐 포함 · 텍스쳐는 오브젝트 상자에 폄) · 글자는 말랑하지 않음 · 3D: 모든 모델 (상자처럼 꼭짓점이 적은 것은 잘게 나눠 그림)
//
// ── 명령어 ─────────────────────────────
//   wak.poke("id", [x, y], 힘);              그 자리를 꾹 누름 (오브젝트 가운데 쪽으로 · 힘 = 단위/초 · 3D 는 [x, y, z]) · 말랑하지 않은 오브젝트면 오류
//
// ── 3단계: 진짜 소프트바디 · 고무막 (3D · obJector + jook) ──
//   wak.setSoftBody("id", bit);             말랑한 jook 몸 (setBox · setBall + 다섯째 칸 머티리얼) 을 진짜 소프트바디로 · 0 = 다시 단단한 몸
//     · 소프트바디는 강체가 변형되는 것 — 다섯째 칸에 이어 [분할, 블렌딩, 강성, 감쇠, 변형 경향성, 탄성, 변형 마찰] 로 조절 (뒤 셋은 생략 가능 · 빼면 예전과 똑같음 · 넣으면 강성 대신 1 − 변형 경향성)
//       변형 경향성 0 ~ 1 — 얼마나 잘 변형되는지 (0 = 그냥 강체 · 찌그러지지 않음 · setSoftBody 를 켜도 강체 그대로 · 1 = 아주 물렁)
//       탄성      0 ~ 1 — 원래 모양을 기억하는 정도 (1 = 늘 돌아옴 (기본) · 0 = 찌그러진 채 남음 · 사이 = 누르고 있는 동안 천천히 굳음)
//       변형 마찰  0 ~ 1 — 이만큼의 변형까지는 탄성이 0 이어도 돌아옴 (탄성 0 + 변형 마찰 = 점토 · 탄성 0 + 마찰 0 = 제 무게에 무너져 퍼짐)
//     · 탄성 < 1 인 몸은 현실처럼: 많이 변형될수록 더 단단해짐 (가공 경화) · 부피를 지킴 — 눌린 만큼 옆 · 위로 밀려나 무거운 것이 떨어진 자리 둘레가 솟음 (도넛 꼴) · 압축 한계를 따로 안 주면 0.5
//     · 마디마다 입자 — 원래 모양을 찾아가며 (강성 = 2단계와 같은 진동수) 입자 하나하나가 바닥 · 다른 몸 · 고무막 · 다른 소프트바디에 부딪힘 → 충돌 모양도 실제로 찌그러짐
//     · 자리 · 돌림 · 속도 (obj.id.Xpos · Xvel · jook.obj.id.angle.X …) 는 입자를 따라감 · setModelPos · setVelocity · push 도 됨 · isCollided · collidedObj 도 됨
//     · 분할이 클수록 입자가 많아 느려짐 (분할 3 = 64 개 · 4 = 125 개 추천)
//   wak.setSquashable("id", bit);          1 = 세게 눌려 움푹 들어가면 그대로 남음 (옛날 피구공처럼) · 0 = 다시 펴짐 (처음 0)
//   값 wak.obj.id.softBody · wak.obj.id.squashable (bit · 읽기 · 쓰기 — wak.obj.id.squashable = true; 는 setSquashable 과 같음 · 귀속된 파일은 wak.obj.squashable)
//
// ── 가변체 (리깅 · 2D · 3D) ──
//   wak.setDeformable("id", bit);          말랑한 머티리얼을 입힌 오브젝트를 가변체로 — 부딪힘 · 움직임은 단단한 몸 그대로 (jook · colliders) 이고, 폴리곤 (꼭짓점) 이 리그를 따라 움직임
//     · 리그 = 자동 격자 뼈대 (머티리얼 분할만큼의 마디) + wak.addBone 으로 넣은 뼈
//     · 맞으면 닿은 자리의 리그가 미는 방향으로 움푹 들어가고, 그 부피만큼 둘레가 옆 · 바깥으로 밀려 솟음 (점토 · 찰흙)
//     · 변형 경향성 = 얼마나 깊이 · 탄성 1 = 출렁이며 돌아옴 · 0 = 눌린 채 남음 · 변형 마찰 = 그 아래의 약한 닿음은 돌아옴
//     · setSoftBody 와 함께 쓰지 않음 (하나를 켜면 다른 하나는 꺼짐) · 0 = 다시 원래 모양
//   wak.addBone("id", [x, y, z], 반지름);   가운데에서 (돌리기 전) 그 자리에 뼈 하나 (오브젝트마다 32 개 · 차례대로 1, 2, …) — 반지름 안의 꼭짓점이 뼈를 따라감 (가까울수록 많이)
//   wak.moveBone("id", 번호, [dx, dy, dz]);  그 뼈를 원래 자리에서 이만큼 옮김 (단위 · 용수철로 따라감 · 애니메이션 · 표정 등)
//   wak.clearBones("id");                  넣은 뼈를 모두 지움 (격자 뼈대는 그대로)
//   값 wak.obj.id.deformable (bit · 읽기 · 쓰기)   · 2D 는 [x, y] 로 씀
//   wak.setMembrane([x, y, z], [w, d], "id", 강성, 색);   네 변이 고정된 고무막 (누운 판 · 가운데 [x, y, z] · 크기 w × d · 강성 0 ~ 1 = 아주 늘어남 ~ 팽팽함)
//     · 단단한 공 · 상자 · 소프트바디가 떨어지면 눌려 내려갔다가 튕겨 냄 · 같은 id 로 다시 부르면 평평하게 되돌림 · oje.removeObj 로 지움 · 면 id_1 = 윗면 · id_2 = 아랫면
//   wak.poke("id", [x, y, z], 힘);          소프트바디 · 고무막도 누름 (고무막은 그 자리 둘레를 아래로)
//   · 3단계는 jook 가 1/480 초씩 걷습니다 (고무막 · 소프트바디가 있을 때만) · 2D (colliders) 는 아직 2단계 (그리기만) 입니다
//
// ── 장력 · 파열 (wak.setAdvMate · 3D 고무막 · 소프트바디) ──
//   wak.setAdvMate("머티리얼", 파열, [장력 한계, 촘촘함, 연결부 수]);   머티리얼 (jook.setMaterial 로 먼저 만듦) 에 붙임 → jook.setObjMaterialAs("고무막 또는 몸", "머티리얼") 로 입힐 때 적용
//     · 파열 (bit) = 1 이면 연결부가 장력 한계 (원래 길이의 배 · 1 보다 큼 · 예 1.1) 를 넘게 늘어나는 순간 끊어짐 → 고무막은 그 자리가 찢어져 구멍 · 조각이 생김 · 0 = 끊어지지 않음
//     · 촘촘함 = 단위 길이당 격자 점 수 (0 = 기본 · 고무막 2 ~ 64 칸 · 말랑한 몸은 분할 대신 2 ~ 8) — 촘촘할수록 찢어진 자리가 매끈하지만 느려짐
//     · 연결부 수 = 한 점이 이웃과 잇는 연결부 수 (0 = 기본) — 고무막 4 (가로 · 세로) · 6 (+ 대각선 하나) · 8 (+ 대각선 둘 · 기본) · 말랑한 몸 6 (축) · 18 (+ 면 대각선 · 기본) · 26 (+ 몸 대각선)
//     · setAdvMate 는 입히기 전에 부름 (이미 입힌 것은 다시 setObjMaterialAs 하면 바뀜 · 고무막은 다시 평평해짐)
//     · 넷째 칸 압축 한계 (선택 · 0 ~ 1 미만): [장력 한계, 촘촘함, 연결부 수, 압축 한계] — 말랑한 몸의 연결부가 원래 길이의 이 배보다 짧아지지 않음 (밀도가 있어 끝까지 눌리지 않음 · 한계에 닿은 마디는 조각 전체가 단단히 받쳐 무거운 것도 밀어냄) · 생략하면 머티리얼 밀도로 (0.8 × 밀도 ÷ (밀도 + 1) · 밀도 1 = 0.4)
//     · 말랑한 몸 (setSoftBody) 도 파열이 1 이면 연결부가 끊어진 만큼 조각으로 갈라짐 — 조각마다 제 모양을 지키며 따로 움직이고 · 그림도 조각대로 떨어짐 (벌어진 틈의 깨진 안쪽 면도 그림 — 보이는 것만 · 같은 몸의 조각끼리도 부딪혀 무더기로 쌓임 · 위치 · 속도 = 가장 큰 조각)
//   Force = 점에서 [x, y, z] 로 뻗는 힘 (속도와 달리 질량과 함께 커짐) — 연결부는 늘어난 만큼 Force 를 받음 · 무거운 것이 누를수록 · 강체로 세게 밀수록 커짐
//   wak.setVunerable([x, y, z], Force, "id");   취약점 — 그 격자 점에 붙은 연결부의 Force 한계 (한계가 유독 작은 곳 · 넘으면 거기서 끊어짐 · 0 = 취약점 없음 · 좌표 = 처음 만들 때 맨 왼쪽 아래 점이 [0, 0, 0] · 고무막은 [x, 0, z])
//   wak.setSelfResist("id", Force);          물체 전체의 Force 한계 (두께 · 질긴 정도 · 0 = 없음) — 너무 작으면 자기 무게 (자기 Force) 를 못 이기고 스스로 찢어짐
//     · 취약점 · setSelfResist 도 파열이 1 일 때만 · 머티리얼을 다시 입히면 (setObjMaterialAs) 지워지니 입힌 뒤에 부름
//   wak.setDebrisLife("id", ms);           떨어져 나간 조각이 사라지기까지 시간 (떨어져 나온 때부터 · 0 = 사라지지 않음 · 기본 0) · 가장 큰 조각은 그대로
//   wak.setDebrisCollide("id", bit);        떨어져 나간 조각이 부딪히는지 (기본 1 · 0 = 바닥 · 다른 몸을 그냥 지나 떨어지다가 큰 조각보다 30 아래에서 사라짐)
//     · 값 wak.obj.id.pieces 는 사라진 조각을 빼고 셈 · 머티리얼을 다시 입혀도 두 설정은 그대로
//   값 wak.getVunerable([x, y, z], "id")    (float · 취약점이 아닌 점은 0)
//   값 wak.obj.id.pieces    (int · 읽기 전용 · 갈라진 조각 수 — 말랑하지 않으면 0 · 하나면 1)
//
// ── 예 ─────────────────────────────────
//   run{
//       dis.setDisplay();
//       dis.setupObject();
//       col.setGravity(1);
//       col.setMaterial("젤리", 0.5, 1, 0.3, [4, 1, 0.3, 0.15]);
//       dis.setObject([0, -320], "땅", [2000, 40], "#888888");
//       col.setCollider([0, -320], [2000, 40], "땅", 0, false);
//       dis.setObject([0, 100], "j", [160, 160], "#ff5d8f");
//       col.setCollider([0, 100], [160, 160], "j", 0.3, true);
//       col.obj.j.setObjMaterialAs("젤리");
//   }`;
const WAK_SRC_EN = `// wakppuBall — softness (read-only reference · 0.9.3c)
// A sub-library of DisPlayer · obJector. The same file must have Use DisPlayer (2D · colliders bodies) or Use obJector (3D · jook bodies).
// Softness goes into materials — setMaterial takes a fifth slot only in files that Use this library (otherwise a check error).
//
// ── Use ────────────────────────────────
//   Use DisPlayer call dis;   (or Use obJector call oje;)
//   Use colliders call col;   (3D: Use jook call jook;)
//   Use wakppuBall call wak;
//
// ── Material fifth slot ────────────────
//   col.setMaterial("jelly", friction, density, restitution, [parts, blend, stiffness, damping]);   (3D: jook.setMaterial)
//   col.obj.id.setObjMaterialAs("jelly");     makes that object soft (3D: jook.obj.id.setObjMaterialAs · a face id means its model)
//     parts      integer 1 ~ 8 — like a Blender lattice, splits the object into parts × parts (3D: × parts) cells · 1 = not soft
//     blend      0 ~ 1 — 0 = each point follows only the nearest part (blocky chunks) · 1 = neighbouring parts are blended smoothly
//     stiffness  0 ~ 1 — strength of the springs between parts and back to the original shape (0 = slow, big wobble · 1 = fast, small)
//     damping    0 ~ 1 — how fast the wobble dies (1 = returns without wobbling)
//   · On impact it squashes along the contact by the approach speed, spreads sideways (as if keeping its volume) and springs back with a wobble · deeper around the contact point
//   · Drawing only — the collision shape stays a rigid box · ball · slow resting contacts do not squash (stage 3 setSoftBody deforms the collision shape too)
//   · 2D: rectangles · circles · polygons (with textures · the texture is stretched over the object's box) · text is never soft · 3D: every model (low-poly ones like boxes are subdivided for drawing)
//
// ── Commands ───────────────────────────
//   wak.poke("id", [x, y], force);           presses that point (toward the object's centre · force = units/s · 3D: [x, y, z]) · error if the object is not soft
//
// ── Stage 3: real soft bodies · rubber membranes (3D · obJector + jook) ──
//   wak.setSoftBody("id", bit);             turns a soft jook body (setBox · setBall + a fifth-slot material) into a real soft body · 0 = rigid again
//     · a soft body is a rigid body that deforms — tune it by extending the fifth slot: [split, blending, stiffness, damping, deform tendency, elasticity, deform friction] (the last three are optional · without them nothing changes · with them stiffness is replaced by 1 − tendency)
//       deform tendency 0 ~ 1 — how easily it deforms (0 = just a rigid body · never squashes · setSoftBody keeps it rigid · 1 = very squishy)
//       elasticity      0 ~ 1 — how well it remembers its shape (1 = always springs back (default) · 0 = stays squashed · in between = sets slowly while pressed)
//       deform friction 0 ~ 1 — deformation up to this much springs back even at elasticity 0 (elasticity 0 + friction = clay · elasticity 0 + friction 0 = slumps flat under its own weight)
//     · bodies with elasticity < 1 behave like real material: the more they deform, the harder they get (work hardening) · volume is kept — pressed material is pushed sideways and up, so a rim rises around the spot where something heavy landed (donut shape) · compression limit defaults to 0.5
//     · one particle per lattice node — they keep returning to the original shape (stiffness = same frequency as stage 2) and each particle collides with the ground · other bodies · membranes · other soft bodies → the collision shape really deforms
//     · position · rotation · velocity (obj.id.Xpos · Xvel · jook.obj.id.angle.X …) follow the particles · setModelPos · setVelocity · push work · so do isCollided · collidedObj
//     · more divisions = more particles = slower (3 = 64 · 4 = 125 recommended)
//   wak.setSquashable("id", bit);          1 = a deep dent stays (like an old dodgeball) · 0 = it pops back out (default 0)
//   values wak.obj.id.softBody · wak.obj.id.squashable (bit · read and write — wak.obj.id.squashable = true; equals setSquashable · in an attached file wak.obj.squashable)
//
// ── Deformable bodies (rigging · 2D · 3D) ──
//   wak.setDeformable("id", bit);          turns an object wearing a soft material into a deformable body — collisions · motion stay those of the rigid body (jook · colliders) while the polygons (vertices) follow a rig
//     · rig = an automatic lattice skeleton (as many nodes as the material's split) + bones added with wak.addBone
//     · on a hit the rig dents in the push direction and the same volume is pushed aside and up around it (clay)
//     · deform tendency = how deep · elasticity 1 = wobbles back · 0 = stays dented · deform friction = weaker touches below it spring back
//     · not used together with setSoftBody (turning one on turns the other off) · 0 = back to the original shape
//   wak.addBone("id", [x, y, z], radius);   one bone at that place from the centre (before rotation) (32 per object · numbered 1, 2, … in order) — vertices within the radius follow it (more when closer)
//   wak.moveBone("id", number, [dx, dy, dz]); moves that bone this far from its original place (units · follows by spring · animation · faces …)
//   wak.clearBones("id");                  removes all added bones (the lattice stays)
//   value wak.obj.id.deformable (bit · read · write)   · 2D uses [x, y]
//   wak.setMembrane([x, y, z], [w, d], "id", stiffness, color);   rubber membrane pinned on all four edges (lying sheet · centre [x, y, z] · size w × d · stiffness 0 ~ 1 = very stretchy ~ taut)
//     · rigid balls · boxes · soft bodies dropped on it sink in and get bounced back · calling it again with the same id flattens it · remove with oje.removeObj · face id_1 = top · id_2 = bottom
//   wak.poke("id", [x, y, z], force);       also pokes soft bodies · membranes (a membrane is pushed down around that point)
//   · with stage 3, jook steps every 1/480 s (only while a membrane or soft body exists) · 2D (colliders) is still stage 2 (drawing only)
//
// ── Tension · rupture (wak.setAdvMate · 3D membranes · soft bodies) ──
//   wak.setAdvMate("material", rupture, [tension limit, density, connections]);   on a material (made first with jook.setMaterial) → applied when jook.setObjMaterialAs("membrane or body", "material") puts it on
//     · rupture (bit) = 1: a link breaks the moment it stretches past the tension limit (times its rest length · above 1 · e.g. 1.1) → a membrane tears there (holes · flaps) · 0 = never breaks
//     · density = lattice points per unit length (0 = default · membranes 2 ~ 64 cells · soft bodies use it instead of the split, 2 ~ 8) — denser tears look smoother but run slower
//     · connections = links from one point to its neighbours (0 = default) — membranes 4 (across · along) · 6 (+ one diagonal) · 8 (+ both diagonals · default) · soft bodies 6 (axes) · 18 (+ face diagonals · default) · 26 (+ body diagonals)
//     · call setAdvMate before putting the material on (calling setObjMaterialAs again applies changes · a membrane becomes flat again)
//     · optional fourth slot, compression limit (0 ~ below 1): [tension limit, density, connections, compression limit] — soft-body links never get shorter than this fraction of their rest length (it has density, so it cannot be crushed flat · points at the limit brace the whole piece, so even heavy things are pushed back) · omitted = from the material density (0.8 × density ÷ (density + 1) · density 1 = 0.4)
//     · soft bodies (setSoftBody) with rupture 1 also split into pieces where links break — each piece keeps its own shape and moves on its own · drawing splits the same way (the inner fracture faces of open cracks are drawn — only visible ones · pieces of one body collide with each other and pile up · position · velocity = the biggest piece)
//   Force = a push from a point along [x, y, z] (unlike velocity it grows with mass) — a link takes Force as it stretches · more when something heavy presses or a rigid body shoves harder
//   wak.setVunerable([x, y, z], Force, "id");   weak point — the Force limit of the links at that lattice point (an unusually small limit · past it they break there · 0 = not weak · coordinates = the bottom-left point at creation is [0, 0, 0] · membranes use [x, 0, z])
//   wak.setSelfResist("id", Force);          the Force limit of the whole object (thickness · toughness · 0 = none) — too small and it cannot hold its own weight (its own Force) and tears by itself
//     · weak points and setSelfResist also need rupture 1 · putting the material on again (setObjMaterialAs) clears them, so call them afterwards
//   wak.setDebrisLife("id", ms);           how long a broken-off piece lasts before it disappears (from when it broke off · 0 = never · default 0) · the biggest piece stays
//   wak.setDebrisCollide("id", bit);        whether broken-off pieces collide (default 1 · 0 = they pass through the floor and other bodies and vanish 30 below the biggest piece)
//     · the value wak.obj.id.pieces does not count vanished pieces · both settings survive putting the material on again
//   value wak.getVunerable([x, y, z], "id")    (float · 0 where there is no weak point)
//   value wak.obj.id.pieces    (int · read-only · number of pieces — 0 if not soft · 1 if whole)
//
// ── Example ────────────────────────────
//   run{
//       dis.setDisplay();
//       dis.setupObject();
//       col.setGravity(1);
//       col.setMaterial("jelly", 0.5, 1, 0.3, [4, 1, 0.3, 0.15]);
//       dis.setObject([0, -320], "ground", [2000, 40], "#888888");
//       col.setCollider([0, -320], [2000, 40], "ground", 0, false);
//       dis.setObject([0, 100], "j", [160, 160], "#ff5d8f");
//       col.setCollider([0, 100], [160, 160], "j", 0.3, true);
//       col.obj.j.setObjMaterialAs("jelly");
//   }`;
const COL_SRC = `// colliders — DisPlayer 의 하위 내장 라이브러리 (읽기 전용 설명서)
// DisPlayer 에 종속됩니다: 같은 파일에 Use DisPlayer 가 있어야 하고,
// dis.setupObject() 로 만든 오브젝트에만 씁니다.
//
// ── 사용 ───────────────────────────────
//   Use DisPlayer call dis;
//   Use colliders call col;
//
// ── 명령어 ─────────────────────────────
//   col.setVelocity("id", [x, y]);   속도 벡터 (px/초, 오른쪽·위쪽이 +)
//                                    · 행렬 안의 obj.Xvel · obj.Yvel = 그 오브젝트의 지금 속도
//                                      (예: col.setVelocity("ball", [obj.Xvel, obj.Yvel - 10]);)
//   col.setVelocityX("id", 속도);    가로 속도만 바꿈 (세로는 그대로) · col.setVelocityY("id", 속도) 는 세로만
//                                      (예: col.setVelocityX("p", 120);  col.setVelocityY("p", obj.Yvel + 300);)
//
// ── 속도 속성 (변수처럼 읽고 바꿈) ──────
//   obj.id.Velocity   matrix[1, 2]     obj.id.Xvel · obj.id.Yvel   float
//                                    (obj.ball.Yvel = 0;  getVar("ball", "velocity") 도 가능)
//                                    · 바꾸거나 묶어두기 전까지 속도가 계속 유지됨
//                                      (프로그램이 끝나도 화면이 열려 있으면 계속 움직임 · ✕ 로 멈춤)
//                                    · [0, 0] 이면 멈춤 · 화면 프레임에 맞춰 부드럽게 움직임
//                                    · moveObj 로 옮기는 동안에는 moveObj 가 위치를 정함
//   col.setAnchor("id", true);       묶어두기 — 속도를 0 으로 하고, 속도로는 움직이지 않음
//   col.setAnchor("id", false);      풀기 — 이후 setVelocity 로 다시 움직임
//   col.setLink("id1", "id2");      dis.setLink 와 같음 — 콜라이더와 그림을 묶어 같이 움직이게 할 때
//
// ── 콜라이더 (사각형 충돌) ──────────────
//   col.setCollider([x, y], [가로, 세로], "id", 탄성계수, 중력);
//                                    · [x, y] 는 콜라이더 가운데의 화면 좌표 (오브젝트와 같은 좌표)
//                                    · id 오브젝트가 있으면 그 오브젝트에 붙음 — 붙인 뒤에는 지금의 간격대로 오브젝트를 따라감
//                                      (오브젝트와 딱 겹치게: 오브젝트 위치를 그대로 · 귀속된 파일에서는 [obj.Xpos, obj.Ypos])
//                                    · 없으면 보이지 않는 콜라이더(벽 · 바닥)를 [x, y] 에 만듦 — 멈춰 있는 동안은 부딪혀도 밀리지 않음
//                                    · 탄성계수 0 ~ 1 (0 = 튀지 않음, 1 = 그대로 튐) · 두 물체 중 큰 값 사용
//                                    · 중력 true = 아래로 빨라짐 (기본 980 px/초² · col.setGravity 로 바꿈)
//                                    · 묶어둔(setAnchor true) 오브젝트는 움직이지 않는 벽 · 바닥이 됨
//                                    · setColider 로 써도 같은 명령
//   col.setColliderVisible(true);    콜라이더 테두리 보이기 (기본: 안 보임)
//   col.setGravity(f);               중력 배율 — 1 = 980 px/초² (기본), 0.5 = 절반, 0 = 무중력, 음수 = 위쪽
//
// ── 질량 · 머티리얼 · 무게 중심 (회전 물리 · 0.9.2) ──
//   col.setMaterial("머티리얼", 마찰, 밀도, 반발계수);
//                                    머티리얼 만들기 (같은 이름이면 바꿈) · 마찰 0 이상 · 밀도 0 보다 큼 · 반발계수 0 ~ 1
//   col.obj.id.setObjMaterialAs("머티리얼");
//                                    그 콜라이더에 입힘 — 마찰 · 밀도 · 반발계수 (= setCollider 의 탄성계수) 를 옮김
//                                    · id 가 변수 · 태그면 col.setObjMaterialAs(id, "머티리얼"); · setCollider 를 다시 부르면 탄성계수가 바뀌므로 그 뒤에 입힙니다
//   col.setMass("id", 질량);          질량 (처음 = 밀도 × 가로 × 세로 ÷ 10000 — 100 × 100 · 밀도 1 = 질량 1 · 밀도는 처음 1)
//   col.push("id", [x, y]);          충격량 (질량 × 속도) — 속도가 충격량 / 질량 만큼 바뀜 (무거우면 덜 움직임)
//   col.setCenter("id", [x, y]);     무게 중심 (콜라이더 가운데 기준 · 돌리기 전 좌표) — 정하면 그 오브젝트의 회전 물리가 켜짐
//                                    · setMassCenter 도 같은 명령
//                                    · 모서리를 맞으면 돌고, 무게 중심이 받침 밖으로 나가면 넘어짐 · [0, 0] = 가운데 (고른 물체)
//   col.setSpin("id", 도);            각속도 (도/초 · 반시계 +) — 회전 물리가 켜진 것만 돎
//   obj.id.Angle                     돌아간 각도 (도 · 반시계 + · 읽기 전용)
//   · 부딪히면 질량의 역수 비율로 밀어 떼고 충격량을 줌 (운동량 보존) — 같은 크기 · 같은 밀도끼리는 예전과 같음 · 묶어둔 것 · 보이지 않는 벽은 질량 무한
//   · 마찰은 두 값의 기하 평균 √(a × b) · 머티리얼을 입히지 않은 콜라이더는 마찰 0 (예전처럼 미끄러짐)
//   · setCenter 를 부르지 않은 콜라이더는 돌지 않습니다 (예전과 같음)
//
// ── 부딪힘 알림 (읽기 전용) ─────────────
//   col.obj.id.isCollided            bit — 지난 프레임에 다른 콜라이더와 부딪혔으면 (눌려 닿아 있는 동안도) 1, 아니면 0
//   col.obj.id.collidedObj           string — 마지막으로 부딪힌 콜라이더(오브젝트) id · 부딪히는 순간 써짐 (아직 없으면 "")
//                                    · 콜라이더가 없으면 0 · "" · 귀속된 파일에서는 col.obj.isCollided = 자기 자신
//                                    · obj.id.isCollided 로 써도 같음 · setLink 로 묶인 것 · 부모 · 자식끼리는 부딪히지 않음
//                                    · 둘 다 멈춰 있는 (묶어둔) 콜라이더끼리는 부딪힘으로 치지 않음
//   예: if [col.obj.ball.isCollided && col.obj.ball.collidedObj == "floor"] { … }
//
// ── 트리거 (충돌 없는 판정 영역) ────────
//   col.setTrigger([x, y], [가로, 세로], "id", hold);
//                                    · [x, y] = 트리거 가운데의 화면 좌표 · id 오브젝트가 있으면 붙음 (그 간격대로 따라감), 없으면 보이지 않는 트리거를 만듦
//                                    · 다른 오브젝트가 경계나 안쪽에 닿으면
//                                      obj.id.IsTrigged = 1 (bit) · obj.id.TriggedId = 닿은 오브젝트 id (string)
//                                    · hold false: 닿아 있는 동안만 1, 떨어지면 0
//                                      hold true: 한 번 닿으면 obj.id.IsTrigged = 0; 으로 풀 때까지 1
//                                    · 닿음 판정은 콜라이더가 있으면 콜라이더, 없으면 오브젝트 크기 기준
//                                    · setColliderVisible(true) 면 노란 점선으로 보임
//
// ── 예 ─────────────────────────────────
//   Use jawbreaker call jaw;
//   Use DisPlayer call dis;
//   Use colliders call col;
//   run{
//       dis.setDisplay();
//       dis.setupObject();
//       dis.setObject([60, 100], "ball", [40, 40], "#4de2b4");
//       col.setVelocity("ball", [120, 60]);   // 1초에 오른쪽 120, 위로 60
//       jaw.wait(2000);
//       col.setVelocity("ball", [0, 0]);      // 멈춤
//   }
//
// · C 변환에서도 같은 물리로 움직입니다 (DisPlayer.jbl 의 C 변환 설명 참고).`;
const COL_SRC_EN = `// colliders — built-in sub-library of DisPlayer (read-only reference)
