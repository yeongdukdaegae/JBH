// tools — Claude 가 부르는 도구 (jb_docs · jb_api · jb_outline · jb_run) 와 사람의 명령 (/jb-new · /jb-check · /jb-docs · /jb-run · /jb-outline) 의 몸
import {
  baseOf,
  checker,
  codeFiles,
  docLang,
  exists,
  findProjects,
  isAbs,
  jbHome,
  join,
  mkdirs,
  onPath,
  readText,
  rel,
  type $T,
} from './env'
import { parseCheck } from './lint'
import { outlineReport, report } from './report'

// ── jb_docs: 라이브러리 설명서 한 권 · 또는 찾는 낱말 둘레만 ──
export async function docsText($: $T, lib: string, query = ''): Promise<string> {
  const home = await jbHome($)
  if (!home) return 'JawBreaker 저장소를 찾지 못했습니다 (JB_HOME)'
  const dir = join(home, `editor/native/docs/${await docLang($)}`)
  const names = (await $.fs.list(dir).catch(() => [])).filter(e => e.name.endsWith('.jbl')).map(e => e.name.slice(0, -4))
  const want = lib.trim()
  const hit = names.find(n => n === want) ?? names.find(n => n.toLowerCase() === want.toLowerCase())
  if (!hit) return `설명서가 없는 라이브러리: "${want}" — 있는 것: ${names.sort().join(' · ')}`
  const text = (await readText($, join(dir, `${hit}.jbl`))) ?? ''
  const q = query.trim().toLowerCase()
  if (!q) return text.length > 45_000 ? `${text.slice(0, 45_000)}\n… (잘림 — query 로 찾을 낱말을 주십시오)` : text
  const lines = text.split('\n')
  const keep = new Set<number>()
  lines.forEach((l, i) => {
    if (l.toLowerCase().includes(q)) for (let k = Math.max(0, i - 2); k <= Math.min(lines.length - 1, i + 4); k++) keep.add(k)
  })
  if (!keep.size) return `${hit}.jbl 에 "${query}" 이(가) 없습니다 — query 없이 부르면 전체 (${lines.length} 줄)`
  const out: string[] = [`${hit}.jbl — "${query}" 둘레 (줄 번호: 내용)`]
  let prev = -2
  for (const i of [...keep].sort((a, b) => a - b).slice(0, 400)) {
    if (i !== prev + 1) out.push('  …')
    out.push(`${i + 1}: ${lines[i]}`)
    prev = i
  }

  return out.join('\n')
}

// ── jb_api: 자동완성 표의 명령어 · 값 (인자 · 설명 · 준말) ──
export async function apiText($: $T, lib = '', name = ''): Promise<string> {
  const home = await jbHome($)
  if (!home) return 'JawBreaker 저장소를 찾지 못했습니다 (JB_HOME)'
  const ac = (await readText($, join(home, `editor/native/ac-${await docLang($)}.txt`))) ?? (await readText($, join(home, 'editor/native/ac-ko.txt'))) ?? ''
  let abbr: Record<string, Record<string, string>> = {}
  try {
    abbr = JSON.parse((await readText($, join(home, 'tools/abbr.json'))) ?? '{}') as Record<string, Record<string, string>>
  } catch {
    abbr = {}
  }
  const rows = new Map<string, { lib: string; name: string; kind: string; params: string; desc: string }>()
  for (const line of ac.split('\n')) {
    const [l, n, kind, params, , desc] = line.split('\t')
    if (!l || !n || l.startsWith('@') || !['func', 'builtin', 'var'].includes(kind ?? '')) continue
    rows.set(`${l}.${n}`, { lib: l, name: n, kind: kind ?? '', params: params ?? '', desc: (desc ?? '').replace(new RegExp(`^${l} · `), '') })
  }
  const libs = [...new Set([...rows.values()].map(r => r.lib))].sort()
  if (!lib.trim()) return `라이브러리 (Use 이름 call 별칭;): ${libs.join(' · ')}\n한 라이브러리의 목록은 lib 를, 한 명령은 name 도 주십시오.`
  const L = libs.find(x => x === lib.trim()) ?? libs.find(x => x.toLowerCase() === lib.trim().toLowerCase())
  if (!L) return `자동완성 표에 없는 라이브러리: "${lib}" — 있는 것: ${libs.join(' · ')} (프로젝트의 lib/*.jbl 은 그 파일을 직접 읽으십시오)`
  const short = new Map(Object.entries(abbr[L] ?? {}))
  const n = name.trim().toLowerCase()
  const list = [...rows.values()].filter(r => r.lib === L && (!n || r.name.toLowerCase().includes(n) || (short.get(r.name) ?? '').toLowerCase() === n))
  if (!list.length) return `${L} 에 "${name}" 이(가) 없습니다 — name 없이 부르면 ${L} 의 전체 목록`
  const fmt = (r: (typeof list)[number]) =>
    `${r.kind === 'var' ? '값 ' : ''}${r.name}${r.kind === 'var' ? ` : ${r.params}` : r.params || '()'}${short.has(r.name) ? `  (준말 ${short.get(r.name)})` : ''} — ${r.desc}`

  return [`${L} (${list.length}) — 인자 꼴은 형식.이름 · 정확한 쓰임은 jb_docs(lib: "${L}", query: 명령어)`, ...list.map(fmt)].join('\n')
}

