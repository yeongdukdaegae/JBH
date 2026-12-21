// jawbreaker — Claude 가 JawBreaker 게임 프로젝트를 쓸 때 (1 단계)
//   ① 규칙 주입 (prompt.compose) · ③ 즉시 린트 + ④ 엔진 검사 (.jb · .jbl · .jbs 를 Edit / Write 한 뒤 결과를 context 로)
//   ⑥ /jb-new · /jb-check · ⑦ .jbx 쓰기 막기
//   찾는 것: JB_HOME (JawBreaker 저장소 · 설명서 · 자동완성 표) · JB_CHECKER (검사기) · JB_DOC_LANG (설명서 언어 · 기본 ko)
import type { EngineInterface, Register, ToolCallResult } from 'claude-code'
import { lint, parseApi, parseCheck, type Finding } from './lint'

type $T = EngineInterface

const MAX_FILES = 300
const SKIP_DIRS = new Set(['build', 'out', 'node_modules', 'dist'])

// ── 경로 (Windows 의 \ 도) ──
const sepOf = (p: string) => (p.includes('\\') && !p.includes('/') ? '\\' : '/')
const join = (a: string, b: string) => (a.endsWith('/') || a.endsWith('\\') ? a + b : a + sepOf(a) + b)
function dirOf(p: string): string {
  const i = Math.max(p.lastIndexOf('/'), p.lastIndexOf('\\'))
  return i <= 0 ? (i === 0 ? p.slice(0, 1) : '.') : p.slice(0, i)
}
const baseOf = (p: string) => p.slice(Math.max(p.lastIndexOf('/'), p.lastIndexOf('\\')) + 1)
const isAbs = (p: string) => p.startsWith('/') || /^[A-Za-z]:[\\/]/.test(p)
const isJbCode = (p: string) => /\.jbl?$/i.test(p)
const isJbFile = (p: string) => /\.(jb|jbl|jbs)$/i.test(p)

async function exists($: $T, p: string): Promise<boolean> {
  try {
    return await $.fs.exists(p)
  } catch {
    return false
  }
}
async function readText($: $T, p: string): Promise<string | undefined> {
  try {
    return await $.fs.read(p)
  } catch {
    return undefined
  }
}

// ── JawBreaker 저장소 (설명서 · 자동완성 표 · 예제 · 검사기) ──
let HOME: string | null | undefined
async function jbHome($: $T): Promise<string | null> {
  if (HOME !== undefined) return HOME
  const ok = async (d: string) => (await exists($, join(d, 'editor/native/docs'))) && (await exists($, join(d, 'docs/ai')))
  const env = await $.env.get('JB_HOME')
  if (env && (await ok(env))) return (HOME = env)
  // 작업 폴더에서 위로 (저장소 안의 examples/… 에서 일할 때)
  let d = await $.session.cwd()
  for (let i = 0; i < 12; i++) {
    if (await ok(d)) return (HOME = d)
    const up = dirOf(d)
    if (up === d) break
    d = up
  }
  // 저장소의 tools/claude/jawbreaker 에서 불러왔을 때
  const fromPlugin = dirOf(dirOf(dirOf($.plugin.root)))
  if (await ok(fromPlugin)) return (HOME = fromPlugin)

  return (HOME = null)
}
const docLang = async ($: $T) => (await $.env.get('JB_DOC_LANG')) || 'ko'

let API: Map<string, Set<string>> | null | undefined
async function api($: $T): Promise<Map<string, Set<string>> | undefined> {
  if (API !== undefined) return API ?? undefined
  const home = await jbHome($)
  const ac = home ? await readText($, join(home, `editor/native/ac-${await docLang($)}.txt`)) : undefined
  const ac2 = ac ?? (home ? await readText($, join(home, 'editor/native/ac-ko.txt')) : undefined)
  API = ac2 ? parseApi(ac2, home ? await readText($, join(home, 'tools/abbr.json')) : undefined) : null

  return API ?? undefined
}

