// home — 설명서 · 명령어 표 · 뼈대 · 검사기를 어디서 읽을지
//   순서: 설정 jawbreaker.home → editor/native/docs 가 있는 작업 폴더 (JawBreaker 저장소를 연 경우) → JB_HOME → 확장에 든 사본 (data/)
import { execFile } from 'node:child_process'
import { existsSync, readFileSync } from 'node:fs'
import { join } from 'node:path'
import * as vscode from 'vscode'
import { docLangOf } from './docs'
import { parseTable, type Table } from './table'

let extRoot = ''
export const setExtensionRoot = (p: string) => (extRoot = p)

const cfg = () => vscode.workspace.getConfiguration('jawbreaker')

/** JawBreaker 저장소 (또는 JDH 설치) 폴더 — 못 찾으면 undefined (그때는 확장의 data/) */
export function home(): string | undefined {
  const set = cfg().get<string>('home', '').trim()
  if (set && existsSync(set)) return set
  for (const f of vscode.workspace.workspaceFolders ?? []) if (existsSync(join(f.uri.fsPath, 'editor/native/docs'))) return f.uri.fsPath
  const env = process.env.JB_HOME
  if (env && existsSync(env)) return env

  return undefined
}

export function docLang(): string {
  const set = cfg().get<string>('docLanguage', 'auto')

  return set && set !== 'auto' ? set : docLangOf(vscode.env.language)
}

/** 데이터 파일 하나 — 저장소에 있으면 그것 (판이 맞음) · 아니면 확장의 사본 */
export function dataFile(repoRel: string, bundledRel: string): string | undefined {
  const h = home()
  if (h && existsSync(join(h, repoRel))) return join(h, repoRel)
  const b = join(extRoot, 'data', bundledRel)

  return existsSync(b) ? b : undefined
}

export const docsDir = () => dataFile(`editor/native/docs/${docLang()}`, `docs/${docLang()}`) ?? dataFile('editor/native/docs/en', 'docs/en')
export const templatesDir = () => dataFile('tools/claude/jawbreaker/templates', 'templates')

let TABLE: { key: string; table: Table } | undefined
/** 명령어 표 (언어가 바뀌면 다시 읽음) */
export function table(): Table {
  const ac = dataFile(`editor/native/ac-${docLang()}.txt`, `ac-${docLang()}.txt`) ?? dataFile('editor/native/ac-en.txt', 'ac-en.txt')
  const abbr = dataFile('tools/abbr.json', 'abbr.json')
  const key = `${ac}|${abbr}`
  if (TABLE?.key === key) return TABLE.table
  const t = parseTable(ac ? readFileSync(ac, 'utf8') : '', abbr ? readFileSync(abbr, 'utf8') : undefined)
  TABLE = { key, table: t }

  return t
}
export const resetCaches = () => {
  TABLE = undefined
  CHECKER = undefined
}

// ── 검사기 · 실행기 ──
export type Tool = { bin: string; kind: 'runtime' | 'jdh' }
let CHECKER: Tool | null | undefined

function onPath(cmd: string): Promise<string | undefined> {
  return new Promise(res => {
    const probe = process.platform === 'win32' ? ['where', [cmd]] : ['sh', ['-c', `command -v ${cmd}`]]
    execFile(probe[0] as string, probe[1] as string[], { timeout: 5000 }, (err, out) => res(err ? undefined : out.toString().split(/\r?\n/)[0]?.trim() || undefined))
  })
}

/** 설정 checkerPath → <home>/runtime/jawbreaker(.exe) → PATH 의 jawbreaker → PATH 의 jdh */
export async function tool(): Promise<Tool | null> {
  if (CHECKER !== undefined) return CHECKER
  const set = cfg().get<string>('checkerPath', '').trim()
  if (set) return (CHECKER = { bin: set, kind: /jdh(\.exe)?$/i.test(set) ? 'jdh' : 'runtime' })
  const h = home()
  if (h)
    for (const n of ['runtime/jawbreaker', 'runtime/jawbreaker.exe']) if (existsSync(join(h, n))) return (CHECKER = { bin: join(h, n), kind: 'runtime' })
  const rt = await onPath('jawbreaker')
  if (rt) return (CHECKER = { bin: rt, kind: 'runtime' })
  const jdh = await onPath('jdh')

  return (CHECKER = jdh ? { bin: jdh, kind: 'jdh' } : null)
}

export async function hasJdh(): Promise<string | undefined> {
  const t = await tool()

  return t?.kind === 'jdh' ? t.bin : onPath('jdh')
}
