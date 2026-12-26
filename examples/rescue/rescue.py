#!/usr/bin/env python3
"""Rescue 명령줄 판 — 화면 없이 (서버 · 복구용 리눅스 USB). 같은 엔진 (lib/) 을 씀

  python3 rescue.py scan    <폴더> [--originals 원본폴더]
  python3 rescue.py analyze <폴더> [--originals 원본폴더]           암호화 양상을 파일마다 자세히
  python3 rescue.py recover <폴더> --out <새 폴더> [--originals 원본폴더] [--keys 키파일] [--memdump 덤프] [--pubkey 공개키] [--window 시간] [--no-seeds]
  python3 rescue.py carve   <디스크 이미지> --out <새 폴더>          지워진 원본 찾기
  python3 rescue.py keys    <메모리 덤프 · hiberfil.sys> [--pubkey 공개키] [--out 새 폴더]   AES 키 · RSA 소수 찾기
  python3 rescue.py hiber   <hiberfil.sys> --out <새 파일>       절전 파일을 풀어 날 메모리로 (페이지 차례는 원래 주소가 아님)
  python3 rescue.py guard   <지킬 폴더[;폴더…]> --out <덤프 · 격리 폴더> [--yes] [--isolate]
                            극절전으로 지킴 → 낯선 프로세스가 키를 만들거나 폴더를 잠그기 시작하면
                            안내 · 멈춤 · 통신 끊기 · 메모리 뜨기 · 대조 → (묻고 · --yes 면 확실할 때 바로) 끝내고 격리
  python3 rescue.py guard --scan                                 지금 도는 프로세스 중 수상한 것 (미끼 없이 · 2 초 지켜봄)
  python3 rescue.py guard --release <pid> · --restore <격리 파일>  잘못 잡았을 때 되돌림
"""
import argparse
import os
import sys
import time

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), 'lib'))
import engine  # noqa: E402
import guard  # noqa: E402
import hiber  # noqa: E402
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


def _keys(o):
    ks = _dump(o.path)
    print('AES 키 %d 개' % len(ks) + ''.join('\n  ' + k for k in ks))
    pubs = [engine.rsakey.load_public(o.pubkey)] if o.pubkey else engine.rsakey.moduli_in_dump(o.path)
    if o.pubkey and not pubs[0]:
        raise ValueError('공개키로 읽을 수 없습니다: ' + o.pubkey)
    found = {}
    for _, found in engine.rsakey.find_primes(o.path, pubs):
        pass
    print('RSA 공개키 %d 개로 소수를 찾음 (%s)' % (len(pubs), '준 공개키' if o.pubkey else '덤프 안의 키 묶음'))
    for n, e in pubs:
        if n in found:
            k = engine.rsakey.Private(n, e, *found[n])
            print('  RSA-%d 개인키를 되살림 — %s' % (n.bit_length(), k.where))
            if o.out:
                os.makedirs(o.out, exist_ok=True)
                for name, b in (('RSA-%d_%08x.pem' % (n.bit_length(), n & 0xffffffff), k.pem()), ('00000000.dky', k.blob())):
                    with open(os.path.join(o.out, name), 'xb') as h:
                        h.write(b)
                print('  저장: ' + o.out)
    if not found:
        print('  찾지 못함 — 재부팅했거나 메모리가 다시 쓰였으면 남아 있지 않습니다')
    return 0


