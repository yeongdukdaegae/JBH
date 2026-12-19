---
title: Extensions
kicker: JawBreaker 0.10.4
lede: Three file types add to JawBreaker. A `.jbl` is a library written in JB. A `.jbx` is a library written in C. A `.jbp` is a plugin that changes the editor.
---

## At a glance

| File | Written in | What it changes | Runs in | Made with |
|---|---|---|---|---|
| `.jbl` | JB | your game: new functions and variables | Dev., EXE, HTML, APK, Lite | any text editor |
| `.jbx` | C | your game: new commands and values | Dev., EXE, HTML, APK (not Lite) | `jdh new lib` · `jdh lib build` |
| `.jbp` | C or C++ | JawBreaker Dev. itself: menus, buttons, panels, themes | Dev. on Windows, Linux and macOS | `jdh plugin new` · `jdh plugin pack` |

A `.jbl` or `.jbx` goes into the project's `lib/` folder and travels with the game. A `.jbp` is installed once into Dev. and never ends up in a game.

## .jbl: libraries in JB

A `.jbl` file is plain JB code with a `Lib id` line at the top. It holds `var` and `func` only, so it has no `run{ }` of its own. Use it to share helpers between files or projects: score keeping, menus, text formatting, small game rules.

### Example

`lib/greet.jbl`

```jb
Lib id greet;
Use jawbreaker call jaw;

var int call said = 0;

func hello(string who){
    said += 1;
    print("Hi " + who + " (" + said + ")");
}
func string shout(string s){ return(s + "!"); }
```

`main.jb`

```jb
Use jawbreaker call jaw;
Use greet call g;

run{
    g.hello("Mina");
    print(g.shout("ready"));
    jaw.terminate();
}
```

A library can sit under a parent with `Lib id greet parent base;`. It then inherits the parent's functions and variables, and the parent has to be in the `Use` lines too. A `.jbl` can load other libraries with its own `Use` lines.

### Where it is used

- `jdh new server <name> jb` puts `lib/zerkit.jbl` into the server project. It wraps the `Zerver` library with logging and HTTP helpers. Open it as a full example.

### Links

