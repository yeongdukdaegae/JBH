// jawbreaker — Claude 가 JawBreaker 게임 프로젝트를 쓸 때 (3 단계 · 0.3.0) — 이 파일은 잇기만 함
//   env.ts       바깥 (저장소 · 검사기 · 프로젝트 찾기)   config.ts  설정 (대상 · 끝내기 전 확인) · 이 세션의 작업 상태
//   lint.ts      한 파일 린트 (순수)          structure.ts  파일 사이의 구조 · 나누기 조언 (순수)
//   target.ts    대상별 제한 · 그림 경로 (순수)  examples.ts   jb_example · /jb-target · /jb-build
//   report.ts    고친 뒤 · /jb-check 의 글    tools.ts      도구 · 명령의 몸
//   rules/ko.md  규칙 (prompt.compose)       templates/    /jb-new 의 여러 파일 뼈대 (2d · 3d)
import type { Register, ToolCallResult } from 'claude-code'
import { config, markNudged, noteEdit, noteRun, pending, setConfig } from './config'
import { isAbs, isJbCode, isJbFile, join, projectOf, readText, rel, type $T } from './env'
import { buildCommand, exampleText, targetCommand } from './examples'
import { outlineReport, report } from './report'
import { apiText, checkCommand, docsText, newProject, oneProject, rulesText, runGame } from './tools'

// 모델은 mcp__jawbreaker__<이름> 으로 (엔진이 이름을 플러그인에 맡기면 이름만으로) 부름
const T = {
  docs: /^(mcp__jawbreaker__)?jb_docs$/,
  api: /^(mcp__jawbreaker__)?jb_api$/,
  outline: /^(mcp__jawbreaker__)?jb_outline$/,
  run: /^(mcp__jawbreaker__)?jb_run$/,
  example: /^(mcp__jawbreaker__)?jb_example$/,
}
const failed = (what: string) => ({ deny: `jawbreaker: ${what} 도구가 실패했습니다 — 다시 부르거나 /jb-check 로 확인` })

type Args = Record<string, unknown>
const str = (a: Args, k: string) => (typeof a[k] === 'string' ? (a[k] as string) : '')

// ── Edit · Write 뒤: 린트 (그 파일) + 검사 · 구조 (그 프로젝트) → 도구 결과 뒤에 (Claude 만 읽음) ──
async function onEdit<R extends ToolCallResult>($: $T, file: string, run: () => Promise<R>): Promise<R | { deny: string }> {
  if (/\.jbx$/i.test(file)) return { deny: '.jbx 는 사용자 라이브러리 묶음 (이진) 입니다 — 라이브러리 폴더를 고친 뒤 jdh lib build 로 다시 구우십시오.' }
  const abs = isAbs(file) ? file : join(await $.session.cwd(), file)
  // build/ 는 엔진 · jdh · jb_run 이 만드는 곳 (다시 만들면 사라짐) — JB 프로젝트 안이면 막음
  if (/[\\/]build[\\/]/.test(abs)) {
    const project = await projectOf($, abs).catch(() => null)
    if (project && rel(project, abs).startsWith('build/'))
      return { deny: `build/ 는 만들어지는 곳 (jdh build · jb_run 의 그림) 이라 고쳐도 다시 만들면 사라집니다 — 코드는 codes/ · 그림 · 소리는 assets/ 에 두십시오.` }
  }
  const ran = await run()
  if (!isJbFile(file) || ran.deny !== undefined || ran.isError === true) return ran
  try {
    const project = await projectOf($, abs)
    if (!project) return ran
    const r = await report($, project, isJbCode(abs) ? [abs] : [], rel(project, abs))
    noteEdit(project, r.clean, r.firstError)
    const extra: string[] = []
    if (/\.jbs$/i.test(abs) && !/^\s*main\s*=/m.test((await readText($, abs)) ?? ''))
      extra.push('⚠ project.jbs 에 main = 이 없음 → 엔진이 맨 위 main.jb 를 찾음 (codes/ 꼴이면 main = codes/main.jb 를 다시 넣으십시오)')

    return { ...ran, context: [...(ran.context ?? []), r.text, ...extra] }
  } catch {
    return ran
  }
}

async function projectArg($: $T, a: Args): Promise<{ project?: string; error?: string }> {
  return oneProject($, str(a, 'project'))
}

