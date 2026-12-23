// sync — 저장소에서 확장으로 복사: 명령어 표 · 준말 · 설명서 (data/) · 공유 린트 (src/shared/) · 뼈대 (data/templates/)
//   npm run sync (vscode:prepublish 가 부름) — 저장소의 tools/vscode/jawbreaker 에서
import { cpSync, existsSync, mkdirSync, readFileSync, readdirSync, rmSync, writeFileSync } from 'node:fs'
import { dirname, join, resolve } from 'node:path'
import { fileURLToPath } from 'node:url'

const here = dirname(fileURLToPath(import.meta.url))
const ext = resolve(here, '..')
const repo = resolve(ext, '../../..')
const need = p => { if (!existsSync(p)) { console.error(`없음: ${p}`); process.exit(1) } return p }

const data = join(ext, 'data')
rmSync(data, { recursive: true, force: true })
mkdirSync(data, { recursive: true })
for (const f of readdirSync(need(join(repo, 'editor/native')))) if (/^ac-.+\.txt$/.test(f)) cpSync(join(repo, 'editor/native', f), join(data, f))
cpSync(need(join(repo, 'tools/abbr.json')), join(data, 'abbr.json'))
cpSync(need(join(repo, 'editor/native/docs')), join(data, 'docs'), { recursive: true })

// 공유 규칙 (Claude Code 플러그인과 같은 린트 · 구조 · 대상) — 고치는 곳은 tools/claude/jawbreaker/hooks
const hooks = need(join(repo, 'tools/claude/jawbreaker/hooks'))
const shared = join(ext, 'src/shared')
mkdirSync(shared, { recursive: true })
for (const f of ['lint.ts', 'structure.ts', 'target.ts'])
  writeFileSync(join(shared, f), `// 이 파일은 scripts/sync.mjs 가 tools/claude/jawbreaker/hooks/${f} 에서 복사함 — 여기서 고치지 마십시오\n` + readFileSync(join(hooks, f), 'utf8'))
cpSync(need(join(repo, 'tools/claude/jawbreaker/templates')), join(data, 'templates'), { recursive: true })

const n = readdirSync(join(data, 'docs')).length
console.log(`✔ sync: 명령어 표 · 준말 · 설명서 (${n} 언어) · 공유 린트 3 · 뼈대 → ${ext}`)
