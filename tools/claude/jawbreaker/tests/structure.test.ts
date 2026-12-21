import { describe, expect, test } from 'claude-code/testing'
import { analyzeFile, mainOf, outlineText, reachable, resolveTarget, structureFindings } from '../hooks/structure'

const proj = (files: Record<string, string>) => Object.entries(files).map(([p, t]) => analyzeFile(p, t))
const rules = (files: Record<string, string>, main = 'main.jb') => structureFindings(proj(files), main).map(f => `${f.path}:${f.rule}`)

const MAIN = 'Use jawbreaker call jaw;\n// main.jb — 시작점\nrun{\n  jaw.setup("objects/pad.jb");\n}\n'

describe('연결', () => {
  test('setup · sendto · extends · Use 한 Lib', () => {
    const f = analyzeFile(
      'scenes/menu.jb',
      'Use rules call rl;\nrun{ jaw.setup("../objects/a.jb"); jaw.sendto("scenes/game.jb"); jaw.extends("./base.jb"); deBug("x.jb") save as ("d"); }\n',
    )
    expect(f.setups).toEqual(['objects/a.jb', 'x.jb'])
    expect(f.sendtos).toEqual(['scenes/game.jb'])
    expect(f.extendsOf).toEqual(['scenes/base.jb'])
    expect(f.uses).toEqual(['rules'])
  })
  test('주석 안의 경로는 연결이 아님 (// 와 /* */)', () => {
    const f = analyzeFile('a.jb', '// server.jb 가 jaw.setup("monitor.jb"); 로 띄움\n/* jaw.setup("x.jb"); */\nrun{ print("jaw.setup(\\"y.jb\\")"); }\n')
    expect(f.setups).toEqual([])
  })
  test('resolveTarget', () => {
    expect(resolveTarget('a/b/c.jb', '../d.jb')).toBe('a/d.jb')
    expect(resolveTarget('a/b/c.jb', 'd/e.jb')).toBe('d/e.jb')
    expect(resolveTarget('c.jb', './e.jb')).toBe('e.jb')
  })
  test('맨 위 주석 · public · func · 오브젝트', () => {
    const f = analyzeFile(
      'objects/ball.jb',
      '// ball.jb — 공\nvar public int call score;\nfunc drop(){ }\nrun{ dis.setObjCyl([0, 0], "ball", 20, "#fff"); }\n',
    )
    expect(f.summary).toBe('ball.jb — 공')
    expect(f.publics).toEqual(['score'])
    expect(f.funcs).toEqual(['drop'])
    expect(f.objects).toEqual(['ball'])
  })
  test('mainOf', () => {
    expect(mainOf('jbs 1\nname = A\nmain = scenes/start.jb\n')).toBe('scenes/start.jb')
    expect(mainOf('jbs 1\n')).toBe('main.jb')
  })
})

describe('검사기가 말하지 않는 구조 문제', () => {
  test('아무도 돌리지 않는 파일', () => {
    expect(rules({ 'main.jb': MAIN, 'objects/pad.jb': 'run{ }\n', 'objects/lost.jb': 'run{ }\n' })).toEqual(['objects/lost.jb:orphan'])
  })
  test('귀속된 파일 · Lib 은 엔진이 스스로 읽음', () => {
    const files = {
      'main.jb': MAIN,
      'objects/pad.jb': 'Use rules call rl;\nrun{ }\n',
      'objects/slime.jb': 'run{ jaw.extends("objects/enemy.jb"); dis.BelongObj("slime"); }\n',
      'objects/enemy.jb': 'run{ }\n',
      'lib/rules.jbl': 'Lib id rules;\nfunc f(){ }\n',
    }
    expect(rules(files)).toEqual([])
    expect([...reachable(proj(files), 'main.jb')].sort()).toEqual(['lib/rules.jbl', 'main.jb', 'objects/enemy.jb', 'objects/pad.jb', 'objects/slime.jb'])
  })
  test('Lib id 없는 .jbl', () => expect(rules({ 'main.jb': MAIN, 'objects/pad.jb': '', 'lib/x.jbl': 'func f(){ }\n' })).toEqual(['lib/x.jbl:lib-id']))
})

describe('나누기 조언 (파일마다 하나)', () => {
  const body = (n: number) => Array.from({ length: n }, (_, i) => `    print(${i});`).join('\n')
  test('혼자 다 하는 main', () => expect(rules({ 'main.jb': `run{\n${body(90)}\n}\n` })).toEqual(['main.jb:main-does-all']))
  test('setup 하는 main 은 커도 main-does-all 아님 · 대신 큰 파일', () =>
    expect(rules({ 'main.jb': `run{\n  jaw.setup("a.jb");\n${body(210)}\n}\n`, 'a.jb': '' })).toEqual(['main.jb:big-file']))
  test('작게 나눈 프로젝트는 조언 없음', () => expect(rules({ 'main.jb': MAIN, 'objects/pad.jb': `run{\n${body(40)}\n}\n` })).toEqual([]))
})

test('구조도', () => {
  const text = outlineText(proj({ 'main.jb': MAIN, 'objects/pad.jb': '// pad.jb — 판\nrun{ }\n', 'old.jb': 'run{ }\n' }), 'main.jb')
  expect(text.split('\n')[0]).toContain('main.jb')
  expect(text).toContain('setup → objects/pad.jb')
  expect(text).toContain('pad.jb — 판')
  expect(text).toContain('old.jb  (1 줄 · ⚠ 아무도 안 돌림)')
})

describe('기본 폴더 꼴 (assets/ · codes/ · 맨 위 lib/)', () => {
  const CMAIN = 'Use rules call rl;\nrun{\n  jaw.setup("codes/objects/pad.jb");\n}\n'
  test('codes/ 꼴은 조언 없음', () =>
    expect(rules({ 'codes/main.jb': CMAIN, 'codes/objects/pad.jb': 'run{ }\n', 'lib/rules.jbl': 'Lib id rules;\n' }, 'codes/main.jb')).toEqual([]))
  test('codes/ 아래 .jbl 은 엔진이 못 찾음', () =>
    expect(rules({ 'codes/main.jb': 'run{ }\n', 'codes/lib/x.jbl': 'Lib id x;\n' }, 'codes/main.jb')).toEqual(['codes/lib/x.jbl:lib-place']))
  test('codes/ 꼴인데 밖에 둔 .jb', () =>
    expect(rules({ 'codes/main.jb': 'run{\n  jaw.setup("enemy.jb");\n}\n', 'enemy.jb': 'run{ }\n' }, 'codes/main.jb')).toEqual(['enemy.jb:codes-place']))
  test('codes/ 가 없는 옛 꼴은 그대로 둠', () => expect(rules({ 'main.jb': 'run{ }\n' })).toEqual([]))
})
