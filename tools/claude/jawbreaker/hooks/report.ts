// report — 고친 뒤 · /jb-check 에서 Claude (와 사람) 에게 보이는 글: 린트 + 엔진 검사 + 구조
import { config } from './config'
import { api, baseOf, codeFiles, dirOf, exists, join, readText, rel, runCheck, type $T } from './env'
import { lint, type Finding } from './lint'
import { assetRefs, MEDIA, targetLint } from './target'
import { analyzeFile, mainOf, outlineText, structureFindings, type FileInfo, type StructureFinding } from './structure'

const SRC = /\.(jb|jbl|py|js|mjs|c|cpp|cs)$/i

const fmtFinding = (file: string, f: Finding) => `  ${f.severity === 'error' ? '✖' : '⚠'} ${file}:${f.line} [${f.rule}] ${f.message}`
const fmtStruct = (f: StructureFinding) => `  ⚠ ${f.path} [${f.rule}] ${f.message}`

/** 이 프로젝트의 lib/*.jbx 라이브러리 id (파일 이름 = id · jdh lib add 가 그렇게 둠) */
async function jbxIds($: $T, project: string): Promise<Set<string>> {
  const list = await $.fs.list(join(project, 'lib')).catch(() => [])

  return new Set(list.filter(e => e.kind === 'file' && /\.jbx$/i.test(e.name)).map(e => e.name.replace(/\.jbx$/i, '')))
}

/** importFile · importFolder 의 경로가 실제로 있는지 (프로젝트 맨 위 기준 · ./ ../ 는 그 파일 기준) */
async function assetFindings($: $T, project: string, file: string, text: string): Promise<Finding[]> {
  const out: Finding[] = []
  for (const r of assetRefs(text)) {
    if (!r.path || r.path.startsWith('terra/')) continue   // terra/<이름>.png = 엔진 내장 그림 (runtime/src/assets.c)
    const base = r.path.startsWith('./') || r.path.startsWith('../') ? dirOf(file) : project
    if (!(await exists($, join(base, r.path))))
      out.push({
        line: r.line,
        rule: 'asset-missing',
        severity: 'error',
        message: `${r.kind === 'folder' ? '폴더' : '파일'} "${r.path}" 이(가) 없음 — 그림 · 소리는 assets/ 아래에 두고 프로젝트 맨 위 기준 경로로 (예: "assets/images/hero.png")`,
      })
  }

  return out
}

export async function lintFiles($: $T, project: string, files: readonly string[]): Promise<{ lines: string[]; errors: number; warns: number }> {
  const table = await api($)
  const { target } = config()
  const jbx = target === 'lite' ? await jbxIds($, project) : new Set<string>()
  const lines: string[] = []
  let errors = 0
  let warns = 0
  for (const f of files) {
    const text = await readText($, f)
    if (text === undefined) continue
    const found = [...lint(text, { api: table }), ...targetLint(text, target, jbx), ...(await assetFindings($, project, f, text))].sort((a, b) => a.line - b.line)
    for (const x of found) {
      if (x.severity === 'error') errors++
      else warns++
      if (lines.length < 40) lines.push(fmtFinding(rel(project, f), x))
    }
  }

  return { lines, errors, warns }
}

/** codes/ 꼴 프로젝트에서 assets/ 밖에 둔 그림 · 소리 (코드 폴더에 섞임) */
export async function assetPlaceFindings($: $T, project: string, codesLayout: boolean): Promise<StructureFinding[]> {
  if (!codesLayout) return []
  const media = await codeFiles($, project, [], 0, MEDIA)

  return media
    .map(p => rel(project, p))
    .filter(p => !p.startsWith('assets/'))
    .slice(0, 5)
    .map(p => ({ path: p, line: 1, rule: 'asset-place', severity: 'warn' as const, message: '그림 · 소리 · 글꼴 · 모델은 assets/ 아래 (assets/images · sounds · fonts · models)' }))
}