- [Writing your own .jbl library](../docs/#writing-your-own-jbl-library) in the manual
- [Library reference](../docs/reference/) for everything a `.jbl` can call
- [zerkit.jbl](https://github.com/yeongdukdaegae/JBH/blob/main/sdk/libs/zerkit.jbl) on GitHub

## .jbx: libraries in C

A `.jbx` is a library written once in C and packed into one file. Dev., HTML and APK compile the C to WebAssembly. An EXE compiles it together with the runtime. Your game calls it like any built-in library. Use it for work that is slow in JB, for code you already have in C, or for features that need the engine's C API (drawing, objects, files, network, servers).

### Steps

```
jdh new lib Hello                     → Hello/ (jdl.json · native/Hello.c · lore.md · lang/)
cd Hello
jdh lib check                         → checks jdl.json against the C and compiles it once
jdh lib build                         → Hello-0.1.0.jbx
jdh lib add Hello-0.1.0.jbx <project> → copies it into <project>/lib/
```

`jdh lib list <project>` shows the libraries in a project and `jdh lib remove <id> <project>` takes one out.

### Example

`jdl.json` declares what the game can call.

```json
{
  "jdl": 1,
  "id": "Hello",
  "version": "0.1.0",
  "requires": { "engine": ">=1.6", "libs": [] },
  "permissions": [],
  "commands": {
    "hello": { "params": ["string"] },
    "reset": { "params": [] }
  },
  "values": { "count": "int" },
  "native": ["native/Hello.c"]
}
```

`native/Hello.c` implements it.

```c
#include "jdh.h"
#include <stdio.h>

static int count;

JDH_COMMAND(hello, const char *name) {
    char line[256];
    count++;
    snprintf(line, sizeof line, "%s, %s", jdh_t("HELLO"), name);
    jdh_log(line);
}
JDH_COMMAND(reset, void) { count = 0; }
JDH_VALUE(int, count) { return count; }
```

`main.jb` uses it.

```jb
Use jawbreaker call jaw;
Use Hello call hi;

run{
    hi.hello("Mina");
    hi.hello("Joon");
    print(hi.count);
    jaw.terminate();
}
```

### Good to know

- Commands don't return anything. Return data through a value (`JDH_VALUE`), or declare `"returns": "int"` and write a `JDH_FUNCTION`.
- `JDH_INIT()`, `JDH_FRAME(dt)` and `JDH_STOP()` run at start, every frame and at the end.
- List and matrix parameters such as `"[float, ...]"` or `"matrix[2, 3]"` arrive as C arrays. The header lists every type.
- Engine features need a permission in `jdl.json`: `draw`, `objects.read`, `objects.write`, `files.read`, `network` or `server`.
- Visible text goes into `lang/<language>.json` and is read with `jdh_t("KEY")`.
- `lore.md` becomes the library's manual. Dev. shows it when you open the `.jbx`.
- Lite can't load `.jbx` files.

### Links

- [sdk/jdh.h](https://github.com/yeongdukdaegae/JBH/blob/main/sdk/jdh.h): the C API, with every macro and type
- [ServerKit](https://github.com/yeongdukdaegae/JBH/tree/main/sdk/libs/ServerKit): a full `.jbx` source (an HTTP server)
- [Libraries in C](../docs/#libraries-in-c) in the manual

## .jbp: plugins for Dev.

A `.jbp` is a plugin package for JawBreaker Dev. It changes the editor, not your game: menu entries, shortcuts, toolbar buttons, tool panels, autocomplete entries, themes and event hooks. One `.jbp` can carry a Windows `.dll`, a Linux `.so` and a macOS `.dylib`, and Dev. loads the one that fits.

The official plugins are all `.jbp` files: Emulator (runs the game in a tab with save points, macros and a recorder), ModelList, LayerCake, Styler and forest.

### Steps

```
jdh plugin new hi              → hi/ (hi.c · plugin.json · lang/)
jdh plugin build hi --all      → hi.dll · hi.so · hi.dylib
jdh plugin pack hi             → hi.jbp
jdh plugin install hi.jbp      → copies it into Dev.'s plugin folder
```

Then turn it on in Settings under Important → Apply plugins and press "Save and restart". You can also install from Dev. with "Install plugin (.jbp)".

### Example

`hi/hi.c` adds a menu entry with a shortcut and a toolbar button. Both insert a line at the cursor.

```c
#include "jdh_plugin.h"
static const JdhHost *H;
static const wchar_t *T(const wchar_t *key) { return jdhTr(H, L"hi", key, key); }
static void hello(void *ud) { (void)ud; H->replace(L"print(\"hi\");"); }

JDH_PLUGIN int jdh_plugin_init(const JdhHost *h) {
    if (h->api < 2) return 0;
    H = h;
    h->command(T(L"MENU"), L"Ctrl+Alt+H", hello, NULL);
    h->button(L"✦", T(L"BUTTON"), hello, NULL);
    h->log(T(L"LOADED"));
    return 1;
}
JDH_PLUGIN void jdh_plugin_stop(void) {}
```

`hi/plugin.json` names it and lists the binaries.

```json
{
  "id": "hi",
  "name": "hi",
  "version": "1.0",
  "api": 2,
  "jdhMin": "0.10.4",
  "dll": "hi.dll",
  "so": "hi.so",
  "dylib": "hi.dylib"
}
```

### Good to know

- Plugins run inside Dev. with the same rights, so only install ones you trust.
- A plugin can change how the editor looks and behaves, but it can't change the compiler. Checking, running and building stay untouched.
- If a plugin crashes Dev., Dev. turns it off on the next start. Hold Shift while opening Dev., or start it with `--no-plugins`, to open without any plugins.
- For one source that builds on every OS, use only the OS-common `u*` and `cv*` functions (UTF-8 text, `JdhColor`, canvas numbers). `sdk/plugins/cvdemo` shows how.
- Visible text goes into `lang/<language>.json` and is read with `T(L"KEY")`.

### Links

- [sdk/jdh_plugin.h](https://github.com/yeongdukdaegae/JBH/blob/main/sdk/jdh_plugin.h): the plugin API (API II)
- [sdk/plugins/hello](https://github.com/yeongdukdaegae/JBH/tree/main/sdk/plugins/hello): menu, autocomplete, manual page, panel and events
- [sdk/plugins/cvdemo](https://github.com/yeongdukdaegae/JBH/tree/main/sdk/plugins/cvdemo): the OS-common API
- [All sample plugins](https://github.com/yeongdukdaegae/JBH/tree/main/sdk/plugins), including Emulator, LayerCake and Styler
