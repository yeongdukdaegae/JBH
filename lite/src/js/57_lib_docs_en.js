const BUILTIN_SRC_EN = `// jawbreaker — core built-in library (read-only reference)
//
// ── Project layout ─────────────────────
//   projectFolder/
//     project.jbs      exactly one at the root; marks the folder as a project
//     main.jb          code file (.jb)
//     lib/             library files (.jbl) · user libraries (.jbx)
//       base.jbl       Lib id base;
//       greet.jbl      Lib id greet parent base;
//
// ── project.jbs format ─────────────────
//   jbs 1              (first line, required)
//   name = Name
//   main = main.jb     ▶ the file Run starts
//
// ── Code files (.jb) ───────────────────
//   Use jawbreaker call jaw;     use a library id under an alias
//   var type call name = value;  the top level allows only Use, var, func, run
//   var public type call name;   a variable shared by the whole project (every .jb · .jbl)
//                                · no value at declaration → set it in run with name = value;
//                                · the same declaration in another file is the same variable (same type)
//   var private type call name = v;   only inside run · not readable as obj.id.name (a hidden variable of object code)
//                                · declared once per run — running this line again (loop · goTo) is an error
//   run{ ... }                   code runs only inside run! Several run blocks run at the same time
//   run call name{ ... }         give this run a name (id) — used by jaw.breakRun · freezeRun · reviveRun · runState (with setCore: run call name setCore(n){ … })
//                                · without a name: a fixed id xxxx-xxxx-xxxx-xxxx from the file path + which run it is (same every run · jaw.runId())
//                                (top-level vars are shared · use wait to order them ·
//                                 terminate or an error in one run stops them all)
//
// ── Commands (jaw.command or just command) ──
//   print(value) / log(value)  print to the debug log
//   wait(ms)              wait ms milliseconds
//   isKeyInput("key")     1 while that key is held, otherwise 0  (bit · in expressions)
//   fileExists("path")    1 if that file is in the project, otherwise 0  (bit · in expressions)
//                         · path: from the project root (./ ../ = from this file) · a folder gives 1 if it has files
//                         · also sees files made by genJson in this run · C executable: from the folder it runs in
//                         · e.g. if [jaw.fileExists("save/s.json")]{ jaw.loadJson("save/s.json", "sav"); }
//                         · letters "a"–"z" · digits "0"–"9" · "space" "enter" "esc" "tab" "backspace"
//                           "up" "down" "left" "right" "shift" "ctrl" "alt" (case doesn't matter)
//                         · letters are also found by key position (other layouts / IMEs) · even a quick press stays 1 for at least 1 frame
//                         · every key while the display (DisPlayer) is open · without a display, only keys pressed
//                           outside the editor's text area (press keys right after clicking Run)
//                         · keys pressed with keyClick / keyPush and buttons bound with can.bindInput count too
//                         · e.g. if [jaw.isKeyInput("right")]{ obj.p.Xpos = obj.p.Xpos + 4; }
//   keyClick("key")       act as if the key was tapped (isKeyInput is 1 for 1 frame)
//   keyPush("key")        act as if the key is held down (1 until keyRlse)
//   keyRlse("key")        release a key pressed with keyPush · keyClick (a real key is 0 once you let go)
//   terminate()           end everything that is running (every run block too)
//   terminateThis()       end only this run{ } block (also from inside a function · other runs · the screen keep going)
//   sendto("path")        move on to a .jb file in the project — this run ends here (it doesn't come back)
//                         · the next line doesn't run · other run{ } blocks of the same file go on · the display · objects · sound stay
//                         · files may keep sending to each other (menu → game → menu …, no limit)
//                         (relative to the project root; ./ ../ are relative to this file; the path must be a quoted constant)
//   setup("path")         run a .jb file in the project alongside (continues without waiting)
//                         · the program ends only after files started by setup finish
//   deBug("path") save as ("id");   run alongside like setup — an error in that file does not stop the program, only that file ends
//                         · the error stays in id: id.bugOn (1 if one happened) · id.bugMsg (message) · id.bugLine (line) · id.bugFile (file) · id.running (1 while running)
//                         · logged as ⚠ debug 'id' — file:line · id is a name of letters · digits · _ · the same id again stops the earlier one
//   termDebug("id")       stop a file started with deBug and remove its entry (id.… then reads 0 · "")
//   breakRun("id")        stop the run with that id (ends at its next statement · does not run again)
//   freezeRun("id")       freeze the run with that id (stops where it is · remaining wait time stops too)
//   reviveRun("id")       revive a frozen run (continues from where it froze · a stopped run is not revived)
//                         · "id" = a run of plain code · "id.object" = a run bound to that object (only in files with Use DisPlayer)
//                         · several runs with the same id: all of them · a run that freezes itself needs another run to revive it
//   runState("id")        value: 0 running · 1 frozen · 2 ended (stopped · reached the end)
//   classes (runners) (0.10.4) — objects with no position or shape (ghosts) · not tied to scenes · a bundle of part runs
//   run belongClass("ai", "hp"){ ... }   makes this run a part of the classes (several allowed) · does not start by itself · jaw.belongToClass("ai"); at the top of a run does the same
//   jaw.setClass("ai");                  loads the class — its part runs start at once · one per name (a second call is ignored) · file vars are per class · stop it per run (jaw.terminateThis · breakRun)
//   jaw.hookClass("ai") to ("enemy");    hooks the class to an object — one instance per object (own file variables · id "&" (or "") · obj.Xpos = that object) · it exists only while that object exists (stops when removed · restarts when re-created)
//   jaw.runClass("ai");                  runs the part runs once each, in order, like a bundle of functions (inside this run · then the next line)
//   runId()               value: id of the current run (run call name · otherwise the fixed hex id)
//   throw("message")      raise an error on purpose — kept in the id inside a deBug file, otherwise stops like any error
//   goTo(line)            jump to the statement on that line and continue from there (the number in the editor's gutter)
//                         · only to a statement in the current block or a block around it (e.g. leave a loop and go back up)
//                         · not into an inner block · another function · another run · the line must start a statement
//                         · e.g. go back to the line that draws a menu — goTo(42);   · the C conversion needs a number constant
//                         · adding or removing lines above changes the numbers
//   break()               leave the loop — exits the innermost loop
//                         (inside an if outside any loop: leaves that if)
//   return()              back to the loop's start — the innermost loop's condition check
//                         (inside an if outside any loop: back to that if's condition)
//   returnVal(value)         in a value-returning function: return that value and leave (see Libraries)
//
// ── Syntax ─────────────────────────────
//   var type call name;          types: int float string bit  (matrix · list below)
//   type name; · type name = value;   short form (no var · call) — int a = 5;  float b;  matrix[2, 2] m;  public int hp;  (Type-named types use var … call)
//   name = value;
//   a % b                        remainder — 7 % 3 → 1 · floats too (7.5 % 2 → 1.5) · dividing by 0 is a run error · e.g. if [tick % 180 == 0]{ }   (every 3 s at 60 fps)
//   name += value;               compound assignment (0.10.0b) — same as name = name + value; · -= *= /= too
//                                list items · matrix elements · obj.id.Xpos too: l[2] += 1; · m[1, 2] *= 2; · obj.p.Xpos += 4;
//                                strings append with +=: s += "!"; · the old form (k = k + 1;) still works
//   name++; · name--;            add 1 · subtract 1 (++name; · --name; too) — int · float variables · list items · matrix elements · obj.id.Xpos · only as its own statement (not print(i++);)
//   "text %name% text"           %name% → the variable's value (%alias.var% works too, %% = a % sign)
//   "Wild %dex[n]% appeared!"   %list[index]% · %matrix[row, col]% · %c[1][2]% too (an expression inside the brackets)
//   "Wild " dex[n] " appeared!" a value written right before or after a string is joined (= "Wild " + dex[n] + " appeared!")
//                                · put spaces inside the quotes · e.g. print("Lv." lv "  HP " hp * 2);
//   [[www.example.com]]          hyperlink — written outside the quotes (joined to strings) · yellow by default · [[address|#ff0000]] for that color
//                                underlined in print and text objects · clicking opens the browser (https:// when no scheme)
//                                e.g. print("Visit: " [[www.example.com]]);  dis.setText([0, 0], [[jaw.dev|#4de2b4]], "lnk", 30, false, "#ffffff");
//   if [condition]{ } else if [condition]{ } else{ }
//   loop [condition]{ }          repeat while the condition is true (instead of while)
//   [cond] and [cond]            chain several bracket conditions (if · loop)
//                                and · or · xor (exactly one) · nand · nor · not [cond] · && · || work too
//                                precedence not > and · nand > xor > or · nor  ·  group with ( )
//                                e.g. if [hp > 0] and not [jaw.isKeyInput("esc")] or ([x < 0] xor [y < 0]){ }
//   loop{ }                      repeat forever (end with break() or terminate())
//   loop for 1000{ }             repeat for 1000 milliseconds (the end time is set at the start · checked before each pass)
//   loop [condition] for 3000{ } repeat while the condition holds and 3000 ms haven't passed
//                                break() · return() work as usual · wait · waitF inside are fine
//   loop [for (10)]{ }           repeat 10 times (0.10.0b) — the count is read once at the start · decimals dropped · 0 or less = no pass
//                                break() · return() work as usual (return() counts as a pass) · not chained with other conditions · works with loop for ms
//
// ── Matrices ───────────────────────────
//   var matrix[rows, cols] call m;      a matrix of floats (indexes start at 1)
//   var public matrix[1, 4] call coord; public works too
//   m = [1, 1, 4 | 5, 1, 4];            , = next column · | = next row (sizes must match)
//   m[1, 4] = 4;                        one element reads and writes like a float variable
//   var float call x = m[2, 1];
//   print(m);  "value %m%"              → [1, 1, 4 | 5, 1, 4]
//
// ── Lists ──────────────────────────────
//   var list call myList;            an empty list (items are numbers or strings · mixing is fine)
//   var list call b = [1, 2, "three"];  start with items
//   myList[a]                        the a-th item (indexes start at 1) — change it: myList[2] = "x";
//                                       assigning past the end grows the list to that index · the gap items are 0
//                                       (b = [1, 2]; b[5] = 9; → [1, 2, 0, 0, 9] · reading must stay in range)
//   myList.add(value);               add at the end
//   myList.insert(index, value);     insert at that position (later items shift back)
//   myList.remove(index);            remove that item
//   myList.clear();                  remove everything
//   myList.length                    number of items (int)
//   myList.find(value)               index of the first match (0 if none)
//   print(myList);  "%myList%"    → [1, 2, "three"]
//   · an item used where a number is expected must be a number, where a string is expected a string
//     (checked when it runs: var int call x = b[1] + 1;   var string call s = b[3];)
//   · item + item joins text if either is a string, otherwise adds · - * / calculate as floats
//   · b = a; copies (changing b leaves a alone) · not allowed as function parameters (use a public list)
//
// ── compound ───────────────────────────
//   like a list, but an item can be anything: number · string · matrix · list · compound
//   var compound call c = [1, "name", [1, 2 | 3, 4], b];   (b is a list variable)
//   c.add(m);  c.insert(1, b);  c.remove(2);  c.clear();  c.length  c.find(value)   same as lists
//   c[3][1, 2]                          an element of a matrix item (change it: c[3][1, 2] = 5;)
//   c[4][2]                             an item of a list · compound item (change it: c[4][2] = "x";)
//   var matrix[2, 2] call m2 = c[3];    taking an item out checks the expected type when it runs
//   var list call l2 = c[4];            (matrices including size · list · compound · number · string)
//   print(c);                           → [1, "name", [1, 2 | 3, 4], [1, 2, "three"]]
//   · items are copied in (changing the original variable later leaves c alone) · == and find compare all the way in
//   · a list still holds only numbers and strings — use compound for matrices and lists
//   · a [ … ] inside a compound is a compound when it holds strings · lists · another [ … ] etc., and a matrix when it holds only numbers (like an [x, y] position)
//       var compound call party = [["Pikachu", 35, [0, 0]], ["Squirtle", 44, [1, 2]]];   → party[2][1] = "Squirtle" · party[1][3] = [0, 0] (matrix)
//       party.add(["Bulbasaur", 45, [3, 3]]);   party[1] = ["Raichu", 60, [0, 0]];   party[1][2] = party[1][2] - 10;
//       var compound call bag = [];         [] = an empty list · compound
//
// ── user-defined types (Type · 0.10.1) ──
//   Type Vec{ var float call x; var float call y; }          a field is var type call name; (default: = value)
//   Type Monster{
//       var string call name = "slime";   var int call hp = 30;
//       var Vec call pos = Vec(1.5, 2);   var list call tags = ["a"];   var compound call bag = [];
//   }
//   var Monster call m;                 every field gets its default (none written: 0 / "" / [] / zero matrix / that type's default)
//   var Monster call o = Monster("orc", 80);   fields in order · the rest take defaults · Monster() = all defaults
//   o.hp = o.hp - 5;   o.pos.x = 10;   o.tags[2] = "boss";   print("%o.name%");
//   · a type name is one per project · made in any .jb · .jbl, usable in every file (start it with a capital letter)
//   · field names · types are checked before running (o.hpp · o.hp = "x" get a red line) · a field default may only use numbers · text · [ ] · arithmetic · making another type
//   · copied like a value — after var Monster call b = o; changing b leaves o as it was · also copied when passed to and returned from functions
//       func Monster hurt(Monster m, int d){ m.hp = m.hp - d; returnVal(m); }      o = hurt(o, 15);
//   · ==  != compare every field · print · "" + o → Monster{name: "orc", hp: 80, …}
//   · cannot go in a list → put it in a compound (var compound call ms = [m, o];)
//       take it out into a typed variable: var Monster call b = ms[2];   (not ms[2].name directly — the type is only known when running)
//   · JSON: toJson(o) → {"name":"orc","hp":80,…} · Monster(fromJson("…")) fills fields by name from a compound (missing fields take defaults)
//   · data · Store (db.set / db.get) · the network carry it as JSON with field names
//   · a type cannot hold itself as a field (Type Node{ var Node call next; } is an error) — use a compound field for many
//
// ── function values (func types · 0.10.1) ──
//   func float dbl(float x){ returnVal(x * 2); }
//   var func(float) float call f = dbl;      a function type = func(parameter types, …) return type (types only, no names)
//   f(3);   var float call y = f(3) * 2;     call through the variable — as a statement or in an expression (in an expression, like any function, it cannot wait)
//   var func(string) call h = noop;         no return value → leave the return type out (cannot be called in an expression)
//   func float twice(func(float) float g, float x){ returnVal(g(g(x))); }       twice(dbl, 3) → 12
//   func func(float) float pick(bit big){ if [big]{ returnVal(sq); } returnVal(dbl); }    a function that returns a function
//   · what goes in: named funcs (this file · jaw.extends parents · library functions fx.half) · method values (objectId.function) · anonymous functions — closures that capture outer variables work too (see anonymous functions below)
//   · parameter and return types must match exactly (checked before running) · a function must be given when declared (no empty function value)
//   · a .jb function runs on the variables of the file (object) where the value was made · a library function on its library's variables (same as calling it directly)
//   · as a type field: Type Button{ var func(string) call onClick = noop; }   (a default function name is required)
//       to call it, take it into a variable first: var func(string) call h = b.onClick; h("a");   (not b.onClick("a") directly)
//   · ==  != : the same function? · print · "" + f → <func dbl(float) float>
//   · it points at code, not data — cannot go into lists · compound · data · toJson · Store · the network · as (nor can a type with a function field)
//   · not as a public variable · a function-type variable cannot share its name with a function (f(…) would be ambiguous)
//   · method values: var func(int) call heal = hero.heal;   heal(5); = hero.heal(5);  (runs on that object's file · variables when called · runtime error if the object is gone)
//   · anonymous functions: func(type name, …) returnType { … }   anywhere a value goes — pass it · a variable · type fields take named functions only
//       var func(float) float call tri = func(float x) float { returnVal(x * 3); };     apply(func(float x) float { returnVal(x + 1); }, 2)
//       using an outer (run · function) variable captures it (closure) — its value is copied when the function is made (later changes outside do not affect it · each loop pass keeps its own value)
//       a value-captured variable is read-only — to change it capture it with ref(name, …): it shares the same slot as outside (changes show outside · it lives on after the outer function ends)
//       var int call count = 0;   var func() int call next = func() int ref(count) { count = count + 1; returnVal(count); };
//       · file variables (top-level var) are always shared (no ref needed) · parameters and string parameters cannot be ref · print → <func(float) float>
//   · straight onto a server route: zer.handle("srv", "GET /api/score", score);  — see the Zerver docs
//
// ── data (raw bytes) ───────────────────
//   var data call d = value;       "data" (a bundle of bytes) that takes anything and goes into anything
//                                · number → 8-byte float · string → UTF-8 · matrix · list · compound → JSON text
//   var int call n = d;            reading it forces the bytes into the receiving type — skipped if they do not fit
//                                · numbers only from 8 bytes · strings only from valid UTF-8 · list · matrix · compound only from JSON [ ]
//                                · when skipped: an assignment keeps the old value · a declaration · parameter gets the default
//   print(d);   "" + d             shown as hex (over 64 bytes: the first 32 bytes … (size B))
//                                · no calculation (+ - == …) · cannot go into a list · compound (move it into another type first)
//   data.d.getPart(start, end)     the bytes of that range (data · in expressions) — indexes from 0 · end excluded (getPart(0, 4) = first 4 bytes)
//                                · out-of-range parts are cut off · end < start gives empty data
//   data.d.setPart(start, end, v); replace that range with the bytes of v (the length may differ · start = end inserts)
//                                · data connected to the camera · microphone is disconnected first (the bytes of that moment are changed)
//   jaw.copyFileData("path") as ("var"); put a project file's bytes into a data variable (files written this run too)
//   jaw.overWriteFile(v, "path");  overwrite a file with the bytes of v · written to the same place as genJson
//   jaw.openExFile("png|jpg") as ("v");  open an outside file with a picker into a data · string variable · extension and content type check (path form: EXE only)
//   jaw.saveExFile(v, "png|jpg");  write a new file with a save dialog (browsers without one download it) · jaw.updateExFile(v); write again to the opened file · jaw.exFile = its name
//                                · cannot write code (.jb · .jbl) · project.jbs · libraries (.jbx)
//
// ── Math functions (in expressions · jaw.sin(30) works too) ──
//   sin(deg) cos(deg) tan(deg)         angles are in degrees by default   sin(30) → 0.5
//   sinRad(x) cosRad(x) tanRad(x)      the Rad suffix = radians   sinRad(pi() / 2) → 1
//   asin acos atan atan2(y, x)         results in degrees  (asinRad … atan2Rad give radians)
//   sqrt(x) pow(a, b) ln(x) log10(x)   pi()
//   abs(x) min(a, b) max(a, b)         int when all values are ints
//   floor(x) ceil(x) round(x)          → int
//   digits(x)                          → int · digits in the integer part (12345 → 5 · -987.6 → 3 · 0 → 1)
//   random(a, b)                       random number from a up to (not including) b
//   values that can't be calculated (sqrt(-1), asin(2) …) are run errors
//   no matrix-to-matrix + - yet (elements can be calculated)
//
// ── String functions (in expressions · jaw.strLen(s) works too) ──
//   characters are numbered from 1 · a Hangul syllable or an emoji is one character
//   strLen(s)                       number of characters → int   strLen("abc") → 3
//   subStr(s, from, count)          count characters from the from-th   subStr("Jawbreaker", 4, 5) → "break"
//   charAt(s, n)                    the n-th character ("" if none)
//   findStr(s, t)                   position of the first t → int (0 if none)
//   replaceStr(s, old, new)         replace every old
//   upperStr(s) · lowerStr(s)       A-Z upper · lower case
//   trimStr(s)                      remove spaces · line breaks at both ends
//   startsWith(s, t) · endsWith(s, t)   1 (bit) if s starts · ends with t
//   toInt(s) · toFloat(s)           string → number (0 if it isn't a number)   toInt(" 42 ") → 42
//   splitStr(s, sep)                split into a list — only straight into a list variable
//                                   var list call a = splitStr("a,b,c", ",");   (sep "" = one character each)
//   joinStr(list, sep)              join the items into text   joinStr(["a", 1], "|") → "a|1"
//   toJson(v) · fromJson("…")       value → JSON text · JSON text → compound ({ } → [["name", value], …] — read with c["name"] · error on that line if wrong)
//   urlEncode(s) · urlDecode(s)     text for a URL (%XX) · back (+ → space)
//   base64(s) · fromBase64(s)       UTF-8 → base64 · back ("" if wrong)
//   sha256Str(s)                    SHA-256 (64 hex characters · do not store passwords as they are — mix with randomToken)
//   randomToken(n)                  n hex characters from a secure random source (1 ~ 1024 · login tokens …)
//   number → string: "" + value   (e.g. "score: " + score)
//
// ── Current time (in expressions · values · this computer's time zone) ──
//   jaw.nowYear · jaw.nowMonth · jaw.nowDate   year · month (1 – 12) · day (1 – 31) → int
//   jaw.nowDay                      day of the week → int (0 Sun · 1 Mon · 2 Tue · 3 Wed · 4 Thu · 5 Fri · 6 Sat)
//   jaw.nowHour · jaw.nowMinute · jaw.nowSecond · jaw.nowMilli   hour (0 – 23) · minute · second · millisecond (0 – 999) → int
//   jaw.nowTime                     seconds since 1970-01-01 UTC → float (fraction = milliseconds · for timing)
//   jaw.setFps(n);                frames per second (1 – 1000 · default 60) — drawing, oje.waitF / frame waits and click checks all follow it · above the monitor refresh rate (e.g. 165 Hz) it stops at the refresh rate · movement timed with jaw.now stays the same at any rate
//   jaw.maxCore                    number of cores in use now → int (the value set with jaw.setMaxCore · the chosen count when automatic)
//   jaw.nowUtc                      the UTC offset in use (hours) → float — at first this computer's time zone (Korea = 9 · exported HTML · APK use the browser's)
//   jaw.timeSetUtc(hours);          from then on nowYear ~ nowSecond · nowDay are UTC+hours (-14 ~ 14 · 9 = Korea · 5.5 = India · nowTime · nowMilli unchanged)
//                                   · a client can send its jaw.nowUtc to the server so times are stamped in that person's zone
//   read fresh every time · works inside strings too: print("%jaw.nowHour%:%jaw.nowMinute%");
//   jaw.setAlert("text");          shows a system notification now (Windows bottom right · phone notification bar · browser notification · visible even when the window is covered · the game does not stop)
//   jaw.setAlert("text") for ms;   notifies after that time — EXE · APK: even after the app is closed (e.g. for 3600000 = in one hour) · HTML: only while the page is open
//                                  phones and browsers ask for permission once · if the browser cannot show it, a bar appears on the page for a moment · up to 10 per second · with the app closed a phone may be a few minutes late (battery saving) · on Linux · macOS logging out cancels it
//   jaw.clearAlert();              cancels every scheduled notification (an app that schedules on every start should call this first)
//   jaw.getInputPermit();                  asks the person for permission to control the mouse · keyboard of the computer (once per start · refusing is the default) · granted? = jaw.hasInputPermit (bit)
//   jaw.compClick("ctrl, a, lmb");         presses and releases in the written order · jaw.compHold("shift"); keeps down · jaw.compReleaseKey("shift"); lets go (everything is released when the program ends)
//   jaw.moveCs([800, 450]) for 500 ease "sin";   moves the cursor to a screen position (pixels · top left of the main screen is 0, 0) · this run waits during for (ms) · ease = a name ("linear" · "sin" · "sinleft" · "sinright") or a number 0 ~ 6 · both optional (moves at once)
//                                          · EXE only (Windows · Linux X11 · Mac) · not in HTML · APK · Lite · an error without permission · on a Mac the Accessibility permission of the system is needed too
//   jaw.copyText("text");          puts text on the clipboard (EXE · HTML · APK)
//   jaw.pasteText() as ("s");     the clipboard text → a string variable (empty or unreadable → "" · HTML: the browser asks for permission · waits up to 10 s)
//                                   · e.g. copy a Locmitt code to send it by messenger, then paste the code you got back
//   jaw.textInput(1);              turns text input on (0 = off) — uses the device's own input method (Korean etc.) · on phones (HTML · APK) tapping the screen opens the keyboard
//   jaw.inputText                  the typed text → string (incl. text being composed) · jaw.inputDone → bit (1 after Enter)
//   jaw.setInput("");              replaces the input line (usually "" to clear) · resets inputDone — after Enter nothing more is taken until this is called
//                                   · Ctrl+V paste · Ctrl+C copy the line · e.g. if [jaw.inputDone == 1]{ print(jaw.inputText); jaw.setInput(""); }
//   jaw.Lang                       the player's language → string — ko · en · ja · zh-CN · zh-TW · others the first part (fr · de …) · e.g. if [jaw.Lang == "ko"]{ print("안녕"); }
//   e.g. if [jaw.nowDay == 0 or jaw.nowDay == 6]{ print("weekend"); }
//
// ── Network · servers · web APIs → Zerver.jbl (Use Zerver call zer;)
//
// ── C · C++ sub-languages (JawBreaker Dev.) ──
//   Use c "lib/x.c" call m;   ·   Use cpp "lib/x.cpp" call v;
//   C side: #include "jdh.h"  JB_EXPORT int add(int a, int b) { return a + b; }   → var int call n = m.add(1, 2);
//   types: int · bool (bit) · double (float) · const char * (string) · void — jdh compiles them when running · exporting
//   Use cs "lib/X.cs" call k;   C# [JbExport] public static methods (int · bool · double · string) — EXE only · needs the .NET SDK
//
// ── Saving JSON ────────────────────────
//   jaw.setJson("id", value);        keep a value under id (a copy at that moment) — number · string · matrix · list · compound
//                                    a bare [ … ] is a compound:  jaw.setJson("save", [3, "Lee", [10, 20]]);
//                                    · writing the same id again replaces it
//   jaw.genJson("path.json", "id");  save the kept value as a JSON file   → [3,"Lee",[10,20]]
//                                    · number → number · string → "…" · list · compound → [ … ]
//                                    · matrix: one row → [x, y], several rows → [[…], […]]
//                                    · path: from the project root (./ = from this file) · folder/name.json works · overwrites
//                                    · editor: a .json file appears in the project (explorer · save the project to keep it)
//                                    · C program: written relative to the folder it runs in · exported HTML: the file downloads
//   jaw.loadJson("path.json", "var");  read a JSON file into a compound variable (its old value is replaced)
//                                    var compound call sav;   jaw.loadJson("save/s.json", "sav");   print(sav[2]);
//                                    · the variable name goes in "quotes" · that variable must be a compound
//                                    · [ ] → compound · numbers · strings as they are · true/false → 1/0 · null → 0
//                                    · a matrix saved as [x, y] comes back as a compound (take items like sav[3][1])
//                                    · a non-[ ] top level becomes [value] · { } (objects) aren't read (error)
//                                    · files written by genJson in this run are read right away · a C program reads relative to its folder
//
// ── Libraries (.jbl, lib/ folder) ──────
//   Lib id greet parent base;    identified by id; parent is optional
//   define only var / func — inherits the parent's functions and variables
//   func hello(string who){ ... }
//   from another file:  Use greet call g;   g.hello("x");
//   func int add(int a, int b){ returnVal(a + b); }
//                                a value-returning function — the return type follows func (int float string bit matrix[rows, cols] list compound)
//   from another file:  var int call s = g.add(1, 2);   print(g.add(3, 4) * 2);
//   · ending without returnVal(value) gives 0 / "" / an empty list / a zero matrix · calling it as a statement g.add(1, 2); is fine (value dropped)
//   · parameters and return values can be list · compound · matrix[rows, cols] — copied when passed and returned (changing it inside leaves the caller's variable alone)
//       func compound hit(compound mon, int dmg){ mon[2] = mon[2] - dmg; returnVal(mon); }
//       func matrix[1, 2] mid(matrix[1, 2] a, matrix[1, 2] b){ returnVal([(a[1, 1] + b[1, 1]) / 2, (a[1, 2] + b[1, 2]) / 2]); }
//       var compound call p = ["Pikachu", 35]; p = g.hit(p, 10);   a bare [ … ] works too: g.hit(["Squirtle", 44], 3);
//     · a returned list · compound goes into a variable, print or another function (taking an item right away like g.f()[1] isn't supported yet)
//   · a function called inside an expression runs to the end at once, without waiting
//     → wait · dis.waitF · moveObj … for · sendto can't be used inside it
//
// ── Built-in libraries ─────────────────
//   jawbreaker   this reference
//   DisPlayer    display library → see DisPlayer.jbl   (Use DisPlayer call dis;)
//   colliders    under DisPlayer · velocity → see colliders.jbl   (Use colliders call col;)
//   Canvas       under DisPlayer · input (clicks · mouse) · scenes → see Canvas.jbl   (Use Canvas call can;)
//   Magellan     under DisPlayer · images · textures · sound files → see Magellan.jbl   (Use Magellan call mag;)
//   soundMaster  under Magellan · speakers · sound effects · spatial sound → see soundMaster.jbl   (Use soundMaster call sou;)
//   SeongBin     under Canvas · cameras → see SeongBin.jbl   (Use SeongBin call seo;)`;
const DIS_SRC_EN = `// DisPlayer — built-in display library (read-only reference)