async function serveRun($: $T, a: Args) {
  const p = await projectArg($, a)
  if (!p.project) return { result: p.error ?? '프로젝트 없음', content: [{ type: 'text', text: p.error ?? '프로젝트 없음' }] }
  const at = Array.isArray(a.at_ms) ? (a.at_ms as unknown[]).filter((x): x is number => typeof x === 'number') : []
  const r = await runGame($, p.project, { at, keys: str(a, 'keys'), seed: typeof a.seed === 'number' ? a.seed : undefined, size: str(a, 'size') })
  noteRun(p.project, r.ok && r.shots.some(s => s.base64 !== undefined))
  const content: { type: string; [k: string]: unknown }[] = [{ type: 'text', text: r.text }]
  for (const s of r.shots)
    if (s.base64) {
      content.push({ type: 'text', text: `${s.ms} ms:` })
      content.push({ type: 'image', source: { type: 'base64', media_type: 'image/png', data: s.base64 } })
    }

  return { result: r.text, content }
}

// 끝내기 전 확인: JB 코드를 고친 프로젝트에 검사 ✖ 가 남았거나 화면을 보지 않았으면 한 번만 더 일하게 함
async function finishGate($: $T, active: boolean): Promise<string | undefined> {
  if (!config().finishGate || active) return undefined
  const left = pending()
  if (!left.length) return undefined
  const lines = left.slice(0, 3).map(([project, w]) => {
    markNudged(project)

    return !w.ok
      ? `- ${project}: 검사 · 린트 ✖ 가 남았습니다 (${w.firstError ?? '/jb-check 로 확인'}) — 고친 뒤 jb_run 으로 화면 확인`
      : `- ${project}: 고친 뒤 화면을 보지 않았습니다 — jb_run (키가 필요하면 keys) 으로 2 ~ 3 시각을 찍어 기대대로인지 확인`
  })

  return ['[JawBreaker] 끝내기 전에 (한 번만 알림 · 끄기: /config 의 jawbreaker 「끝내기 전 확인」):', ...lines, '확인했으면 결과 (검사 통과 · 본 화면 · 파일 구조) 를 짧게 전하고 끝내십시오.'].join('\n')
}

