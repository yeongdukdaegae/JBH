// language — 자동완성 · 설명 (hover) · 개요 (outline) · 경로 링크 · 정의로 이동
import { existsSync, readFileSync } from 'node:fs'
import { join } from 'node:path'
import * as vscode from 'vscode'
import { contextAt, OBJ_PROPS, TYPES } from './context'
import { excerpt } from './docs'
import { docsDir, table } from './home'
import { t } from './i18n'
import { files, libFiles, projectOf, structureOf } from './project'
import { noComment, stripBlockComments, useLines } from './shared/lint'
import { resolveTarget } from './shared/structure'
import { find, plainDesc, signature, type Entry } from './table'

const SEL: vscode.DocumentSelector = { language: 'jawbreaker' }

/** 이 글의 Use 줄 → 별칭 → 라이브러리 (jaw · dis …) */
function aliases(text: string): Map<string, string> {
  const m = new Map<string, string>()
  for (const u of useLines(text.split('\n'))) m.set(u.alias, u.lib)

  return m
}

const KIND: Record<Entry['kind'], vscode.CompletionItemKind> = {
  func: vscode.CompletionItemKind.Method,
  builtin: vscode.CompletionItemKind.Function,
  var: vscode.CompletionItemKind.Property,
  keyword: vscode.CompletionItemKind.Keyword,
  lib: vscode.CompletionItemKind.Module,
  snippet: vscode.CompletionItemKind.Snippet,
}

function item(e: Entry, alias = ''): vscode.CompletionItem {
  const it = new vscode.CompletionItem({ label: e.name, description: e.shortOf ? t('shortOf', e.shortOf) : e.params || undefined }, KIND[e.kind])
  it.detail = signature(e, alias)
  it.documentation = new vscode.MarkdownString(plainDesc(e))
  if (e.insert && e.insert !== e.name) it.insertText = new vscode.SnippetString(e.insert)
  if (e.shortOf) it.sortText = `~${e.name}` // 준말은 본래 이름 뒤에

  return it
}

/** 프로젝트의 .jbl 라이브러리 (Lib id) → 그 파일의 func 들 */
function projectLib(doc: vscode.TextDocument, lib: string): { file: string; funcs: { name: string; line: number; sig: string }[] } | undefined {
  const project = projectOf(doc.uri.fsPath)
  const file = project ? libFiles(project).get(lib) : undefined
  if (!file) return undefined
  const funcs: { name: string; line: number; sig: string }[] = []
  readFileSync(file, 'utf8')
    .split('\n')
    .forEach((l, i) => {
      const m = /^\s*func\s+(?:[\w[\], ]+\s+)?([A-Za-z_]\w*)\s*(\([^)]*\))/.exec(l)
      if (m?.[1]) funcs.push({ name: m[1], line: i, sig: l.trim().replace(/\{.*$/, '').trim() })
    })

  return { file, funcs }
}