def _guard(o):
    if o.restore:
        print('되돌림: ' + guard.restore(o.restore))
        return 0
    if o.release:
        guard.os_().resume(o.release)
        print('다시 돌림: pid %d (Windows 방화벽 규칙 "Rescue 차단 …" 은 guard-log.txt 를 보고 지우세요)' % o.release)
        return 0
    out = o.out or os.path.join(os.path.expanduser('~'), 'rescue-guard')
    if o.scan:
        g = guard.Guard([], out)
        g.start(low_power=False)
        p0 = g.os.procs()
        time.sleep(2)
        sus = g.suspects(g.os.procs(), {p: d['writes'] for p, d in p0.items()})
        for s in sus:
            print('%6d  %3d 점  %s\n        %s\n        %s' % (s['pid'], s['score'], s['name'], s['target'], ' · '.join(s['why'])))
        print('수상한 프로세스 %d 개 (점수가 높다고 랜섬웨어인 것은 아님 — 미끼를 두고 지키려면 guard <폴더> --out <폴더>)' % len(sus))
        g.stop()
        return 0
    if not o.path or not o.out:
        raise ValueError('guard <지킬 폴더> --out <덤프 · 격리 폴더> 가 필요합니다')
    g = guard.Guard(o.path.split(';'), o.out, auto=o.yes, isolate=o.isolate, notify=lambda m: print('\n' + m, flush=True))
    g.start()
    print('지키는 중 (%s · %s) — 미끼 %d 개 · 그만두려면 Ctrl+C' % (g.mode, g.power, len(g.baits)))
    try:
        while True:
            g.wait(o.interval)
            for s in g.tick():
                print('    한 일: %s' % ' · '.join(s['state']))
                if s['dump']:
                    print('    복구: rescue.py recover <당한 폴더> --out <새 폴더> --memdump "%s"' % s['dump'])
                if o.yes and (s['strong'] or s['pid'] in g.watching):
                    continue                                    # 이미 끝내고 격리함 · 의심 낮음이라 지켜보며 다시 돌림
                q = input('    [k] 끝내고 격리 · [w] 지켜보며 다시 돌림 · [r] 잘못 잡음 — 다시 돌림 · [t] 다시 돌리고 앞으로 믿음 · [Enter] 멈춘 채로 둠 > ').strip().lower()
                if q == 'k':
                    print('    ' + ' · '.join(g.finish(s['pid'])['state'][-2:]))
                elif q == 'w':
                    g.release(s['pid'], watch=True)
                    print('    지켜보며 다시 돌림 — 파일 형식을 지우거나 미끼를 건드리면 바로 다시 멈춤')
                elif q in ('r', 't'):
                    g.release(s['pid'], trust=q == 't')
                    print('    다시 돌림' + (' · 앞으로 믿음 (믿는-프로그램.txt)' if q == 't' else ''))
    except (KeyboardInterrupt, EOFError):
        pass
    finally:
        g.stop()
        print('\n그만 지킴 — 기록: %s' % os.path.join(g.out, 'guard-log.txt'))
    return 0


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument('cmd', choices=['scan', 'analyze', 'recover', 'carve', 'keys', 'hiber', 'guard'])
    a.add_argument('path', nargs='?', default='')
    a.add_argument('--yes', action='store_true', help='guard: 묻지 않고 끝내고 격리')
    a.add_argument('--isolate', action='store_true', help='guard: 잡으면 기계 전체의 통신도 끊음')
    a.add_argument('--scan', action='store_true', help='guard: 미끼 없이 지금 수상한 프로세스만 봄')
    a.add_argument('--release', type=int, default=0, help='guard: 잘못 멈춘 프로세스를 다시 돌림')
    a.add_argument('--restore', default='', help='guard: 격리 파일을 원래 자리로')
    a.add_argument('--interval', type=float, default=1.0, help='guard: 알림이 없을 때 깨는 간격 (초)')
    a.add_argument('--out', default='')
    a.add_argument('--originals', default='', help='백업 · 메일 첨부 등 온전한 원본이 있는 폴더')
    a.add_argument('--keys', default='', help='키 파일: 줄마다 [알고리즘] 키 [IV]')
    a.add_argument('--memdump', default='', help='감염된 채 (재부팅 전) 떠 둔 메모리에서 AES 키 · RSA 소수를 찾아 써 봄')
    a.add_argument('--pubkey', default='', help='RSA 공개키 (PEM · DER · WannaCry 의 00000000.pky) — 덤프에서 이 키의 소수를 찾음')
    a.add_argument('--window', type=float, default=36, help='시각 씨앗: 파일 시각 앞뒤 몇 시간 (기본 36)')
    a.add_argument('--no-seeds', action='store_true', help='시각 씨앗 찾기를 건너뜀')
    o = a.parse_args()
    if o.cmd == 'guard':
        return _guard(o)
    if not o.path:
        a.error('폴더 · 파일을 적어 주세요')
    if o.cmd in ('recover', 'carve', 'hiber') and not o.out:
        a.error('--out 새 폴더 가 필요합니다')
    if o.cmd == 'hiber':
        st = {}
        for p, st in hiber.unpack(o.path, o.out):
            if sys.stderr.isatty():
                sys.stderr.write('\r\033[K%3d%%' % (p * 100))
        print(hiber.describe(st))
        return 0 if st['bytes'] else 1
    if o.cmd == 'keys' and hiber.looks(o.path):          # 절전 파일 → 잠깐 풀어 두고 찾은 뒤 지움
        import tempfile
        if o.out:
            os.makedirs(o.out, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=o.out or None) as tmp:
            raw, st = os.path.join(tmp, 'hiber.raw'), {}
            for _, st in hiber.unpack(o.path, raw):
                pass
            print('절전 파일: ' + hiber.describe(st))
            o.path = raw
            return _keys(o)
    if o.cmd == 'keys':
        return _keys(o)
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
            r.dumps.append(o.memdump)
        if o.pubkey:
            k = engine.rsakey.load_public(o.pubkey)
            if not k:
                raise ValueError('공개키로 읽을 수 없습니다: ' + o.pubkey)
            r.pubs.append(k + (os.path.basename(o.pubkey),))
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
        print(''.join('\n' + x for x in r.memo))
        print('\n복구됨 %(ok)d (+겉만 확인 %(weak)d) · 부분 %(part)d · 못 함 %(no)d · 내용이 없어짐 %(gone)d' % r.counts)
        print('보고서: ' + os.path.join(o.out, 'report.txt'))
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main())
    except (ValueError, OSError, RuntimeError) as e:
        sys.exit('✖ %s' % e)
