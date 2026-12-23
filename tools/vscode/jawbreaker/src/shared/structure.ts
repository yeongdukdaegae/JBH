// 이 파일은 scripts/sync.mjs 가 tools/claude/jawbreaker/hooks/structure.ts 에서 복사함 — 여기서 고치지 마십시오
// JawBreaker 프로젝트 구조 — 파일 사이의 연결 (setup · sendto · deBug · extends · Use · 귀속) 과 나누기 조언
//   순수 함수만 (파일 · 프로세스에 닿지 않음). 엔진 검사기가 이미 잡는 것 (없는 파일 · public 형식 다름 · 없는 Lib id) 은 다시 잡지 않고,
//   검사기가 말하지 않는 것만: 아무도 돌리지 않는 파일 · 너무 큰 파일 · 시작점이 아닌 main.
import { codeOnly, noComment, stripBlockComments, useLines } from './lint'

export type FileInfo = {
  /** 프로젝트 기준 경로 (/ 로) */
  path: string
  lines: number
  /** 비지 않은 코드 줄 (주석만 있는 줄 제외) */
  codeLines: number
  /** 맨 위 주석 한 줄 (// 이름 — 하는 일) */
  summary: string
  libId?: string
  uses: string[]
  /** setup · deBug 로 같이 돌리는 파일 (프로젝트 기준) */
  setups: string[]
  sendtos: string[]
  extendsOf: string[]
  /** BelongObj · BelongScene · belongObj · belongClass — 누가 부르지 않아도 엔진이 읽음 */
  bound: string[]
  publics: string[]
  funcs: string[]
  runs: number
  /** 이 파일에서 만드는 오브젝트 id (set… 명령의 따옴표 id) */
  objects: string[]
}

export type StructureFinding = { path: string; line: number; rule: string; severity: 'warn'; message: string }

const SRC_EXT = /\.(jb|jbl|py|js|mjs|c|cpp|cs)$/i

/** setup("…") 의 경로 → 프로젝트 기준 (./ ../ 는 이 파일 기준 · 나머지는 프로젝트 최상위 기준) */
export function resolveTarget(from: string, target: string): string {
  const t = target.replace(/\\/g, '/')
  if (!t.startsWith('./') && !t.startsWith('../')) return t.replace(/^\/+/, '')
  const parts = from.split('/').slice(0, -1)
  for (const seg of t.split('/')) {
    if (seg === '.' || seg === '') continue
    if (seg === '..') parts.pop()
    else parts.push(seg)
  }

  return parts.join('/')
}

