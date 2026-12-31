// It depends on Magellan (under DisPlayer): the same file needs Use DisPlayer and Use Magellan.
//
// ── Use ────────────────────────────────
//   Use DisPlayer call dis;
//   Use Magellan call mag;
//   Use soundMaster call sou;
//
// ── Adding sounds ──────────────────────
//   add .wav · .mp3 · .ogg · .m4a to the project with ☰ Open or drag and drop (tap it in the file list to listen)
//   mag.importFile("sfx/jump.wav") save as ("jump");   name the path like an image
//
// ── Speakers ───────────────────────────
//   sou.setSpeaker("name");         make a speaker — every sound comes from a speaker (the same name again keeps it)
//                                   · a speaker is an invisible object (id "spk.name") — read and write spk.name.Position like a camera
//                                   · heard in every scene by default — for one scene only: sou.spk.name.belongtoScene("scene");
//                                   · dis.disableObj("spk.name") = silent at once (no fade) · object names can no longer start with "spk."
//   sou.setVol("speaker", 0 – 255); volume (default 255) · with a fade it changes over that time
//   sou.setFadein("speaker", ms);   sounds grow louder over ms when they start (0 = at once)
//   sou.setFadeout("speaker", ms);  sounds fade over ms when they stop — break · end of play time · end of repeats
//   sou.spk.speaker.belongto("object");
//                                   tie the speaker to an object — it moves there and becomes its child (follows it) · spatial sound ("" = untie)
//   sou.spk.speaker.belongtoScene("scene");
//                                   tie the speaker to a scene — heard only while in that scene, silent elsewhere ("*" = every scene · needs can.setUpScene)
//                                   · quieter the farther it is from the screen (camera) center · panned left/right
//                                   · silent at once (no fade) while the object is missing, disabled or not in the scene · audible again when it's back
//
// ── Playing ────────────────────────────
//   sou.playSfx("speaker", "sound", ms);
//                                   play the sound once — for at most ms milliseconds (shorter sounds play to the end · 0 = to the end)
//                                   · doesn't wait · one speaker can play several sounds at once
//   sou.repeatingPlay("speaker", "sound", count);
//                                   repeat — count 0 = forever (stop with break)
//   sou.repeatPart("speaker", "sound", start, end);
//                                   loop only the start ~ end part (milliseconds) forever — begins at the start point · stop it with break
//                                   · a negative end means to the end of the sound (e.g. loop the song after its intro: sou.repeatPart("bgm", "song", 8000, -1);)
//                                   · fade-in · volume · spatial sound work like other playback · sou.repatPart is the same command
//   sou.break("speaker");           stop every sound on that speaker (follows the fade-out)
//   sou.break("speaker", true);     ignore the fade-out and stop at once (false = follow the fade-out)
//
// ── Example ────────────────────────────
//   run{
//       dis.setDisplay();
//       dis.setupObject();
//       dis.setObject([300, 0], "bird", [30, 30], "#ffd166");
//       mag.importFile("sfx/chirp.ogg") save as ("chirp");
//       sou.setSpeaker("birdSpk");
//       sou.setFadein("birdSpk", 300);
//       sou.setFadeout("birdSpk", 500);
//       sou.spk.birdSpk.belongto("bird");          // heard from the right
//       sou.repeatingPlay("birdSpk", "chirp", 0);
//       jaw.wait(3000);
//       sou.break("birdSpk");                       // fades out over 0.5 s
//   }
//
// · If the browser blocks sound, tap the display once and run again.
// · Stopping (■) or running again stops every sound.
// · C conversion: plays the sound files at the same paths with SDL2_mixer (build with -lSDL2_mixer).
//   In C, volume changes apply at once without a fade.`;
const CAM_SRC = `// SeongBin — Canvas 의 하위 내장 라이브러리 · 카메라 (읽기 전용 설명서)
// Canvas(DisPlayer 하위)에 종속됩니다: 같은 파일에 Use DisPlayer 와 Use Canvas 가 있어야 합니다.
// obJector (3D) 와는 쓸 수 없습니다 — 3D 카메라는 YunMint.
//
// ── 사용 ───────────────────────────────
//   Use DisPlayer call dis;
//   Use Canvas call can;
//   Use SeongBin call seo;
//
// ── 명령어 ─────────────────────────────
//   seo.setUpCam();                 카메라 기능 켜기 — 기본 카메라 cam.default 가 생김
//                                   · cam.default: 장면에 들어갈 때마다 새로 (가운데 [0, 0] · 배율 1 · 따라가기 없음) · 모든 장면에 있음
//   seo.setCam("이름");             카메라 만들기 — 보이지 않는 오브젝트 (id 는 "cam.이름")
//                                   · 만든 장면에 있음 (can.obj.setExistableScene 으로 다른 장면에도) · 비활성화할 수 없음
//                                   · 장면의 메인 카메라는 기본으로 cam.default — 메인 카메라의 위치가 화면 가운데
//                                   · 이제 오브젝트 이름은 "cam." 으로 시작할 수 없음 (스피커의 "spk." 도)
//   seo.setMainCamas("이름");       지금 장면의 메인 카메라를 바꿈 (여러 카메라 · "default" = cam.default)
//   seo.cam.이름.setZoom(배율);     배율 (1 = 그대로 · 2 = 두 배로 크게 보임 · 0 보다 커야 함)
//   seo.cam.이름.moveCamto([x, y]) for ms;
//                                   ms 동안 카메라를 [x, y] 로 옮김 (끝날 때까지 기다림 · for 가 없으면 바로) · 따라가기는 풀림
//   seo.cam.이름.follow("id");      오브젝트를 따라감 — 매 프레임 그 오브젝트가 화면 가운데 (카메라는 따라갈 수 없음)
//   seo.cam.이름.followOut();       따라가기 그만
//
// ── 카메라 = 오브젝트 ──────────────────
//   cam.이름.Position · cam.이름.Xpos · cam.이름.Ypos …   obj.id 와 같이 읽고 바꿈 (cam.main.Xpos = 100;)
//   dis.setObjPos("cam.main", [0, 0]);  · dis.setLink("cam.main", "hud");   명령의 id 에도 "cam.이름"
//   · 카메라에 묶거나(setLink) 자식으로 붙인 오브젝트는 카메라와 같이 움직임 → 화면에 붙어 있는 HUD
//   · 카메라가 있으면 can.MouseX · can.MouseY · isMouseTouched · 버튼 · bindInput 은 세계 좌표 (카메라 기준)
//
// ── 예 ─────────────────────────────────
//   run{
//       dis.setDisplay();
//       dis.setupObject();
//       seo.setUpCam();
//       seo.setCam("main");
//       dis.setObject([0, 0], "player", [40, 40], "#4de2b4");
//       seo.cam.main.follow("player");
//       seo.cam.main.setZoom(1.5);
//       loop{ if [jaw.isKeyInput("right")]{ obj.player.Xpos = obj.player.Xpos + 4; } dis.waitF(1); }
//   }
//
// · C 변환: 같은 카메라 위치 · 배율로 그림 (글자도 배율만큼).`;
const CAM_SRC_EN = `// SeongBin — built-in sub-library of Canvas · cameras (read-only reference)
// It depends on Canvas (under DisPlayer): the same file needs Use DisPlayer and Use Canvas.
// Cannot be used with obJector (3D) — the 3D camera is YunMint.
//
// ── Use ────────────────────────────────
//   Use DisPlayer call dis;
//   Use Canvas call can;
//   Use SeongBin call seo;
//
// ── Commands ───────────────────────────
//   seo.setUpCam();                 turn cameras on — the default camera cam.default appears
//                                   · cam.default: fresh each time a scene is entered (center [0, 0] · zoom 1 · not following) · exists in every scene
//   seo.setCam("name");             make a camera — an invisible object (its id is "cam.name")
//                                   · it exists in the scene it was made in (add more with can.obj.setExistableScene) · can't be disabled
//                                   · each scene's main camera is cam.default by default — the main camera's position is the screen center
//                                   · object names can no longer start with "cam." (nor "spk." for speakers)
//   seo.setMainCamas("name");       change the current scene's main camera (several cameras · "default" = cam.default)
//   seo.cam.name.setZoom(factor);   zoom (1 = as is · 2 = twice as large · must be more than 0)
//   seo.cam.name.moveCamto([x, y]) for ms;
//                                   move the camera to [x, y] over ms (waits until done · without for it jumps) · stops following
//   seo.cam.name.follow("id");      follow an object — it stays at the screen center every frame (not another camera)
//   seo.cam.name.followOut();       stop following
//
// ── Cameras are objects ────────────────
//   cam.name.Position · cam.name.Xpos · cam.name.Ypos …   read and write like obj.id (cam.main.Xpos = 100;)
//   dis.setObjPos("cam.main", [0, 0]);  · dis.setLink("cam.main", "hud");   "cam.name" works as a command id too
//   · objects tied (setLink) or parented to a camera move with it → a HUD that stays on screen
//   · with a camera, can.MouseX · can.MouseY · isMouseTouched · buttons · bindInput use world coordinates
//
// ── Example ────────────────────────────
//   run{
//       dis.setDisplay();
//       dis.setupObject();
//       seo.setUpCam();
//       seo.setCam("main");
//       dis.setObject([0, 0], "player", [40, 40], "#4de2b4");
//       seo.cam.main.follow("player");
//       seo.cam.main.setZoom(1.5);
//       loop{ if [jaw.isKeyInput("right")]{ obj.player.Xpos = obj.player.Xpos + 4; } dis.waitF(1); }
//   }
//
// · C conversion: draws with the same camera position and zoom (text scales too).`;
const MAG_SRC = `// Magellan — DisPlayer 의 하위 내장 라이브러리 · 이미지 · 텍스쳐 (읽기 전용 설명서)
// DisPlayer 에 종속됩니다: 같은 파일에 Use DisPlayer 가 있어야 합니다.
//
// ── 사용 ───────────────────────────────
//   Use DisPlayer call dis;
//   Use Magellan call mag;
//
// ── 이미지 넣기 ────────────────────────
//   ☰ 불러오기 · 끌어다 놓기로 .png · .jpg · .gif · .webp · .bmp 를 프로젝트에 넣음
//   (소리 .wav · .mp3 · .ogg · .m4a 도 같은 방법으로 넣고 importFile 로 이름을 붙여 soundMaster 에서 씀)
//   (글꼴 .ttf 도 importFile 로 이름을 붙여 dis.setFont("이름") 에서 씀)
//   (zip 으로 내보내면 이미지도 같이 들어감 · 파일 목록에서 누르면 미리보기)
//
// ── 명령어 ─────────────────────────────
//   mag.importFolder("경로");
//                                그 폴더(하위 폴더 포함) 안의 이미지 · 소리 · 글꼴 · 타일맵에 모두 이름을 붙임
//                                · 이름 = 확장자를 뺀 파일 이름 (assets/sounds/choose.mp3 → "choose")
//                                · 이름이 겹치면 오류 (그 파일만 importFile 로 따로) · "" = 프로젝트 전체 · 경로는 따옴표 안의 상수
//   mag.importFile("경로") save as ("id");
//                                경로에 짧은 이름(id)을 붙임 — 파일을 복사하거나 따로 저장하지 않고, 이후 id 가 곧 그 경로
//                                · 이름은 프로그램 전체(모든 파일)가 같이 씀 · 같은 id 로 다시 하면 다른 경로를 가리킴
//                                · 경로는 따옴표 안의 상수 (프로젝트 최상위 기준, ./ ../ 는 현재 파일 기준)
//                                · 기다리지 않고 바로 다음 줄 (그림은 파일이 다 읽히면 나타남)
//   mag.setObjTexture("id", "이미지 이름", [x1, y1], [x2, y2]);
//                                오브젝트에 이미지의 [x1, y1] ~ [x2, y2] 부분을 입힘 (이미지 픽셀 · 왼쪽 위가 [0, 0])
//                                · 오브젝트 색은 #ffffff 로 바뀜 — 색을 바꾸면 색 효과 (곱하기)
//                                  (dis.setObjColor("id", "#ff8080"); 붉게 · for ms 로 서서히도 됨)
//                                · 원은 사각형 이미지에서 네 모서리가 잘려나간 모양으로 입혀짐
//                                · 다각형 (dis.setObjPlg) — 꼭짓점 4개: 이미지를 그 모양으로 찌그러뜨려 입힘 (1번째 꼭짓점 = 이미지 왼쪽 위 · 2번째 = 오른쪽 위 · 3번째 = 오른쪽 아래 · 4번째 = 왼쪽 아래)
//                                  볼록하면 원근 (비스듬히 본 평면 = 3D 면처럼) · 오목하면 고르게 휨 · 꼭짓점을 매 프레임 다시 정해도 텍스쳐는 그대로
//                                  꼭짓점 3개: 꼭짓점을 감싸는 사각형에 이미지를 펴고 삼각형 모양으로 자름 (임시)
//                                · x2 < x1 이면 좌우 반전 · y2 < y1 이면 위아래 반전
//                                · 투명도 · 레이어 · 크기 · 태그("<태그>") 모두 그대로 · 이미지 이름을 "" 로 하면 텍스쳐를 벗김
//                                · 스프라이트 시트: 같은 이미지에서 칸만 바꿔 애니메이션 (아래 텍스쳐 · 애니메이션이 더 편함)
//
// ── 텍스쳐 ─────────────────────────────
//   mag.setasTexture("이미지 이름", [x1, y1], [x2, y2]) save as ("텍스쳐 id");
//                                이미지의 [x1, y1] ~ [x2, y2] 사각형을 텍스쳐로 만들고 id 를 붙임 (반전 · 범위 규칙은 setObjTexture 와 같음)
//                                · id 는 프로그램 전체가 같이 씀 · 같은 id 로 다시 하면 바뀜
//   mag.wearTexture("오브젝트 id", "텍스쳐 id");
//                                오브젝트에 텍스쳐 입히기 · "" = 벗기기 · "<태그>" 가능
//                                · 처음 입힐 때 색이 #ffffff 로 (색을 바꾸면 색 효과) · 재생 중인 애니메이션은 멈춤
//   mag.rotateTexture("오브젝트 id", 각도);
//                                텍스쳐만 지금 각도에서 그 각도(도)만큼 더 돌림 — 시계 반대 방향 + · 음수 = 시계 방향 · 바로 (서서히는 없음)
//                                · 오브젝트 · 모양 · 마우스 판정은 그대로 · 칸 밖으로 나간 모서리는 잘리고 빈 곳은 투명 · 90 의 배수면 그대로 돌아감
//                                · 사각형 · 원 · 다각형 모두 · 텍스쳐를 바꿔 입어도 각도는 남음 (반대 각도로 되돌림) · "<태그>" 가능
//                                · 각도가 바뀔 때마다 그 칸을 다시 그려 두므로 큰 그림을 매 프레임 돌리면 느릴 수 있음
//
// ── 애니메이션 ─────────────────────────
//   mag.setasAnime(["텍스쳐 id", …], ms, "애니 id");
//                                텍스쳐들을 순서대로 ms 간격으로 보여 주는 애니메이션 (리스트 변수도 됨)
//   mag.obj.id.applyAnime("애니 id");          애니메이션 재생 (1 배속 · 한 번)
//   mag.obj.id.runAnime("애니 id", 배속);       그 배속으로 재생 (2.0 = 두 배 빠르게 · 0.5 = 절반)
//                                · 한 번 재생하고 마지막 프레임에서 멈춤 · 기다리지 않고 바로 다음 줄
//                                · 재생 중에 다시 부르면 (다른 애니든 같은 애니든) 지금 것이 끝난 뒤 바뀜 — 마지막에 부른 것 하나
//                                  (걷는 동안 매 프레임 runAnime("walk", 1.0) 을 부르면 끊김 없이 이어서 반복)
//   mag.obj.id.breakAnime();                  애니메이션 정지 — 정지한 프레임의 텍스쳐 그대로 · 기다리던 다음 애니도 취소
//   mag.obj.id.animeFrame                     int — 지금 보이는 애니메이션 프레임 (1 부터) · 재생 중이 아니면 -1
//                                · 귀속된 파일에서는 mag.obj.runAnime("walk", 1.0); · mag.obj.animeFrame = 자기 자신
//                                · 글자 · 보이지 않는 오브젝트에는 쓸 수 없음
//
// ── 예 ─────────────────────────────────
//   Use jawbreaker call jaw;
//   Use DisPlayer call dis;
//   Use Magellan call mag;
//   run{
//       dis.setDisplay();
//       dis.setupObject();
//       mag.importFile("img/hero.png") save as ("hero");
//       dis.setObject([0, 0], "player", [96, 96], "#fff");
//       mag.setasTexture("hero", [0, 0], [32, 32]) save as ("w1");     // 32 × 32 칸 4개
//       mag.setasTexture("hero", [32, 0], [64, 32]) save as ("w2");
//       mag.setasTexture("hero", [64, 0], [96, 32]) save as ("w3");
//       mag.setasTexture("hero", [96, 0], [128, 32]) save as ("w4");
//       mag.wearTexture("player", "w1");
//       mag.setasAnime(["w1", "w2", "w3", "w4"], 120, "walk");
//       loop{   // 누르는 동안 걷기 반복 · 떼면 멈춤
//           if [jaw.isKeyInput("right")]{ mag.obj.player.runAnime("walk", 1.5); }
//           else{ mag.obj.player.breakAnime(); }
//           dis.waitF(1);
//       }
//   }
//
// · C 변환: 이름이 가리키는 경로의 이미지 파일을 SDL2_image 로 처음 쓸 때 읽습니다 (프로젝트 폴더에서 실행).`;
const MAG_SRC_EN = `// Magellan — built-in sub-library of DisPlayer · images · textures (read-only reference)
// It depends on DisPlayer: the same file needs Use DisPlayer.
//
// ── Use ────────────────────────────────
//   Use DisPlayer call dis;
//   Use Magellan call mag;
//
// ── Adding images ──────────────────────
//   ☰ Open or drag and drop .png · .jpg · .gif · .webp · .bmp files into the project
//   (zip export includes them · tap one in the file list to preview it)
//
// ── Commands ───────────────────────────
//   mag.importFolder("path");
//                                name every image · sound · font · tilemap in that folder (subfolders too)
//                                · name = the file name without its extension (assets/sounds/choose.mp3 → "choose")
//                                · clashing names are an error (name those with importFile) · "" = the whole project · the path is a quoted constant
//   mag.importFile("path") save as ("id");
//                                gives the path a short name (id) — nothing is copied or stored; from then on the id means that path
//                                · the name is shared by the whole program (every file) · the same id again points it at another path
//                                · the path is a quoted constant (from the project root; ./ ../ from the current file)
//                                · doesn't wait (the picture appears once the file has loaded)
//   mag.setObjTexture("id", "image name", [x1, y1], [x2, y2]);
//                                puts the [x1, y1] ~ [x2, y2] part of the image on the object (image pixels · top-left is [0, 0])
//                                · the object's color becomes #ffffff — changing the color tints it (multiply)
//                                  (dis.setObjColor("id", "#ff8080"); for red · gradually with for ms too)
//                                · circles map the rectangle with its four corners cut off
//                                · polygons (dis.setObjPlg) — 4 corners: the image is warped to that shape (1st corner = image top-left · 2nd = top-right · 3rd = bottom-right · 4th = bottom-left)
//                                  convex = perspective (a plane seen at an angle, like a 3D face) · concave = an even bend · re-setting the corners every frame keeps the texture
//                                  3 corners: the image is spread over the box around the corners and cut to the triangle (for now)
//                                · x2 < x1 flips left-right · y2 < y1 flips upside down
//                                · opacity · layers · size · tags ("<tag>") all still work · image name "" removes the texture
//                                · sprite sheets: animate by changing the cell on the same image (textures · animations below are easier)
//
// ── Textures ───────────────────────────
//   mag.setasTexture("image name", [x1, y1], [x2, y2]) save as ("texture id");
//                                make the [x1, y1] ~ [x2, y2] rectangle of an image a texture with an id (flip · range rules as setObjTexture)
//                                · ids are shared by the whole program · the same id again replaces it
//   mag.wearTexture("object id", "texture id");
//                                put a texture on an object · "" = remove · "<tag>" works
//                                · the first texture turns the color #ffffff (change it to tint) · a playing animation stops
//   mag.rotateTexture("object id", angle);
//                                rotate only the texture by that angle (degrees) more — counterclockwise + · negative = clockwise · immediate (no easing)
//                                · the object · its shape · mouse tests stay · corners that leave the box are cut and empty corners are transparent · multiples of 90 rotate cleanly
//                                · rectangles · circles · polygons · the angle stays when another texture is worn (undo with the opposite angle) · "<tag>" works
//                                · the region is redrawn whenever the angle changes, so spinning a big image every frame can be slow
//
// ── Animations ─────────────────────────
//   mag.setasAnime(["texture id", …], ms, "anime id");
//                                an animation showing the textures in order, ms apart (a list variable works too)
//   mag.obj.id.applyAnime("anime id");        play an animation (1× · once)
//   mag.obj.id.runAnime("anime id", speed);   play it at that speed (2.0 = twice as fast · 0.5 = half)
//                                · plays once and stops on the last frame · doesn't wait (the next line runs at once)
//                                · calling again while one plays (another or the same) switches after the current one ends — the last call wins
//                                  (calling runAnime("walk", 1.0) every frame while walking repeats it seamlessly)
//   mag.obj.id.breakAnime();                  stop the animation — keeps the texture of the frame it stopped on · cancels the waiting next one
//   mag.obj.id.animeFrame                     int — the animation frame now shown (from 1) · -1 when not playing
//                                · in a bound file mag.obj.runAnime("walk", 1.0); · mag.obj.animeFrame = the object itself
//                                · not for text · invisible objects
//
// ── Example ────────────────────────────
//   Use jawbreaker call jaw;
//   Use DisPlayer call dis;
//   Use Magellan call mag;
//   run{
//       dis.setDisplay();
//       dis.setupObject();
//       mag.importFile("img/hero.png") save as ("hero");
//       dis.setObject([0, 0], "player", [96, 96], "#fff");
//       mag.setasTexture("hero", [0, 0], [32, 32]) save as ("w1");     // four 32 × 32 cells
//       mag.setasTexture("hero", [32, 0], [64, 32]) save as ("w2");
//       mag.setasTexture("hero", [64, 0], [96, 32]) save as ("w3");
//       mag.setasTexture("hero", [96, 0], [128, 32]) save as ("w4");
//       mag.wearTexture("player", "w1");
//       mag.setasAnime(["w1", "w2", "w3", "w4"], 120, "walk");
//       loop{   // walk while held · stop when released
//           if [jaw.isKeyInput("right")]{ mag.obj.player.runAnime("walk", 1.5); }
//           else{ mag.obj.player.breakAnime(); }
//           dis.waitF(1);
//       }
//   }
//
// · C conversion: reads the image at the named path with SDL2_image the first time it is used (run it from the project folder).`;
const CAN_SRC = `// Canvas — DisPlayer 의 하위 내장 라이브러리 · 입력 · 장면 (읽기 전용 설명서)
// DisPlayer 에 종속됩니다: 같은 파일에 Use DisPlayer 가 있어야 합니다.
//
// ── 사용 ───────────────────────────────
//   Use DisPlayer call dis;
//   Use Canvas call can;
//
// ── 값 (읽기 전용, 별칭에 따라 이름이 바뀜) ──
//   can.ScreenClicked            화면(디스플레이)을 누르고 있으면 1, 아니면 0  (bit)
//                                · 마우스 · 터치 · 펜 모두 · 위쪽 ✕ 막대는 제외
//                                · 아주 짧게 톡 눌러도 최소 1 프레임은 1 (프레임마다 확인하면 놓치지 않음)
//                                · 화면이 닫혀 있으면 0
//   can.ScreenRightClicked       오른쪽 단추로 화면을 누르고 있으면 1, 아니면 0  (bit) — 우클릭 · 규칙은 ScreenClicked 와 같음
//                                · 서로 섞이지 않음 (왼쪽은 ScreenClicked 만 1) · 위치는 can.MouseX · MouseY · 터치 화면에는 우클릭이 없어 늘 0
//   can.MouseX · can.MouseY      마우스(터치) 위치 (float) — 오브젝트와 같은 좌표
//                                · (0, 0) = 화면 가운데 · 오른쪽 · 위쪽이 +
//                                · 마우스는 누르지 않고 움직여도 바뀜 · 터치는 누른 곳 / 끌고 있는 곳
//   can.Wheel                    마우스 휠 · 터치패드 누적값 (float) — 휠 한 칸 위 = +1 · 아래 = -1 (터치패드는 소수)
//                                · 터치패드 두 손가락 오므림 · 벌림도 여기에 (벌림 = + · 1.25 배쯤 = 1 칸) · 확대 · 축소는 지난 프레임과의 차이로
//   can.TouchCount               화면에 닿은 손가락 수 (int · 마우스는 세지 않음)
//   can.Touch1X · can.Touch1Y    첫째 손가락 위치 (float · 닿은 차례) · can.Touch2X · can.Touch2Y = 둘째 — 없으면 0
//                                · 두 손가락 사이 거리로 오므림 · 벌림 확대를 만듦 (예: examples/chip 의 lib/pinchzoom.jbl)
//   can.setUi("id");             오브젝트를 카메라에 고정 (UI) — 이후 위치는 화면 좌표 ([0, 0] = 화면 가운데 · 위쪽 +)
//                                · 카메라가 움직이거나 배율이 바뀌어도 그 자리 · 그 크기 · 세계 오브젝트보다 위에 그림 (UI 끼리는 레이어 순서)
//                                · 버튼 · isMouseTouched 도 화면 좌표로 맞음 · 콜라이더 · 트리거와는 부딪히지 않음 · 그리기 반경(setRenderLimit)과 상관없음
//                                · 자식(과 그 자식)도 같이 UI · 나중에 UI 의 자식이 된 오브젝트도 UI
//                                · "<태그>" 가능 · 예: HP 막대 · 대사 상자 · 메뉴
//   can.setasButton("id");       오브젝트를 버튼으로 만듦 ("<태그>" · "" (자기 자신) 가능)
//   can.obj.id.IsButtonClicked   그 버튼 위에서 눌렀다가 그 위에서 떼면 1  (bit)
//                                · 한 번의 클릭은 한 번만 1 (읽으면 0 으로 돌아감) — 반복문에서 프레임마다 확인
//                                · 버튼으로 만들기 전의 클릭 · 0.5초 넘게 지난 클릭은 세지 않음
//                                · 꺼져 있거나 지금 장면에 없는 버튼은 0 · 버튼이 아닌 오브젝트에 쓰면 오류
//                                · 귀속된 파일에서는 can.obj.IsButtonClicked = 자기 자신
//                                · 예: can.setasButton("start");  loop{ if [can.obj.start.IsButtonClicked]{ print("시작"); } dis.waitF(1); }
//   can.obj.id.IsButtonPushed    그 버튼을 누르고 있는 동안 1 (bit) — 손가락 · 마우스가 버튼 위에서 눌린 채 (여러 손가락 가능)
//                                · 아주 짧게 눌러도 최소 1 프레임은 1 · 예: 누르는 동안 달리기  loop{ if [can.obj.run.IsButtonPushed]{ … } dis.waitF(1); }
//   can.obj.id.IsButtonRelease   그 버튼에서 누른 것을 뗀 순간 1 (bit) — 어디서 떼든 · 한 번만 (읽으면 0) · 0.5초 넘게 지난 것은 세지 않음
//                                · IsButtonReleased 로 써도 같음 · 귀속된 파일에서는 can.obj.IsButtonPushed 처럼 id 없이 = 자기 자신
//   can.obj.id.IsButtonRightClicked · IsButtonRightPushed · IsButtonRightRelease
//                                위의 셋을 오른쪽 단추로 — 우클릭했다 떼면 1 · 오른쪽 단추로 누르고 있는 동안 1 · 뗀 순간 1  (bit)
//                                · 예: can.setasButton("slot");  loop{ if [can.obj.slot.IsButtonRightClicked]{ print("메뉴"); } dis.waitF(1); }
//   can.bindInput("버튼 id") to ("키");
//                                그 버튼을 누르고 있는 동안 그 키를 누른 것으로 — jaw.isKeyInput("키") 가 1
//                                · 버튼이 아니면 버튼으로 만듦 · 버튼 하나에 키 하나 (다시 쓰면 바뀜 · to ("") = 풀기)
//                                · 여러 손가락으로 여러 버튼을 동시에 누를 수 있음 (화면 조이패드)
//                                · 짧게 톡 눌러도 최소 1 프레임은 1 · 꺼져 있거나 지금 장면에 없는 버튼은 안 눌림
//                                · 예: can.bindInput("btnLeft") to ("left");  can.bindInput("btnJump") to ("space");
//   (키 입력 jaw.isKeyInput 은 jawbreaker 라이브러리로 옮겼습니다)
//                                · 화면 밖으로 나가면 마지막 위치 그대로 · 처음은 (0, 0)
//   can.obj.id.isMouseTouched    마우스(터치)가 그 오브젝트 위에 있으면 1 (bit)
//                                · 사각형 · 글자는 상자 안, 원은 원(타원) 안 · 겹친 오브젝트는 모두 1
//                                · 터치는 누르고 있는 동안만 · 화면 밖이면 0 · 투명도·레이어와 상관없음
//                                · 오브젝트를 누른 것: [can.obj.id.isMouseTouched && can.ScreenClicked]
//                                · 귀속된 파일에서는 can.obj.isMouseTouched = 자기 자신
//
// ── 입력칸 (글자 입력 받기) ─────────────
//   can.setInputBox([x, y], [w, h], "id", "안내 글", #색);   화면 (UI) 에 글자 입력칸을 만듦 — 가운데 [x, y] · 크기 [w, h] · 칸 배경색
//                                · 칸을 누르면 고름 (깜박이는 커서) · 빈 곳을 누르거나 Esc = 풂 · Tab = 다음 칸 (만든 순서 · Shift+Tab 앞 칸)
//                                · ← → Home End · 누른 곳에 커서 · Shift+화살표 / 끌기 = 고르기 · Ctrl+A · C · X · V · 한글 입력기 (조합 중 글자는 밑줄)
//                                · 비어 있고 고르지 않았을 때 "안내 글" 을 흐리게 · 길면 커서 쪽으로 밀림
//                                · 고른 동안 jaw.isKeyInput 은 글자 · 화살표 · Enter · Tab · Esc 키에 0 (게임이 같이 움직이지 않게)
//                                · 글자 크기 · 색 = dis.setText([x, y], "", "id", 크기, 테두리, 색); (안 정하면 칸 높이에 맞춤 · 배경에 맞춰 검정/흰색)
//                                · 투명도 · 색 · 레이어 · 지우기 = 다른 오브젝트처럼 (setObjAlpha · setObjColor · setObjLayer · removeObj)
//   can.setInputMode("id", "text");   "text" (기본) · "number" (숫자 · - · . 만) · "password" (● 로 보임 · 복사 안 됨) · "multi" (여러 줄 · Enter = 줄바꿈 · Ctrl+Enter = 끝)
//   can.setInputMax("id", n);    글자 수 최대 (한글 한 글자 = 1 · 0 = 없음)
//   can.setInputText("id", "글"); 내용을 바꿈 ("" = 비움)
//   can.focusInput("id");        그 칸을 고름 (커서는 끝) · can.focusInput(""); = 풂
//   can.input.id.text            칸의 글자 (string · 조합 중인 글자는 빠짐)
//   can.input.id.done            Enter 를 누르면 1 (bit) — 읽으면 0 으로 돌아감 · 예: if [can.input.name.done]{ print(can.input.name.text); }
//   can.FocusedInput             지금 고른 칸 id (string · 없으면 "")
//                                · HTML · APK: 숨은 입력칸을 그 자리에 옮겨 기기 입력기 · 화면 키보드를 씀 (number = 숫자 키보드)
//
// ── 장면 (scene) ───────────────────────
//   can.setUpScene();            장면 기능을 켬 (장면 명령보다 먼저!) — 지금 화면이 첫 장면 (이름 없음)
//                                · 이미 있는 오브젝트는 모두 첫 장면에 속함
//   can.nameScene("이름");       지금 장면에 이름 붙이기
//   can.setScene("이름");        새 장면 만들기 (이동은 하지 않음)
//   can.sendtoScene("이름");     그 장면으로 이동
//                                · 그 장면에 있을 수 있는 오브젝트만 보이고 · 움직이고 · 충돌 · 트리거 · 마우스 판정
//                                · 나머지는 지워지지 않고 쉬다가 그 장면으로 돌아오면 그대로 다시 나타남
//   can.popupScene("이름");      지금 장면을 통째로 멈춰 두고 그 장면을 엶 (메뉴 · 대화창 · 일시정지 화면 등)
//                                · 멈추는 것: 지금 장면의 장면 코드 · 오브젝트 · 귀속 코드 · 움직임 · 애니메이션 · wait 남은 시간
//                                · 이 줄을 부른 코드는 팝업이 닫힐 때까지 기다렸다가 다음 줄로
//                                · 팝업 장면의 코드(BelongScene)는 열 때마다 처음부터 · 팝업 위에 또 팝업도 됨
//                                · 팝업이 열린 채 sendtoScene 하면 팝업과 멈춘 장면은 버림 · C 변환은 아직 지원하지 않음
//   can.closeScene();            팝업 장면을 닫음 → 멈춰 둔 장면이 멈춘 그 상태에서 다시 시작 (카메라도 그대로)
//   can.obj.setExistableScene("장면", "id");
//                                오브젝트가 있을 수 있는 장면 추가 (여러 번 쓰면 여러 장면 · "*" = 모든 장면)
//                                · 새로 만든 오브젝트는 기본으로 만든 장면에만 있음 · id 에 "<태그>" · "" (자기 자신) 가능
//   can.SceneName                지금 장면 이름 (string · 이름이 없으면 "")
//   can.BelongScene("장면");     run{ } 바로 안 — dis.BelongObj 처럼 이 파일 전체를 그 장면에 귀속
//                                그 장면에 들어오면 이 파일의 run{ } 실행 · 나가면 멈춤 (다시 오면 처음부터)
//   · 오브젝트에 귀속된 코드는 그 오브젝트가 지금 장면에 없거나 꺼져 있으면 쉬었다가 이어서 실행
//   · 예)  can.setUpScene(); can.nameScene("title"); can.setScene("game");
//          dis.setObject([0, 0], "hud", [100, 20], "#fff"); can.obj.setExistableScene("*", "hud");
//          if [can.ScreenClicked]{ can.sendtoScene("game"); }
//
// ── 예 ─────────────────────────────────
//   Use DisPlayer call dis;
//   Use Canvas call can;
//   run{
//       dis.setDisplay();
//       dis.setupObject();
//       dis.setObject([0, 0], "box", [80, 80], "#5c68ff");
//       loop{
//           obj.box.Position = [can.MouseX, can.MouseY];   // 마우스를 따라다님
//           if [can.ScreenClicked]{ obj.box.Color = "#ffd166"; }
//           else{ obj.box.Color = "#5c68ff"; }
//           dis.waitF(1);
//       }
//   }`;
const CAN_SRC_EN = `// Canvas — built-in sub-library of DisPlayer · input · scenes (read-only reference)
// It depends on DisPlayer: the same file needs Use DisPlayer.
//
// ── Use ────────────────────────────────
//   Use DisPlayer call dis;
//   Use Canvas call can;
//
// ── Values (read-only; names follow your alias) ──
//   can.ScreenClicked            1 while the screen (display) is pressed, otherwise 0  (bit)
//                                · mouse · touch · pen · not the ✕ bar at the top
//                                · even a quick tap stays 1 for at least 1 frame (checking every frame won't miss it)
//                                · 0 while the display is closed
//   can.ScreenRightClicked       1 while the screen is pressed with the right mouse button, otherwise 0  (bit) — right click · same rules as ScreenClicked
//                                · the two never mix (the left button only sets ScreenClicked) · position: can.MouseX · MouseY · always 0 on touch screens
//   can.MouseX · can.MouseY      mouse (touch) position (float) — same coordinates as objects
//   can.Wheel                    mouse wheel · touchpad running total (float) — one notch up = +1 · down = -1 (touchpads give fractions)
//                                · touchpad two-finger pinch counts too (spread = + · about 1.25× = 1 notch) · zoom with the change since the last frame
//   can.TouchCount               number of fingers on the screen (int · the mouse is not counted)
//   can.Touch1X · can.Touch1Y    first finger position (float · in touch order) · can.Touch2X · can.Touch2Y = second — 0 if none
//                                · pinch zoom = the distance between two fingers (e.g. lib/pinchzoom.jbl in examples/chip)
//   can.setUi("id");             fix the object to the camera (UI) — from then on its position is a screen coordinate ([0, 0] = screen center · up +)
//                                · it stays put at the same size whatever the camera does · drawn above world objects (UI among itself by layer)
//                                · buttons · isMouseTouched use screen coordinates · it never hits colliders · triggers · setRenderLimit doesn't apply
//                                · its children (and theirs) become UI too · an object later made a child of a UI object becomes UI as well
//                                · "<tag>" works · e.g. HP bars · dialog boxes · menus
//   can.setasButton("id");       makes the object a button ("<tag>" · "" (itself) work)
//   can.obj.id.IsButtonClicked   1 when the button was pressed and released on it  (bit)
//                                · one click is 1 only once (reading it resets it) — check it every frame in a loop
//                                · clicks from before it became a button · clicks older than 0.5 s don't count
//                                · 0 while the button is disabled or not in the current scene · an error on non-buttons
//                                · in a bound file, can.obj.IsButtonClicked = itself
//                                · e.g. can.setasButton("start");  loop{ if [can.obj.start.IsButtonClicked]{ print("start"); } dis.waitF(1); }
//   can.obj.id.IsButtonPushed    1 while the button is held (bit) — a finger · mouse pressed down over it (several fingers work)
//                                · even a very short press is 1 for at least 1 frame · e.g. run while held  loop{ if [can.obj.run.IsButtonPushed]{ … } dis.waitF(1); }
//   can.obj.id.IsButtonRelease   1 the moment a press on the button is let go (bit) — released anywhere · once (reading resets it) · older than 0.5 s doesn't count
//                                · IsButtonReleased works too · in a bound file, can.obj.IsButtonPushed without an id = itself
//   can.obj.id.IsButtonRightClicked · IsButtonRightPushed · IsButtonRightRelease
//                                the three above with the right mouse button — right-clicked · held · let go  (bit)
//                                · e.g. can.setasButton("slot");  loop{ if [can.obj.slot.IsButtonRightClicked]{ print("menu"); } dis.waitF(1); }
//   can.bindInput("button id") to ("key");
//                                while that button is held, the key counts as pressed — jaw.isKeyInput("key") is 1
//                                · makes it a button if it isn't one · one key per button (calling again replaces it · to ("") unbinds)
//                                · several fingers can hold several buttons at once (an on-screen joypad)
//                                · a quick tap stays 1 for at least 1 frame · disabled buttons or ones not in the current scene don't press
//                                · e.g. can.bindInput("btnLeft") to ("left");  can.bindInput("btnJump") to ("space");
//   (key input, jaw.isKeyInput, moved to the jawbreaker library)
//                                · (0, 0) = center of the screen · right and up are +
//                                · the mouse updates while hovering too · touch = where you press / drag
//                                · keeps the last position when the pointer leaves · starts at (0, 0)
//   can.obj.id.isMouseTouched    1 while the mouse (touch) is over that object (bit)
//                                · rectangles · text use their box, circles the circle (ellipse) · overlapping objects are all 1
//                                · touch counts only while pressing · 0 off screen · ignores opacity and layers
//                                · pressing the object: [can.obj.id.isMouseTouched && can.ScreenClicked]
//                                · in a bound file, can.obj.isMouseTouched = the object itself
//
// ── Input boxes (receiving typed text) ─────────────
//   can.setInputBox([x, y], [w, h], "id", "placeholder", #color);   a text input box on the screen (UI) — centre [x, y] · size [w, h] · box background colour
//                                · click the box to focus it (blinking caret) · click an empty spot or Esc = unfocus · Tab = next box (creation order · Shift+Tab previous)
//                                · ← → Home End · click places the caret · Shift+arrows / drag = select · Ctrl+A · C · X · V · IME input (composing text is underlined)
//                                · "placeholder" is shown faintly while empty and not focused · long text scrolls toward the caret
//                                · while a box is focused jaw.isKeyInput returns 0 for letter · arrow · Enter · Tab · Esc keys (so the game does not move along)
//                                · text size · colour = dis.setText([x, y], "", "id", size, outline, color); (default: fits the box height · black/white by background)
//                                · alpha · colour · layer · removal like any object (setObjAlpha · setObjColor · setObjLayer · removeObj)
//   can.setInputMode("id", "text");   "text" (default) · "number" (digits · - · . only) · "password" (shown as ● · cannot be copied) · "multi" (several lines · Enter = new line · Ctrl+Enter = done)
//   can.setInputMax("id", n);    maximum number of characters (one Korean syllable = 1 · 0 = none)
//   can.setInputText("id", "text"); replaces the content ("" = clear)
//   can.focusInput("id");        focuses that box (caret at the end) · can.focusInput(""); = unfocus
//   can.input.id.text            the box's text (string · characters still being composed are left out)
//   can.input.id.done            1 after Enter (bit) — back to 0 once read · e.g. if [can.input.name.done]{ print(can.input.name.text); }
//   can.FocusedInput             id of the focused box (string · "" if none)
//                                · HTML · APK: a hidden input is moved over the box so the device IME · on-screen keyboard is used (number = numeric keyboard)
//
// ── Scenes ─────────────────────────────
//   can.setUpScene();            enable scenes (before any scene command!) — the current screen is the first scene (no name)
//                                · objects that already exist belong to the first scene
//   can.nameScene("name");       name the current scene
//   can.setScene("name");        create a new scene (doesn't move there)
//   can.sendtoScene("name");     move to that scene
//                                · only objects that can exist there are drawn · move · collide · trigger · get mouse hits
//                                · the others aren't deleted; they rest and reappear unchanged when you come back
//   can.popupScene("name");      freeze the whole current scene and open that scene (menu · dialog · pause screen …)
//                                · frozen: the current scene's scene code · objects · bound code · motion · animations · remaining wait time
//                                · the code that called it waits until the popup is closed, then goes on
//                                · the popup's scene code (BelongScene) starts fresh each time · popups can stack
//                                · sendtoScene while a popup is open discards the popups and frozen scenes · not in the C conversion yet
//   can.closeScene();            close the popup scene → the frozen scene resumes exactly where it stopped (camera too)
//   can.obj.setExistableScene("scene", "id");
//                                add a scene the object can exist in (call again for more · "*" = every scene)
//                                · a new object exists only in the scene it was created in · the id can be "<tag>" or "" (itself)
//   can.SceneName                the current scene's name (string · "" if it has no name)
//   can.BelongScene("scene");    directly inside run{ } — like dis.BelongObj, binds this whole file to that scene
//                                entering the scene runs this file's run{ } · leaving stops it (coming back starts over)
//   · code bound to an object pauses while that object isn't in the current scene or is disabled, then continues
//   · e.g. can.setUpScene(); can.nameScene("title"); can.setScene("game");
//          dis.setObject([0, 0], "hud", [100, 20], "#fff"); can.obj.setExistableScene("*", "hud");
//          if [can.ScreenClicked]{ can.sendtoScene("game"); }
//
// ── Example ────────────────────────────
//   Use DisPlayer call dis;
//   Use Canvas call can;
//   run{
//       dis.setDisplay();
//       dis.setupObject();
//       dis.setObject([0, 0], "box", [80, 80], "#5c68ff");
//       loop{
//           obj.box.Position = [can.MouseX, can.MouseY];   // follows the mouse
//           if [can.ScreenClicked]{ obj.box.Color = "#ffd166"; }
//           else{ obj.box.Color = "#5c68ff"; }
//           dis.waitF(1);
//       }
//   }`;
const OJE_SRC = `// obJector — 3D 내장 라이브러리 (읽기 전용 설명서 · 0.9.2) · DisPlayer 의 형제
//   Use obJector call oje;
//   · DisPlayer 와는 같이 쓸 수 없습니다 (형제가 싸웁니다 — 프로그램 전체에서 한쪽만) · colliders 도 안 됨
//   · 2D 는 UI 로만: oje.setText · setObject · setObjCyl · setObjPlg 로 만든 2D 오브젝트는 화면에 고정 (3D 위에 그림)
//   · DisPlayer 와 같은 이름의 명령은 그대로 씀 (setDisplay · setupObject · waitF · setDisplayColor · setResol · setObjColor · setObjAlpha · removeObj · cloneObj · tagObj · disableObj · BelongObj …)
//   · 하위 라이브러리: Canvas (3D 누르기 · 버튼) · Magellan (면 텍스쳐 · .obj 이름 붙이기) · YunMint (3D 카메라 · SeongBin 대신) · soundMaster (3D 위치 소리)
//   · EXE · HTML · APK · 웹 판 (Lite) 모두
//
// ── 좌표 ───────────────────────────────
//   Y 가 위 (대부분의 .obj 파일과 같음) · X 오른쪽 · Z 앞쪽 (화면 밖) · 단위는 자유 (크기 · 카메라 거리와 맞추면 됨)
//   돌림 [x, y, z] (도) — 적용 차례 Z → X → Y
//
// ── 시작 ───────────────────────────────
//   oje.setDisplay();  oje.setupObject();         DisPlayer 처럼 화면 · 오브젝트 기능을 켬
//
// ── 모델 만들기 ─────────────────────────
//   oje.setCube([x, y, z], [가로, 높이, 깊이], "id", 색);
//                                정육면체 (상자) — 면마다 오브젝트 "id_1" ~ "id_6" (색 · 투명도 · 텍스쳐를 따로)
//                                · 처음 만들 때 1 = 윗면 · 2 = x+ 쪽 · 옆면은 위에서 볼 때 시계 반대로 3 (z-) · 4 (x-) · 5 (z+) · 6 = 밑면
//                                · 면은 모델을 돌리면 같이 돎 (1 이 늘 위인 것은 아님) · 같은 id 로 다시 하면 위치 · 크기를 바꿈
//                                  (색이 앞과 같으면 면마다 바꾼 색 · 텍스쳐는 그대로 · 다르면 모든 면이 그 색)
//                                · 텍스쳐: mag.setObjTexture("id_1", "그림", [0, 0], [64, 64]); — 옆면은 그림 위쪽이 위 · 윗면은 z- 쪽 · 밑면은 z+ 쪽
//   oje.setSphere([x, y, z], [지름 x, y, z], "id", 색);      구 (면 하나 = "id_1" · 텍스쳐는 경위도로 감음)
//   oje.setPlane([x, y, z], [가로, 0, 깊이], "id", 색);       바닥판 (위를 봄 · 면 "id_1")
//   oje.setPanel([x, y, z], [x, y, z], "id", 색);        판 (두 꼭짓점 = 마주 보는 꼭짓점인 직사각형 · 양면 — 면 "id_1" 앞 · "id_2" 뒤)
//                                · 앞 (id_1) = 1점이 왼아래 · 2점이 오른위로 보이는 쪽 · 텍스쳐는 그 쪽에서 바로 놓임 (1점이 위면 뒤집힘)
//                                · y 가 다르면 선 판 (가로 = (x1, z1) → (x2, z2)) · y 가 같으면 누운 판 · [x, y] 둘 = 예전 꼴 (XY 위 · Z 는 0)
//   oje.setPolyPanel([x, y], [x, y], [x, y](, [x, y]), "id", 색);   꼭짓점 3 · 4 개의 선 판 (dis.setObjPlg 와 같은 꼴 · XY 위 · 양면)
//   oje.setMesh([x, y, z], [크기 x, y, z], "id", 꼭짓점, 면, 색);
//                                직접 만든 모양 — 꼭짓점 = [[x, y, z], …] · 면 = [[번호 셋이나 넷], …] (밖에서 볼 때 시계 반대 · 번호는 1 부터)
//                                · 면마다 "id_k" · 예) 정팔면체
//                                  var compound call v = [[1, 0, 0], [-1, 0, 0], [0, 1, 0], [0, -1, 0], [0, 0, 1], [0, 0, -1]];
//                                  var compound call f = [[1, 3, 5], [3, 2, 5], [2, 4, 5], [4, 1, 5], [3, 1, 6], [2, 3, 6], [4, 2, 6], [1, 4, 6]];
//                                  oje.setMesh([0, 0, 0], [1, 1, 1], "oct", v, f, "#ffd166");
//   oje.setModel([x, y, z], [크기 x, y, z], "id", "모델");
//                                .obj 파일 — "모델" = mag.importFile("ship.obj") save as ("ship"); 의 이름 또는 프로젝트 안 경로 ("models/ship.obj")
//                                · .mtl 의 재질마다 면 "id_1" … (Kd = 색 · map_Kd = 텍스쳐 · 그림은 프로젝트에 같이 넣음) · 재질이 없으면 "id_1" 하나
//                                · v · vt · f (다각형은 삼각형으로) · 음수 번호 · vn 은 읽지 않음 (면마다 평면 음영) · 크기 1 = 파일의 크기 그대로
//
// ── 움직이기 ───────────────────────────
//   oje.setModelPos("id", [x, y, z]);           바로 그 자리로
//   oje.moveModel("id", [x, y, z], ms);         ms 동안 곧게 (기다리지 않음)
//   oje.moveEase("id", [x, y, z], 종류) for ms; 빠르기 곡선을 골라 이동 (기다리지 않음 · for 를 빼면 1000ms)
//                                종류 0 ~ 6 은 dis.moveEase 와 같음 · UI (2D) 오브젝트는 [x, y] 만 쓰고 끝날 때까지 기다림
//   oje.setRotation("id", [x, y, z]);           돌림을 그 각도로
//   oje.rotateModel("id", [x, y, z], ms);       지금 각도에서 더 돌림 (ms 동안 · 0 = 바로 · 도는 중에 또 부르면 그 목표에서 더)
//   oje.setModelScale("id", [x, y, z]);         크기
//   obj.id.Xpos · obj.id.Ypos · obj.id.Zpos     위치 (읽기 · 넣기) · obj.id.Xscale · Yscale · Zscale 크기 · obj.id.Color
//   · 태그 · removeObj · cloneObj (면도 같이) · disableObj · BelongObj (귀속 코드) · 메서드 모두 2D 오브젝트처럼 · 면만 지우거나 복제할 수는 없음
//   oje.rotateObj("id", [x, y, z], ms);         3D 모델 (면이면 그 모델) 은 rotateModel 과 같음 — x · y · z 축마다 · UI (2D) 는 dis 처럼 각도 하나
//   oje.rotateObj("id", "축", 각도, 종류) for ms;   3D 모델을 "x" · "y" · "z" 한 축으로 더 돌림 · 종류 = moveEase 와 같은 0 ~ 6 · for 를 빼면 1000ms
//                                · 기다리지 않음 (도는 동안 다음 줄이 바로 실행)
//
// ── 카메라 · 빛 ─────────────────────────
//   oje.orbitCamera(방위각, 고도, 거리);        보는 곳 (기본 [0, 0, 0]) 을 둘러싼 카메라 — 방위각 = 위에서 볼 때 돈 각도 · 고도 = 내려다보는 각도 (-89 ~ 89)
//   oje.orbitDrag(1);                           화면을 누른 채 끌면 카메라가 돎 (블렌더식 턴테이블 · 물체가 마우스를 따라 돎) · 0 = 끔
//   oje.setCamera([눈 x, y, z], [보는 곳 x, y, z]);   카메라 자리와 보는 곳을 바로
//   oje.setFov(도);                             세로 시야각 (기본 50 · 5 ~ 170)
//   oje.setLight([x, y, z], 1);                 빛이 오는 방향 (기본 [-0.4, 1, 0.6] = 왼쪽 위 앞)
//   oje.setAmbient(0.35);                       주변광 (0 ~ 1) — 빛을 등진 면의 밝기
//   oje.setLight("id", 1, "#ffd166");         그 오브젝트 (모델 · 면 id_k) 자체의 발광 — 빛을 받지 않아도 그 색으로 밝음 (세기 0 = 끔 · 텍스쳐 면은 원래 밝기까지)
//   oje.setObjLight("id", 1, "#ffffff");      그 오브젝트가 광원 — 둘레의 3D 면을 그 색으로 비춤 (점광 · 따라 움직임 · 4 단위 떨어지면 절반 · 자기는 비추지 않음 · 세기 0 = 끔 · 한 번에 16 개)
//   oje.setFog([x, y, z] 또는 "오브젝트 id", [dx, dy, dz], 퍼짐 각, "#색", 반지름, 진하기, 뿜는 간격 ms, 수명 ms, "안개 id");   점 안개 — 그 자리에서 안개 덩어리를 계속 뿜음 (굴뚝 연기 · 김 · 드라이아이스 · 새벽 안개)
//     · [dx, dy, dz] = 뿜는 방향 (길이 = 빠르기 단위/초 · [0, 0, 0] = 제자리) · 퍼짐 각 0 ~ 360 도 (360 = 사방) · 반지름 = 덩어리 크기 (자라면서 1.4 배까지) · 진하기 0 ~ 1
//     · 오브젝트 id 를 주면 그 오브젝트를 따라 다님 · 땅에 닿으면 땅을 타고 흐름 · optix 빛을 받음 · 카메라가 안개 속이면 화면이 안개 색으로 덮임 · 같은 안개 id 로 다시 부르면 바뀜
//   oje.setFogTexture("안개 id", "텍스쳐 이름");   덩어리 그림 (mag.setasTexture 로 만든 이름 · "" = 기본 구름 덩어리)
//   oje.setFogRise("안개 id", 세기);   + 위로 뜸 (연기 · 김) · − 가라앉아 땅을 따라 퍼짐 (드라이아이스 · 새벽 안개) · 0 = 그대로
//   oje.setFogWind([x, y, z]);   모든 3D 안개를 미는 바람 (단위/초)
//   oje.offFog("안개 id");   그만 뿜음 (이미 나온 덩어리는 수명대로 흩어짐)        oje.clearFog();   3D 안개를 모두 바로 지움
//   oje.setPoint("id", [x, y, z]);             보이지 않는 점 마커 — 다시 쓰면 옮김 · setModelPos · moveModel · YunMint follow · lookAt · setObjLight 에 씀
//   oje.setRenderMode("range");                그리기 범위 — "all" = 전부 (처음) · "range" = 눈에서 setRenderDistance 안의 폴리곤만 · "watchable" = 화면에 보이는 폴리곤만 (거리도 함께)
//   oje.setRenderDistance(100);                 그리기 거리 (단위 · 처음 100 · 0 = 끝 없음) — 넓은 맵 · 끝없는 맵에서 먼 것을 빼 빠르게
//   YunMint: yun.cam.이름.follow("모델 id") · setZoom · moveCamto([x, y, z]) · rotateCam([x, y, z]) · lookAt · setFov · orbit (YunMint 설명서) — SeongBin 은 obJector 와 쓸 수 없음
//
// ── 누르기 ─────────────────────────────
//   can.obj.id.isMouseTouched · can.setasButton("id") · IsButtonClicked … — 모델 id 나 면 id ("box_2") 모두 · 가장 앞에 보이는 면으로 판정
//
// ── 한계 ───────────────────────────────
//   · 깊이 버퍼가 없어 삼각형마다 깊이 순서로 그림 — 서로 꿰뚫는 면은 앞뒤가 틀릴 수 있음
//   · 텍스쳐는 삼각형을 잘게 나눠 원근을 흉내 냄 · 반복 UV (1 을 넘음) 는 삼각형마다 한 칸 안으로 옮김
//   · 그림자 · 반사 · 부드러운 음영 (법선) 은 없음 · 아주 많은 삼각형 (수만 개) 은 느림
//
// ── 예) 끌어 돌려 보는 상자 ─────────────
//   Use obJector call oje;  Use Magellan call mag;
//   run{
//       oje.setDisplay(); oje.setupObject(); oje.setDisplayColor("#3d3d3d");
//       oje.setCube([0, 0, 0], [2, 2, 2], "box", "#e08040");
//       oje.setObjColor("box_2", "#4080e0");
//       oje.orbitCamera(35, 25, 7);  oje.orbitDrag(1);
//       oje.setText([0, 0], "끌어서 돌리기", "help", 24, false, "#ffffff");  oje.nudgeObj("help", [true, true], 16, 16);
//       loop{ oje.rotateModel("box", [0, 1, 0], 0); oje.waitF(1); }
//   }`;
const OJE_SRC_EN = `// obJector — built-in 3D library (read-only manual · 0.9.2) · DisPlayer's brother