// ── 검사기: JB_CHECKER → 저장소의 runtime/jawbreaker → PATH 의 jawbreaker → PATH 의 jdh (jdh check) ──
type Checker = { argv: (project: string) => string[]; name: string }
let CHECKER: Checker | null | undefined
async function onPath($: $T, cmd: string): Promise<boolean> {
  try {
    const r = await $.process.run(['sh', '-c', `command -v ${cmd}`], { timeoutMs: 5000 })
    return r.exitCode === 0 && r.stdout.trim() !== ''
  } catch {
    try {
      const r = await $.process.run(['where', cmd], { timeoutMs: 5000 })
      return r.exitCode === 0
    } catch {
      return false
    }
  }
}
async function checker($: $T): Promise<Checker | null> {
  if (CHECKER !== undefined) return CHECKER
  const env = await $.env.get('JB_CHECKER')
  if (env) return (CHECKER = { name: env, argv: p => [env, '--check', p] })
  const home = await jbHome($)
  for (const bin of ['runtime/jawbreaker', 'runtime/jawbreaker.exe']) {
    const p = home ? join(home, bin) : ''
    if (p && (await exists($, p))) return (CHECKER = { name: p, argv: q => [p, '--check', q] })
  }
  if (await onPath($, 'jawbreaker')) return (CHECKER = { name: 'jawbreaker', argv: q => ['jawbreaker', '--check', q] })
  if (await onPath($, 'jdh')) return (CHECKER = { name: 'jdh check', argv: q => ['jdh', 'check', q] })

  return (CHECKER = null)
}

type CheckResult = { ran: false; why: string } | { ran: true; ok: boolean; errors: ReturnType<typeof parseCheck>; summary: string }
async function runCheck($: $T, project: string): Promise<CheckResult> {
  const c = await checker($)
  if (!c) return { ran: false, why: '검사기를 찾지 못함 — /jb-check 에서 준비 방법 확인' }
  try {
    const r = await $.process.run(c.argv(project), { cwd: project, timeoutMs: 60_000 })
    const out = `${r.stdout}\n${r.stderr}`
    const errors = parseCheck(out)
    const pass = out.split('\n').find(l => l.includes('검사 통과'))?.trim()
    const ok = r.exitCode === 0 && errors.length === 0
    const tail = out.trim().split('\n').slice(-3).join(' · ')

    return { ran: true, ok, errors, summary: ok ? pass || '검사 통과' : errors.length ? `✖ ${errors.length}` : `실패 (종료 ${r.exitCode}): ${tail}` }
  } catch (err) {
    return { ran: false, why: `검사기를 실행하지 못함 (${c.name}): ${String(err).slice(0, 200)}` }
  }
}

// ── 프로젝트 (.jbs 가 있는 폴더) ──
async function hasJbs($: $T, dir: string): Promise<boolean> {
  try {
    return (await $.fs.list(dir)).some(e => e.kind === 'file' && /\.jbs$/i.test(e.name))
  } catch {
    return false
  }
}
async function projectOf($: $T, file: string): Promise<string | null> {
  let d = dirOf(file)
  for (let i = 0; i < 16; i++) {
    if (await hasJbs($, d)) return d
    const up = dirOf(d)
    if (up === d) break
    d = up
  }

  return null
}
async function codeFiles($: $T, dir: string, out: string[] = [], depth = 0): Promise<string[]> {
  if (depth > 6 || out.length >= MAX_FILES) return out
  let entries: Awaited<ReturnType<$T['fs']['list']>> = []
  try {
    entries = await $.fs.list(dir)
  } catch {
    return out
  }
  for (const e of entries) {
    if (e.name.startsWith('.')) continue
    const p = join(dir, e.name)
    if (e.kind === 'dir' && !SKIP_DIRS.has(e.name)) await codeFiles($, p, out, depth + 1)
    else if (e.kind === 'file' && isJbCode(e.name) && out.length < MAX_FILES) out.push(p)
  }

  return out
}

// ── 알림 글 ──
const rel = (project: string, p: string) => (p.startsWith(project) ? p.slice(project.length).replace(/^[\\/]/, '') : p)
const fmtFinding = (file: string, f: Finding) => `  ${f.severity === 'error' ? '✖' : '⚠'} ${file}:${f.line} [${f.rule}] ${f.message}`

async function lintFiles($: $T, project: string, files: readonly string[]): Promise<{ lines: string[]; errors: number; warns: number }> {
  const table = await api($)
  const lines: string[] = []
  let errors = 0
  let warns = 0
  for (const f of files) {
    const text = await readText($, f)
    if (text === undefined) continue
    for (const x of lint(text, { api: table })) {
      if (x.severity === 'error') errors++
      else warns++
      if (lines.length < 40) lines.push(fmtFinding(rel(project, f), x))
    }
  }

  return { lines, errors, warns }
}

