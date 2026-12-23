// 이 파일은 scripts/sync.mjs 가 tools/claude/jawbreaker/hooks/target.ts 에서 복사함 — 여기서 고치지 마십시오
// target — 내보낼 대상 (EXE · HTML · APK · Lite) 에서 안 되는 기능 · 그림 · 소리 파일 경로 (순수)
//   근거: docs/ai/head.md 3-17 · docs/<언어>/Zerver.jbl · Locmitt.jbl · jawbreaker.jbl (하위 언어) · jdh.c 의 HTML · APK 거절
import { codeOnly, stripBlockComments, useLines, type Finding } from './lint'

export const TARGETS = ['exe', 'html', 'apk', 'lite'] as const
export type Target = (typeof TARGETS)[number]
export const isTarget = (s: string): s is Target => (TARGETS as readonly string[]).includes(s)

const NAME: Record<Target, string> = { exe: 'EXE', html: 'HTML', apk: 'APK', lite: 'Lite (웹 판)' }

/** 하위 언어 Use (Use python · Use js "x.js" · Use c "x.c" · Use cs "x.cs") — useLines 는 이름만 보므로 따로 */
const SUB_USE = /^\s*[Uu]se\s+(python|js|c|cpp|cs)\b/

/**
 * 한 파일을 대상에 비춰 봄. jbxIds = 이 프로젝트의 lib/*.jbx 라이브러리 id (Lite 는 사용자 라이브러리를 못 씀).
 * exe 는 아무것도 막지 않음.
 */
export function targetLint(source: string, target: Target, jbxIds: ReadonlySet<string> = new Set()): Finding[] {
  if (target === 'exe') return []
  const lines = stripBlockComments(source.replace(/\r\n?/g, '\n').split('\n'))
  const code = lines.map(codeOnly)
  const out: Finding[] = []
  const t = NAME[target]
  const err = (line: number, rule: string, message: string) => out.push({ line, rule, severity: 'error', message })
  const warn = (line: number, rule: string, message: string) => out.push({ line, rule, severity: 'warn', message })

  lines.forEach((raw, i) => {
    const m = SUB_USE.exec(raw.replace(/\/\/.*$/, ''))
    if (!m) return
    const lang = m[1] as string
    if (lang === 'cs') err(i + 1, 'target', `Use cs (C# 하위 언어) 는 EXE 에서만 — ${t} 로는 내보낼 수 없음 (웹은 C# 을 따로 띄운 백엔드로 · Zerver 의 zer.connect)`)
    else if (lang === 'js') err(i + 1, 'target', `Use js (JS 하위 언어 · QuickJS) 는 아직 EXE 에서만 — ${t} 에서는 안 됨`)
    else if (target === 'lite') err(i + 1, 'target', `Use ${lang} 하위 언어는 Lite 에서 안 됨 (EXE · HTML · APK 로 내보내십시오)`)
  })

  const uses = useLines(lines)
  const zer = uses.filter(u => u.lib === 'Zerver').map(u => u.alias)
  for (const u of uses) {
    if (target === 'lite' && u.lib === 'Locmitt') err(u.line, 'target', 'Locmitt 은 Lite 에서 안 됨 (EXE · HTML · APK 에서)')
    else if (target === 'lite' && u.lib === 'Zerver') warn(u.line, 'target', 'Zerver 는 Lite 에서 제한됨 — 서버는 열 수 없고, 웹 API · zer.connect 클라이언트만')
    else if (target === 'lite' && jbxIds.has(u.lib)) err(u.line, 'target', `사용자 라이브러리 (lib/${u.lib}.jbx) 는 Lite 에서 안 됨`)
  }
  code.forEach((c, i) => {
    for (const a of zer) {
      if (new RegExp(`\\b${a}\\.host\\s*\\(`).test(c)) err(i + 1, 'target', `${a}.host (jb 서버 열기) 는 EXE 에서만 — ${t} 는 zer.connect 로 접속하는 쪽만`)
      if (new RegExp(`\\b${a}\\.spawn\\s*\\(`).test(c)) err(i + 1, 'target', `${a}.spawn (프로그램 띄우기) 은 EXE 에서만 — ${t} 는 따로 띄운 백엔드에 zer.connect`)
    }
    if (target === 'lite' && /\b\w+\.setGL\s*\(/.test(c)) warn(i + 1, 'target', 'glm.setGL 은 Lite 에서 무시됨 (원래 그리기로 · 빼도 같은 결과)')
  })

  return out.sort((a, b) => a.line - b.line)
}

export type AssetRef = { line: number; path: string; kind: 'file' | 'folder' }

/** Magellan 의 importFile("…") · importFolder("…") 에 쓴 경로 (따옴표 안의 상수만) */
export function assetRefs(source: string): AssetRef[] {
  const lines = stripBlockComments(source.replace(/\r\n?/g, '\n').split('\n'))
  const mag = useLines(lines)
    .filter(u => u.lib === 'Magellan')
    .map(u => u.alias)
  if (!mag.length) return []
  const out: AssetRef[] = []
  lines.forEach((raw, i) => {
    const l = raw.replace(/\/\/[^"]*$/, '')
    for (const a of mag)
      for (const m of l.matchAll(new RegExp(`\\b${a}\\.(importFile|importFolder)\\s*\\(\\s*"([^"]*)"`, 'g')))
        out.push({ line: i + 1, path: m[2] ?? '', kind: m[1] === 'importFolder' ? 'folder' : 'file' })
  })

  return out
}

/** 그림 · 소리 · 글꼴 · 타일맵 · 3D 모델 (Magellan 이 이름을 붙이는 것) */
export const MEDIA = /\.(png|jpe?g|gif|webp|bmp|wav|mp3|ogg|m4a|ttf|otf|tl|obj|gltf|glb|stl|ply)$/i
