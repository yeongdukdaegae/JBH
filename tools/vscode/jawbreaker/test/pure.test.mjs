// 순수 모듈 시험 — VS Code 없이 (node --test) · 진짜 명령어 표 · 설명서로
import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import { createRequire } from 'node:module'
import { test } from 'node:test'

const require = createRequire(import.meta.url)
const { parseTable, find, signature } = require('../out/table.js')
const { contextAt } = require('../out/context.js')
const { excerpt, docLangOf } = require('../out/docs.js')
const data = new URL('../data/', import.meta.url)
const tb = parseTable(readFileSync(new URL('ac-ko.txt', data), 'utf8'), readFileSync(new URL('abbr.json', data), 'utf8'))

test('명령어 표: 두 번씩 든 줄을 하나로 · 라이브러리 · 문장 틀', () => {
  const dis = tb.libs.get('DisPlayer')
  assert.ok(dis.length > 20)
  assert.equal(dis.filter(e => e.name === 'setDisplay').length, 1)
  assert.ok(tb.libNames.includes('colliders'))
  assert.ok(tb.snippets.some(e => e.name === 'loop for' && e.insert.includes('\n')))
})

test('준말은 본래 명령어를 가리킴', () => {
  const s = find(tb, 'DisPlayer', 'setD')
  assert.equal(s.shortOf, 'setDisplay')
  assert.match(s.insert, /^setD/)
})

test('한 줄 꼴', () => {
  assert.match(signature(find(tb, 'DisPlayer', 'setDisplay'), 'dis'), /^dis\.setDisplay\(/)
  assert.match(signature(find(tb, 'jawbreaker', 'nowYear'), 'jaw'), /^jaw\.nowYear: int$/)
})

test('커서 자리', () => {
  assert.deepEqual(contextAt([], '    dis.set'), { kind: 'member', alias: 'dis', prefix: 'set' })
  assert.deepEqual(contextAt([], '    x = obj.'), { kind: 'obj', prefix: '' })
  assert.deepEqual(contextAt([], '    obj.ball.Xp'), { kind: 'objProp', id: 'ball', prefix: 'Xp' })
  assert.deepEqual(contextAt([], 'Use Dis'), { kind: 'use', prefix: 'Dis' })
  assert.equal(contextAt([], '    print("dis.').kind, 'none') // 문자열 안
  assert.equal(contextAt([], '    // dis.').kind, 'none') // 줄 주석
  assert.equal(contextAt(['/* 설명', '   계속'], '   dis.').kind, 'none') // 블록 주석 안
  assert.equal(contextAt(['/* 끝 */'], 'dis.s').kind, 'member') // 블록 주석 뒤
  assert.equal(contextAt([], '    x = 1.').kind, 'none') // 숫자
  assert.deepEqual(contextAt([], 'va'), { kind: 'top', prefix: 'va', topLevel: true })
  assert.deepEqual(contextAt(['run{'], '    lo'), { kind: 'top', prefix: 'lo', topLevel: false })
})

test('설명서 대목', () => {
  const doc = readFileSync(new URL('docs/ko/DisPlayer.jbl', data), 'utf8')
  const ex = excerpt(doc, 'setDisplay')
  assert.ok(ex)
  assert.match(ex.text.split('\n')[0], /dis\.setDisplay\(\);/)
  assert.ok(ex.text.split('\n').length > 1)
  assert.equal(excerpt(doc, 'noSuchCommandAnywhere'), undefined)
})

test('설명서 언어', () => {
  assert.equal(docLangOf('ko'), 'ko')
  assert.equal(docLangOf('zh-tw'), 'zh-TW')
  assert.equal(docLangOf('zh-cn'), 'zh-CN')
  assert.equal(docLangOf('fr'), 'en')
})
