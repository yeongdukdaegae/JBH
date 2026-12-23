// 이 파일은 scripts/sync.mjs 가 tools/claude/jawbreaker/hooks/lint.ts 에서 복사함 — 여기서 고치지 마십시오
// JawBreaker 즉시 린트 — 검사기보다 먼저, 고칠 방법까지 알려 주는 가벼운 규칙들
//   순수 함수만 둡니다 (파일 · 프로세스에 닿지 않음): 시험과 예제 전수 점검이 이 파일을 그대로 씁니다.
//   규칙의 근거: docs/ai/head.md 「2. 꼭 지킬 문법 규칙」 · 「3. AI 가 자주 틀리는 것」

export type Severity = 'error' | 'warn'

export type Finding = {
  /** 1 부터 */
  line: number
  rule: string
  severity: Severity
  message: string
}

/** 줄에서 주석 (`//` 뒤) 과 문자열 ("…") 안을 지운 글. 문자열은 "" 로 남겨 자리 (열) 를 지킵니다. */
export function codeOnly(line: string): string {
  let out = ''
  let inStr = false
  for (let i = 0; i < line.length; i++) {
    const c = line[i]
    if (inStr) {
      if (c === '\\') {
        out += '  '
        i++
        continue
      }
      if (c === '"') {
        inStr = false
        out += '"'
        continue
      }
      out += ' '
      continue
    }
    if (c === '"') {
      inStr = true
      out += '"'
      continue
    }
    if (c === '/' && line[i + 1] === '/') break
    out += c
  }

  return out
}

/** 줄에서 `//` 주석만 지운 글 (문자열은 그대로) */
export function noComment(line: string): string {
  let inStr = false
  for (let i = 0; i < line.length; i++) {
    const c = line[i]
    if (inStr) {
      if (c === '\\') i++
      else if (c === '"') inStr = false
    } else if (c === '"') inStr = true
    else if (c === '/' && line[i + 1] === '/') return line.slice(0, i)
  }

  return line
}

/** 여러 줄 주석 (`/* … *\/`) 을 지운 줄들 (줄 수는 그대로) */
export function stripBlockComments(lines: readonly string[]): string[] {
  let inBlock = false

  return lines.map(raw => {
    let s = ''
    let i = 0
    while (i < raw.length) {
      if (inBlock) {
        const end = raw.indexOf('*/', i)
        if (end < 0) return s
        inBlock = false
        i = end + 2
        continue
      }
      const q = raw.indexOf('"', i)
      const b = raw.indexOf('/*', i)
      const c = raw.indexOf('//', i)
      if (b < 0 || (c >= 0 && c < b)) return s + raw.slice(i)
      if (q >= 0 && q < b) {
        // 문자열 안의 /* 는 주석이 아님: 닫는 따옴표까지 그대로
        let j = q + 1
        while (j < raw.length && raw[j] !== '"') j += raw[j] === '\\' ? 2 : 1
        s += raw.slice(i, j + 1)
        i = j + 1
        continue
      }
      s += raw.slice(i, b)
      inBlock = true
      i = b + 2
    }

    return s
  })
}

type LineRule = {
  id: string
  severity: Severity
  test: RegExp
  message: string
}