export const register: Register = (on, options) => {
  setConfig(options)

  on('session.start', async ($, e, next) => {
    await $.command.register({ name: 'jb-new', description: 'JawBreaker 새 프로젝트 — 여러 파일로 나눈 뼈대 (main · objects · ui · lib) · 검사까지', argumentHint: '이름 [2d|3d] [폴더] [--single]' })
    await $.command.register({ name: 'jb-check', description: 'JawBreaker 프로젝트 린트 + 엔진 검사 + 구조', argumentHint: '[프로젝트 폴더]' })
    await $.command.register({ name: 'jb-docs', description: 'JawBreaker 라이브러리 설명서 (찾을 낱말 둘레만)', argumentHint: '라이브러리 [찾을 낱말]' })
    await $.command.register({ name: 'jb-outline', description: 'JawBreaker 프로젝트 구조도 (파일 · setup · Use · 귀속) + 나누기 조언', argumentHint: '[프로젝트 폴더]' })
    await $.command.register({ name: 'jb-target', description: 'JawBreaker 내보낼 대상 (exe · html · apk · lite) — 린트가 그 대상에서 안 되는 기능을 잡음', argumentHint: '[exe|html|apk|lite]' })
    await $.command.register({ name: 'jb-build', description: 'JawBreaker 프로젝트 만들기 (jdh build exe · html · apk — jdh 가 있을 때)', argumentHint: '[exe|html|apk] [폴더]' })
    await $.command.register({ name: 'jb-run', description: 'JawBreaker 프로젝트를 화면 없이 돌려 그 시각의 화면을 PNG 로 (build/claude-shots/)', argumentHint: '[폴더] [ms …]' })

    await $.tool.register({
      name: 'jb_docs',
      title: 'JawBreaker 설명서',
      description:
        'JawBreaker 내장 라이브러리 설명서 (editor/native/docs/<언어>/<lib>.jbl). 명령어를 쓰기 전에 인자 순서 · 특수 문법 (save as · to … for) · 주의를 여기서 확인하십시오. query 를 주면 그 낱말 둘레의 줄만 (줄 번호와 함께). lib 를 틀리면 있는 라이브러리 목록을 돌려줌.',
      inputSchema: {
        type: 'object',
        properties: {
          lib: { type: 'string', description: '라이브러리 id (DisPlayer · colliders · obJector · jook · Canvas · jawbreaker …)' },
          query: { type: 'string', description: '찾을 낱말 (명령어 이름 · 개념) — 없으면 전체' },
        },
        required: ['lib'],
      },
      isDeferred: false,
      isReadOnly: true,
      isConcurrencySafe: true,
    })
    await $.tool.register({
      name: 'jb_api',
      title: 'JawBreaker 명령어 표',
      description:
        'JawBreaker 명령어 · 값 목록 (자동완성 표 · 엔진 검사기와 맞춰짐) — 인자 형식 · 한 줄 설명 · 준말. lib 없이 = 라이브러리 목록 · lib = 그 라이브러리 전체 · name = 이름에 그 글자가 든 것만. 명령어 이름을 지어내지 말고 여기서 고르십시오.',
      inputSchema: {
        type: 'object',
        properties: { lib: { type: 'string' }, name: { type: 'string' } },
      },
      isDeferred: false,
      isReadOnly: true,
      isConcurrencySafe: true,
    })
    await $.tool.register({
      name: 'jb_outline',
      title: 'JawBreaker 구조도',
      description:
        'JawBreaker 프로젝트의 파일 구조: 파일마다 맨 위 설명 · setup / sendto / extends · Use 한 Lib · public 변수 · func · 만드는 오브젝트, 그리고 나누기 조언 (아무도 돌리지 않는 파일 · 너무 큰 파일 · 혼자 다 하는 main). 새 기능을 넣기 전에 어느 파일에 넣을지 정할 때 쓰십시오.',
      inputSchema: { type: 'object', properties: { project: { type: 'string', description: '프로젝트 폴더 (없으면 지금 폴더에서 찾음)' } } },
      isDeferred: false,
      isReadOnly: true,
      isConcurrencySafe: true,
    })
    await $.tool.register({
      name: 'jb_example',
      title: 'JawBreaker 예제',
      description:
        'JawBreaker 저장소의 돌아가는 예제 (examples/). 인자 없이 = 예제 목록 (쓰는 라이브러리) · query = 그 글자가 든 줄 (예: "jook.setBox" · "BelongObj" · "sendto") · name = 그 예제의 구조도와 코드. 설명서만으로 엮는 법이 불확실할 때 실제 코드를 보십시오.',
      inputSchema: { type: 'object', properties: { query: { type: 'string' }, name: { type: 'string', description: '예제 폴더 이름 (arcade · jook · slingshot …)' } } },
      isDeferred: false,
      isReadOnly: true,
      isConcurrencySafe: true,
    })
    await $.tool.register({
      name: 'jb_run',
      title: 'JawBreaker 실행 · 찍기',
      description:
        'JawBreaker 프로젝트를 화면 없이 실행해 정한 시각 (ms) 의 화면을 PNG 로 찍어 돌려줌 (최대 4 장 · 한 장마다 처음부터 다시 실행 · 같은 씨라 같은 장면) + print 로그 · 실행 오류. keys 로 키 입력을 흉내 냄 ("ms:키:d|u,…" — d 누름 · u 뗌). 검사를 통과한 뒤, 화면이 기대대로인지 (빈 화면 · 위치 · 글자) 끝내기 전에 확인하십시오.',
      inputSchema: {
        type: 'object',
        properties: {
          project: { type: 'string', description: '프로젝트 폴더 (없으면 지금 폴더에서 찾음)' },
          at_ms: { type: 'array', items: { type: 'number' }, description: '찍을 시각들 (ms · 기본 [1500])' },
          keys: { type: 'string', description: '예: "300:right:d,900:right:u,1000:space:d,1100:space:u"' },
          seed: { type: 'number', description: 'random 의 씨 (기본 1)' },
          size: { type: 'string', description: '창 크기 (기본 640x360)' },
        },
      },
      isDeferred: false,
      runsCode: true,
    })

    return next(e)
  })

  // 명령 (사람)
  on('command.run', { command: 'jb-new' }, async ($, e) => ({ text: await newProject($, e.args) }))
  on('command.run', { command: 'jb-check' }, async ($, e) => ({ text: await checkCommand($, e.args) }))
  on('command.run', { command: 'jb-docs' }, async ($, e) => {
    const [lib = '', ...q] = e.args.trim().split(/\s+/)

    return { text: lib ? await docsText($, lib, q.join(' ')) : await apiText($) }
  })
  on('command.run', { command: 'jb-outline' }, async ($, e) => {
    const p = await oneProject($, e.args)

    return { text: p.project ? await outlineReport($, p.project) : (p.error ?? '프로젝트 없음') }
  })
  on('command.run', { command: 'jb-run' }, async ($, e) => {
    const words = e.args.trim().split(/\s+/).filter(Boolean)
    const at = words.filter(w => /^\d+$/.test(w)).map(Number)
    const p = await oneProject($, words.filter(w => !/^\d+$/.test(w)).join(' '))
    if (!p.project) return { text: p.error ?? '프로젝트 없음' }
    const r = await runGame($, p.project, { at })

    return { text: [r.text, ...r.shots.filter(s => s.base64).map(s => `  ${s.ms} ms → ${s.path}`)].join('\n') }
  })

  on('command.run', { command: 'jb-target' }, async ($, e) => ({ text: await targetCommand($, e.args) }))
  on('command.run', { command: 'jb-build' }, async ($, e) => {
    const words = e.args.trim().split(/\s+/).filter(Boolean)
    const kind = words.find(w => /^(exe|html|apk|lite)$/i.test(w)) ?? ''
    const p = await oneProject($, words.filter(w => w !== kind).join(' '))

    return { text: p.project ? await buildCommand($, p.project, kind) : (p.error ?? '프로젝트 없음') }
  })

  // 도구 (Claude)
  on('tool.run', { tool: T.example }, async ($, e) => {
    const a = e as unknown as Args
    const text = await exampleText($, str(a, 'query'), str(a, 'name'))

    return { result: text, content: [{ type: 'text', text }] }
  }).catch(() => failed('example'))
  on('tool.run', { tool: T.docs }, async ($, e) => {
    const a = e as unknown as Args
    const text = await docsText($, str(a, 'lib'), str(a, 'query'))

    return { result: text, content: [{ type: 'text', text }] }
  }).catch(() => failed('docs'))
  on('tool.run', { tool: T.api }, async ($, e) => {
    const a = e as unknown as Args
    const text = await apiText($, str(a, 'lib'), str(a, 'name'))

    return { result: text, content: [{ type: 'text', text }] }
  }).catch(() => failed('api'))
  on('tool.run', { tool: T.outline }, async ($, e) => {
    const p = await projectArg($, e as unknown as Args)
    const text = p.project ? await outlineReport($, p.project) : (p.error ?? '프로젝트 없음')

    return { result: text, content: [{ type: 'text', text }] }
  }).catch(() => failed('outline'))
  on('tool.run', { tool: T.run }, async ($, e) => serveRun($, e as unknown as Args)).catch(() => failed('run'))

  on('prompt.compose', async ($, e, next) => {
    const r = await next(e)
    const rules = await rulesText($).catch(() => null)
    const t = config().target
    const text = rules && `${rules}\n\n내보낼 대상: **${t}**${t === 'exe' ? '' : ` — 린트가 ${t} 에서 안 되는 기능을 ✖ 로 잡습니다`} (바꾸기: 사람이 /jb-target)`

    return text ? { ...r, sections: [...r.sections, { id: 'jawbreaker:rules', text, scope: 'session' as const }] } : r
  })

  on('classic.Stop', async ($, e, next) => {
    const r = await next(e)
    if (r.block) return r
    const why = await finishGate($, e.stop_hook_active === true)

    return why ? { ...r, block: why } : r
  }).catch(($, e, next) => next(e))

  // 이 훅이 실패해도 고치기는 그대로 (검사만 빠짐)
  on('tool.call', { tool: 'Edit' }, async ($, e, next) => onEdit($, e.file_path, () => next(e))).catch(($, e, next) => next(e))
  on('tool.call', { tool: 'Write' }, async ($, e, next) => onEdit($, e.file_path, () => next(e))).catch(($, e, next) => next(e))
}
