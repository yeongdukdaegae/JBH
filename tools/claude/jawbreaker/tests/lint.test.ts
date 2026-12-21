import { describe, expect, test } from 'claude-code/testing'
import { keyCanon, lint, nearest, parseApi, parseCheck } from '../hooks/lint'

const rules = (src: string, api?: Map<string, Set<string>>) => lint(src, { api }).map(f => f.rule)
const inRun = (body: string) => `Use jawbreaker call jaw;\nrun{\n${body}\n}\n`

describe('문법 실수 (엔진 0.10.2 의 검사기도 잡지만, 고칠 방법을 붙임)', () => {
  const cases: [string, string][] = [
    ['while', 'while [k < 3]{ k = k + 1; }'],
    ['for-loop', 'for (k = 0; k < 3; k = k + 1){ print(k); }'],
    ['incdec', 'k++;'],
    ['return-paren', 'return k;'],
    ['break', 'loop{ break; }'],
    ['continue', 'loop [k < 3]{ continue; }'],
    ['let-const', 'let z = 3;'],
    ['type-name', 'var bool call z = true;'],
    ['console', 'console.log(k);'],
    ['sleep', 'sleep(10);'],
    ['to-string', 'print(str(k));'],
    ['not-in-bracket', 'if [not [on]]{ print(1); }'],
  ]
  for (const [rule, body] of cases) test(rule, () => expect(rules(inRun(body))).toContain(rule))

  test('import · function 은 파일 최상위에서', () => {
    expect(rules('import foo;\n')).toContain('import')
    expect(rules('function hit(){ }\n')).toContain('function')
  })
})

describe('검사기는 통과하지만 실행 때 틀리는 것', () => {
  test('f-string 은 끼워 넣기가 아님', () => expect(rules(inRun('print(f"점수 {score}");'))).toContain('fstring'))
  test('모르는 키 이름', () => {
    expect(rules(inRun('if [jaw.isKeyInput("Spacebarr")]{ }'))).toContain('key-name')
    expect(rules(inRun('if [jaw.isKeyInput("left arrow")]{ }'))).toContain('key-name')
  })
  test('하위 라이브러리만 Use', () => expect(rules('Use colliders call col;\nrun{ }\n')).toContain('use-parent'))
  test('2D 와 3D 를 한 파일에', () => expect(rules('Use DisPlayer call dis;\nUse obJector call oje;\nrun{ }\n')).toContain('mix-2d-3d'))
  test('화면 무한 반복에 기다림이 없음', () =>
    expect(rules('Use DisPlayer call dis;\nrun{\n  loop{ dis.setObject([0, 0], "b", [10, 10], "#fff"); }\n}\n')).toContain('loop-wait'))
})

describe('맞는 코드에는 아무것도 내지 않음', () => {
  test('0.10.2 문법 (짧은 선언 · if (…) · += · loop [for (n)] · double)', () => {
    const src = [
      'Use jawbreaker call jaw;',
      'Use DisPlayer call dis;',
      'Use colliders call col;',
      'int fails = 0;',
      'double ratio = 0.25;',
      'func int add(int a, int b){ return(a + b); }',
      'run{',
      '  dis.setDisplay(); dis.setupObject();',
      '  if (fails == 0) { fails += 1; }',
      '  loop [for (3)]{ print("n " + fails); }',
      '  loop{ if [jaw.isKeyInput("space") || jaw.isKeyInput(" ") || jaw.isKeyInput("F1")]{ break(); } dis.waitF(1); }',
      '  print("%fails%점 // 주석 아님 while for (") ; // while k++',
      '  if not [fails == 0]{ print(1); }',
      '  /* return x; */ return();',
      '}',
    ].join('\n')
    expect(lint(src)).toEqual([])
  })
})

describe('없는 명령어 + 비슷한 이름', () => {
  const api = parseApi('DisPlayer\tsetObject\tfunc\t\t\t\nDisPlayer\tsetDisplay\tfunc\t\t\t\nDisPlayer\twaitF\tfunc\t\t\t\n', '{"DisPlayer": {"setObject": "setObj"}}')
  test('준말은 맞는 이름', () => expect(rules('Use DisPlayer call dis;\nrun{ dis.setObj([0, 0], "b", [1, 1], "#fff"); }\n', api)).toEqual([]))
  test('틀린 이름에 후보', () => {
    const f = lint('Use DisPlayer call dis;\nrun{ dis.setObjekt([0, 0], "b", [1, 1], "#fff"); }\n', { api })
    expect(f.map(x => x.rule)).toEqual(['unknown-command'])
    expect(f[0]?.message).toContain('setObject')
  })
  test('nearest', () => expect(nearest('setDisply', ['setDisplay', 'waitF'])).toEqual(['setDisplay']))
})

test('키 이름은 엔진처럼 읽음', () => {
  expect(keyCanon('Space')).toBe('space')
  expect(keyCanon(' ')).toBe('space')
  expect(keyCanon('ArrowLeft')).toBe('left')
  expect(keyCanon('f12')).toBe('f12')
  expect(keyCanon('f13')).toBeUndefined()
})

test('검사기 출력', () => {
  expect(parseCheck("✖ main.jb:137  값(식)이 필요합니다 (현재: ';')\n")).toEqual([{ file: 'main.jb', line: 137, message: "값(식)이 필요합니다 (현재: ';')" }])
  expect(parseCheck('검사 통과: main.jb (라이브러리 0 · 코드 파일 1)\n')).toEqual([])
})