// 한 줄 규칙 — 주석 · 문자열을 지운 글에 맞춰 봄. 오탐을 내지 않는 것만 둡니다 (examples/ 전부 0 건).
const LINE_RULES: readonly LineRule[] = [
  { id: 'while', severity: 'error', test: /\bwhile\b/, message: 'while 은 없음 → loop [조건]{ … }' },
  {
    id: 'for-loop',
    severity: 'error',
    test: /(?<!\[\s*)\bfor\s*\(/,
    message: 'for (…) 반복은 없음 → 횟수는 loop [for (10)]{ … } · 조건은 loop [조건]{ … }',
  },
  { id: 'incdec', severity: 'error', test: /(\w|\])\s*(\+\+|--)|(\+\+|--)\s*\w/, message: '++ · -- 는 없음 → k += 1; 또는 k = k + 1;' },
  {
    id: 'return-paren',
    severity: 'error',
    test: /\breturn\b(?!\s*\()/,
    message: '값 돌려주기는 괄호 필수: return x; → return(x); · 그냥 나가기는 return();',
  },
  { id: 'break', severity: 'error', test: /\bbreak\s*;/, message: 'break; → break();' },
  { id: 'continue', severity: 'error', test: /\bcontinue\b/, message: 'continue 는 없음 → 반복의 처음으로는 return();' },
  {
    id: 'not-in-bracket',
    severity: 'error',
    test: /\[\s*not\s*\[/,
    message: '[not [x]] 의 안쪽 [x] 는 행렬로 읽힘 (검사기는 「행렬에는 ! 를 쓸 수 없습니다」) → if not [x]{ … } (not 을 대괄호 밖에) 또는 if [x == false]{ … }',
  },
  { id: 'let-const', severity: 'error', test: /^\s*(let|const)\s+[A-Za-z_]\w*\s*=/, message: 'let · const 는 없음 → var int call 이름 = 값;' },
  {
    id: 'type-name',
    severity: 'error',
    test: /\bvar\s+(public\s+)?(bool|boolean|array|number|char)\b/,
    message: '없는 형식 → 참 · 거짓은 bit · 실수는 float (double 도 됨) · 목록은 list (섞이면 compound)',
  },
  { id: 'function', severity: 'error', test: /^\s*(function\s+\w+|def\s+\w+\s*\()/, message: '함수는 func: func 이름(int a){ … } · 값을 돌려주면 func int 이름(…){ return(…); }' },
  { id: 'import', severity: 'error', test: /^\s*(import\s|#include\b|from\s+\w+\s+import\b)/, message: '라이브러리는 Use: Use DisPlayer call dis;' },
  { id: 'console', severity: 'error', test: /(?<![\w.])(console\.log|System\.out\.println|printf)\s*\(/, message: '로그는 print(값);' },
  { id: 'sleep', severity: 'error', test: /(?<![\w.])(sleep|setTimeout|time\.sleep)\s*\(/, message: '기다리기는 jaw.wait(ms); · 화면 프레임은 dis.waitF(1); (3D 는 oje.waitF(1);)' },
  { id: 'to-string', severity: 'error', test: /(?<![\w.])(str|toString|String|parseInt|parseFloat)\s*\(/, message: '숫자 → 글자는 "" + n · 글자 → 숫자는 jaw.toInt(s) · jaw.toFloat(s)' },
]

// 날글 (문자열을 지우기 전) 에 맞춰 봐야 하는 것
const RAW_RULES: readonly LineRule[] = [
  { id: 'fstring', severity: 'error', test: /(^|[^\w"])f"[^"]*\{|`[^`]*\$\{/, message: 'f"…{x}" · `${x}` 는 끼워 넣기가 아님 (검사는 통과해도 글자 그대로 나옴) → "점수 " + score 또는 "%score%점"' },
]

// 하위 라이브러리 → 같은 파일에 함께 Use 해야 하는 부모 (그중 하나) — head.md 3-5
export const PARENTS: Readonly<Record<string, readonly string[]>> = {
  colliders: ['DisPlayer', 'obJector'],
  Canvas: ['DisPlayer', 'obJector'],
  Magellan: ['DisPlayer', 'obJector'],
  soundMaster: ['Magellan'],
  SeongBin: ['Canvas'],
  jook: ['obJector'],
  YunMint: ['obJector'],
  Fluwery: ['obJector'],
  wakppuBall: ['DisPlayer', 'obJector'],
  SteamFunk: ['DisPlayer', 'obJector'],
}

/** jaw.isKeyInput 이 알아듣는 키 이름 — 엔진의 key_canon (runtime/src/builtins.c) 과 keyNames (runtime/src/render/r10_window.c) 그대로 */
export const KEY_NAMES: ReadonlySet<string> = new Set([
  ...'abcdefghijklmnopqrstuvwxyz0123456789'.split(''),
  'space', 'enter', 'esc', 'tab', 'backspace', 'delete', 'insert', 'capslock', 'home', 'end', 'pageup', 'pagedown',
  'up', 'down', 'left', 'right', 'shift', 'ctrl', 'alt', 'meta', 'cmd',
  ...Array.from({ length: 12 }, (_, i) => `f${i + 1}`),
  'comma', 'period', 'slash', 'semicolon', 'quote', 'bracketleft', 'bracketright', 'backslash', 'minus', 'equal', 'backquote',
])
const KEY_ALIAS: Readonly<Record<string, string>> = {
  ' ': 'space', spacebar: 'space', return: 'enter', escape: 'esc', control: 'ctrl', arrowup: 'up', arrowdown: 'down',
  arrowleft: 'left', arrowright: 'right', shiftleft: 'shift', shiftright: 'shift', controlleft: 'ctrl', controlright: 'ctrl',
  altleft: 'alt', altright: 'alt', metaleft: 'meta', metaright: 'meta', numpadenter: 'enter',
}
/** 엔진이 키 이름을 읽는 대로 (소문자 · 별칭) — 알아듣지 못하면 undefined */
export function keyCanon(name: string): string | undefined {
  const k = name.toLowerCase()
  const c = KEY_ALIAS[k] ?? k
  if (KEY_NAMES.has(c)) return c
  // 그 밖의 글자 하나 (키보드의 기호 키: '!' · '+' …)
  return c.length === 1 && c > ' ' && c < '\x7f' ? c : undefined
}

/** 파일의 Use 줄: 라이브러리 → 별칭 (`Use 라이브러리 call 별칭;` · 별칭이 없으면 라이브러리 이름) */
export function useLines(lines: readonly string[]): { lib: string; alias: string; line: number }[] {
  const out: { lib: string; alias: string; line: number }[] = []
  lines.forEach((raw, i) => {
    const m = /^\s*[Uu]se\s+([A-Za-z_]\w*)(?:\s+call\s+([A-Za-z_]\w*))?/.exec(codeOnly(raw))
    if (m && m[1]) out.push({ lib: m[1], alias: m[2] ?? m[1], line: i + 1 })
  })

  return out
}

/** 무한 반복 `loop{` 의 몸 (닫는 } 까지) 을 찾아, 화면 라이브러리를 쓰면서 기다림이 없으면 알림 (head.md 3-4) */
function loopWithoutWait(code: readonly string[], drawAliases: readonly string[]): Finding[] {
  if (!drawAliases.length) return []
  const out: Finding[] = []
  const text = code.join('\n')
  const lineAt = (pos: number) => text.slice(0, pos).split('\n').length
  const re = /\bloop\s*\{/g
  let m: RegExpExecArray | null
  while ((m = re.exec(text))) {
    let depth = 0
    let end = -1
    for (let i = m.index + m[0].length - 1; i < text.length; i++) {
      if (text[i] === '{') depth++
      else if (text[i] === '}' && --depth === 0) {
        end = i
        break
      }
    }
    if (end < 0) continue
    const body = text.slice(m.index, end)
    const draws = drawAliases.some(a => new RegExp(`\\b${a}\\.\\w`).test(body))
    const waits = /\b(waitF|wait|waitS)\s*\(|\bfor\s+\d|\bsendto|\bterminate\s*\(/.test(body)
    if (draws && !waits)
      out.push({
        line: lineAt(m.index),
        rule: 'loop-wait',
        severity: 'warn',
        message: '화면을 쓰는 무한 반복에 기다림이 없음 → 끝에 dis.waitF(1); (3D 는 oje.waitF(1);) — 없으면 화면이 굳음',
      })
  }

  return out
}

export type LintOptions = {
  /** 라이브러리 → 그 라이브러리의 명령어 · 값 이름 (자동완성 표 + 준말). 있으면 「없는 명령어」 후보를 붙입니다. */
  api?: ReadonlyMap<string, ReadonlySet<string>>
}

/** 한 파일 (.jb · .jbl) 의 글 → 찾은 것들 (줄 순) */
export function lint(source: string, options: LintOptions = {}): Finding[] {
  const raw = source.replace(/\r\n?/g, '\n').split('\n')
  const lines = stripBlockComments(raw)
  const code = lines.map(codeOnly)
  const out: Finding[] = []

  code.forEach((c, i) => {
    for (const r of LINE_RULES) if (r.test.test(c)) out.push({ line: i + 1, rule: r.id, severity: r.severity, message: r.message })
    const rawNoComment = (lines[i] ?? '').replace(/\/\/.*$/, '')
    for (const r of RAW_RULES) if (r.test.test(rawNoComment)) out.push({ line: i + 1, rule: r.id, severity: r.severity, message: r.message })
  })

  // Use: 부모 · 2D 와 3D
  const uses = useLines(lines)
  const libs = new Set(uses.map(u => u.lib))
  for (const u of uses) {
    const need = PARENTS[u.lib]
    if (need && !need.some(p => libs.has(p)))
      out.push({
        line: u.line,
        rule: 'use-parent',
        severity: 'error',
        message: `${u.lib} 는 하위 라이브러리 → 같은 파일에 부모도 Use: ${need.map(p => `Use ${p} call …;`).join(' 또는 ')}`,
      })
  }
  if (libs.has('DisPlayer') && libs.has('obJector')) {
    const at = uses.find(u => u.lib === 'obJector')?.line ?? 1
    out.push({
      line: at,
      rule: 'mix-2d-3d',
      severity: 'warn',
      message: 'DisPlayer (2D) 와 obJector (3D) 는 같은 장면에서 같이 못 씀 — 3D 에서 2D UI 는 oje.setText · oje.setObject',
    })
  }

  // 화면 무한 반복의 기다림
  const drawAliases = uses.filter(u => u.lib === 'DisPlayer' || u.lib === 'obJector').map(u => u.alias)
  out.push(...loopWithoutWait(code, drawAliases))

  // 키 이름 (문자열이라 날글에서)
  lines.forEach((l, i) => {
    for (const m of l.matchAll(/isKeyInput\s*\(\s*"([^"]*)"/g)) {
      const k = m[1] ?? ''
      if (keyCanon(k) === undefined)
        out.push({
          line: i + 1,
          rule: 'key-name',
          severity: 'error',
          message: `엔진이 모르는 키 이름 "${k}" (검사는 통과해도 눌리지 않음) — a~z · 0~9 · space enter esc tab backspace up down left right shift ctrl alt · f1~f12 …`,
        })
    }
  })

  // 별칭.명령어( 가 그 라이브러리에 있는지 (표가 있을 때만)
  if (options.api) {
    const byAlias = new Map(uses.map(u => [u.alias, u.lib] as const))
    code.forEach((c, i) => {
      for (const m of c.matchAll(/(?<![\w.])([A-Za-z_]\w*)\.([A-Za-z_]\w*)\s*\(/g)) {
        const lib = byAlias.get(m[1] ?? '')
        const name = m[2] ?? ''
        const names = lib ? options.api?.get(lib) : undefined
        if (!names || !names.size || names.has(name)) continue
        const near = nearest(name, names)
        out.push({
          line: i + 1,
          rule: 'unknown-command',
          severity: 'error',
          message: `${lib} 에 ${name} 이(가) 없음${near.length ? ` — 비슷한 것: ${near.join(' · ')}` : ''} (설명서 editor/native/docs/<언어>/${lib}.jbl 로 확인)`,
        })
      }
    })
  }

  return out.sort((a, b) => a.line - b.line)
}

/** 편집 거리 (대소문자 무시) 가 가까운 이름 최대 3 개 */
export function nearest(name: string, names: Iterable<string>): string[] {
  const n = name.toLowerCase()
  const scored: [number, string][] = []
  for (const c of names) {
    const d = distance(n, c.toLowerCase())
    const sub = c.toLowerCase().includes(n) || n.includes(c.toLowerCase())
    const limit = Math.max(2, Math.floor(n.length / 3))
    if (d <= limit || (sub && n.length >= 4)) scored.push([sub ? Math.min(d, 1) : d, c])
  }

  return scored
    .sort((a, b) => a[0] - b[0] || a[1].length - b[1].length)
    .slice(0, 3)
    .map(s => s[1])
}

function distance(a: string, b: string): number {
  const row = Array.from({ length: b.length + 1 }, (_, j) => j)
  for (let i = 1; i <= a.length; i++) {
    let prev = row[0] ?? 0
    row[0] = i
    for (let j = 1; j <= b.length; j++) {
      const cur = row[j] ?? 0
      row[j] = Math.min((row[j] ?? 0) + 1, (row[j - 1] ?? 0) + 1, prev + (a[i - 1] === b[j - 1] ? 0 : 1))
      prev = cur
    }
  }

  return row[b.length] ?? 0
}

/** 자동완성 표 (editor/native/ac-<언어>.txt · 탭 구분: 라이브러리 이름 종류 …) + 준말 표 (tools/abbr.json) → 라이브러리별 이름 */
export function parseApi(acText: string, abbrJson?: string): Map<string, Set<string>> {
  const api = new Map<string, Set<string>>()
  const add = (lib: string, name: string) => {
    let s = api.get(lib)
    if (!s) api.set(lib, (s = new Set()))
    s.add(name)
  }
  for (const line of acText.split('\n')) {
    const [lib, name, kind] = line.split('\t')
    if (!lib || !name || lib.startsWith('@')) continue
    if (kind === 'func' || kind === 'builtin' || kind === 'var') add(lib, name)
  }
  if (abbrJson) {
    try {
      const d = JSON.parse(abbrJson) as Record<string, Record<string, string>>
      for (const [lib, pairs] of Object.entries(d)) for (const short of Object.values(pairs)) add(lib, short)
    } catch {
      // 준말 표를 못 읽으면 자동완성 표만
    }
  }

  return api
}

/** 검사기 출력의 「✖ 파일:줄  메시지」 줄들 */
export function parseCheck(output: string): { file: string; line: number; message: string }[] {
  const out: { file: string; line: number; message: string }[] = []
  for (const l of output.split('\n')) {
    const m = /✖\s*([^:\s][^:]*):(\d+)\s+(.*)$/.exec(l.trim())
    if (m) out.push({ file: m[1] ?? '', line: Number(m[2]), message: (m[3] ?? '').trim() })
  }

  return out
}
