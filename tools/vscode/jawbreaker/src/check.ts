// check — 진단 셋: 치는 동안 린트 (그 파일) · 저장할 때 엔진 검사 (프로젝트) · 구조 알림 (프로젝트)
import { execFile } from 'node:child_process'
import { existsSync } from 'node:fs'
import { dirname, join } from 'node:path'
import * as vscode from 'vscode'
import { table, tool } from './home'
import { t } from './i18n'
import { jbxIds, projectOf, relOf, structureOf } from './project'
import { lint, parseApi, parseCheck, type Finding } from './shared/lint'
import { structureFindings } from './shared/structure'
import { assetRefs, isTarget, targetLint, type Target } from './shared/target'

const cfg = () => vscode.workspace.getConfiguration('jawbreaker')
export const target = (): Target => {
  const v = cfg().get<string>('target', 'exe')

  return isTarget(v) ? v : 'exe'
}
export const isJbDoc = (d: vscode.TextDocument) => d.languageId === 'jawbreaker' || d.languageId === 'jbs'

let API: { from: object; api: Map<string, Set<string>> } | undefined
function api(): Map<string, Set<string>> {
  const tb = table()
  if (API?.from === tb) return API.api
  // 명령어 표 (준말 포함) → 린트의 「없는 명령어」 판정
  const m = new Map<string, Set<string>>()
  for (const [lib, list] of tb.libs) m.set(lib, new Set(list.map(e => e.name)))
  API = { from: tb, api: m.size ? m : parseApi('') }

  return API.api
}

const sev = (f: Finding) => (f.severity === 'error' ? vscode.DiagnosticSeverity.Error : vscode.DiagnosticSeverity.Warning)

function diag(doc: vscode.TextDocument, f: Finding, source: string): vscode.Diagnostic {
  const line = Math.min(Math.max(f.line - 1, 0), Math.max(doc.lineCount - 1, 0))
  const text = doc.lineAt(line).text
  const start = text.length - text.trimStart().length
  const d = new vscode.Diagnostic(new vscode.Range(line, start, line, Math.max(text.length, start + 1)), f.message, sev(f))
  d.source = source
  d.code = f.rule

  return d
}

export class Checker implements vscode.Disposable {
  private lintSet = vscode.languages.createDiagnosticCollection('jawbreaker-lint')
  private checkSet = vscode.languages.createDiagnosticCollection('jawbreaker-check')
  private structSet = vscode.languages.createDiagnosticCollection('jawbreaker-structure')
  private timers = new Map<string, ReturnType<typeof setTimeout>>()
  private running = new Map<string, Promise<void>>()
  readonly status = vscode.window.createStatusBarItem(vscode.StatusBarAlignment.Left, 50)
  readonly output = vscode.window.createOutputChannel('JawBreaker')

  constructor() {
    this.status.command = 'jawbreaker.check'
    this.status.name = 'JawBreaker'
  }

  dispose() {
    for (const x of [this.lintSet, this.checkSet, this.structSet, this.status, this.output]) x.dispose()
    for (const tm of this.timers.values()) clearTimeout(tm)
  }

  /** 치는 동안 (300 ms 모아서) */
  schedule(doc: vscode.TextDocument) {
    if (!isJbDoc(doc) || !cfg().get<boolean>('lintOnType', true)) return
    const key = doc.uri.toString()
    clearTimeout(this.timers.get(key))
    this.timers.set(key, setTimeout(() => this.lintDoc(doc), 300))
  }

  lintDoc(doc: vscode.TextDocument) {
    if (doc.languageId !== 'jawbreaker' || doc.isClosed) return
    const text = doc.getText()
    const project = doc.uri.scheme === 'file' ? projectOf(doc.uri.fsPath) : undefined
    const found: Finding[] = [...lint(text, { api: api() }), ...targetLint(text, target(), project ? jbxIds(project) : new Set())]
    if (project)
      for (const r of assetRefs(text)) {
        if (!r.path || r.path.startsWith('terra/')) continue // terra/<이름>.png = 엔진 내장 그림
        const base = r.path.startsWith('./') || r.path.startsWith('../') ? dirname(doc.uri.fsPath) : project
        if (!existsSync(join(base, r.path)))
          found.push({ line: r.line, rule: 'asset-missing', severity: 'error', message: t('assetMissing', r.kind === 'folder' ? t('folder') : t('file'), r.path) })
      }
    this.lintSet.set(doc.uri, found.map(f => diag(doc, f, 'JawBreaker')))
  }