/** 프로젝트의 모든 코드 파일 → 구조 (main · 파일마다 연결) */
export async function structureOf($: $T, project: string): Promise<{ main: string; files: FileInfo[] }> {
  const jbsName = (await $.fs.list(project).catch(() => [])).find(e => e.kind === 'file' && /\.jbs$/i.test(e.name))?.name
  const jbs = jbsName ? ((await readText($, join(project, jbsName))) ?? '') : ''
  const main = mainOf(jbs)
  const files: FileInfo[] = []
  for (const p of await codeFiles($, project, [], 0, SRC)) {
    const text = await readText($, p)
    if (text !== undefined) files.push(analyzeFile(rel(project, p), text))
  }

  return { main, files }
}

/**
 * 린트 (files) + 검사 (프로젝트) + 구조.
 * focus 가 있으면 구조 조언은 그 파일 것과 「아무도 안 돌림」 만 (고칠 때마다 다른 파일 조언을 되풀이하지 않게).
 */
export async function report($: $T, project: string, files: readonly string[], focus?: string): Promise<{ text: string; clean: boolean; firstError?: string }> {
  const name = baseOf(project)
  const l = await lintFiles($, project, files)
  const c = await runCheck($, project)
  const s = await structureOf($, project)
  const sf = [
    ...structureFindings(s.files, s.main).filter(f => !focus || f.path === focus || f.rule === 'orphan' || f.rule === 'lib-id' || f.rule === 'lib-place' || f.rule === 'codes-place'),
    ...(await assetPlaceFindings($, project, s.files.some(f => f.path.startsWith('codes/')))),
  ]
  const checkLine = c.ran ? c.summary : `검사 건너뜀 (${c.why})`
  const clean = c.ran && c.ok && l.errors === 0
  $.ui.status(c.ran ? `JB ${c.ok && !l.errors ? '✔' : '✖'} ${name}` : `JB ? ${name}`)
  const tgt = config().target
  const out = [`[JawBreaker] ${name}${tgt === 'exe' ? '' : ` (대상 ${tgt})`} — 검사: ${checkLine} · 린트 ✖ ${l.errors} ⚠ ${l.warns} · 파일 ${s.files.length}${sf.length ? ` · 구조 ⚠ ${sf.length}` : ''}`]
  if (c.ran && !c.ok) for (const e of c.errors.slice(0, 20)) out.push(`  ✖ ${e.file}:${e.line} ${e.message}`)
  if (l.lines.length) out.push('린트 (고칠 방법 · 검사가 통과해도 실행 때 틀리는 것 포함):', ...l.lines)
  if (sf.length) out.push('구조 (사람처럼 나누기 · 검사기가 말하지 않는 것):', ...sf.slice(0, 12).map(fmtStruct))
  if (!clean && (l.errors || (c.ran && !c.ok))) out.push('→ 다음 일로 넘어가기 전에 위 ✖ 줄들을 고치십시오.')

  return { text: out.join('\n'), clean, firstError: c.ran && !c.ok && c.errors[0] ? `${c.errors[0].file}:${c.errors[0].line} ${c.errors[0].message}` : l.errors ? l.lines.find(x => x.includes('✖'))?.trim() : undefined }
}

/** 구조도 + 조언 (jb_outline · /jb-outline) */
export async function outlineReport($: $T, project: string): Promise<string> {
  const s = await structureOf($, project)
  const sf = [...structureFindings(s.files, s.main), ...(await assetPlaceFindings($, project, s.files.some(f => f.path.startsWith('codes/'))))]

  return [
    `[JawBreaker] ${baseOf(project)} 구조 — 파일 ${s.files.length} · main = ${s.main}`,
    outlineText(s.files, s.main),
    ...(sf.length ? ['', '조언:', ...sf.map(fmtStruct)] : ['', '구조 조언 없음']),
  ].join('\n')
}
