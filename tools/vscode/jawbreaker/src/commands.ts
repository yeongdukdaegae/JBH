// commands — 실행 · 검사 · 새 프로젝트 · 설명서 · 구조 · 대상 · 만들기
import { cpSync, existsSync, mkdirSync, readdirSync, readFileSync, statSync, writeFileSync } from 'node:fs'
import { join } from 'node:path'
import * as vscode from 'vscode'
import { Checker, target } from './check'
import { docsDir, hasJdh, table, templatesDir, tool } from './home'
import { t } from './i18n'
import { projectOf, structureOf } from './project'
import { outlineText, structureFindings } from './shared/structure'
import { TARGETS } from './shared/target'

/** 지금 편집기 · 작업 폴더에서 프로젝트 하나 (여럿이면 고름) */
async function currentProject(): Promise<string | undefined> {
  const ed = vscode.window.activeTextEditor
  const fromEd = ed?.document.uri.scheme === 'file' ? projectOf(ed.document.uri.fsPath) : undefined
  if (fromEd) return fromEd
  const found = await vscode.workspace.findFiles('**/*.jbs', '**/{build,node_modules,out}/**', 50)
  const dirs = [...new Set(found.map(u => projectOf(u.fsPath)).filter((p): p is string => !!p))]
  if (dirs.length <= 1) {
    if (!dirs.length) void vscode.window.showWarningMessage(t('noProject'))

    return dirs[0]
  }
  const pick = await vscode.window.showQuickPick(dirs.map(d => ({ label: d.split(/[\\/]/).pop() ?? d, description: vscode.workspace.asRelativePath(d), d })))

  return pick?.d
}

function terminal(name: string, cwd: string, cmd: string[]) {
  const quote = (s: string) => (/^[\w./:\\-]+$/.test(s) ? s : process.platform === 'win32' ? `"${s}"` : `'${s.replace(/'/g, `'\\''`)}'`)
  const term = vscode.window.terminals.find(x => x.name === name) ?? vscode.window.createTerminal({ name, cwd })
  term.show(true)
  term.sendText((process.platform === 'win32' ? '& ' : '') + cmd.map(quote).join(' '))
}

export function registerCommands(ctx: vscode.ExtensionContext, checker: Checker) {
  const reg = (id: string, fn: (...a: unknown[]) => unknown) => ctx.subscriptions.push(vscode.commands.registerCommand(id, fn))

  reg('jawbreaker.check', async () => {
    const p = await currentProject()
    if (!p) return
    await vscode.workspace.saveAll(false)
    await checker.checkProject(p, { reveal: true })
  })

  reg('jawbreaker.run', async () => {
    const p = await currentProject()
    if (!p) return
    await vscode.workspace.saveAll(false)
    const tl = await tool()
    if (!tl) return void vscode.window.showErrorMessage(t('noRunner'))
    terminal('JawBreaker', p, tl.kind === 'jdh' ? [tl.bin, 'run', p] : [tl.bin, p])
  })

  reg('jawbreaker.newProject', async () => {
    const kind = await vscode.window.showQuickPick(
      [
        { label: '2D', description: t('kind2d'), k: '2d' },
        { label: '3D', description: t('kind3d'), k: '3d' },
      ],
      { placeHolder: t('pickKind') },
    )
    if (!kind) return
    const name = await vscode.window.showInputBox({ prompt: t('projectName'), value: 'MyProject', validateInput: v => (/^[\p{L}\p{N}_-]+$/u.test(v) ? undefined : t('badName')) })
    if (!name) return
    const base = vscode.workspace.workspaceFolders?.[0]?.uri
    const where = await vscode.window.showOpenDialog({ canSelectFolders: true, canSelectFiles: false, defaultUri: base, openLabel: t('pickFolder') })
    if (!where?.[0]) return
    const dir = join(where[0].fsPath, name)
    if (existsSync(dir)) return void vscode.window.showErrorMessage(t('exists', dir))
    const tpl = templatesDir()
    if (!tpl || !existsSync(join(tpl, kind.k))) return void vscode.window.showErrorMessage(t('noTemplates'))
    cpSync(join(tpl, kind.k), dir, { recursive: true })
    const fill = (d: string) => {
      for (const n of readdirSync(d)) {
        const p = join(d, n)
        if (statSync(p).isDirectory()) fill(p)
        else writeFileSync(p, readFileSync(p, 'utf8').replaceAll('{{NAME}}', name))
      }
    }
    fill(dir)
    for (const sub of kind.k === '3d' ? ['images', 'sounds', 'fonts', 'models'] : ['images', 'sounds', 'fonts']) mkdirSync(join(dir, 'assets', sub), { recursive: true })
    const main = join(dir, 'codes/main.jb')
    if (existsSync(main)) await vscode.window.showTextDocument(vscode.Uri.file(main))
    void vscode.window.showInformationMessage(t('created', dir))
    void checker.checkProject(dir)
  })

  reg('jawbreaker.openDocs', async (lib?: unknown) => {
    const dir = docsDir()
    if (!dir) return void vscode.window.showErrorMessage(t('noDocs'))
    let name = typeof lib === 'string' ? lib : undefined
    if (!name) {
      const libs = readdirSync(dir)
        .filter(n => n.endsWith('.jbl'))
        .map(n => n.replace(/\.jbl$/, ''))
      const pick = await vscode.window.showQuickPick(
        libs.map(l => ({ label: l, description: table().libs.get(l)?.length ? `${table().libs.get(l)?.length}` : '' })),
        { placeHolder: t('pickLib') },
      )
      name = pick?.label
    }
    if (!name) return
    const doc = await vscode.workspace.openTextDocument(vscode.Uri.file(join(dir, `${name}.jbl`)))
    await vscode.window.showTextDocument(doc, { preview: true })
  })

  reg('jawbreaker.outline', async () => {
    const p = await currentProject()
    if (!p) return
    const s = structureOf(p)
    const hints = structureFindings(s.files, s.main)
    const text = [`# ${p.split(/[\\/]/).pop()} — ${t('outlineTitle')} (main = ${s.main})`, '', outlineText(s.files, s.main), '', hints.length ? `${t('hints')}:` : t('noHints'), ...hints.map(h => `  ⚠ ${h.path} [${h.rule}] ${h.message}`)].join('\n')
    const doc = await vscode.workspace.openTextDocument({ content: text, language: 'markdown' })
    await vscode.window.showTextDocument(doc, { preview: true })
  })

  reg('jawbreaker.setTarget', async () => {
    const pick = await vscode.window.showQuickPick(
      TARGETS.map(x => ({ label: x, picked: x === target() })),
      { placeHolder: t('pickTarget') },
    )
    if (!pick) return
    await vscode.workspace.getConfiguration('jawbreaker').update('target', pick.label, vscode.ConfigurationTarget.Workspace)
    void vscode.window.showInformationMessage(t('targetSet', pick.label))
  })

  reg('jawbreaker.build', async () => {
    const p = await currentProject()
    if (!p) return
    const jdh = await hasJdh()
    if (!jdh) return void vscode.window.showErrorMessage(t('noJdh'))
    const pick = await vscode.window.showQuickPick(['exe', 'html', 'apk'], { placeHolder: t('pickBuild') })
    if (!pick) return
    await vscode.workspace.saveAll(false)
    terminal('JawBreaker build', p, [jdh, 'build', pick, p])
  })
}
