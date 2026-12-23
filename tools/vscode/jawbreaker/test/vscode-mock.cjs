// 시험용 가짜 vscode 모듈 — 확장이 쓰는 만큼만 (VS Code 를 띄우지 않고 activate · 제공자들을 돌려 봄)
const { readFileSync } = require('node:fs')
const enumProxy = () => new Proxy({}, { get: (_, k) => String(k) })
class Position { constructor(line, character) { this.line = line; this.character = character } }
class Range { constructor(a, b, c, d) { this.start = new Position(a, b); this.end = new Position(c, d) } }
class Uri { constructor(fsPath) { this.fsPath = fsPath; this.scheme = 'file' } static file(p) { return new Uri(p) } with(x) { return Object.assign(new Uri(this.fsPath), x) } toString() { return 'file://' + this.fsPath } }
class MarkdownString { constructor(v = '') { this.value = v } appendCodeblock(c) { this.value += '\n```\n' + c + '\n```\n'; return this } appendMarkdown(m) { this.value += m; return this } }
class SnippetString { constructor(v) { this.value = v } }
class CompletionItem { constructor(label, kind) { this.label = label; this.kind = kind } }
class Hover { constructor(contents, range) { this.contents = contents; this.range = range } }
class Location { constructor(uri, pos) { this.uri = uri; this.range = pos } }
class DocumentSymbol { constructor(name, detail, kind) { this.name = name; this.detail = detail; this.kind = kind } }
class DocumentLink { constructor(range, target) { this.range = range; this.target = target } }
class Diagnostic { constructor(range, message, severity) { this.range = range; this.message = message; this.severity = severity } }
const providers = {}, commands = {}, collections = {}
const reg = k => (sel, p) => { providers[k] = p; return { dispose() {} } }
const config = {}
function doc(path, languageId = 'jawbreaker', text) {
  text ??= readFileSync(path, 'utf8')
  const lines = text.split('\n')
  return {
    uri: Uri.file(path), languageId, isClosed: false, lineCount: lines.length,
    getText: r => (r ? (lines[r.start.line] ?? '').slice(r.start.character, r.end.character) : text),
    lineAt: i => ({ text: lines[i] ?? '', range: new Range(i, 0, i, (lines[i] ?? '').length) }),
    getWordRangeAtPosition(pos, re) {
      const l = lines[pos.line] ?? ''
      for (const m of l.matchAll(new RegExp(re.source, 'g'))) if (m.index <= pos.character && pos.character <= m.index + m[0].length) return new Range(pos.line, m.index, pos.line, m.index + m[0].length)
    },
    getTextOf(r) { return (lines[r.start.line] ?? '').slice(r.start.character, r.end.character) },
  }
}
const vscode = {
  Position, Range, Uri, MarkdownString, SnippetString, CompletionItem, Hover, Location, DocumentSymbol, DocumentLink, Diagnostic,
  CompletionItemKind: enumProxy(), SymbolKind: enumProxy(), DiagnosticSeverity: { Error: 0, Warning: 1, Information: 2 }, StatusBarAlignment: { Left: 1 }, ConfigurationTarget: { Workspace: 2 },
  env: { language: 'ko' },
  languages: {
    registerCompletionItemProvider: reg('completion'), registerHoverProvider: reg('hover'), registerDocumentSymbolProvider: reg('symbols'), registerDocumentLinkProvider: reg('links'), registerDefinitionProvider: reg('definition'),
    createDiagnosticCollection(name) { const m = new Map(); const c = { set: (u, d) => m.set(u.fsPath, d), delete: u => m.delete(u.fsPath), dispose() {}, [Symbol.iterator]: function* () { for (const k of m.keys()) yield [Uri.file(k)] }, map: m }; collections[name] = c; return c },
  },
  window: { createStatusBarItem: () => ({ show() {}, dispose() {} }), createOutputChannel: () => ({ appendLine() {}, show() {}, dispose() {} }), activeTextEditor: undefined, terminals: [] },
  workspace: {
    workspaceFolders: [], textDocuments: [],
    getConfiguration: () => ({ get: (k, d) => (k in config ? config[k] : d) }),
    onDidOpenTextDocument: () => ({ dispose() {} }), onDidChangeTextDocument: () => ({ dispose() {} }), onDidCloseTextDocument: () => ({ dispose() {} }), onDidSaveTextDocument: () => ({ dispose() {} }), onDidChangeConfiguration: () => ({ dispose() {} }),
    findFiles: async () => [],
  },
  commands: { registerCommand: (id, fn) => { commands[id] = fn; return { dispose() {} } }, executeCommand: async () => {} },
}
module.exports = { vscode, providers, commands, collections, config, doc, Position }
