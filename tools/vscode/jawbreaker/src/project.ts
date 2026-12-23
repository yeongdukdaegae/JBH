// project — .jbs 가 있는 폴더 (프로젝트) · 그 안의 코드 파일 · 구조
import { existsSync, readdirSync, readFileSync, statSync } from 'node:fs'
import { dirname, join, relative, sep } from 'node:path'
import { analyzeFile, mainOf, type FileInfo } from './shared/structure'

const SKIP = new Set(['build', 'out', 'node_modules', 'dist'])
const MAX = 400

/** 파일 · 폴더에서 위로 올라가며 .jbs 가 있는 폴더 */
export function projectOf(path: string): string | undefined {
  let d = existsSync(path) && statSync(path).isDirectory() ? path : dirname(path)
  for (let i = 0; i < 12; i++) {
    if (jbsIn(d)) return d
    const up = dirname(d)
    if (up === d) break
    d = up
  }

  return undefined
}

export function jbsIn(dir: string): string | undefined {
  try {
    const f = readdirSync(dir).find(n => /\.jbs$/i.test(n))

    return f ? join(dir, f) : undefined
  } catch {
    return undefined
  }
}

/** 프로젝트 기준 경로 (/ 로) */
export const relOf = (project: string, file: string) => relative(project, file).split(sep).join('/')

export function files(dir: string, ext: RegExp = /\.(jb|jbl|py|js|mjs|c|cpp|cs)$/i, out: string[] = [], depth = 0): string[] {
  if (depth > 6 || out.length >= MAX) return out
  let names: string[] = []
  try {
    names = readdirSync(dir)
  } catch {
    return out
  }
  for (const n of names) {
    if (n.startsWith('.')) continue
    const p = join(dir, n)
    let st
    try {
      st = statSync(p)
    } catch {
      continue
    }
    if (st.isDirectory()) {
      if (!SKIP.has(n)) files(p, ext, out, depth + 1)
    } else if (ext.test(n) && out.length < MAX) out.push(p)
  }

  return out
}

export type Structure = { project: string; main: string; files: FileInfo[] }

/** 구조 — overrides: 아직 저장하지 않은 글 (열린 편집기) */
export function structureOf(project: string, overrides: ReadonlyMap<string, string> = new Map()): Structure {
  const jbs = jbsIn(project)
  const main = mainOf(jbs ? readFileSync(jbs, 'utf8') : '')
  const list: FileInfo[] = []
  for (const p of files(project)) {
    let text = overrides.get(p)
    if (text === undefined)
      try {
        text = readFileSync(p, 'utf8')
      } catch {
        continue
      }
    list.push(analyzeFile(relOf(project, p), text))
  }

  return { project, main, files: list }
}

/** 이 프로젝트의 lib/*.jbl — Lib id → 파일 */
export function libFiles(project: string): Map<string, string> {
  const out = new Map<string, string>()
  for (const p of files(join(project, 'lib'), /\.jbl$/i)) {
    const t = readFileSync(p, 'utf8')
    const m = /^\s*Lib\s+id\s+([A-Za-z_]\w*)/m.exec(t)
    out.set(m?.[1] ?? (p.split(/[\\/]/).pop() ?? '').replace(/\.jbl$/i, ''), p)
  }

  return out
}

/** 이 프로젝트의 lib/*.jbx id (Lite 는 못 씀) */
export function jbxIds(project: string): Set<string> {
  try {
    return new Set(readdirSync(join(project, 'lib')).filter(n => /\.jbx$/i.test(n)).map(n => n.replace(/\.jbx$/i, '')))
  } catch {
    return new Set()
  }
}