async function report($: $T, project: string, files: readonly string[]): Promise<{ text: string; clean: boolean }> {
  const name = baseOf(project)
  const l = await lintFiles($, project, files)
  const c = await runCheck($, project)
  const checkLine = c.ran ? c.summary : `검사 건너뜀 (${c.why})`
  const clean = c.ran && c.ok && l.errors === 0
  $.ui.status(c.ran ? `JB ${c.ok && !l.errors ? '✔' : '✖'} ${name}` : `JB ? ${name}`)
  const out = [`[JawBreaker] ${name} — 검사: ${checkLine} · 린트 ✖ ${l.errors} ⚠ ${l.warns}`]
  if (c.ran && !c.ok) for (const e of c.errors.slice(0, 20)) out.push(`  ✖ ${e.file}:${e.line} ${e.message}`)
  if (l.lines.length) out.push('린트 (고칠 방법 · 검사가 통과해도 실행 때 틀리는 것 포함):', ...l.lines)
  if (!clean && (l.errors || (c.ran && !c.ok))) out.push('→ 다음 일로 넘어가기 전에 위 줄들을 고치십시오.')

  return { text: out.join('\n'), clean }
}

// ── /jb-new ──
async function newProject($: $T, args: string): Promise<string> {
  const [name, kind0, where] = args.trim().split(/\s+/)
  const kind = (kind0 ?? '2d').toLowerCase()
  if (!name) return '쓰는 법: /jb-new 이름 [2d|3d] [폴더]   예) /jb-new Catch 2d'
  if (!/^[\p{L}\p{N}_-]+$/u.test(name)) return `프로젝트 이름은 글자 · 숫자 · _ · - 만: ${name}`
  if (kind !== '2d' && kind !== '3d') return `종류는 2d 또는 3d: ${kind0}`
  const home = await jbHome($)
  if (!home) return 'JawBreaker 저장소를 찾지 못했습니다 — 뼈대 (docs/ai/sample-2d.jb · sample-3d.jb) 를 읽으려면 JB_HOME 을 저장소 폴더로 정하십시오.'
  const sample = await readText($, join(home, `docs/ai/sample-${kind}.jb`))
  if (!sample) return `뼈대를 읽지 못했습니다: ${join(home, `docs/ai/sample-${kind}.jb`)}`
  const cwd = await $.session.cwd()
  const base = where ? (isAbs(where) ? where : join(cwd, where)) : cwd
  const dir = join(base, name)
  if (await exists($, dir)) return `이미 있습니다: ${dir}`
  const mk = await $.process.run(['mkdir', '-p', dir], { timeoutMs: 10_000 }).catch(() => undefined)
  if (!mk || mk.exitCode !== 0) return `폴더를 만들지 못했습니다: ${dir}`
  await $.fs.write(join(dir, 'project.jbs'), `jbs 1\nname = ${name}\nmain = main.jb\n`)
  await $.fs.write(join(dir, 'main.jb'), sample)
  const r = await report($, dir, [join(dir, 'main.jb')])

  return [`✔ 만들었습니다: ${dir} (${kind} 뼈대 · project.jbs · main.jb)`, r.text].join('\n')
}

// ── /jb-check ──
async function checkCommand($: $T, args: string): Promise<string> {
  const cwd = await $.session.cwd()
  const arg = args.trim()
  let projects: string[] = []
  if (arg) {
    const p = isAbs(arg) ? arg : join(cwd, arg)
    const proj = (await hasJbs($, p)) ? p : await projectOf($, p)
    if (!proj) return `JawBreaker 프로젝트 (.jbs 가 있는 폴더) 가 아닙니다: ${p}`
    projects = [proj]
  } else if (await hasJbs($, cwd)) projects = [cwd]
  else {
    const up = await projectOf($, join(cwd, 'x'))
    if (up) projects = [up]
    else
      for (const e of await $.fs.list(cwd).catch(() => [])) {
        if (e.kind === 'dir' && !e.name.startsWith('.') && (await hasJbs($, join(cwd, e.name)))) projects.push(join(cwd, e.name))
        if (projects.length >= 30) break
      }
  }
  if (!projects.length) return '여기에는 JawBreaker 프로젝트가 없습니다 — /jb-check 폴더 · 새로 만들기는 /jb-new 이름 2d'

  const out: string[] = []
  for (const p of projects) out.push((await report($, p, await codeFiles($, p))).text)
  const c = await checker($)
  if (!c) {
    const home = await jbHome($)
    out.push(
      '',
      '검사기 준비:',
      home ? `  리눅스 · 맥: SDL2 개발 파일 (예: sudo apt install libsdl2-dev) 을 깐 뒤  make -C ${join(home, 'runtime')}` : '  JawBreaker 저장소를 받고 JB_HOME 을 그 폴더로 정함',
      '  Windows: JDH 를 설치하면 jdh check 를 씀 (PATH)',
      '  다른 곳에 있으면 JB_CHECKER=검사기 경로',
    )
  }

  return out.join('\n')
}

