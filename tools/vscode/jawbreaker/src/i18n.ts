// i18n — 확장이 직접 내는 글 (한국어 · 영어). 린트 메시지는 엔진 · 플러그인과 같은 한국어 표를 씀.
import * as vscode from 'vscode'

const KO = {
  assetMissing: '{0} "{1}" 이(가) 없음 — 그림 · 소리는 assets/ 아래에 두고 프로젝트 맨 위 기준 경로로 (예: "assets/images/hero.png")',
  folder: '폴더',
  file: '파일',
  noChecker: '검사기를 찾지 못함 — 린트만 돕니다',
  noCheckerLong: 'JawBreaker 검사기를 찾지 못했습니다. JDH 를 설치하거나 (Windows) · 저장소에서 make -C runtime 으로 실행기를 만든 뒤 jawbreaker.checkerPath 를 정하십시오. 그때까지는 린트만 돕니다.',
  openSettings: '설정 열기',
  checking: '엔진 검사 중…',
  passed: '검사 통과',
  engineCheck: 'JawBreaker 엔진 검사',
  structure: 'JawBreaker 구조',
  noProject: 'JawBreaker 프로젝트 (.jbs 가 있는 폴더) 를 찾지 못했습니다 — 파일을 열거나 「새 프로젝트」 로 만드십시오.',
  noRunner: '실행기 (jawbreaker · jdh) 를 찾지 못했습니다 — jawbreaker.checkerPath 를 정하십시오.',
  projectName: '프로젝트 이름 (글자 · 숫자 · _ · -)',
  badName: '글자 · 숫자 · _ · - 만 쓸 수 있습니다',
  pickKind: '어떤 프로젝트?',
  kind2d: '2D — DisPlayer · colliders (판 · 공 · 점수)',
  kind3d: '3D — obJector · jook (바닥 · 탑 · 던지는 공)',
  pickFolder: '이 폴더 안에 만들기',
  exists: '이미 있습니다: {0}',
  noTemplates: '뼈대를 찾지 못했습니다 (확장의 data/templates · 또는 jawbreaker.home)',
  created: '만들었습니다: {0}',
  pickLib: '설명서를 볼 라이브러리',
  noDocs: '설명서를 찾지 못했습니다 — jawbreaker.home 을 JawBreaker 저장소로 정하십시오',
  pickTarget: '내보낼 대상 — 그 대상에서 안 되는 기능을 린트가 표시',
  targetSet: '대상 = {0}',
  pickBuild: '무엇을 만들까요? (jdh build)',
  noJdh: 'jdh 가 없습니다 — JawBreaker Dev. (JDH) 를 설치하면 jdh build 를 씁니다.',
  outlineTitle: '구조',
  noHints: '구조 조언 없음',
  hints: '조언',
  docsAt: '설명서',
  shortOf: '{0} 의 준말',
  objectId: '오브젝트',
  objectValue: '오브젝트 값',
} as const

type Key = keyof typeof KO

const EN: Record<Key, string> = {
  assetMissing: '{0} "{1}" does not exist — keep images and sounds under assets/ and use paths from the project root (e.g. "assets/images/hero.png")',
  folder: 'Folder',
  file: 'File',
  noChecker: 'Checker not found — lint only',
  noCheckerLong: 'JawBreaker checker not found. Install JDH (Windows) or build the runtime with make -C runtime in the repository, then set jawbreaker.checkerPath. Until then only lint runs.',
  openSettings: 'Open settings',
  checking: 'Engine check…',
  passed: 'Check passed',
  engineCheck: 'JawBreaker engine check',
  structure: 'JawBreaker structure',
  noProject: 'No JawBreaker project (a folder with a .jbs) found — open one of its files or create one with "New project".',
  noRunner: 'Runtime (jawbreaker · jdh) not found — set jawbreaker.checkerPath.',
  projectName: 'Project name (letters · digits · _ · -)',
  badName: 'Only letters, digits, _ and - are allowed',
  pickKind: 'Which kind of project?',
  kind2d: '2D — DisPlayer · colliders (pad · ball · score)',
  kind3d: '3D — obJector · jook (floor · tower · thrown ball)',
  pickFolder: 'Create inside this folder',
  exists: 'Already exists: {0}',
  noTemplates: 'Templates not found (the extension’s data/templates, or jawbreaker.home)',
  created: 'Created: {0}',
  pickLib: 'Library to read',
  noDocs: 'Docs not found — set jawbreaker.home to the JawBreaker repository',
  pickTarget: 'Export target — lint marks features that do not work there',
  targetSet: 'Target = {0}',
  pickBuild: 'What to build? (jdh build)',
  noJdh: 'jdh not found — install JawBreaker Dev. (JDH) to use jdh build.',
  outlineTitle: 'Structure',
  noHints: 'No structure hints',
  hints: 'Hints',
  docsAt: 'Docs',
  shortOf: 'short for {0}',
  objectId: 'object',
  objectValue: 'object value',
}

export function t(key: Key, ...args: string[]): string {
  const s: string = vscode.env.language.toLowerCase().startsWith('ko') ? KO[key] : EN[key]

  return args.reduce((acc, a, i) => acc.replaceAll(`{${i}}`, a), s)
}
