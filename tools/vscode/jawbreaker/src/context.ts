// context — 커서 자리가 무엇을 바라는지 (Dev. 의 acManual 과 같은 규칙) — 순수
//   별칭.   → 그 라이브러리의 명령어 · 값        obj.   → 오브젝트 id · 바꾸는 중인 오브젝트의 값
//   obj.id. → 오브젝트 값 (Position · Xpos …)    Use 뒤 → 라이브러리 이름        나머지 → 문장 틀 · 별칭 · 형식
import { codeOnly, stripBlockComments } from './shared/lint'

export type Ctx =
  | { kind: 'none' }
  | { kind: 'member'; alias: string; prefix: string }
  | { kind: 'obj'; prefix: string }
  | { kind: 'objProp'; id: string; prefix: string }
  | { kind: 'use'; prefix: string }
  | { kind: 'top'; prefix: string; topLevel: boolean }

/** before = 그 줄의 커서 앞 글 · prevLines = 그 앞 줄들 (블록 주석 · 깊이를 보려고) */
export function contextAt(prevLines: readonly string[], before: string): Ctx {
  const all = stripBlockComments([...prevLines, before])
  const cur = all[all.length - 1] ?? ''
  if (cur.length < before.length) return { kind: 'none' } // 블록 주석 안
  const code = codeOnly(before)
  if (code.length < before.length || inString(before)) return { kind: 'none' } // 줄 주석 · 문자열 안
  const m = /([A-Za-z_]\w*)?(?:\.([A-Za-z_]\w*))?\.([A-Za-z_]\w*)?$|([A-Za-z_]\w*)$/.exec(before)
  const prefix = (m?.[3] ?? m?.[4] ?? '') as string
  if (m && m[0].includes('.')) {
    const a = m[1] ?? ''
    if (m[2] !== undefined) return a === 'obj' ? { kind: 'objProp', id: m[2], prefix } : { kind: 'none' }
    if (!a) return { kind: 'none' }
    if (a === 'obj') return { kind: 'obj', prefix }

    return { kind: 'member', alias: a, prefix }
  }
  if (/^\s*[Uu]se\s+[A-Za-z_]*$/.test(before)) return { kind: 'use', prefix }
  let depth = 0
  for (const l of all.map(codeOnly)) for (const ch of l) depth += ch === '{' ? 1 : ch === '}' ? -1 : 0

  return { kind: 'top', prefix, topLevel: depth <= 0 }
}

function inString(s: string): boolean {
  let q = false
  for (let i = 0; i < s.length; i++) {
    if (!q && s[i] === '/' && s[i + 1] === '/') return false
    if (s[i] === '"' && s[i - 1] !== '\\') q = !q
  }

  return q
}

/** 오브젝트 값 (Dev. · Lite 의 OBJ_AC 와 같음) */
export const OBJ_PROPS: readonly [string, string][] = [
  ['Position', 'matrix[1, 2]'],
  ['Scale', 'matrix[1, 2]'],
  ['Color', 'string'],
  ['Text', 'string'],
  ['Xpos', 'float'],
  ['Ypos', 'float'],
  ['Xscale', 'float'],
  ['Yscale', 'float'],
  ['Velocity', 'matrix[1, 2]'],
  ['Xvel', 'float'],
  ['Yvel', 'float'],
  ['IsTrigged', 'bit'],
  ['TriggedId', 'string'],
]

/** 형식 이름 (Dev. 의 색칠 표 TY) */
export const TYPES = ['int', 'float', 'double', 'string', 'bit', 'matrix', 'list', 'compound', 'data'] as const
