#!/usr/bin/env python3
"""Rescue 명령줄 판 — 화면 없이 (서버 · 복구용 리눅스 USB). 같은 엔진 (lib/) 을 씀

  python3 rescue.py scan    <폴더> [--originals 원본폴더]
  python3 rescue.py analyze <폴더> [--originals 원본폴더]           암호화 양상을 파일마다 자세히
  python3 rescue.py recover <폴더> --out <새 폴더> [--originals 원본폴더] [--keys 키파일] [--memdump 덤프] [--window 시간] [--no-seeds]
  python3 rescue.py carve   <디스크 이미지> --out <새 폴더>          지워진 원본 찾기
  python3 rescue.py keys    <메모리 덤프>                            AES 키 찾기
"""
import argparse
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), 'lib'))
import engine  # noqa: E402
import pattern  # noqa: E402
import salvage  # noqa: E402


def _drive(job):
    tty, last = sys.stderr.isatty(), ''
    for _ in job.run():
        if tty and job.now != last:
            last = job.now
            sys.stderr.write('\r\033[K%3d%%  %s' % (job.progress * 100, last[:100]))
            sys.stderr.flush()
    if tty:
        sys.stderr.write('\r\033[K')


def _dump(path):
    keys = []
    for p, keys in engine.keys_from_dump(path):
        if sys.stderr.isatty():
            sys.stderr.write('\r\033[K%3d%%  키 %d 개' % (p * 100, len(keys)))
    if sys.stderr.isatty():
        sys.stderr.write('\r\033[K')
    return keys


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument('cmd', choices=['scan', 'analyze', 'recover', 'carve', 'keys'])
    a.add_argument('path')
    a.add_argument('--out', default='')
    a.add_argument('--originals', default='', help='백업 · 메일 첨부 등 온전한 원본이 있는 폴더')
    a.add_argument('--keys', default='', help='키 파일: 줄마다 [알고리즘] 키 [IV]')
    a.add_argument('--memdump', default='', help='감염된 채 떠 둔 메모리에서 AES 키를 찾아 써 봄')
    a.add_argument('--window', type=float, default=36, help='시각 씨앗: 파일 시각 앞뒤 몇 시간 (기본 36)')
    a.add_argument('--no-seeds', action='store_true', help='시각 씨앗 찾기를 건너뜀')
    o = a.parse_args()
    if o.cmd in ('recover', 'carve') and not o.out:
        a.error('--out 새 폴더 가 필요합니다')
    if o.cmd == 'keys':
        print('\n'.join(_dump(o.path)) or '찾지 못했습니다')
        return 0
    if o.cmd == 'carve':
        if os.path.isdir(o.out) and os.listdir(o.out):
            raise ValueError('결과 폴더가 비어 있지 않습니다: ' + o.out)
        n = 0
        for n, (p, why) in enumerate(salvage.carve(o.path, o.out), 1):
            print('%s  %s' % (os.path.relpath(p, o.out), why))
        print('%d 개를 찾았습니다' % n)
        return 0
    s = engine.Scan(o.path, o.originals, o.keys, o.window)
    r = engine.Recover(s, o.out, not o.no_seeds) if o.cmd == 'recover' else None      # 결과 폴더가 틀리면 검사 전에 알림
    _drive(s)
    if r:
        if o.memdump:
            r.keys += [('', bytes.fromhex(k), None) for k in _dump(o.memdump)]
        _drive(r)
    print('\n'.join(s.lines) + '\n')
    if o.cmd == 'analyze':
        for f in s.files:
            if f['state'] not in ('ok', 'weak', 'note', 'unknown'):
                print('\n'.join(pattern.text(s, f)) + '\n')
        return 0
    for f in s.files:
        res = engine.RESULT.get(f.get('result', ''), '')
        print('%s  %s  %s%s' % (f['map'], engine.STATES[f['state']][0], f['rel'], ' → ' + res if res else ''))
        print('    ' + (f['how'] + ' · ' + f['proof'] if f.get('how') else f['why']))
    for e in s.errors:
        print('읽지 못함: ' + e)
    if r:
        print('\n복구됨 %(ok)d (+겉만 확인 %(weak)d) · 부분 %(part)d · 못 함 %(no)d · 내용이 없어짐 %(gone)d' % r.counts)
        print('보고서: ' + os.path.join(o.out, 'report.txt'))
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main())
    except (ValueError, OSError, RuntimeError) as e:
        sys.exit('✖ %s' % e)
