// table — 엔진 명령어 표 (editor/native/ac-<언어>.txt · Dev. 의 자동완성과 같은 표) 와 준말 (tools/abbr.json) — 순수
//   한 줄 = 라이브러리 \t 이름 \t 종류 \t 인자 \t 끼울 글 \t 설명
//   종류: func · builtin (별칭.이름(…)) · var (별칭.이름 값) · keyword (obj. · cam. · spk.) · lib (@lib — Use 뒤) · snippet (@stmt — 문장 틀)

export type Kind = 'func' | 'builtin' | 'var' | 'keyword' | 'lib' | 'snippet'
export type Entry = {
  lib: string
  name: string
  kind: Kind
  /** 인자 꼴 (형식.이름 · 값이면 형식) */
  params: string
  /** 끼울 글 (VS Code 스니펫 꼴 — $0 = 커서) */
  insert: string
  desc: string
  /** 준말이면 그 본래 이름 */
  shortOf?: string
}

export type Table = {
  /** 라이브러리 → 그 라이브러리의 명령어 · 값 (func · builtin · var · keyword) */
  libs: Map<string, Entry[]>
  /** Use 뒤에 쓰는 라이브러리 이름 (@lib) */
  libNames: string[]
  /** 문장 틀 (@stmt) */
  snippets: Entry[]
}

const KINDS = new Set<Kind>(['func', 'builtin', 'var', 'keyword', 'lib', 'snippet'])

export function parseTable(acText: string, abbrJson?: string): Table {
  const libs = new Map<string, Entry[]>()
  const libNames: string[] = []
  const snippets: Entry[] = []
  const seen = new Set<string>()
  for (const line of acText.replace(/\r/g, '').split('\n')) {
    const [lib = '', name = '', kind = '', params = '', insert = '', desc = ''] = line.split('\t')
    if (!lib || !name || !KINDS.has(kind as Kind)) continue
    const key = `${lib}\t${name}\t${kind}`
    if (seen.has(key)) continue // 표에 같은 줄이 두 번씩 있음
    seen.add(key)
    const e: Entry = { lib, name, kind: kind as Kind, params, insert: insert.replace(/\\n/g, '\n'), desc }
    if (lib === '@lib') libNames.push(name)
    else if (lib === '@stmt') snippets.push(e)
    else {
      let list = libs.get(lib)
      if (!list) libs.set(lib, (list = []))
      list.push(e)
    }
  }
  if (abbrJson) {
    try {
      const d = JSON.parse(abbrJson) as Record<string, Record<string, string>>
      for (const [lib, pairs] of Object.entries(d)) {
        const list = libs.get(lib)
        if (!list) continue
        for (const [full, short] of Object.entries(pairs)) {
          const base = list.find(e => e.name === full)
          if (base && !list.some(e => e.name === short)) list.push({ ...base, name: short, insert: base.insert.replace(full, short), shortOf: full })
        }
      }
    } catch {
      // 준말 표를 못 읽으면 명령어 표만
    }
  }

  return { libs, libNames, snippets }
}

export function find(table: Table, lib: string, name: string): Entry | undefined {
  return table.libs.get(lib)?.find(e => e.name === name)
}

/** 「설명」 칸 앞의 「라이브러리 · 」 를 뗌 */
export const plainDesc = (e: Entry) => e.desc.replace(new RegExp(`^${e.lib}\\s*·\\s*`), '')

/** 한 줄 꼴: 별칭.이름(인자) · 값이면 이름: 형식 */
export function signature(e: Entry, alias = ''): string {
  const pre = alias ? `${alias}.` : ''
  if (e.kind === 'var') return `${pre}${e.name}: ${e.params}`
  if (e.kind === 'keyword') return `${e.insert}…`

  return `${pre}${e.name}${e.params.startsWith('(') ? '' : ' '}${e.params}`
}
