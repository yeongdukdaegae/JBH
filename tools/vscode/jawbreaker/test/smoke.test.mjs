// 확장을 가짜 vscode 로 켜서 제공자 · 진단을 진짜 프로젝트 (JawBreaker 저장소의 뼈대 · 예제) 에 돌려 봄
import assert from 'node:assert/strict'
import { cpSync, mkdtempSync, writeFileSync, mkdirSync } from 'node:fs'
import { createRequire } from 'node:module'
import { tmpdir } from 'node:os'
import { join, resolve } from 'node:path'
import { test } from 'node:test'
import { fileURLToPath } from 'node:url'

const require = createRequire(import.meta.url)
const Module = require('node:module')
const mock = require('./vscode-mock.cjs')
const load = Module._load
Module._load = function (req, ...rest) { return req === 'vscode' ? mock.vscode : load.call(this, req, ...rest) }

const ext = resolve(fileURLToPath(import.meta.url), '../..')
const { activate } = require('../out/extension.js')
activate({ extensionPath: ext, subscriptions: [] })
const { providers, commands, collections, doc, Position } = mock

// 확장의 뼈대 (2d) 로 프로젝트 하나
const proj = join(mkdtempSync(join(tmpdir(), 'jbvsc-')), 'Demo')
cpSync(join(ext, 'data/templates/2d'), proj, { recursive: true })
mkdirSync(join(proj, 'assets/images'), { recursive: true })
const ballPath = join(proj, 'codes/objects/ball.jb')
const ball = doc(ballPath)
const at = (d, needle, extra = 0) => { const lines = d.getText().split('\n'); const i = lines.findIndex(l => l.includes(needle)); return new Position(i, lines[i].indexOf(needle) + needle.length + extra) }
const labels = list => list.map(c => (typeof c.label === 'string' ? c.label : c.label.label))

test('명령이 다 등록됨', () => {
  for (const id of ['run', 'check', 'newProject', 'openDocs', 'outline', 'setTarget', 'build']) assert.equal(typeof commands[`jawbreaker.${id}`], 'function', id)
})

test('자동완성: 별칭. → 라이브러리 명령어 (스니펫) · 프로젝트의 .jbl 함수 · obj. · obj.id.', () => {
  const text = ball.getText().replace('dis.waitF(1);', 'dis.')
  const d = doc(ballPath, 'jawbreaker', text)
  const dis = providers.completion.provideCompletionItems(d, at(d, '        dis.'))
  assert.ok(labels(dis).includes('setObject') && labels(dis).includes('waitF'))
  assert.ok(dis.find(c => labels([c])[0] === 'waitF').insertText)
  const d2 = doc(ballPath, 'jawbreaker', text.replace('        dis.', '        rl.'))
  assert.deepEqual(labels(providers.completion.provideCompletionItems(d2, at(d2, '        rl.'))).sort(), ['caught', 'clampX'])
  const d3 = doc(ballPath, 'jawbreaker', text.replace('        dis.', '        obj.'))
  const ids = labels(providers.completion.provideCompletionItems(d3, at(d3, '        obj.')))
  assert.ok(ids.includes('ball') && ids.includes('pad') && ids.includes('score'), ids.join(','))
  const d4 = doc(ballPath, 'jawbreaker', text.replace('        dis.', '        obj.ball.'))
  assert.ok(labels(providers.completion.provideCompletionItems(d4, at(d4, '        obj.ball.'))).includes('Xpos'))
})

test('자동완성: Use 뒤 → 라이브러리 이름 + 프로젝트의 Lib id', () => {
  const d = doc(ballPath, 'jawbreaker', 'Use \n' + ball.getText())
  const list = labels(providers.completion.provideCompletionItems(d, new Position(0, 4)))
  assert.ok(list.includes('DisPlayer') && list.includes('rules'))
})

test('설명 (hover): 명령어 꼴 · 설명 · 설명서 대목', () => {
  const h = providers.hover.provideHover(ball, at(ball, 'dis.setObjCyl', -2))
  assert.match(h.contents.value, /dis\.setObjCyl\(/)
  assert.match(h.contents.value, /DisPlayer\.jbl:\d+/)
  const own = providers.hover.provideHover(ball, at(ball, 'rl.caught', -2))
  assert.match(own.contents.value, /func bit caught/)
})

test('개요 · 링크 · 정의로 이동', () => {
  const syms = providers.symbols.provideDocumentSymbols(ball).map(s => `${s.kind}:${s.name}`)
  for (const s of ['Module:DisPlayer', 'Function:drop', 'Variable:score', 'Event:run', 'Object:ball']) assert.ok(syms.includes(s), `${s} in ${syms}`)
  const main = doc(join(proj, 'codes/main.jb'))
  const links = providers.links.provideDocumentLinks(main).map(l => l.target.fsPath.slice(proj.length + 1))
  assert.deepEqual(links, ['codes/objects/pad.jb', 'codes/objects/ball.jb', 'codes/ui/hud.jb'])
  const def = providers.definition.provideDefinition(ball, at(ball, 'rl.caught', -2))
  assert.match(def.uri.fsPath, /lib[\\/]rules\.jbl$/)
  const useDef = providers.definition.provideDefinition(ball, at(ball, 'Use rules', -2))
  assert.match(useDef.uri.fsPath, /lib[\\/]rules\.jbl$/)
})

test('치는 동안 린트: 다른 언어 문법 · 없는 명령어 · 없는 그림 (깨끗한 파일은 0)', async () => {
  const p = join(proj, 'codes/ui/bad.jb')
  const bad = 'Use jawbreaker call jaw;\nUse DisPlayer call dis;\nUse Magellan call mag;\nrun{\n  mag.importFile("assets/images/none.png") save as ("n");\n  int k = 0;\n  k++;\n  dis.setDisplai();\n}\n'
  writeFileSync(p, bad)
  const { Checker } = require('../out/check.js')
  const c = new Checker()
  c.lintDoc(doc(p, 'jawbreaker', bad))
  const found = collections['jawbreaker-lint'].map.get(p).map(d => d.code).sort()
  assert.deepEqual(found, ['asset-missing', 'incdec', 'unknown-command'])
  c.lintDoc(ball)
  assert.equal(collections['jawbreaker-lint'].map.get(ballPath).length, 0)
})

test('저장할 때 엔진 검사: 오류를 그 파일 · 줄에 (진짜 검사기 · 있을 때만)', async t => {
  const bin = resolve(ext, '../../../runtime/jawbreaker')
  const { existsSync, readFileSync } = await import('node:fs')
  if (!existsSync(bin)) return t.skip('runtime/jawbreaker 없음 (make -C runtime)')
  mock.config.checkerPath = bin
  require('../out/home.js').resetCaches()
  const { Checker } = require('../out/check.js')
  const c = new Checker()
  await c.checkProject(proj)
  const clean = [...collections['jawbreaker-check'].map.values()].flat()
  assert.equal(clean.length, 0, clean.map(d => d.message).join(' · '))
  const hud = join(proj, 'codes/ui/hud.jb')
  writeFileSync(hud, readFileSync(hud, 'utf8').replace('shown = score;', 'shown = score;\n        k++;'))
  await c.checkProject(proj)
  const errs = collections['jawbreaker-check'].map.get(hud)
  assert.ok(errs && errs.length >= 1, 'hud.jb 에 오류')
  assert.equal(errs[0].range.start.line, 9)
  delete mock.config.checkerPath
})
