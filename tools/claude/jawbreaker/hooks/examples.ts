// examples — jb_example (돌아가는 예제에서 쓰는 법 찾기) · /jb-target · /jb-build 의 몸
import { config } from './config'
import { baseOf, codeFiles, jbHome, join, onPath, readText, rel, type $T } from './env'
import { useLines } from './lint'
import { outlineReport } from './report'
import { TARGETS, type Target } from './target'

const CAP = 30000

async function exampleDirs($: $T): Promise<{ root: string; names: string[] } | null> {
  const home = await jbHome($)
  if (!home) return null
  const root = join(home, 'examples')
  const list = await $.fs.list(root).catch(() => [])

  return { root, names: list.filter(e => e.kind === 'dir' && !e.name.startsWith('.')).map(e => e.name).sort() }
}

/** 예제 한 줄 요약: 맨 위 주석 · 쓰는 라이브러리 */
async function summary($: $T, dir: string): Promise<string> {
  const files = await codeFiles($, dir)
  const libs = new Set<string>()
  let head = ''
  for (const f of files) {
    const t = (await readText($, f)) ?? ''
    for (const u of useLines(t.split('\n'))) if (u.lib !== 'jawbreaker') libs.add(u.lib)
    if (!head && /main\.jb$/i.test(f)) head = /^\s*\/\/\s*(.+)$/m.exec(t)?.[1]?.slice(0, 90) ?? ''
  }

  return `${baseOf(dir)}  (파일 ${files.length}${libs.size ? ` · ${[...libs].slice(0, 6).join(' ')}` : ''})${head ? ` — ${head}` : ''}`
}

/**
 * jb_example — 낱말 없이 = 예제 목록 · query = 그 글자가 든 줄 (예제별 · 앞뒤 한 줄) · name = 그 예제의 구조도 + 파일들.
 * 설명서에 없는 「실제로 어떻게 엮는지」 를 볼 때 씀 (예: query "jook.setBox" · "BelongObj" · "sendto").
 */
export async function exampleText($: $T, query = '', name = ''): Promise<string> {
  const ex = await exampleDirs($)
  if (!ex) return 'JawBreaker 저장소를 찾지 못했습니다 — JB_HOME 을 저장소 폴더로'
  if (name) {
    const hit = ex.names.find(n => n.toLowerCase() === name.toLowerCase())
    if (!hit) return `예제 "${name}" 없음 — 있는 것: ${ex.names.join(' · ')}`
    const dir = join(ex.root, hit)
    const out = [await outlineReport($, dir), '']
    let size = 0
    for (const f of await codeFiles($, dir)) {
      const t = (await readText($, f)) ?? ''
      if (size + t.length > CAP) {
        out.push(`… (${rel(dir, f)} 부터는 길어서 뺌 — jb_example 의 query 로 찾으십시오)`)
        break
      }
      size += t.length
      out.push(`── ${rel(dir, f)} ──`, t)
    }

    return out.join('\n')
  }
  if (!query) {
    const lines = [`예제 ${ex.names.length} 개 (${ex.root}) — name 으로 열기 · query 로 쓰는 곳 찾기`]
    for (const n of ex.names) lines.push('  ' + (await summary($, join(ex.root, n))))

    return lines.join('\n')
  }
  const q = query.toLowerCase()
  const out: string[] = []
  let hits = 0
  for (const n of ex.names) {
    const dir = join(ex.root, n)
    for (const f of await codeFiles($, dir)) {
      const lines = ((await readText($, f)) ?? '').split('\n')
      lines.forEach((l, i) => {
        if (hits >= 40 || !l.toLowerCase().includes(q)) return
        hits++
        out.push(`${n}/${rel(dir, f)}:${i + 1}`, ...lines.slice(Math.max(0, i - 1), i + 2).map(x => '    ' + x))
      })
    }
  }

  return hits ? [`"${query}" — ${hits} 곳${hits >= 40 ? ' (40 에서 멈춤)' : ''}`, ...out].join('\n') : `"${query}" 이(가) 든 예제가 없음 — jb_api · jb_docs 로 확인`
}

// ── /jb-target ──
export async function targetCommand($: $T, arg: string): Promise<string> {
  const t = arg.trim().toLowerCase()
  if (!t) return `지금 대상: ${config().target}   (바꾸기: /jb-target ${TARGETS.join('|')} — 린트가 그 대상에서 안 되는 기능을 잡음)`
  if (!(TARGETS as readonly string[]).includes(t)) return `대상은 ${TARGETS.join(' · ')} 중 하나: ${t}`
  const r = await $.config.set({ key: 'jawbreaker.target', value: t })
  if (r.deny) return `바꾸지 못했습니다: ${r.deny} — /config 의 jawbreaker 「내보낼 대상」 에서 바꾸십시오`

  return `✔ 대상 = ${t as Target} — 다음 검사부터 ${t === 'exe' ? '제한 없음' : `${t} 에서 안 되는 기능을 ✖ 로`}`
}

// ── /jb-build ── (jdh 가 있는 곳에서만: Windows 의 JDH 설치 · 또는 PATH)
export async function buildCommand($: $T, project: string, kind: string): Promise<string> {
  const k = (kind || config().target).toLowerCase()
  if (k === 'lite') return 'Lite 는 웹 판 에디터에서 바로 돌립니다 (따로 만들 파일 없음)'
  if (!['exe', 'html', 'apk'].includes(k)) return `만들 것은 exe · html · apk: ${k}`
  if (!(await onPath($, 'jdh'))) return 'jdh 가 없습니다 — JawBreaker Dev. (JDH) 를 설치하면 jdh build 를 씁니다 (Windows). 이 환경에서는 /jb-check · jb_run 까지.'
  const r = await $.process.run(['jdh', 'build', k, project], { cwd: project, timeoutMs: 300000 })
  const tail = `${r.stdout ?? ''}${r.stderr ?? ''}`.trim().split('\n').slice(-30).join('\n')

  return `${r.exitCode === 0 ? '✔' : '✖'} jdh build ${k} ${baseOf(project)} (종료 ${r.exitCode})\n${tail}`
}