// ── jb_run: 화면 없이 실행해 그 시각의 화면을 찍음 (+ print 로그) ──
export type Shot = { ms: number; path: string; base64?: string }
export type RunResult = { ok: boolean; text: string; shots: Shot[] }

async function runtimeBin($: $T): Promise<string | null> {
  const env = (await $.env.get('JB_RUNNER')) ?? (await $.env.get('JB_CHECKER'))
  if (env && !/\bjdh(\.exe)?$/i.test(env)) return env
  const home = await jbHome($)
  for (const b of ['runtime/jawbreaker', 'runtime/jawbreaker.exe']) if (home && (await exists($, join(home, b)))) return join(home, b)
  if (await onPath($, 'jawbreaker')) return 'jawbreaker'

  return null
}

export async function runGame(
  $: $T,
  project: string,
  opts: { at?: readonly number[]; keys?: string; seed?: number; size?: string },
): Promise<RunResult> {
  const bin = await runtimeBin($)
  if (!bin) return { ok: false, shots: [], text: '실행기 (runtime/jawbreaker) 를 찾지 못했습니다 — 찍기에는 C 실행기가 필요합니다 (jdh 만으로는 안 됨). make -C $JB_HOME/runtime 또는 JB_RUNNER=경로' }
  const at = [...new Set((opts.at?.length ? opts.at : [1500]).map(n => Math.round(Math.min(Math.max(n, 100), 30_000))))].sort((a, b) => a - b).slice(0, 4)
  const size = /^\d{2,4}x\d{2,4}$/.test(opts.size ?? '') ? (opts.size as string) : '640x360'
  const keys = (opts.keys ?? '').trim()
  if (keys && !/^\d+:[^:,]+:[du](,\d+:[^:,]+:[du])*$/.test(keys)) return { ok: false, shots: [], text: `keys 꼴이 틀림: "${keys}" — "ms:키:d|u,…" (예: "300:right:d,900:right:u")` }
  const dir = join(project, 'build/claude-shots')
  await mkdirs($, dir)
  const headless = !(await $.env.get('DISPLAY')) && !(await $.env.get('WAYLAND_DISPLAY'))
  const env: Record<string, string> = { SDL_AUDIODRIVER: 'dummy', JDH_RUN_SEED: String(opts.seed ?? 1) }
  if (headless) env.SDL_VIDEODRIVER = 'offscreen'
  const shots: Shot[] = []
  const logs: string[] = []
  let ok = true
  for (const ms of at) {
    const path = join(dir, `shot-${ms}.png`)
    const argv = [bin, '--no-box', '--mute', '--size', size, '--shot', path, '--shot-at', String(ms), ...(keys ? ['--keys', keys] : []), project]
    const r = await $.process.run(argv, { cwd: project, env, timeoutMs: ms + 20_000 }).catch((err: unknown) => ({ exitCode: -1, stdout: '', stderr: String(err) }))
    const out = `${r.stdout}\n${r.stderr}`.trim()
    const errs = parseCheck(out)
    if (r.exitCode !== 0 || errs.length) ok = false
    const shot: Shot = { ms, path }
    try {
      shot.base64 = (await $.fs.read(path, { as: 'bytes' })).base64
    } catch {
      ok = false
    }
    shots.push(shot)
    logs.push(`── ${ms} ms (종료 ${r.exitCode}${shot.base64 ? '' : ' · 그림 없음'})`, ...out.split('\n').filter(Boolean).slice(-15))
  }
  const text = [
    `[JawBreaker] ${baseOf(project)} 실행 — ${at.map(ms => `${ms} ms`).join(' · ')} · ${size}${keys ? ` · 키 ${keys}` : ''} · 씨 ${opts.seed ?? 1}${headless ? ' · 화면 없이' : ''}`,
    ...logs,
    ok ? '그림을 보고 기대한 화면인지 확인하십시오 (빈 화면 · 오브젝트 위치 · 글자).' : '✖ 실행 중 오류 또는 그림 없음 — 위 로그를 보고 고치십시오.',
  ].join('\n')

  return { ok, text, shots }
}

// ── /jb-new: 사람처럼 나눈 뼈대 (플러그인의 templates/) · --single 이면 한 파일 (저장소의 docs/ai/sample-*.jb) ──
async function copyTree($: $T, from: string, to: string, name: string, out: string[]): Promise<void> {
  await mkdirs($, to)
  for (const e of await $.fs.list(from)) {
    const src = join(from, e.name)
    const dst = join(to, e.name)
    if (e.kind === 'dir') await copyTree($, src, dst, name, out)
    else if (e.kind === 'file') {
      const t = await readText($, src)
      if (t === undefined) continue
      await $.fs.write(dst, t.replaceAll('{{NAME}}', name))
      out.push(dst)
    }
  }
}

