// config — 플러그인 설정 (userConfig · /config 에서 바꾸면 모듈이 다시 읽혀 register 가 새 값으로 부름) · 이 세션의 작업 상태
import type { PluginOptions } from 'claude-code'
import { isTarget, type Target } from './target'

export type Config = { target: Target; finishGate: boolean }

let current: Config = { target: 'exe', finishGate: true }

export function setConfig(o: PluginOptions): void {
  const t = typeof o.target === 'string' ? o.target.toLowerCase() : 'exe'
  current = { target: isTarget(t) ? t : 'exe', finishGate: o.finishGate !== false }
}
export const config = (): Config => current

/**
 * 프로젝트마다 이 세션에서 JB 코드를 고친 뒤의 상태 — 끝내기 전 확인 (classic.Stop) 이 씀.
 * 모듈을 다시 읽으면 (설정 변경 · 플러그인 고침) 비워짐: 그때는 확인을 한 번 건너뜀.
 */
export type Work = { ok: boolean; firstError?: string; ran: boolean; nudged: boolean }
const work = new Map<string, Work>()

export function noteEdit(project: string, ok: boolean, firstError?: string): void {
  work.set(project, { ok, firstError, ran: false, nudged: false })
}
export function noteRun(project: string, ok: boolean): void {
  const w = work.get(project)
  if (w && ok) w.ran = true
}
/** 끝내기 전에 할 일이 남은 프로젝트 (한 번 알린 것은 다시 고치기 전까지 빼냄) */
export function pending(): [string, Work][] {
  return [...work.entries()].filter(([, w]) => !w.nudged && (!w.ok || !w.ran))
}
export function markNudged(project: string): void {
  const w = work.get(project)
  if (w) w.nudged = true
}
