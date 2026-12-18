---
title: Vibe coding with JawBreaker
kicker: AI guide · JawBreaker 0.10.4
lede: Describe what you want, let an AI assistant write the .jb code, run it, and tell it what to fix. This page covers how to set that up so the AI writes JawBreaker and not something that only looks like it.
---

## The one problem to solve first

JawBreaker is its own language. Claude, ChatGPT, Gemini and the rest have never seen it in training. Ask one for "a JawBreaker game" with no context and you get code that looks plausible but uses `while`, `if (x > 0)`, `import` and commands that don't exist.

The fix is simple: give the AI the language guide before you ask for anything. With the guide in context, the same models write code that passes the check most of the time.

## Get the guide file

<div class="files">
<a class="file" href="jawbreaker-ai-guide.md" download><b>jawbreaker-ai-guide.md</b><span>English · rules, common mistakes, two working examples, then the full reference of every library</span></a>
<a class="file" href="jawbreaker-ai-guide-ko.md" download><b>jawbreaker-ai-guide-ko.md</b><span>한국어 · same structure, Korean reference</span></a>
</div>

The file has two parts:

1. **Sections 1 to 7**: the grammar rules, the mistakes AIs make most, a 2D and a 3D example that run as they are, and a table of the libraries.
2. **Appendix**: the built-in reference of every library, word for word.

The whole file is long (around 230 KB). If your AI has a small context window, paste sections 1 to 7 plus the appendix of each library you plan to use. For a 2D game that's usually jawbreaker, DisPlayer and colliders.

## Chat assistants (Claude, ChatGPT, Gemini)

1. Start a new chat. Attach the guide file, or paste it in as the first message.
2. Describe the program. Be concrete about what's on the screen and what the keys do.
3. Ask for the whole `main.jb`, not a snippet.
4. Paste it into a JawBreaker project and press Run.
5. If something is wrong, copy the error from the debug log into the chat word for word, with the line it points to.

A first message that works well:

```
I attached the JawBreaker guide. Only use syntax and commands that are in it.

Make a 2D game in one main.jb:
- a ship at the bottom that moves with left/right
- space shoots a bullet upward
- a row of 8 blocks at the top; a bullet that touches a block removes both
- show the score in the top left

Use DisPlayer and colliders. Give me the complete file.
```

The line "only use syntax and commands that are in it" does a lot of work. Leave it in.

## Coding agents (Claude Code, Cursor, Codex)

Agents that can run commands do better, because they can check their own work.

1. Copy `jawbreaker-ai-guide.md` into the project folder.
2. Tell the agent to read it before writing code. If your agent reads a rules file automatically (`CLAUDE.md`, `AGENTS.md`, `.cursorrules`), put a line there that points to the guide.
3. Let it use `jdh`:

```
jdh check                                         check every file, run nothing
jdh run --shot frame.png --shot-at 2000 --hide    run 2 s, save one frame, quit
```

`jdh check` prints errors as `file:line`. That's the fastest loop: the agent writes, checks, fixes, and only then runs. `--shot` gives an agent that can read images a way to see the result without you.

A rules-file line you can copy:

```
This project is written in JawBreaker (.jb). Read jawbreaker-ai-guide.md before
editing code and use only the syntax and commands in it. After every change run
`jdh check` and fix all errors before telling me you're done.
```

## What AIs get wrong

Even with the guide, these come up. If you see one, point the AI at it by name.

| Wrong | Right |
|---|---|
| `if (x > 0)` · `while (…)` | `if [x > 0]` · `loop [x > 0]{ }` |
| `for (int i = 0; i < 10; i++)` | `loop [for (10)]{ }` |
| `k++` | `k += 1;` |
| `int hp = 10;` at the top, `let`, `const` | `var int call hp = 10;` (or the short `int hp = 10;`) |
| `return a + b;` | `returnVal(a + b);` |
| code at the top level | everything inside `run{ }` |
| `import` · `#include` | `Use DisPlayer call dis;` |
| `str(n)` · `toString()` | `"" + n` |
| indexes from 0 | indexes from 1 |
| a drawing loop with no wait | end each pass with `dis.waitF(1);` |
| `Use colliders` alone | also `Use DisPlayer` (sub-libraries need their parent) |
| expecting a box to fall | add physics with the same id: `col.setCollider` (2D), `jook.setBox` (3D) |

Two more that are easy to miss:

- **Order at the start of a 2D program:** `setDisplay()`, then `setResol(…)`, then `setupObject()`, then objects.
- **Waiting inside a function used in an expression.** It runs to the end at once, so `wait` and `waitF` can't be used there. Move the waiting into `run`.

## Working in small steps

The AI does best when each request is small and can be tested.

1. Get something on screen first. One object that moves.
2. Add one rule at a time: collisions, then score, then a menu.
3. After each step, run it. Don't stack three untested changes.
4. When the AI suggests a command you haven't seen, search for it in the built-in reference (or the [library reference](index.html#reference)). If it isn't there, it doesn't exist. Tell the AI which section to use instead.
5. Keep object ids short and consistent (`ship`, `bullet1`). Ask the AI to list the ids it uses when the file gets long.

If a chat gets long and the AI starts slipping back to C-like syntax, start a new chat with the guide and the current `main.jb`.

## Prompts that help

- "Before writing code, list which libraries and commands from the guide you will use."
- "This line gives the error below. Quote the part of the guide that covers this command, then fix it."
- "Rewrite only the function `spawn()`. Keep everything else the same."
- "Explain what each `run` block does in one line."

## Limits

- **Lite** (the browser version) has no `Zerver`, `Locmitt`, `.jbx` libraries, Python or C. Tell the AI if you're targeting Lite.
- **Experimental features** (marked in the patch notes) only pass the check when experimental features are on in Settings.
- The guide covers 0.10.4. Commands added later won't be in it. Download the guide again after you update.

## Everything else

The [manual](index.html) covers installing, the editor, the language and building EXE, HTML and APK files.
