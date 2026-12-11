# JDH (JawBreaker Development Helper) — Source

**English** · [한국어](README.ko.md)

## Design philosophy

> To let everyone use the simplicity of Python and the performance of C, through high versatility.

Jawbreaker's syntax, engine, libraries and interop with other languages are all decided against this one sentence.

| Path | Contents |
|---|---|
| `src/jdh.c` | The `jdh` command (library templates · checking · building · adding) |
| `sdk/jdh.h` | The header that libraries include (write it once, in C) |
| `src/jbdev.c` | JawBreaker Dev. — the native Windows editor |
| `editor/native/` | Built-in manual · autocomplete lists · patch notes of JawBreaker Dev. · game templates for HTML · APK export |
| `lite/` | JawBreaker Lite — the web editor (separate product · updated separately) |
| `runtime/` | C runtime source (`jdh build exe` compiles it together with your libraries) |
| `tests/` | Editor tests and test libraries |
| `build-win.bat` | Windows build (needs llvm-mingw) |
| `installer/jdh.iss` | Installer (Inno Setup 6) |
| `.github/workflows/build.yml` | Automatic build on GitHub |

## Build option 1 — let GitHub do it (no PC needed)

1. Create a new repository on GitHub and upload the contents of this folder as they are.
2. In the repository, open the **Actions** tab → **JDH build** → **Run workflow**.
3. When it finishes, download `JDH-Setup` from **Artifacts** at the bottom of that run. It contains `JDH-Setup-<version>.exe`.

## Build option 2 — directly on a Windows PC

1. Download llvm-mingw: from https://github.com/mstorsjo/llvm-mingw/releases take the file whose name ends in `ucrt-x86_64.zip`. Unpack it into this folder under the name `llvm-mingw`.
2. Run `build-win.bat`. You get `jdh.exe` · `jbdev.exe` in `dist\`.
3. Install Inno Setup 6 (https://jrsoftware.org/isdl.php), open `installer\jdh.iss` and press Compile. You get `installer\out\JDH-Setup-<version>.exe`.

## Publishing a new version · updates

- Push a version tag (like `v0.6.0` · it must match `JDH_VERSION` in `win/version.h`) and GitHub builds, tests and publishes it as a release (installer · update files).
- An installed JDH checks for a new version when you open JawBreaker Dev. and asks "Update now?". From the command line: `jdh update`.
- Updates download only the changed files (using the release's change list), verify them with SHA-256, and then replace them all at once. Running it on the same version (`jdh update --repair`) fixes a broken installation.
- To turn the check off, set the environment variable `JDH_NO_UPDATE=1`.

## After installing

- **JawBreaker Dev.** in the Start menu · on the desktop opens the editor.
- You can use `jdh` from the command line (in a new command window).

```
jdh new lib Hello          create a library template
cd Hello
jdh lib check              check it
jdh lib build              build it into Hello-0.1.0.jbx
jdh lib add Hello-0.1.0.jbx <project folder>
```

A built `.jbx` also goes into `lib/` if you open a project in JawBreaker Dev. and import it (the same folder as `.jbl` libraries · the `ext/` folder of older projects is still read).

## Write libraries once, in C

A single `native/Hello.c` is compiled to WebAssembly for the web (Dev. runs · HTML · APK) and together with the runtime for EXEs.
`jdh lib build` compiles it for the web, checks that the declaration (`jdl.json`) matches the commands · values · argument types, and packs it into a `.jbx`. A `lore.md` in the library folder becomes its manual — opening the `.jbx` in the editor shows it (more pages can go in `doc/`).
The compiler (zig) comes with the installer. When you build yourself, put zig in `dist\toolchain\zig` or point to it with the environment variable `JDH_ZIG`.

## Update roadmap

The per-version plan is in [ROADMAP.md](ROADMAP.md).

## AI use

This project was made with the help of AI (Claude).

## License

[Apache License 2.0](LICENSE) — copyright and third-party notices are in [NOTICE](NOTICE).