const completion: vscode.CompletionItemProvider = {
  provideCompletionItems(doc, pos) {
    const tb = table()
    const lines: string[] = []
    for (let i = Math.max(0, pos.line - 400); i < pos.line; i++) lines.push(doc.lineAt(i).text)
    const ctx = contextAt(lines, doc.lineAt(pos.line).text.slice(0, pos.character))
    const text = doc.getText()
    switch (ctx.kind) {
      case 'none':
        return []
      case 'member': {
        const lib = aliases(text).get(ctx.alias)
        if (!lib) return []
        const list = tb.libs.get(lib)
        if (list) return list.filter(e => e.kind !== 'keyword').map(e => item(e, ctx.alias))
        const own = projectLib(doc, lib)

        return (own?.funcs ?? []).map(f => {
          const it = new vscode.CompletionItem(f.name, vscode.CompletionItemKind.Function)
          it.detail = f.sig
          it.insertText = new vscode.SnippetString(`${f.name}($0)`)

          return it
        })
      }
      case 'obj': {
        const project = projectOf(doc.uri.fsPath)
        const ids = new Set<string>()
        if (project) for (const f of structureOf(project, new Map([[doc.uri.fsPath, text]])).files) for (const o of f.objects) ids.add(o)

        return [...ids].map(id => {
          const it = new vscode.CompletionItem(id, vscode.CompletionItemKind.Variable)
          it.detail = t('objectId')

          return it
        })
      }
      case 'objProp':
        return OBJ_PROPS.map(([n, ty]) => {
          const it = new vscode.CompletionItem({ label: n, description: ty }, vscode.CompletionItemKind.Property)
          it.detail = `${t('objectValue')} · ${ty}`

          return it
        })
      case 'use': {
        const project = projectOf(doc.uri.fsPath)
        const own = project ? [...libFiles(project).keys()] : []

        return [...tb.libNames, ...own].map(n => {
          const it = new vscode.CompletionItem(n, vscode.CompletionItemKind.Module)
          const short = n.length > 4 ? n.replace(/[a-z]/g, '').toLowerCase() || n.slice(0, 3).toLowerCase() : n.toLowerCase()
          it.insertText = new vscode.SnippetString(`${n} call \${1:${short.length >= 2 ? short : n.slice(0, 3).toLowerCase()}};`)

          return it
        })
      }
      case 'top': {
        const out: vscode.CompletionItem[] = tb.snippets.map(e => {
          const it = item(e)
          it.kind = vscode.CompletionItemKind.Snippet

          return it
        })
        for (const ty of TYPES) out.push(new vscode.CompletionItem(ty, vscode.CompletionItemKind.TypeParameter))
        for (const [a, lib] of aliases(text)) {
          const it = new vscode.CompletionItem({ label: a, description: lib }, vscode.CompletionItemKind.Module)
          it.command = { command: 'editor.action.triggerSuggest', title: '' }
          it.insertText = `${a}.`
          out.push(it)
        }
        for (const k of ctx.topLevel ? ['Use', 'var', 'func', 'run', 'Lib'] : ['obj', 'true', 'false', 'not', 'save as']) out.push(new vscode.CompletionItem(k, vscode.CompletionItemKind.Keyword))
        // 이 파일의 함수
        text.split('\n').forEach(l => {
          const m = /^\s*func\s+(?:[\w[\], ]+\s+)?([A-Za-z_]\w*)\s*\(/.exec(l)
          if (m?.[1]) out.push(new vscode.CompletionItem(m[1], vscode.CompletionItemKind.Function))
        })

        return out
      }
    }
  },
}

/** 커서 아래 「별칭.이름」 */
function wordAt(doc: vscode.TextDocument, pos: vscode.Position): { alias?: string; name: string; range: vscode.Range } | undefined {
  const range = doc.getWordRangeAtPosition(pos, /[A-Za-z_]\w*/)
  if (!range) return undefined
  const name = doc.getText(range)
  const before = doc.lineAt(pos.line).text.slice(0, range.start.character)
  const m = /([A-Za-z_]\w*)\.$/.exec(before)

  return { alias: m?.[1], name, range }
}

let DOCS = new Map<string, string>()
function docText(lib: string): { path: string; text: string } | undefined {
  const dir = docsDir()
  if (!dir) return undefined
  const path = join(dir, `${lib}.jbl`)
  if (!existsSync(path)) return undefined
  let text = DOCS.get(path)
  if (text === undefined) DOCS.set(path, (text = readFileSync(path, 'utf8')))

  return { path, text }
}
export const resetDocs = () => (DOCS = new Map())

const hover: vscode.HoverProvider = {
  provideHover(doc, pos) {
    const w = wordAt(doc, pos)
    if (!w) return undefined
    const text = doc.getText()
    if (w.alias === 'obj') return undefined
    const lib = w.alias ? aliases(text).get(w.alias) : undefined
    const tb = table()
    if (lib) {
      const e = find(tb, lib, w.name)
      if (!e) {
        const own = projectLib(doc, lib)?.funcs.find(f => f.name === w.name)

        return own ? new vscode.Hover(new vscode.MarkdownString().appendCodeblock(own.sig, 'jawbreaker'), w.range) : undefined
      }
      const md = new vscode.MarkdownString()
      md.appendCodeblock(signature(e, w.alias), 'jawbreaker')
      md.appendMarkdown(plainDesc(e) + (e.shortOf ? ` _(${t('shortOf', e.shortOf)})_` : ''))
      const d = docText(lib)
      const ex = d && excerpt(d.text, e.shortOf ?? e.name)
      if (d && ex) {
        md.appendCodeblock(ex.text, 'jawbreaker')
        md.appendMarkdown(`[${t('docsAt')}: ${lib}.jbl:${ex.line}](${vscode.Uri.file(d.path).with({ fragment: `L${ex.line}` })})`)
      }

      return new vscode.Hover(md, w.range)
    }
    // Use 줄의 라이브러리 이름 · 별칭
    const line = doc.lineAt(pos.line).text
    const um = /^\s*[Uu]se\s+([A-Za-z_]\w*)/.exec(line)
    const libName = um?.[1] === w.name ? w.name : aliases(text).get(w.name)
    if (libName) {
      const d = docText(libName)
      if (!d) return undefined
      const head = d.text.split('\n').slice(0, 3).map(l => l.replace(/^\/\/ ?/, '')).join('\n')

      return new vscode.Hover(new vscode.MarkdownString().appendCodeblock(head, 'jawbreaker').appendMarkdown(`[${t('docsAt')}: ${libName}.jbl](${vscode.Uri.file(d.path)})`), w.range)
    }

    return undefined
  },
}

const symbols: vscode.DocumentSymbolProvider = {
  provideDocumentSymbols(doc) {
    const out: vscode.DocumentSymbol[] = []
    const lines = stripBlockComments(doc.getText().split('\n'))
    const sym = (name: string, detail: string, kind: vscode.SymbolKind, i: number) => {
      const r = doc.lineAt(i).range
      out.push(new vscode.DocumentSymbol(name, detail, kind, r, r))
    }
    let runs = 0
    lines.forEach((raw, i) => {
      const l = raw.replace(/\/\/.*$/, '')
      let m: RegExpExecArray | null
      if ((m = /^\s*[Uu]se\s+([A-Za-z_]\w*)(?:\s+"[^"]*")?(?:\s+call\s+([A-Za-z_]\w*))?/.exec(l))) sym(m[1] as string, m[2] ? `→ ${m[2]}` : '', vscode.SymbolKind.Module, i)
      else if ((m = /^\s*Lib\s+id\s+([A-Za-z_]\w*)/.exec(l))) sym(m[1] as string, 'Lib', vscode.SymbolKind.Package, i)
      else if ((m = /^\s*func\s+(?:([\w[\], ]+?)\s+)?([A-Za-z_]\w*)\s*\(([^)]*)\)/.exec(l))) sym(m[2] as string, `(${m[3]})${m[1] ? ` → ${m[1]}` : ''}`, vscode.SymbolKind.Function, i)
      else if ((m = /^\s*var\s+public\s+([\w[\], ]+?)\s+call\s+([A-Za-z_]\w*)/.exec(l))) sym(m[2] as string, `public ${m[1]}`, vscode.SymbolKind.Variable, i)
      else if (/^\s*run\b/.test(l)) sym(`run${++runs > 1 ? ` ${runs}` : ''}`, '', vscode.SymbolKind.Event, i)
      for (const o of l.matchAll(/\.(?:set(?:Object|ObjCyl|Text|Cube|Sphere|Model|Poly\w*|Image\w*))\s*\([^;]*?"([A-Za-z_][\w-]*)"/g)) sym(o[1] as string, t('objectId'), vscode.SymbolKind.Object, i)
    })

    return out
  },
}

/** setup · sendto · extends · deBug · importFile · importFolder · Use "x.py" 의 경로 → 파일 링크 */
const links: vscode.DocumentLinkProvider = {
  provideDocumentLinks(doc) {
    const project = projectOf(doc.uri.fsPath)
    if (!project) return []
    const relFile = doc.uri.fsPath.slice(project.length + 1).split(/[\\/]/).join('/')
    const out: vscode.DocumentLink[] = []
    const re = /\b(?:setup|sendto|extends|deBug|setUpJaw|sendJaw|importFile|importFolder)\s*\(\s*"([^"]+)"|^\s*[Uu]se\s+\w+\s+"([^"]+)"/g
    const all: string[] = []
    for (let i = 0; i < doc.lineCount; i++) all.push(doc.lineAt(i).text)
    const live = stripBlockComments(all).map(noComment) // 주석 속 경로는 링크로 만들지 않음
    for (let i = 0; i < live.length; i++) {
      const l = live[i] ?? ''
      for (const m of l.matchAll(re)) {
        const p = (m[1] ?? m[2]) as string
        const target = join(project, resolveTarget(relFile, p))
        if (!existsSync(target)) continue
        const at = (m.index ?? 0) + m[0].indexOf(p)
        out.push(new vscode.DocumentLink(new vscode.Range(i, at, i, at + p.length), vscode.Uri.file(target)))
      }
    }

    return out
  },
}

/** Use X → lib/X.jbl · 별칭.f → 그 .jbl 의 func f · f( → 이 프로젝트의 func f */
const definition: vscode.DefinitionProvider = {
  provideDefinition(doc, pos) {
    const w = wordAt(doc, pos)
    const project = projectOf(doc.uri.fsPath)
    if (!w || !project) return undefined
    const text = doc.getText()
    const line = doc.lineAt(pos.line).text
    const um = /^\s*[Uu]se\s+([A-Za-z_]\w*)/.exec(line)
    const libs = libFiles(project)
    if (um?.[1] === w.name && libs.has(w.name)) return new vscode.Location(vscode.Uri.file(libs.get(w.name) as string), new vscode.Position(0, 0))
    if (w.alias) {
      const lib = aliases(text).get(w.alias)
      const own = lib ? projectLib(doc, lib) : undefined
      const f = own?.funcs.find(x => x.name === w.name)
      if (own && f) return new vscode.Location(vscode.Uri.file(own.file), new vscode.Position(f.line, 0))
      if (lib && !own) {
        const d = docText(lib)
        const ex = d && excerpt(d.text, w.name)
        if (d && ex) return new vscode.Location(vscode.Uri.file(d.path), new vscode.Position(ex.line - 1, 0))
      }

      return undefined
    }
    const re = new RegExp(`^\\s*func\\s+(?:[\\w[\\], ]+\\s+)?${w.name}\\s*\\(`)
    for (const f of [doc.uri.fsPath, ...files(project, /\.jbl?$/i).filter(p => p !== doc.uri.fsPath)]) {
      const lines = (f === doc.uri.fsPath ? text : readFileSync(f, 'utf8')).split('\n')
      const i = lines.findIndex(l => re.test(l))
      if (i >= 0) return new vscode.Location(vscode.Uri.file(f), new vscode.Position(i, 0))
    }

    return undefined
  },
}

export function registerLanguage(ctx: vscode.ExtensionContext) {
  ctx.subscriptions.push(
    vscode.languages.registerCompletionItemProvider(SEL, completion, '.', ' '),
    vscode.languages.registerHoverProvider(SEL, hover),
    vscode.languages.registerDocumentSymbolProvider(SEL, symbols),
    vscode.languages.registerDocumentLinkProvider(SEL, links),
    vscode.languages.registerDefinitionProvider(SEL, definition),
  )
}

