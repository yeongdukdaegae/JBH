// JawBreaker for VS Code — 시작점 (이어 붙이기만)
//   table.ts · context.ts · docs.ts   순수 (명령어 표 · 커서 자리 · 설명서 대목) — test/ 가 그대로 씀
//   home.ts      설명서 · 표 · 뼈대 · 검사기를 어디서 읽을지     project.ts  .jbs 프로젝트 · 파일 · 구조
//   check.ts     진단 (치는 동안 린트 · 저장할 때 엔진 검사 · 구조) · 상태 줄
//   language.ts  자동완성 · 설명 · 개요 · 경로 링크 · 정의로 이동    commands.ts  실행 · 검사 · 새 프로젝트 · 설명서 · 구조 · 대상 · 만들기
//   shared/      Claude Code 플러그인 (tools/claude/jawbreaker/hooks) 과 같은 린트 · 구조 · 대상 규칙 (scripts/sync.mjs 가 복사)
import * as vscode from 'vscode'
import { Checker, isJbDoc } from './check'
import { registerCommands } from './commands'
import { resetCaches, setExtensionRoot } from './home'
import { registerLanguage, resetDocs } from './language'

export function activate(ctx: vscode.ExtensionContext) {
  setExtensionRoot(ctx.extensionPath)
  const checker = new Checker()
  ctx.subscriptions.push(checker)
  registerLanguage(ctx)
  registerCommands(ctx, checker)

  const cfg = () => vscode.workspace.getConfiguration('jawbreaker')
  ctx.subscriptions.push(
    vscode.workspace.onDidOpenTextDocument(d => checker.schedule(d)),
    vscode.workspace.onDidChangeTextDocument(e => checker.schedule(e.document)),
    vscode.workspace.onDidCloseTextDocument(d => checker.clearDoc(d)),
    vscode.workspace.onDidSaveTextDocument(d => {
      const p = checker.relevant(d)
      if (p && cfg().get<boolean>('checkOnSave', true)) void checker.checkProject(p)
      else if (p) checker.structure(p)
    }),
    vscode.workspace.onDidChangeConfiguration(e => {
      if (!e.affectsConfiguration('jawbreaker')) return
      resetCaches()
      resetDocs()
      for (const d of vscode.workspace.textDocuments) checker.schedule(d)
    }),
  )
  for (const d of vscode.workspace.textDocuments) checker.schedule(d)
  void vscode.workspace.findFiles('**/*.jbs', '**/{build,node_modules}/**', 1).then(f => vscode.commands.executeCommand('setContext', 'jawbreaker.inProject', f.length > 0))
  const first = vscode.window.activeTextEditor?.document
  if (first && isJbDoc(first)) {
    const p = checker.relevant(first)
    if (p) void checker.checkProject(p)
  }
}

export function deactivate() {}
