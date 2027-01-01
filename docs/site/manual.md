---
title: JawBreaker Manual
kicker: Manual · JawBreaker 0.10.13
lede: How to install JawBreaker, find your way around JawBreaker Dev., write .jb code and ship it as an EXE, an HTML page or an Android app.
---

## Install

JawBreaker Dev. is the editor. It comes with `jdh`, the command-line tool that runs, checks and builds projects. Download the file for your system from the [releases page](https://github.com/yeongdukdaegae/JBH/releases).

| System | File | Notes |
|---|---|---|
| Windows | `JDH-Setup-0.10.13.exe` | Installer. Adds JawBreaker Dev. to the Start menu and the desktop. |
| macOS | `JDH-mac.dmg` | Universal (Apple silicon and Intel). `JDH-mac.tar.gz` holds the same thing as an archive. |
| Linux | `jdh_0.10.13_amd64.deb` · `jdh_0.10.13_arm64.deb` | Installs Dev. into the desktop menu. The `.tar.gz` archives are there if you don't use `.deb`. |

Open a new terminal after installing, so `jdh` is on the path. `jdh version` prints the version you have.

### Updates

Dev. looks for a new version when it opens and asks before updating. Only the changed files are downloaded, and each one is checked with SHA-256 before anything is replaced. On Windows a progress window shows the download, with a Cancel button that works until files are being replaced (0.10.13).

- From the terminal: `jdh update`. Add `--yes` to skip the question.
- If an install breaks: `jdh update --repair` checks every installed file and fixes the bad ones. The "Repair install" button in Settings does the same, but it also removes your plugins once the repair has succeeded.
- To skip small patches (0.10.12 → 0.10.13) and only take 0.x updates, turn on "Only major updates" in Settings.
- To turn the check off completely, set the environment variable `JDH_NO_UPDATE=1`.

### JawBreaker Lite

Lite is the same language in a single HTML file that runs in the browser. Nothing to install. It is updated separately from Dev., and a few things are missing: servers (`Zerver`), `Locmitt`, user libraries (`.jbx`), `optix`, `Terra`, `KefRame`, `mozzarella`, and the Python and C sub-languages. `glm.setGL()` is ignored there. Lite releases are tagged `lite-v…` on the releases page.

## JawBreaker Dev.

### Starting a project

The start window lists recent projects and servers. From there:

- **New project** makes a folder with `project.jbs` and `main.jb` in it.
- **Open folder** opens an existing project. A project folder is any folder with `project.jbs` at its root.
- **New server** makes a server project (JawBreaker, Node, Python or PHP). See Zerver in the reference.

The **Snacks Found.** link on the start window brings you to this site.

### The window

- **Project panel** on the left: the files of the project. Right-click for new file, new folder, rename, delete (goes to the Recycle Bin), import files and export as zip. Drag files onto a folder to move them, or drop them on the code to insert their path (without quotes). Files changed by other programs show up on their own, see "Folder refresh" in Settings.
- **Code** in the middle, in tabs. Images and sounds open in a preview instead.
- **Debug log** at the bottom: everything `print()` writes, plus errors with file and line.
- **Toolbar**: Save, Check, Run (▶) and Stop (■).

Shortcuts you will use a lot: Ctrl+S save all files, Alt+S save only this one (0.10.9), Ctrl+Z / Ctrl+Y undo and redo, Ctrl+F find, Ctrl+H replace. The Edit menu also has go to line, duplicate line, move line up and down, toggle comment and a clipboard history of what you copied.

### Writing code

- **Autocomplete** offers every built-in command as you type, with the parameter names and types (`float.posX`, `int.type`).
- **Built-in reference** opens the manual of each library inside Dev. It is read-only, and it is the same text as the [library reference](reference/) on this site.
- **Syntax check** runs while you type and again when you save. Since 0.10.10 the file is saved first and checked in the background. The log shows the file, line and reason.
- **Check** (toolbar) checks the whole project without running it. Same as `jdh check`.

### Running and debugging

**Run** saves (it can ask first, see Settings) and starts `main` from `project.jbs`. Since 0.10.4 Run uses compiled code on Windows and Linux. If compiling fails it falls back to the interpreter, so you still get a run.

To debug, click a line number in the gutter to set a breakpoint (a red dot), then start with the 🐞 button instead of Run. When it stops you see the line and the variables. F8 continue, F10 step over, F11 step into, Shift+F11 step out. From the terminal, `jdh run --debug` does the same.

If you'd rather see output in its own console window, turn on "Show the run console in its own window" in Settings → Run.

### Settings

Settings has five tabs: Display, Features, Sound, Patch notes and Bug report. The ones you'll touch most:

- **Language**: English, 한국어, 日本語, 简体中文, 繁體中文.
- **Theme**: Default, Dark or Light. **Editor font**: import a .ttf, .otf or .ttc.
- **Autosave**: off, or every 1, 2, 5 or 10 minutes.
- **Folder refresh**: how often the project panel looks for files changed outside Dev.: off, 1, 3 (default), 10 or 30 seconds. It only re-reads when something changed.
- **RAM limit** for games you run (see below).
- **Important**: plugins, experimental features and Repair install.
- **Sound**: ambient music while you work, and the volume of games run from Dev.
- **Bug report**: copies your environment info and opens a GitHub issue.

**Experimental features.** New features in a letter patch (like 0.9.6b) start out as experimental. While the switch is off, code that uses them does not pass the check. The patch notes mark them "(experimental)".

**RAM limit.** Caps how much memory decoded images, sounds and text use while a game runs. When it fills up, the least recently used ones are dropped and reloaded later. "Auto" picks a value for your machine.

### Plugins

Plugins change the editor itself. The official ones ship with Dev. Turn them on in Settings under Important → Apply plugins, then press "Save and restart". Three of them let you work on the game by looking at it, with pictures on the [intro page](../jawbreaker/#plugins).

**Emulator** (Ctrl+Shift+E) runs the game in a tab beside the code.

- Pause with Alt+Space, and set the speed from 0.25× to 8×.
- "Save point" keeps up to 9 places in a run. "Load point" replays your input and brings you back there.
- Macros sit in a side panel. Alt+R starts and stops recording your input.
- The Recorder plugin adds ⏺ to the toolbar and saves a video. Game sound is recorded too since 0.10.9, and the record menu can turn it off.
- With experimental features on: a time slider, a free camera, and "Edit". Click an object in the paused game, drag its handles, and "Apply to code" changes the line that made it.

**ModelList** (Ctrl+Shift+M) shows and builds 3D models without running the game. Select code like `oje.setCube` lines, copy it and press "Paste" under `{ }`, and it becomes a model. "Copy" turns the model back into code. G, R and S move, rotate and scale, and F1 lists all shortcuts. It also edits keyframes, bones, physics bodies and textures.

**LayerCake** (Ctrl+Shift+L) is the 2D version, for `DisPlayer` objects, their layers and their colliders.

The others are Guide (a dictionary of the commands your code uses, Ctrl+Shift+U), Git (changed files, commit, push, pull and branches in a panel), Discord RPC (shows what you are working on in your Discord profile), Styler and forest. Saving with Ctrl+S or Alt+S stops the game running in the Emulator tab; autosave does not.

Plugins run with the same rights as Dev., so only install `.jbp` files you trust. If a plugin crashes Dev., it is turned off the next time. Hold Shift while opening Dev. (or start it with `--no-plugins`) to open without any plugins.

## Your first program

Make a new project and put this in `main.jb`:

```jb
Use jawbreaker call jaw;
Use DisPlayer call dis;

run{
    dis.setDisplay();
    dis.setResol(720);
    dis.setupObject();
    dis.setDisplayColor("#1d2230");
    dis.setObject([0, 0], "box", [120, 120], "#ffd166");
    loop{
        if [jaw.isKeyInput("left")]{ obj.box.Xpos -= 6; }
        if [jaw.isKeyInput("right")]{ obj.box.Xpos += 6; }
        dis.waitF(1);
    }
}
```

Press Run. A yellow square appears in the middle, and the arrow keys move it.

What each part does:

1. `Use … call …;` loads a library under a short name. `jaw` and `dis` are names you choose.
2. Code runs only inside `run{ }`.
3. `setDisplay()` opens the screen, `setResol(720)` makes the short side 720 units, and `setupObject()` must come before any object is made.
4. `setObject(position, id, size, colour)` makes a rectangle with the id `box`.
5. `obj.box.Xpos` is that object's x position. You read and write it like a variable.
6. `dis.waitF(1)` waits one frame. A loop that draws must wait, or the screen never updates.

## Projects

```
MyGame/
  project.jbs      required, exactly one, at the root
  main.jb          the file Run starts
  lib/             .jbl libraries and .jbx user libraries (optional)
  img/  snd/       your images, sounds and models (any names)
```

`project.jbs`:

```
jbs 1
name = MyGame
main = main.jb
icon = art/icon.png
```

`jbs 1` must be the first line. `icon` is optional. It is used for the EXE, HTML and APK builds. You can also set it with "Project icon" in the project menu. Paths in code are relative to the project root. `./` and `../` are relative to the current file.

## The language

### Top level

A `.jb` file holds only four kinds of things at the top level: `Use`, `var`, `func` and `run`. Everything that does something goes inside `run{ }`.

### Variables and types

```jb
var int call hp = 10;
var float call speed = 2.5;
var string call name = "Mina";
var bit call alive = true;
int lives = 3;        // short form, same thing
```

| Type | Holds |
|---|---|
| `int` | whole numbers |
| `float` | decimals (`double` is the same) |
| `string` | text |
| `bit` | `true` or `false` (1 or 0) |
| `matrix[rows, cols]` | a grid of floats. Positions and sizes are matrices: `[x, y]`, `[x, y, z]` |
| `list` | numbers and strings |
| `compound` | anything, including matrices, lists and other compounds |
| `data` | raw bytes |

Indexes start at 1 for lists, matrices and characters. A matrix is written with `,` between columns and `|` between rows: `[1, 2 | 3, 4]`.

`var public int call best;` shares a variable across every file of the project. It can't take a value in the declaration, so set it inside a `run`.

You can define your own types (0.10.1):

```jb
Type Monster{
    var string call name = "slime";
    var int call hp = 30;
}
var Monster call m = Monster("orc", 80);
```

### Changing values

```jb
hp = hp - 1;
hp -= 1;            // += -= *= /= work too
score += 10;
label += "!";       // appends to a string
```

`hp++;` and `hp--;` add or take away 1 (0.10.10). They have to stand on their own: `print(hp++);` is an error.

`%` gives the remainder: `7 % 3` is 1. It works on floats too (`7.5 % 2` is 1.5), and dividing by 0 is a run error. It's handy for doing something every so often, for example every 3 seconds at 60 frames per second:

```jb
if [tick % 180 == 0]{
    print("3 seconds");
}
```

### Text

```jb
print("Score " + score);
print("Lv." lv " HP " hp);       // a value next to a string is joined
print("Hello %name%!");          // %name% is replaced by the variable
print("100%% done");             // %% is a plain % sign
```

A number becomes text with `"" + n`. Text becomes a number with `jaw.toInt(s)` or `jaw.toFloat(s)`.

### Conditions

Conditions go in square brackets, not round ones.

```jb
if [hp > 0]{
    print("alive");
} else if [hp == 0]{
    print("down");
} else{
    print("gone");
}

if [x > 0] and not [jaw.isKeyInput("esc")]{ … }
```

`and`, `or`, `xor`, `nand`, `nor` and `not` chain bracket conditions. `&&` and `||` work too.

### Loops

```jb
loop [i < 10]{ … }           // while the condition holds
loop [for (10)]{ … }         // 10 times
loop{ … }                    // forever
loop for 1000{ … }           // for 1000 ms
loop [alive] for 3000{ … }   // while alive, at most 3000 ms
```

`break();` leaves the loop. `return();` jumps back to the loop's condition. Note the brackets: both are written like calls.

### Functions

```jb
func hit(int dmg){
    hp -= dmg;
}

func int add(int a, int b){
    returnVal(a + b);
}
```

`returnVal(value)` returns a value. A function used inside an expression runs to the end at once, so it can't `wait`, `waitF` or `sendto`.

Functions are values too. You can store them in variables, pass them around and write anonymous ones:

```jb
var func(float) float call twice = func(float x) float { returnVal(x * 2); };
print(twice(4));
```

### Several runs at once

A file can have several `run{ }` blocks. They all start together and share the file's top-level variables. An error in one stops all of them, and `terminate()` ends everything.

```jb
run call spawner{ … }               // a named run
run belongObj("enemy"){ … }         // one copy of this run per object with id "enemy"
```

Named runs can be stopped, frozen and revived with `jaw.breakRun`, `jaw.freezeRun` and `jaw.reviveRun`.

**A run you call like a function** (0.10.13). With `loadedAtStart` the file is loaded when the program starts, even without `jaw.setup`, and the run waits until someone calls it:

```jb
// effects.jb
var public int call shakes;

run call hit loadedAtStart {
    shakes++;
    print("hit");
}
```

Any other file can now write `hit();` or `jaw.runLoaded("hit");`. The caller waits until the run ends. It takes no arguments and returns nothing, so pass values through `var public`. The name must be the only one in the project.

### Clones (0.10.10)

`dis.cloneObj("coin", "coin.%count%");` copies an object and numbers the copies: `coin.1`, `coin.2` and so on. Leave out the second value and you get the same names (0.10.12). `run belongObj("coin") isCloned { … }` runs once for every clone and never for the original. Inside it, `obj.Xpos` and the id `"&"` mean that clone.

```jb
Use jawbreaker call jaw;
Use DisPlayer call dis;
Use Magellan call mag;
Use soundMaster call sou;
Use mozzarella call moz;

run{
    int i = 0;
    dis.setDisplay();
    dis.setResol(720);
    dis.setupObject();
    dis.setDisplayColor("#1e2230");
    sou.setSpeaker("band");
    dis.setObject([0, 0], "coin", [60, 60], "#ffd34a");
    loop [for (5)]{
        i++;
        dis.cloneObj("coin", "coin.%count%");
        moz.playNote("band", i, 5, 14, 0.4, 0.8);
        wait(200);
    }
    loop{
        dis.waitF(1);
    }
}

run belongObj("coin") isCloned {
    float speed = 3 + random(1, 5);
    loop{
        obj.Xpos += speed;
        if [abs(obj.Xpos) > 500]{ speed = 0 - speed; }
        dis.waitF(1);
    }
}
```

A clone's `var private` variables start with the value the original had at that moment and change on their own afterwards.

### Classes (new in 0.10.4)

A class is a bundle of runs with no position or shape. It isn't tied to a scene.

```jb
run belongClass("ai"){
    loop{ … dis.waitF(1); }
}

run{
    jaw.setClass("ai");                  // start the class's runs
    jaw.hookClass("ai") to ("enemy");    // or: one copy per "enemy" object
}
```

With `hookClass`, each copy has its own file variables, and `obj.Xpos` means the object it is attached to. The copy stops when the object is removed. `jaw.runClass("ai")` runs the class's runs once each, in order, like a list of functions.

### Moving between files

- `jaw.sendto("menu.jb")` moves this run to another file. It does not come back.
- `jaw.setup("music.jb")` starts another file alongside this one.
- `jaw.deBug("risky.jb") save as ("d")` starts a file whose errors don't stop the program. You can read `d.bugOn`, `d.bugMsg` and `d.bugLine`.

### Objects

Every object has an id. Its values read and write like variables:

```jb
obj.ball.Xpos = 0;
obj.ball.Ypos += 4;
obj.score.Text = "Score " + score;
```

In 2D the middle of the screen is (0, 0), and right and up are positive. In 3D, y is up. Angles are in degrees. Functions ending in `Rad` (`sinRad`) use radians.

### Writing your own .jbl library

```jb
Lib id greet;
func hello(string who){ print("Hi " + who); }
```

Put it in `lib/`. Another file uses it with `Use greet call g;` and `g.hello("Mina");`. A library can take a parent (`Lib id greet parent base;`) and inherits its functions and variables.

## Libraries

Each library is loaded with `Use` and an alias of your choice. Some libraries sit under a parent, and the parent must be in the same file's `Use` lines too.

| Library | Use line | What it does | Needs |
|---|---|---|---|
| [jawbreaker](reference/jawbreaker.html) | `Use jawbreaker call jaw;` | the language, maths, text, JSON, time, keys | |
| [DisPlayer](reference/DisPlayer.html) | `Use DisPlayer call dis;` | 2D screen, objects, text, movement | |
| [obJector](reference/obJector.html) | `Use obJector call oje;` | 3D screen, shapes, models, light, camera | |
| [colliders](reference/colliders.html) | `Use colliders call col;` | 2D physics and collisions | DisPlayer |
| [Canvas](reference/Canvas.html) | `Use Canvas call can;` | mouse, touch, buttons, sliders, input boxes, video, scenes | DisPlayer or obJector |
| [Magellan](reference/Magellan.html) | `Use Magellan call mag;` | load images, textures, sounds, models, fonts | DisPlayer or obJector |
| [soundMaster](reference/soundMaster.html) | `Use soundMaster call sou;` | speakers, sound effects, 3D sound | Magellan |
| [mozzarella](reference/mozzarella.html) | `Use mozzarella call moz;` | instruments and notes without sound files (0.10.13) | soundMaster |
| [SeongBin](reference/SeongBin.html) | `Use SeongBin call seo;` | 2D camera | Canvas |
| [YunMint](reference/YunMint.html) | `Use YunMint call yun;` | 3D camera | obJector |
| [jook](reference/jook.html) | `Use jook call jook;` | 3D physics | obJector |
| [wakppuBall](reference/wakppuBall.html) | `Use wakppuBall call wak;` | soft bodies, breaking, bending | DisPlayer or obJector |
| [Fluwery](reference/Fluwery.html) | `Use Fluwery call fl;` | 3D liquids | obJector, jook |
| [SteamFunk](reference/SteamFunk.html) | `Use SteamFunk call sf;` | gas, smoke, wind | DisPlayer or obJector |
| [Terra](reference/Terra.html) | `Use Terra call tra;` | terrain, open worlds, seas, lakes, clouds | obJector, jook |
| [optix](reference/optix.html) | `Use optix call opx;` | lights, shadows, materials, glass, metal, lasers | obJector or DisPlayer |
| [GLManager](reference/GLManager.html) | `Use GLManager call glm;` | draw 3D on the GPU | |
| [KefRame](reference/KefRame.html) | `Use KefRame call kef;` | keyframes, animation, bones | wakppuBall |
| [PageJaw](reference/PageJaw.html) | `Use PageJaw call pj;` | scrolling web pages | |
| [Zerver](reference/Zerver.html) | `Use Zerver call zer;` | networking, servers, web APIs | |
| [Store](reference/Store.html) | `Use Store call db;` | key and value storage that survives restarts | |
| [Locmitt](reference/Locmitt.html) | `Use Locmitt call lm;` | play together over LAN or a short code, no server | |

2D (`DisPlayer`) and 3D (`obJector`) don't mix in one scene. Text and objects you make with `oje.setText` and `oje.setObject` in a 3D scene stay fixed on the screen as UI. To show a 3D scene inside a 2D one, use `can.setPIPScene` (0.10.4).

The full command list of every library is in the [library reference](reference/).

### Notes and instruments (0.10.13)

`mozzarella` plays notes without sound files. It sits under `soundMaster`, so the `Use` lines for `Magellan` and `soundMaster` have to be there too.

```jb
sou.setSpeaker("band");
moz.playNote("band", 1, 4, 1, 1.5);         // speaker, note, octave, instrument, seconds
moz.playNote("band", 3, 4, 1, 1.5, 0.4);    // the last value is how hard it is played, 0 to 1
```

Notes 1 to 7 are C to B, and 1.5 is C sharp. Octave 4 is the middle of a piano. There are 15 instruments: 0 is an 8-bit beep, 1 a piano, 4 an acoustic guitar, 7 a violin, 14 a music box, and the full list is on the [mozzarella](reference/mozzarella.html) page. The call doesn't wait, so two in a row make a chord and a `wait` between them makes a melody.

`moz.setAsVInst("bell.wav", 5, 1, 20);` turns your own recording into instrument 20. The two numbers in the middle are the octave and note it was recorded at.

### Gamepads (0.10.12)

`jaw.isPadInput("a")` is 1 while that button is held. The sticks are `jaw.pad.LX`, `LY`, `RX` and `RY` from -1 to 1, the triggers `jaw.pad.LT` and `RT` from 0 to 1, and `jaw.pad.on` tells whether a pad is plugged in. `jaw.padRumble(0.6) for 200;` shakes it. The other pads are `jaw.pad2`, `jaw.pad3`, `jaw.pad4` and `jaw.isPadInput("a", 2)`.

Buttons are `a b x y lb rb lt rt up down left right start back ls rs`, in Xbox positions. It works the same in EXE, HTML and APK. Not everyone has a pad, so add it to the keyboard as the next example does.

### First-person view (0.10.13)

`can.lockMouse(true);` hides the cursor and holds it in the screen. `can.MoveX` and `can.MoveY` tell how far the mouse moved since the last frame. Esc lets it go and a click takes it back. In a browser the player has to click once first.

```jb
Use jawbreaker call jaw;
Use obJector call oje;
Use Canvas call can;
Use GLManager call glm;

run{
    float x = 0;
    float z = 6;
    float yaw = 0;
    float pitch = 0;
    float ax = 0;
    float az = 0;
    glm.setGL();
    oje.setDisplay();
    oje.setupObject();
    oje.setDisplayColor("#8fb4d8");
    oje.setLight([-0.5, 0.9, 0.6], 0.9);
    oje.setCube([0, -0.1, 0], [40, 0.2, 40], "floor", "#6f8f5a");
    oje.setCube([0, 1, 0], [1, 2, 1], "pillar", "#e0a040");
    can.lockMouse(true);
    loop{
        yaw += can.MoveX * 0.14;
        pitch = max(-80, min(80, pitch + can.MoveY * 0.14));
        ax = jaw.isKeyInput("d") - jaw.isKeyInput("a") + jaw.pad.LX;
        az = jaw.isKeyInput("w") - jaw.isKeyInput("s") + jaw.pad.LY;
        x += (cos(yaw) * ax + sin(yaw) * az) * 0.06;
        z += (sin(yaw) * ax - cos(yaw) * az) * 0.06;
        oje.setCamera([x, 1.6, z], [x + sin(yaw) * cos(pitch), 1.6 + sin(pitch), z - cos(yaw) * cos(pitch)]);
        oje.waitF(1);
    }
}
```

`examples/fps` is a whole online shooter built this way.

### Sliders and video

```jb
can.setSlider([0, -300], [300, 20], "vol", 0, 100, 40, "#4aa3ff");    // 0.10.13
```

`can.slider.vol.value` is the value, `held` is 1 while it is being dragged, and `done` is 1 once after the player lets go. `can.setSliderStep("vol", 5);` makes it snap.

For video (0.10.10), import the file and place it:

```jb
mag.importFile("intro.mp4") save as ("intro");
can.setVideoPlayer([0, 0], [1280, 720], "op", "intro", 0, 0, 255, "off");
```

The three numbers are the start, the end (0 means to the end) and the volume from 0 to 255. The last value says what happens at the end: `"hold"`, `"off"` or `"loop"`. `oje.setVideoPlayer` puts a video in 3D space or on one face of an object (0.10.11). Use `.mp4` with H.264 and AAC if it has to work everywhere. Linux and macOS need ffmpeg installed.

### High-quality 3D (new in 0.10.7)

`optix` can draw 3D with realistic light and materials. It needs GPU drawing, so put `glm.setGL();` in the project. It works in EXE and HTML, not in Lite. Nothing changes until you call one of these commands.

```jb
Use jawbreaker call jaw;
Use obJector call oje;
Use GLManager call glm;
Use optix call opx;

run{
    oje.setDisplay();
    glm.setGL();
    oje.setupObject();
    oje.setDisplayColor("#3a4656");
    oje.setLight([-0.5, 0.9, 0.6], 0.9);     // where the light comes from
    oje.setCamera([0, 1.5, 6], [0, 0, 0]);

    oje.setCube([0, -1, 0], [10, 0.4, 10], "floor", "#6b6f76");
    oje.setSphere([-1, 0, 0], [1.5, 1.5, 1.5], "gold", "#e0a040");
    oje.setSphere([1, 0, 0], [1.5, 1.5, 1.5], "clay", "#b5654a");

    opx.setMaterial("floor", 0, 0.5);        // metal, roughness (0 to 1)
    opx.setMaterial("gold", 1, 0.2);
    opx.setMaterial("clay", 0, 0.9);
    opx.setQuality(3);

    loop{
        oje.waitF(1);
    }
}
```

`opx.setQuality` switches a whole set of effects at once:

| Level | What you get |
|---|---|
| 0 | off |
| 1 | HDR and soft tone mapping |
| 2 | level 1, plus per-pixel light, sun shadows, ambient occlusion and reflections of the sky |
| 3 | level 2, plus bloom and film tone mapping |

Start at 2 and go up or down depending on how it runs. You can change single effects after `setQuality`:

- `opx.setExposure(1)` is the brightness of the picture. 0 adjusts it automatically.
- `opx.setToneMap(1)` is 0 for none, 1 for soft, 2 for film.
- `opx.setMaterialMap("id", "normal", "n.png")` adds an image to a material. The kinds are `normal`, `rough`, `metal`, `ao` and `glow`. glTF models bring their own.
- `opx.setEnvMap("sky.hdr")` makes materials mirror a panorama (`.hdr`, `.png` or `.jpg`, twice as wide as high).
- `opx.setReflectZone([0, 1, 0], [8, 3, 6], "room")` captures the surroundings for materials inside that box. Use it for rooms, where the sky would look wrong. A scene can have up to 8.

The `materials` example shows every mix of metal and roughness, with keys 0 to 3 for the quality levels. All commands are on the [optix](reference/optix.html) page.

Screen effects came in 0.10.9 and also need GPU drawing:

- `oje.setAntiAliasing(1)` smooths edges. 2 gathers several frames, which is smoother still and stops thin lines from flickering.
- `oje.setFocus("hero", 1)` keeps that object sharp and blurs what is nearer or farther. A number instead of the id is a distance from the camera.
- `oje.setMotionBlur(0.5)` smears the camera and moving objects along their path.
- `opx.setGodRay(1)` makes sunlight visible in the air, through windows and trees.

### Lasers and light in water (0.10.13)

```jb
opx.setAirFog(1, "#ffffff");
opx.setLaser("beam", [-4, 1, 0], [1, 0, 0], 1, "#ff3040", 0.05);
```

A laser shows where the air is hazy. It bends in glass (`opx.setRealTransp` with `opx.setObjRefract`), and white light splits into a rainbow in a prism. Put an object id in place of the direction to keep aiming at it. One more value, `[40, 0]`, spreads it into a fan, and `[30, 30]` makes a cone like a flashlight. `opx.offLaser("beam");` removes it. See `examples/laser`.

`opx.setWaterRay(1);` shows shafts of sunlight while the camera is inside a sea or lake. See `examples/undersea`. Both look best with `glm.setGL();`.

### Light in 2D (0.10.10)

`optix` also works with `DisPlayer`: `opx.setLight([x, y], strength, "#color");`, `opx.setSpark`, `opx.setObjGlow`, `opx.setObjBlend`, `opx.setBloom` and `opx.clearLights`. The other `opx` commands are accepted in 2D and do nothing. `opx.setObjAfI("id", true, 0.6, 0.4, 40);` leaves faint copies behind a moving object, in 2D and 3D.

### Characters with bones

`oje.setModel` reads the bones and motions of `.glb` and `.gltf` files (0.10.8). Motion and bone names are the ones in the file. If you get a name wrong, the error lists all of them.

```jb
Use jawbreaker call jaw;
Use obJector call oje;
Use GLManager call glm;
Use optix call opx;

run{
    float x = 0;
    string now = "";
    string want = "Idle";
    glm.setGL();
    oje.setDisplay();
    oje.setupObject();
    oje.setDisplayColor("#8fb4d8");
    oje.setLight([-0.5, 0.9, 0.6], 0.9);
    oje.setCamera([0, 1.6, 5], [0, 0.9, 0]);
    oje.setCube([0, -0.1, 0], [20, 0.2, 20], "floor", "#6f8f5a");
    oje.setModel([0, 0, 0], [1, 1, 1], "hero", "models/hero.glb");
    opx.setQuality(2);
    loop{
        want = "Idle";
        if [jaw.isKeyInput("right")]{ x += 0.03; want = "Walk"; oje.setRotation("hero", [0, 90, 0]); }
        if [jaw.isKeyInput("left")]{ x -= 0.03; want = "Walk"; oje.setRotation("hero", [0, -90, 0]); }
        if [want != now]{
            oje.playModelAnim("hero", want, 1) for 200;
            now = want;
        }
        oje.setModelPos("hero", [x, 0, 0]);
        oje.waitF(1);
    }
}
```

This one uses the model from `examples/walker`. Call `oje.playModelAnim` when the motion changes, not on every frame.

| Command | What it does |
|---|---|
| `oje.playModelAnim("hero", "Run", 1) for 200;` | plays a motion, blending over 200 ms. 1 repeats, 0 plays once |
| `oje.setAnimLayer("hero", "Spine", "Shoot");` | plays another motion from that bone down |
| `oje.setBoneChild("hero", "Hand_R") as ("sword");` | puts an object in the hand. It keeps the distance it had when you call this, so place it at the hand first |
| `oje.setBoneLook("hero", "Head", [x, y, z]);` | turns the head toward a point |
| `oje.setBoneIK("hero", "Hand_R", "handle") for 200;` | moves the hand to a point or an object, and the arm bends with it (0.10.9) |
| `oje.setIKBend("hero", "Hand_R", [0, 0, -1]);` | which way the elbow or knee bends (0.10.9) |
| `oje.setFootIK("hero", ["Foot_L", "Foot_R"], 0.5);` | keeps the feet on slopes and stairs. Turn it off while jumping with `oje.setFootIK("hero");` (0.10.9) |

`obj.hero.anim` is the motion playing now, `obj.hero.animEnd` is 1 when a play-once motion has finished, and `oje.isIKReached("hero", "Hand_R")` is 1 when the hand got there. To move single bones with keyframes, use `"hero.Head"` as a part in [KefRame](reference/KefRame.html).

### Notifications and input control (0.10.8)

`jaw.setAlert("text");` shows a system notification. With `for ms` it comes later, in EXE and APK even after the program is closed:

```jb
jaw.clearAlert();                                  // drop the ones from last time
jaw.setAlert("Your crops are ready") for 3600000;  // in one hour
```

An EXE can also move the mouse and press keys, for assistant-type programs. The person has to agree first, and refusing is the default:

```jb
jaw.getInputPermit();
if [jaw.hasInputPermit]{
    jaw.moveCs([800, 450]) for 500;
    jaw.compClick("lmb");
}
```

## Shipping

The same project builds for Windows, the browser, Android and consoles. In Dev. it is all in the project menu.

### EXE (Windows)

"Convert to EXE" asks whether the EXE should also open a debug console that shows `print` output and errors. Pick yes while testing and no for release.

Error messages of built programs show file names as `***` (0.10.13), in HTML and APK too. Put `hide_directory = 0` in `project.jbs` to see the real names.

### HTML

"Export as HTML" makes one HTML file that runs in any recent browser. Send it as a file or put it on a web server.

### Android (APK and AAB)

"Convert to Android app" makes one of two files. An APK installs directly on a phone. An AAB is the file you upload to Google Play. The window asks for the file type, app name, package name (like `com.example.game`), version code, version name, screen orientation and icon. Android 7.0 or newer. People installing an APK have to allow apps from unknown sources.

`jdh build apk --html page.html` packs a finished HTML page (for example a Lite file) into an app instead of a project. Add `--editor` for editor-like pages: the page resizes with the on-screen keyboard, file pickers and downloads work, and outside links open in the browser.

To update an app that is already installed, build it with the same package name, a bigger version code and the same signing key. Dev. makes the key on the first build and keeps it on your PC. Use "Export key" to back it up. If you lose the key, you can't update the app, only reinstall it.

For Google Play, build an AAB (`jdh build aab`, same options as `jdh build apk`) and upload it in the Play Console. The same signing key is used as your upload key. Choose your own package name before the first upload, because it can't change afterwards, and use a bigger version code for every upload.

Apps target Android 16 (API 36). On phones with a notch, the game is drawn beside the notch, not under it.

### Consoles (0.10.12)

| Command | What you get |
|---|---|
| `jdh build deck` | a zip for the Steam Deck that starts in full screen |
| `jdh build switch` | Nintendo Switch homebrew (`.nro`). Needs devkitPro, runs on modified consoles only and can't be sold |
| `jdh build port --console switch` | a source bundle for an official port, also for `xbox` and `ps`. You compile it with the SDK you get after the console maker approves you |

"Convert for consoles" in the Dev. menu does the same.

## Command line (jdh)

```
jdh version
jdh new project <name>
jdh new server <name> [jb|node|python|php]
jdh run [project] [--main file.jb] [--debug]
jdh check [project] [file]
jdh lock [project]
jdh verify [project]
jdh build exe  [project] [-o file] [--console]
jdh build html [project] [-o file] [--lang ko] [--ram auto|MB]
jdh build apk  [project | --html file [--editor]] [-o file] [--label name] [--pkg com.example.game]
               [--version-code N] [--version-name 1.0]
               [--orientation auto|landscape|portrait] [--icon icon.png]
jdh build aab  [project] [same options as build apk]    # the file for Google Play
jdh build deck   [project] [-o file.zip]
jdh build switch [project] [-o file.nro]
jdh build port   [project] [--console switch|xbox|ps] [-o file.zip]
jdh apk-key [path | export <file> | import <file>]
jdh open [folder|file]
jdh update [--yes] [--repair]
jdh port [open|close|list|firewall|router] [port]
```

- `jdh check` doesn't run anything. It checks JB, C, C++, JS, Python, JSON and C# files and prints errors as `file:line`.
- `jdh lock` records a reviewed project in `jdh.lock`: the JDH version, the Python version, the packages in `lib/site/` with their licences, and a hash for every file. After that `jdh run` and `jdh build` refuse to work if anything differs, and `py.exec`, `py.eval`, `js.exec` and `js.eval` are blocked. `jdh verify` lists what changed. Run `jdh lock` again after another review, or delete `jdh.lock` to unlock.
- `jdh run --shot out.png --shot-at 2000 --size 1280x720` runs the game, saves one frame after 2 s and quits. It is handy for previews and for checking code an AI wrote.
- `jdh port` opens a port on your router with UPnP, for servers people join from outside. The same tool ships on its own as `PortBreaker.exe`.

### Libraries in C

You can write a library once in C. It is compiled to WebAssembly for Dev., HTML and APK, and compiled together with the runtime for EXE.

```
jdh new lib Hello
cd Hello
jdh lib check
jdh lib build                       → Hello-0.1.0.jbx
jdh lib add Hello-0.1.0.jbx <project>
```

A `lore.md` in the library folder becomes its manual. Dev. shows it when you open the `.jbx`.

Engine features need a permission in `jdl.json`: `draw`, `objects.read`, `objects.write`, `files.read`, `files.write` (0.10.5), `store` (0.10.5, the same storage as `Store`), `network` or `server`. More on the [Extensions](../extensions/) page.

## What's new in 0.10.13

- **Runs you can call.** `run call hit loadedAtStart { … }`. See [Several runs at once](#several-runs-at-once).
- **mozzarella.** [Notes and instruments](#notes-and-instruments-0-10-13) without sound files.
- **Lasers, underwater light, sliders and a locked mouse.** `opx.setLaser`, `opx.setWaterRay`, `can.setSlider`, `can.lockMouse`. There is an online shooter in `examples/fps`.
- **Faster.** Wide tilemaps, physics with many bodies, gas, water and big 3D scenes.
- **Safer.** Files that pretend to be something else are not opened. Servers turn away false headers and silent connections, and `jdh lock` catches more kinds of added code.
- **Clearer errors.** The message says why a variable can't be used: made inside a `{ }`, in another run, on a later line or in another file.
- **Changed.** `setUpJaw` and `sendJaw` need a quoted path for `.py` and `.c` files too.

## What's new in 0.10.12

- **Gamepads**, up to four. See [Gamepads](#gamepads-0-10-12).
- **Google Play and consoles.** `jdh build aab`, `deck`, `switch` and `port`. See [Shipping](#shipping).
- **Clones without a name.** `dis.cloneObj("a");` makes `a.1`, `a.2` and so on.
- **Git panel.** A Push button that shows how many commits are waiting. Empty folders get a `.gitkeep`.

## What's new in 0.10.11

- **Video in 3D.** `oje.setVideoPlayer` stands in the scene or covers one face of an object.
- **Colour.** `setObjHue`, `setObjSat` and `setObjBright` in `dis.` and `oje.` change an object, its texture or its video.
- **Pivot.** `dis.setObjPivot("door", [-50, 0]);` turns a 2D object around a point other than its middle.
- **Fixed.** Long mp3 files no longer cut out when they loop, and the Emulator tab looks the same as full screen.

## What's new in 0.10.10

- **`i++;` and `i--;`** as statements.
- **Video**, runs for clones, and `optix` in 2D. See [Clones](#clones-0-10-10), [Sliders and video](#sliders-and-video) and [Light in 2D](#light-in-2d-0-10-10).
- **Dev.** Saving is faster because the check runs in the background.

## What's new in 0.10.9

- **Bone IK.** `oje.setBoneIK` puts a hand or foot at a point or on an object, `oje.setFootIK` keeps feet on the ground. Bones of a glTF model can also be moved with KefRame keyframes. See [Characters with bones](#characters-with-bones).
- **Screen effects.** `oje.setAntiAliasing(0..2)`, `oje.setFocus`, `oje.setMotionBlur` and `opx.setGodRay`.
- **Guide plugin.** The right sidebar lists the commands of the libraries your code uses, with search and insert.
- **Dev.** Alt+S saves only the current file. The Emulator keeps its aspect ratio (type `16:9` or `1280x720` in the size box, 0 fills the tab) and no longer starts the game on every save. The Recorder records game sound.
- **Fixed.** Scene boxes no longer change the scene around them when their file is started with `setup`. HTML and APK no longer lose the first letter of the first text.

## What's new in 0.10.8

- **Characters with bones.** `oje.setModel` now reads the bones and motions of `.glb` and `.gltf` files. `oje.playModelAnim("id", "Run", 1) for 200;` blends into a motion, `oje.setAnimLayer("id", "Spine", "Shoot");` plays another one on part of the body, `oje.setBoneChild("id", "Hand_R") as ("sword");` puts an object in a hand, and `oje.setBoneLook("id", "Head", [x, y, z]);` turns the head. `obj.id.anim` and `obj.id.animEnd` tell which motion is playing and whether it has finished. See `examples/walker`.
- **Better shadows.** `opx.setShadowLevel(1..3);` sets the quality of sun shadows: 2 reaches about 360 m, and 3 also softens the edge the farther the blocker is. `opx.setLightShadow(1);` lets the four nearest `opx.setLight` lights cast shadows.
- **Locked projects.** `jdh lock` records a reviewed project and `jdh verify` shows what changed since. Code files in the `<name>_data` folder next to an EXE are no longer used.
- **Any text file.** Dev. opens and edits every text file, whatever its extension, and keeps its encoding and line endings.
- **Water.** `tra.setQuality(0..3);` sets the look of seas and lakes, and `tra.setWaterPattern` the light net on the surface. `tra.isColSoaked("id")` tells whether a body is in the water. See `examples/shallows`.
- **Shader files.** `oje.setShader("file.glsl");` redraws the 3D picture through your own GLSL function.
- **Notifications and input control.** See [the section above](#notifications-and-input-control-0-10-8).
- **Python on every system.** Linux and macOS games carry Python as Windows ones do, and Python servers run on the Python inside JDH.
- **Faster 3D** without `glm.setGL`, and faster particle water and gas.

## What's new in 0.10.7

- **High-quality 3D.** `opx.setQuality(0..3)` turns on HDR, tone mapping, per-pixel light, sun shadows, ambient occlusion and bloom in one line. `opx.setMaterial("id", metal, roughness)` and `opx.setMaterialMap` give objects real materials, and glTF files bring their own. `opx.setEnvMap` and `opx.setReflectZone` add reflections of the surroundings. See [High-quality 3D](#high-quality-3d-new-in-0-10-7).
- **3D clouds.** `tra.setUltCloud(1);` turns the clouds of `tra.setCloud` into volumes lit by the sun. Give `tra.setCloud` a model such as `"cloud.glb"` instead of an image and the clouds take its shape.
- **Faster 3D.** Crowded scenes need far fewer draw calls, and scenes with many material images no longer leak memory. Sun shadows are sharper up close.
- **Trees.** `realoak`, `realbirch`, `realpine` and `realbush` have separate leaves that let some light through.
- **Scene boxes moved to Canvas.** Use `can.setPIPScene` and `can.offPIPScene`; the `dis.` form is an error now. Commands inside a box no longer change the scene around it.
- **Sun direction.** `oje.setLight` is where the light comes from. If your shadows used to be missing, use a positive y.
- **Dev.** Autocomplete shows an example value for every parameter. HTML and APK games show errors in a dialog with the file, line and reason, and buttons to copy, close or restart.

## What's new in 0.10.6

- **APK from an HTML page.** `jdh build apk --html page.html [--editor]` packs one HTML file into an Android app. See [Android](#android-apk-and-aab).
- **File icons (Windows).** `.jb`, `.jbl` and `.jbs` show the JawBreaker icons in Explorer right after installing. `.js`, `.json`, `.yml`, `.txt`, `.md`, `.csv` and similar files get matching icons too, but only when no other program owns that type. "Open with" lists JawBreaker once instead of twice.
- **Terra runs smoother.** Height commands (`tra.setHeight`, `raise`, `flatten`, `smooth`) no longer wait for the background terrain bake, so other runs don't freeze. `tra.setHeight` is about 4.5 times faster.
- **Fixes.** `jaw.saveExFile` accepts docx and xlsx in HTML and APK, and checks the content in the EXE. `tra.setPoliageMipmap` no longer crashes some GPU drivers. Calling `setFullscreen` before the window exists no longer makes it flicker.

## What's new in 0.10.5

- **Input boxes.** `can.setInputBox([x, y], [w, h], "id", "placeholder", color)` puts a text box on the screen, with a caret, selection, copy and paste, IME and Tab to the next box. Read it with `can.input.id.text`, and `can.input.id.done` turns 1 after Enter. `can.setInputMode` switches between text, number, password and multi-line.
- **Outside files.** `jaw.openExFile("png|jpg") as ("v")` lets the player pick a file, `jaw.saveExFile(v, "png")` saves a new one and `jaw.updateExFile(v)` writes it again. The type is checked against the content.
- **Tables and fans.** `dis.setGraph` draws a table (`dis.setGphCont` fills it from a matrix). `dis.setObjFan` draws a sector whose angle and direction can be animated.
- **SVG.** `dis.saveAsSvg("id", "out.svg")` saves an object and its children as a vector image.
- **Libraries in C** can ask for `files.write` and `store`.
- **Dev.** Folder refresh setting, Emulator macros in a side panel, recording keys, and a new app icon that matches this site.
- **Fix.** `isCollided`, `collidedObjId` and `collidedPointX/Y` now see the whole last frame. Before, a short touch such as a bounce often read 0.

## What's new in 0.10.4

- **Classes.** `jaw.setClass`, `run belongClass(…)`, `jaw.hookClass(…) to (…)` and `jaw.runClass`. See [Classes](#classes-new-in-0-10-4).
- **Scene box.** `can.setPIPScene("scene", [x, y], [w, h])` draws another scene, even a 3D one, inside a box on the 2D screen. The scene keeps running and takes clicks. Not in HTML yet.
- **Graphics.** Clouds from `tra.setCloud` cast shadows. Point fog fades where it meets the ground. 2D fog flows along colliders. Software sun shadows include objects off screen.
- **Faster compiled code.** Reading `obj.id.Xpos`, `Ypos`, `Xscale`, `Yscale`, `Xvel` and `Yvel` is about 5 times faster. Run in Dev. uses compiled code on Windows and Linux.
- **Dev.** JSON files are coloured. Typing repaints only the changed lines, so text doesn't flicker. On Linux: the same JSON colours, compiled Run and HiDPI scaling (`JBDEV_SCALE`).

The full list for every version is under Patch notes in Dev.

## When something goes wrong

**The screen opens but nothing moves.** The loop is missing `dis.waitF(1);` (or `oje.waitF(1);` in 3D).

**"Not found" for a command of a sub-library.** Add the parent's `Use` line. `colliders` needs `DisPlayer`, `jook` needs `obJector`, and so on. See the table in [Libraries](#libraries).

**An object falls through the floor.** Drawing and physics are separate. Give the floor a collider with the same id (`col.setCollider` in 2D, `jook.setBox` in 3D), and pin it with `setAnchor("floor", true)`.

**There are no shadows on the ground.** `oje.setLight` takes the direction the light comes from, so y has to be positive for light from above. Up to 0.10.6 shadows were computed the other way round, so old projects may need the sign flipped.

**`dis.setPIPScene` gives a "moved" error.** Since 0.10.7 it belongs to Canvas: `can.setPIPScene` and `can.offPIPScene`.

**`opx.setQuality` or `opx.setMaterial` changes nothing.** They need GPU drawing. Add `Use GLManager call glm;` and `glm.setGL();`.

**A motion or bone "doesn't exist", or a character that doesn't move.** The names come from the model file, and the error message lists the ones it has. If the character stands frozen in the first frame of a motion, `oje.playModelAnim` is probably being called on every pass of the loop.

**`jdh run` says the project is locked.** Someone ran `jdh lock` and a file changed after that. `jdh verify` shows which. Run `jdh lock` again to accept the change, or delete `jdh.lock`.

**A sound or image is refused although the file is there.** Since 0.10.13 the content has to be what it claims to be. A program, archive or web page named `.png` or `.mp3` is not opened. Save the file again from the program that made it.

**The error says `***` instead of a file name.** That is a built program hiding its file names. Run the project in Dev., or put `hide_directory = 0` in `project.jbs`.

**No video on Linux or macOS.** Install ffmpeg.

**`if (x > 0)` is an error.** Conditions use square brackets: `if [x > 0]`.

**A new command doesn't pass the check.** It may be experimental. Turn on experimental features in Settings, under Important.

**Dev. crashes on start.** Hold Shift while opening it to start without plugins. If that doesn't help, run `jdh update --repair`.

Still stuck? Settings → Bug report opens a GitHub issue with your environment filled in.
