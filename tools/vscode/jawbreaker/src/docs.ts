// docs — 라이브러리 설명서 (editor/native/docs/<언어>/<라이브러리>.jbl · 읽기 전용 주석 문서) 에서 한 명령어의 대목을 뽑음 — 순수
//   설명서 꼴:  //   dis.setDisplay();            한 줄 설명
//               //                                · 이어지는 설명 (깊게 들여 씀)

/** name 을 부르는 줄 (별칭.name( · 또는 name( ) 과 그 아래 이어지는 설명 줄들. 없으면 undefined */
export function excerpt(doc: string, name: string, maxLines = 14): { line: number; text: string } | undefined {
  const lines = doc.replace(/\r/g, '').split('\n')
  const call = new RegExp(`^//\\s{1,6}(?:[A-Za-z_]\\w*\\.)?${escape(name)}\\s*\\(`)
  const value = new RegExp(`^//\\s{1,6}(?:[A-Za-z_]\\w*\\.)?${escape(name)}\\b`)
  let at = lines.findIndex(l => call.test(l))
  if (at < 0) at = lines.findIndex(l => value.test(l))
  if (at < 0) return undefined
  const out = [strip(lines[at] ?? '')]
  for (let i = at + 1; i < lines.length && out.length < maxLines; i++) {
    const l = lines[i] ?? ''
    if (!/^\/\/\s{8,}\S/.test(l)) break // 들여 쓴 이어짐 줄만
    out.push(strip(l))
  }

  return { line: at + 1, text: out.join('\n') }
}

const strip = (l: string) => l.replace(/^\/\/ ?/, '').replace(/\s+$/, '')
const escape = (s: string) => s.replace(/[.*+?^${}()|[\]\\]/g, '\\$&')

/** VS Code 표시 언어 → 설명서 언어 폴더 */
export function docLangOf(vscodeLang: string): string {
  const l = vscodeLang.toLowerCase()
  if (l.startsWith('ko')) return 'ko'
  if (l.startsWith('ja')) return 'ja'
  if (l === 'zh-tw' || l === 'zh-hk' || l.startsWith('zh-hant')) return 'zh-TW'
  if (l.startsWith('zh')) return 'zh-CN'

  return 'en'
}