export function analyzeFile(path: string, text: string): FileInfo {
  const raw = text.replace(/\r\n?/g, '\n').split('\n')
  const live = stripBlockComments(raw).map(noComment)   // 주석을 뺀 날글 (경로 · id 는 문자열 안이라 그대로)
  const code = live.map(codeOnly)
  const firstComment = raw.find(l => /^\s*\/\/\s*\S/.test(l))
  const info: FileInfo = {
    path,
    lines: raw.length,
    codeLines: code.filter(c => c.trim() !== '').length,
    summary: firstComment ? firstComment.replace(/^\s*\/\/\s*/, '').trim().slice(0, 120) : '',
    uses: useLines(raw).map(u => u.lib),
    setups: [],
    sendtos: [],
    extendsOf: [],
    bound: [],
    publics: [],
    funcs: [],
    runs: 0,
    objects: [],
  }
  live.forEach((l, i) => {
    const c = code[i] ?? ''
    const lib = /^\s*Lib\s+id\s+([A-Za-z_]\w*)/.exec(c)
    if (lib) info.libId = lib[1]
    // 경로 인자는 날글에서 (문자열이라)
    for (const m of l.matchAll(/(?<![\w])(?:\w+\.)?(setup|deBug|sendto|extends|setUpJaw|sendJaw)\s*\(\s*"([^"]+)"/g)) {
      const kind = m[1]
      const to = resolveTarget(path, m[2] ?? '')
      if (kind === 'setup' || kind === 'deBug' || kind === 'setUpJaw') info.setups.push(to)
      else if (kind === 'sendto' || kind === 'sendJaw') info.sendtos.push(to)
      else info.extendsOf.push(to)
    }
    for (const m of l.matchAll(/\b(BelongObj|BelongScene|belongObj|belongClass|belongToClass)\s*\(\s*"([^"]*)"/g)) info.bound.push(`${m[1]}("${m[2]}")`)
    const pub = /\bvar\s+public\s+[\w[\], ]+?\s+call\s+([A-Za-z_]\w*)|^\s*public\s+\w+(?:\[[^\]]*\])?\s+([A-Za-z_]\w*)/.exec(c)
    if (pub) info.publics.push((pub[1] ?? pub[2]) as string)
    const fn = /^\s*func\s+(?:[\w[\], ]+\s+)?([A-Za-z_]\w*)\s*\(/.exec(c)
    if (fn && fn[1]) info.funcs.push(fn[1])
    if (/^\s*run\b[^{]*\{?/.test(c) && /^\s*run\b/.test(c)) info.runs++
    for (const m of l.matchAll(/\.(?:set(?:Object|ObjCyl|Text|Cube|Sphere|Model|Poly\w*|Image\w*)|importFile\b[^;]*save as)\s*\([^;]*?"([A-Za-z_][\w-]*)"/g))
      if (m[1] && !info.objects.includes(m[1])) info.objects.push(m[1])
  })

  return info
}

/** main 에서 닿는 파일 (setup · deBug · sendto · extends) + 엔진이 스스로 읽는 파일 (귀속) + 라이브러리 (Use) */
export function reachable(files: readonly FileInfo[], main: string): Set<string> {
  const byPath = new Map(files.map(f => [f.path, f] as const))
  const byLib = new Map(files.filter(f => f.libId).map(f => [f.libId as string, f.path] as const))
  const seen = new Set<string>()
  const queue = [main, ...files.filter(f => f.bound.length).map(f => f.path)]
  while (queue.length) {
    const p = queue.shift() as string
    if (seen.has(p)) continue
    seen.add(p)
    const f = byPath.get(p)
    if (!f) continue
    queue.push(...f.setups, ...f.sendtos, ...f.extendsOf)
    for (const u of f.uses) {
      const lp = byLib.get(u)
      if (lp) queue.push(lp)
    }
  }

  return seen
}

export const LIMITS = { bigFile: 200, bigMain: 80 }

/** 검사기가 말하지 않는 구조 문제와 나누기 조언 */
const baseName = (p: string) => p.slice(p.lastIndexOf('/') + 1)

export function structureFindings(files: readonly FileInfo[], main: string): StructureFinding[] {
  const out: StructureFinding[] = []
  const reach = reachable(files, main)
  // 기본 폴더 꼴 — 코드는 codes/ · 그림 · 소리는 assets/ · .jbl 은 맨 위 lib/ (엔진이 그곳에서만 찾음)
  const codesLayout = files.some(f => f.path.startsWith('codes/'))
  for (const f of files) {
    if (!SRC_EXT.test(f.path)) continue
    if (/\.jbl$/i.test(f.path) && !f.path.startsWith('lib/'))
      out.push({ path: f.path, line: 1, rule: 'lib-place', severity: 'warn', message: '.jbl 은 프로젝트 맨 위 lib/ 에 두어야 엔진이 찾음 (codes/ 아래 X) — lib/' + baseName(f.path) })
    if (codesLayout && /\.jb$/i.test(f.path) && !f.path.startsWith('codes/'))
      out.push({ path: f.path, line: 1, rule: 'codes-place', severity: 'warn', message: '이 프로젝트의 코드는 codes/ 아래 — codes/' + f.path + ' 로 옮기고 setup 경로도 같이 고치십시오' })
    if (/\.jb$/i.test(f.path) && !reach.has(f.path))
      out.push({
        path: f.path,
        line: 1,
        rule: 'orphan',
        severity: 'warn',
        message: '아무도 돌리지 않는 파일 (검사는 통과해도 실행되지 않음) — main 쪽에서 jaw.setup("' + f.path + '"); · sendto · 또는 이 파일에 dis.BelongObj("id")',
      })
    if (/\.jbl$/i.test(f.path) && !f.libId)
      out.push({ path: f.path, line: 1, rule: 'lib-id', severity: 'warn', message: '.jbl 맨 위에 Lib id 이름; 이 없으면 Use 로 쓸 수 없음' })
    // 나누기 조언은 파일마다 하나 (가장 센 것)
    const isMain = f.path === main
    if (isMain && f.codeLines > LIMITS.bigMain && !f.setups.length && !f.sendtos.length)
      out.push({
        path: f.path,
        line: 1,
        rule: 'main-does-all',
        severity: 'warn',
        message: `main 이 혼자 다 함 (코드 ${f.codeLines} 줄 · setup 없음${f.objects.length ? ` · 오브젝트 ${f.objects.length} 개` : ''}) — main 은 시작점만 (화면 켜기 · 공용 public 값 · jaw.setup 으로 codes/objects/ · codes/ui/ · codes/scenes/ 의 파일을 돌림)`,
      })
    else if (f.codeLines > LIMITS.bigFile)
      out.push({
        path: f.path,
        line: 1,
        rule: 'big-file',
        severity: 'warn',
        message: `코드 ${f.codeLines} 줄 — 사람이라면 나눌 크기 (${LIMITS.bigFile} 줄 넘음): 오브젝트마다 codes/objects/이름.jb · 장면마다 codes/scenes/이름.jb · 상태 없는 함수는 lib/이름.jbl`,
      })
    else if (f.objects.length >= 6 && f.funcs.length + f.runs >= 4 && f.codeLines > LIMITS.bigFile / 2)
      out.push({
        path: f.path,
        line: 1,
        rule: 'many-roles',
        severity: 'warn',
        message: `오브젝트 ${f.objects.length} 개 (${f.objects.slice(0, 5).join(' · ')} …) 를 한 파일에서 다룸 — 하는 일이 다르면 파일을 나누십시오`,
      })
  }

  return out
}

/** 사람이 읽는 구조도 (트리 + 연결) */
export function outlineText(files: readonly FileInfo[], main: string): string {
  const reach = reachable(files, main)
  const sorted = [...files].sort((a, b) => (a.path === main ? -1 : b.path === main ? 1 : a.path.localeCompare(b.path)))
  const lines: string[] = []
  for (const f of sorted) {
    const tags: string[] = []
    if (f.path === main) tags.push('main')
    if (f.libId) tags.push(`Lib id ${f.libId}`)
    if (f.bound.length) tags.push(f.bound.join(' '))
    if (/\.jb$/i.test(f.path) && !reach.has(f.path)) tags.push('⚠ 아무도 안 돌림')
    lines.push(`${f.path}  (${f.codeLines} 줄${tags.length ? ' · ' + tags.join(' · ') : ''})${f.summary ? ' — ' + f.summary : ''}`)
    const rel = [
      ...f.setups.map(s => `setup → ${s}`),
      ...f.sendtos.map(s => `sendto → ${s}`),
      ...f.extendsOf.map(s => `extends → ${s}`),
      ...f.uses.filter(u => files.some(x => x.libId === u)).map(u => `Use ${u}`),
    ]
    for (const r of rel) lines.push(`    ${r}`)
    if (f.publics.length) lines.push(`    public: ${f.publics.join(', ')}`)
    if (f.funcs.length) lines.push(`    func: ${f.funcs.slice(0, 12).join(', ')}${f.funcs.length > 12 ? ' …' : ''}`)
    if (f.objects.length) lines.push(`    오브젝트: ${f.objects.slice(0, 12).join(', ')}${f.objects.length > 12 ? ' …' : ''}`)
  }

  return lines.join('\n')
}

/** project.jbs 의 main = … (없으면 main.jb) */
export function mainOf(jbs: string): string {
  const m = /^\s*main\s*=\s*(.+?)\s*$/m.exec(jbs)

  return (m?.[1] ?? 'main.jb').replace(/\\/g, '/')
}
