import { describe, expect, test } from 'claude-code/testing'
import { assetRefs, targetLint } from '../hooks/target'

const rules = (src: string, t: Parameters<typeof targetLint>[1], jbx: string[] = []) =>
  targetLint(src, t, new Set(jbx)).map(f => `${f.line}:${f.severity}`)

describe('대상별 제한', () => {
  const SERVER = 'Use Zerver call zer;\nrun{\n  zer.host("srv", 7000);\n}\n'
  test('EXE 는 아무것도 막지 않음', () => expect(rules(SERVER + 'Use cs "lib/a.cs" call a;\n', 'exe')).toEqual([]))
  test('서버 열기는 EXE 만', () => expect(rules(SERVER, 'html')).toEqual(['3:error']))
  test('Lite: Zerver 경고 + 서버 ✖', () => expect(rules(SERVER, 'lite')).toEqual(['1:warn', '3:error']))
  test('spawn 은 EXE 만', () => expect(rules('Use Zerver call z;\nrun{ z.spawn("p", "node", ["a.js"]); }\n', 'apk')).toEqual(['2:error']))
  test('C# 하위 언어는 HTML · APK 에서도 ✖', () => expect(rules('Use cs "lib/a.cs" call a;\n', 'apk')).toEqual(['1:error']))
  test('파이썬: HTML 은 됨 · Lite 는 ✖', () => {
    expect(rules('Use python call py;\n', 'html')).toEqual([])
    expect(rules('Use python call py;\n', 'lite')).toEqual(['1:error'])
  })
  test('Lite: Locmitt · 사용자 라이브러리 ✖ · setGL 경고', () =>
    expect(rules('Use Locmitt call lm;\nUse fx call fx;\nUse GLManager call glm;\nrun{\n  glm.setGL();\n}\n', 'lite', ['fx'])).toEqual(['1:error', '2:error', '5:warn']))
  test('colliders 를 C 하위 언어로 잘못 읽지 않음', () => expect(rules('Use DisPlayer call dis;\nUse colliders call col;\n', 'lite')).toEqual([]))
  test('주석 속은 무시', () => expect(rules('// Use Locmitt call lm;\n/* zer.host("a", 1); */\n', 'lite')).toEqual([]))
})

describe('그림 · 소리 경로', () => {
  test('importFile · importFolder 의 상수 경로', () =>
    expect(assetRefs('Use DisPlayer call dis;\nUse Magellan call mag;\nrun{\n  mag.importFolder("assets");\n  mag.importFile("assets/images/hero.png") save as ("hero");\n}\n')).toEqual([
      { line: 4, path: 'assets', kind: 'folder' },
      { line: 5, path: 'assets/images/hero.png', kind: 'file' },
    ]))
  test('Magellan 을 Use 하지 않으면 없음', () => expect(assetRefs('run{ mag.importFile("x.png"); }\n')).toEqual([]))
})
