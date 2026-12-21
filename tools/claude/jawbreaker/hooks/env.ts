// env — 이 플러그인이 기대는 바깥: JawBreaker 저장소 (JB_HOME) · 설명서 언어 (JB_DOC_LANG) · 검사기 (JB_CHECKER) · 프로젝트 찾기 · 파일 읽기
//   모든 함수는 $ 를 받아 그 자리에서만 씀 (모듈 변수는 캐시만 · 다시 불러오면 처음부터)
import type { EngineInterface } from 'claude-code'
import { parseApi, parseCheck } from './lint'

export type $T = EngineInterface

export const MAX_FILES = 300
export const SKIP_DIRS = new Set(['build', 'out', 'node_modules', 'dist'])

// ── 경로 (Windows 의 \ 도) ──
export const sepOf = (p: string) => (p.includes('\\') && !p.includes('/') ? '\\' : '/')
export const join = (a: string, b: string) => (a.endsWith('/') || a.endsWith('\\') ? a + b : a + sepOf(a) + b)
export function dirOf(p: string): string {
  const i = Math.max(p.lastIndexOf('/'), p.lastIndexOf('\\'))
  return i <= 0 ? (i === 0 ? p.slice(0, 1) : '.') : p.slice(0, i)
}
export const baseOf = (p: string) => p.slice(Math.max(p.lastIndexOf('/'), p.lastIndexOf('\\')) + 1)
export const isAbs = (p: string) => p.startsWith('/') || /^[A-Za-z]:[\\/]/.test(p)
export const isJbCode = (p: string) => /\.jbl?$/i.test(p)
export const isJbFile = (p: string) => /\.(jb|jbl|jbs)$/i.test(p)

export async function exists($: $T, p: string): Promise<boolean> {
  try {
    return await $.fs.exists(p)
  } catch {
    return false
  }
}
export async function readText($: $T, p: string): Promise<string | undefined> {
  try {
    return await $.fs.read(p)
  } catch {
    return undefined
  }
}

// ── JawBreaker 저장소 (설명서 · 자동완성 표 · 예제 · 검사기) ──
let HOME: string | null | undefined
export async function jbHome($: $T): Promise<string | null> {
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
export async function docLang($: $T): Promise<string> {
  return (await $.env.get("JB_DOC_LANG")) || "ko"
}

let API: Map<string, Set<string>> | null | undefined
export async function api($: $T): Promise<Map<string, Set<string>> | undefined> {
  if (API !== undefined) return API ?? undefined
  const home = await jbHome($)
  const ac = home ? await readText($, join(home, `editor/native/ac-${await docLang($)}.txt`)) : undefined
  const ac2 = ac ?? (home ? await readText($, join(home, 'editor/native/ac-ko.txt')) : undefined)
  API = ac2 ? parseApi(ac2, home ? await readText($, join(home, 'tools/abbr.json')) : undefined) : null

  return API ?? undefined
}

// ── 검사기: JB_CHECKER → 저장소의 runtime/jawbreaker → PATH 의 jawbreaker → PATH 의 jdh (jdh check) ──
export type Checker = { argv: (project: string) => string[]; name: string }
let CHECKER: Checker | null | undefined
export async function onPath($: $T, cmd: string): Promise<boolean> {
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
export async function checker($: $T): Promise<Checker | null> {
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

export type CheckResult = { ran: false; why: string } | { ran: true; ok: boolean; errors: ReturnType<typeof parseCheck>; summary: string }
export async function runCheck($: $T, project: string): Promise<CheckResult> {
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
export async function hasJbs($: $T, dir: string): Promise<boolean> {
  try {
    return (await $.fs.list(dir)).some(e => e.kind === 'file' && /\.jbs$/i.test(e.name))
  } catch {
    return false
  }
}
export async function projectOf($: $T, file: string): Promise<string | null> {
  let d = dirOf(file)
  for (let i = 0; i < 16; i++) {
    if (await hasJbs($, d)) return d
    const up = dirOf(d)
    if (up === d) break
    d = up
  }

  return null
}
export async function codeFiles($: $T, dir: string, out: string[] = [], depth = 0, ext: RegExp = /\.jbl?$/i): Promise<string[]> {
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
    if (e.kind === 'dir' && !SKIP_DIRS.has(e.name)) await codeFiles($, p, out, depth + 1, ext)
    else if (e.kind === 'file' && ext.test(e.name) && out.length < MAX_FILES) out.push(p)
  }

  return out
}

/** 프로젝트 기준 경로 (/ 로) */
export const rel = (project: string, p: string) => (p.startsWith(project) ? p.slice(project.length).replace(/^[\\/]/, '') : p).replace(/\\/g, '/')

/** 인자 (폴더 · 파일 · 빈 것) → 프로젝트들: 그 폴더 · 위로 올라가며 · 빈 것이면 지금 폴더 · 위 · 바로 아래 (최대 30) */
export async function findProjects($: $T, arg: string): Promise<{ projects: string[]; error?: string }> {
  const cwd = await $.session.cwd()
  const a = arg.trim()
  if (a) {
    const p = isAbs(a) ? a : join(cwd, a)
    const proj = (await hasJbs($, p)) ? p : await projectOf($, p)

    return proj ? { projects: [proj] } : { projects: [], error: `JawBreaker 프로젝트 (.jbs 가 있는 폴더) 가 아닙니다: ${p}` }
  }
  if (await hasJbs($, cwd)) return { projects: [cwd] }
  const up = await projectOf($, join(cwd, 'x'))
  if (up) return { projects: [up] }
  const projects: string[] = []
  for (const e of await $.fs.list(cwd).catch(() => [])) {
    if (e.kind === 'dir' && !e.name.startsWith('.') && (await hasJbs($, join(cwd, e.name)))) projects.push(join(cwd, e.name))
    if (projects.length >= 30) break
  }

  return projects.length ? { projects } : { projects, error: '여기에는 JawBreaker 프로젝트가 없습니다 — 폴더를 주거나 /jb-new 이름 2d 로 만드십시오' }
}

/** 폴더 만들기 (부모까지) */
export async function mkdirs($: $T, dir: string): Promise<boolean> {
  const r = await $.process.run(['mkdir', '-p', dir], { timeoutMs: 10_000 }).catch(() => undefined)
  if (r && r.exitCode === 0) return true
  const w = await $.process.run(['cmd', '/c', 'mkdir', dir.replace(/\//g, '\\')], { timeoutMs: 10_000 }).catch(() => undefined)

  return (w?.exitCode === 0) || (await exists($, dir))
}