const ASSET_DIRS = ['images', 'sounds', 'fonts']
const ASSET_DIRS_3D = [...ASSET_DIRS, 'models']

export async function newProject($: $T, args: string): Promise<string> {
  const words = args.trim().split(/\s+/).filter(Boolean)
  const single = words.includes('--single')
  const [name, kind0, where] = words.filter(w => w !== '--single')
  const kind = (kind0 ?? '2d').toLowerCase()
  if (!name) return '쓰는 법: /jb-new 이름 [2d|3d] [폴더] [--single]   예) /jb-new Catch 2d   (기본은 사람처럼 여러 파일로 나눈 뼈대)'
  if (!/^[\p{L}\p{N}_-]+$/u.test(name)) return `프로젝트 이름은 글자 · 숫자 · _ · - 만: ${name}`
  if (kind !== '2d' && kind !== '3d') return `종류는 2d 또는 3d: ${kind0}`
  const cwd = await $.session.cwd()
  const base = where ? (isAbs(where) ? where : join(cwd, where)) : cwd
  const dir = join(base, name)
  if (await exists($, dir)) return `이미 있습니다: ${dir}`
  const made: string[] = []
  if (single) {
    const home = await jbHome($)
    const sample = home ? await readText($, join(home, `docs/ai/sample-${kind}.jb`)) : undefined
    if (!sample) return '한 파일 뼈대 (docs/ai/sample-*.jb) 를 읽지 못했습니다 — JB_HOME 을 저장소 폴더로 정하거나 --single 없이'
    if (!(await mkdirs($, dir))) return `폴더를 만들지 못했습니다: ${dir}`
    if (!(await mkdirs($, join(dir, 'codes')))) return `폴더를 만들지 못했습니다: ${join(dir, 'codes')}`
    await $.fs.write(join(dir, 'project.jbs'), `jbs 1\nname = ${name}\nmain = codes/main.jb\n`)
    await $.fs.write(join(dir, 'codes/main.jb'), sample)
    made.push(join(dir, 'project.jbs'), join(dir, 'codes/main.jb'))
  } else await copyTree($, join($.plugin.root, `templates/${kind}`), dir, name, made)
  // 기본 폴더 — 코드는 codes/ · 그림 · 소리 · 글꼴 (· 3D 모델) 은 assets/ 아래 (빈 폴더로 만들어 둠)
  for (const sub of kind === '3d' ? ASSET_DIRS_3D : ASSET_DIRS) if (await mkdirs($, join(dir, `assets/${sub}`))) made.push(join(dir, `assets/${sub}/`))
  const code = made.filter(p => /\.jbl?$/i.test(p))
  const r = await report($, dir, code)

  return [`✔ 만들었습니다: ${dir} (${kind}${single ? ' · 한 파일' : ' · 여러 파일'})`, ...made.map(p => `  ${rel(dir, p)}`), '', r.text, '', await outlineReport($, dir)].join('\n')
}

// ── /jb-check ──
export async function checkCommand($: $T, args: string): Promise<string> {
  const { projects, error } = await findProjects($, args)
  if (!projects.length) return error ?? '프로젝트 없음'
  const out: string[] = []
  for (const p of projects) out.push((await report($, p, await codeFiles($, p))).text)
  if (!(await checker($))) {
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

/** 명령 인자 → 프로젝트 하나 (/jb-run · /jb-outline) */
export async function oneProject($: $T, arg: string): Promise<{ project?: string; error?: string }> {
  const { projects, error } = await findProjects($, arg)
  if (projects.length === 1) return { project: projects[0] }

  return { error: error ?? `프로젝트가 여럿입니다 — 폴더를 주십시오: ${projects.map(p => baseOf(p)).join(' · ')}` }
}

// ── 규칙 (prompt.compose) — JB 프로젝트에서 일할 때만 ──
let RULES: string | null | undefined
export async function rulesText($: $T): Promise<string | null> {
  if (RULES !== undefined) return RULES
  const cwd = await $.session.cwd()
  const home = await jbHome($)
  const { projects } = await findProjects($, '')
  if (!projects.length && !(home !== null && cwd.startsWith(home))) return (RULES = null)
  const tpl = await readText($, join($.plugin.root, 'rules/ko.md'))
  if (!tpl) return (RULES = null)
  const lang = await docLang($)
  const where = (p: string) => (home ? join(home, p) : `(JawBreaker 저장소)/${p}`)

  return (RULES = tpl
    .replaceAll('{{DOCS}}', where(`editor/native/docs/${lang}`))
    .replaceAll('{{GUIDE}}', where('docs/ai/jawbreaker-guide.md'))
    .replaceAll('{{EXAMPLES}}', where('examples')))
}