  /** 엔진 검사 + 구조 (프로젝트 하나) */
  async checkProject(project: string, opts: { reveal?: boolean } = {}): Promise<void> {
    const prev = this.running.get(project)
    if (prev) await prev
    const p = this.run(project, opts)
    this.running.set(project, p)
    try {
      await p
    } finally {
      this.running.delete(project)
    }
  }

  private async run(project: string, opts: { reveal?: boolean }) {
    this.structure(project)
    const tl = await tool()
    const name = project.split(/[\\/]/).pop() ?? project
    if (!tl) {
      this.setStatus(`$(question) JB`, t('noChecker'))
      if (opts.reveal) {
        const pick = await vscode.window.showWarningMessage(t('noCheckerLong'), t('openSettings'))
        if (pick) void vscode.commands.executeCommand('workbench.action.openSettings', 'jawbreaker.checkerPath')
      }

      return
    }
    this.setStatus(`$(sync~spin) JB ${name}`, t('checking'))
    const argv = tl.kind === 'jdh' ? ['check', project] : ['--check', project]
    const out = await new Promise<{ code: number; text: string }>(res =>
      execFile(tl.bin, argv, { cwd: project, timeout: 60_000, maxBuffer: 4 << 20 }, (err, so, se) =>
        res({ code: err ? (typeof err.code === 'number' ? err.code : 1) : 0, text: `${so}\n${se}` }),
      ),
    )
    const errors = parseCheck(out.text)
    const ok = out.code === 0 && errors.length === 0
    // 파일마다 모음 (지난번 것은 지움)
    for (const [uri] of this.checkSet) if (projectOf(uri.fsPath) === project) this.checkSet.delete(uri)
    const byFile = new Map<string, vscode.Diagnostic[]>()
    for (const e of errors) {
      const file = join(project, e.file)
      const line = Math.max(e.line - 1, 0)
      const d = new vscode.Diagnostic(new vscode.Range(line, 0, line, 1000), e.message, vscode.DiagnosticSeverity.Error)
      d.source = t('engineCheck')
      const list = byFile.get(file) ?? []
      list.push(d)
      byFile.set(file, list)
    }
    for (const [file, list] of byFile) this.checkSet.set(vscode.Uri.file(file), list)
    const pass = out.text.split('\n').find(l => l.includes('검사 통과') || /check passed/i.test(l))?.trim()
    this.output.appendLine(`[${new Date().toLocaleTimeString()}] ${name}: ${ok ? (pass ?? '✔') : out.text.trim().split('\n').slice(-12).join('\n')}`)
    if (ok) this.setStatus(`$(check) JB ${name}`, pass ?? t('passed'))
    else this.setStatus(`$(error) JB ${errors.length || '?'}`, errors[0] ? `${errors[0].file}:${errors[0].line} ${errors[0].message}` : out.text.trim().slice(-200))
    if (!ok && !errors.length && opts.reveal) this.output.show(true)
  }

  structure(project: string) {
    for (const [uri] of this.structSet) if (projectOf(uri.fsPath) === project) this.structSet.delete(uri)
    if (!cfg().get<boolean>('structureHints', true)) return
    const open = new Map<string, string>()
    for (const d of vscode.workspace.textDocuments) if (d.languageId === 'jawbreaker' && d.uri.scheme === 'file') open.set(d.uri.fsPath, d.getText())
    const s = structureOf(project, open)
    const by = new Map<string, vscode.Diagnostic[]>()
    for (const f of structureFindings(s.files, s.main)) {
      const d = new vscode.Diagnostic(new vscode.Range(0, 0, 0, 1000), f.message, vscode.DiagnosticSeverity.Information)
      d.source = t('structure')
      d.code = f.rule
      const file = join(project, f.path)
      by.set(file, [...(by.get(file) ?? []), d])
    }
    for (const [file, list] of by) this.structSet.set(vscode.Uri.file(file), list)
  }

  private setStatus(text: string, tip: string) {
    const tg = target()
    this.status.text = tg === 'exe' ? text : `${text} · ${tg}`
    this.status.tooltip = tip
    this.status.show()
  }

  relevant(doc: vscode.TextDocument): string | undefined {
    return isJbDoc(doc) && doc.uri.scheme === 'file' ? projectOf(doc.uri.fsPath) : undefined
  }

  clearDoc(doc: vscode.TextDocument) {
    this.lintSet.delete(doc.uri)
  }

  static rel = relOf
}