// ── 규칙 (prompt.compose) — JB 프로젝트에서 일할 때만 ──
let RULES: string | null | undefined
async function rulesText($: $T): Promise<string | null> {
  if (RULES !== undefined) return RULES
  const cwd = await $.session.cwd()
  const home = await jbHome($)
  let active = (await hasJbs($, cwd)) || (await projectOf($, join(cwd, 'x'))) !== null || (home !== null && cwd.startsWith(home))
  if (!active)
    for (const e of await $.fs.list(cwd).catch(() => [])) if (e.kind === 'dir' && !e.name.startsWith('.') && (await hasJbs($, join(cwd, e.name)))) { active = true; break }
  if (!active) return (RULES = null)
  const tpl = await readText($, join($.plugin.root, 'rules/ko.md'))
  if (!tpl) return (RULES = null)
  const lang = await docLang($)
  const where = (p: string) => (home ? join(home, p) : `(JawBreaker 저장소)/${p}`)

  return (RULES = tpl
    .replaceAll('{{DOCS}}', where(`editor/native/docs/${lang}`))
    .replaceAll('{{GUIDE}}', where('docs/ai/jawbreaker-guide.md'))
    .replaceAll('{{EXAMPLES}}', where('examples')))
}

// ── Edit · Write 뒤 ──
async function onEdit<R extends ToolCallResult>($: $T, file: string, run: () => Promise<R>): Promise<R | { deny: string }> {
  if (/\.jbx$/i.test(file)) return { deny: '.jbx 는 사용자 라이브러리 묶음 (이진) 입니다 — 라이브러리 폴더를 고친 뒤 jdh lib build 로 다시 구우십시오.' }
  const ran = await run()
  if (!isJbFile(file) || ran.deny !== undefined || ran.isError === true) return ran
  try {
    const abs = isAbs(file) ? file : join(await $.session.cwd(), file)
    const project = await projectOf($, abs)
    if (!project) return ran
    const r = await report($, project, isJbCode(abs) ? [abs] : [])

    return { ...ran, context: [...(ran.context ?? []), r.text] }
  } catch {
    return ran
  }
}

export const register: Register = on => {
  on('session.start', async ($, e, next) => {
    await $.command.register({ name: 'jb-new', description: 'JawBreaker 새 프로젝트 (project.jbs + main.jb 뼈대 · 검사까지)', argumentHint: '이름 [2d|3d] [폴더]' })
    await $.command.register({ name: 'jb-check', description: 'JawBreaker 프로젝트 린트 + 엔진 검사', argumentHint: '[프로젝트 폴더]' })

    return next(e)
  })

  on('command.run', { command: 'jb-new' }, async ($, e) => ({ text: await newProject($, e.args) }))
  on('command.run', { command: 'jb-check' }, async ($, e) => ({ text: await checkCommand($, e.args) }))

  on('prompt.compose', async ($, e, next) => {
    const r = await next(e)
    const text = await rulesText($).catch(() => null)

    return text ? { ...r, sections: [...r.sections, { id: 'jawbreaker:rules', text, scope: 'session' as const }] } : r
  })

  // 고친 뒤: 린트 (그 파일) + 검사 (그 프로젝트) → 도구 결과 뒤에 (Claude 만 읽음) · 이 훅이 실패해도 고치기는 그대로 (검사만 빠짐)
  on('tool.call', { tool: 'Edit' }, async ($, e, next) => onEdit($, e.file_path, () => next(e))).catch(($, e, next) => next(e))
  on('tool.call', { tool: 'Write' }, async ($, e, next) => onEdit($, e.file_path, () => next(e))).catch(($, e, next) => next(e))
}
