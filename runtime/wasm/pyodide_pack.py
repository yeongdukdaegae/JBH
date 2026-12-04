#!/usr/bin/env python3
"""Pyodide 꾸러미 (npm 의 pyodide · package/ 폴더) → jbpy.js (HTML · APK 게임에 jdh build html 이 넣음)
   python3 runtime/wasm/pyodide_pack.py <pyodide 폴더> <나갈 jbpy.js>"""
import sys, os, gzip, base64, json
src, out = sys.argv[1], sys.argv[2]
here = os.path.dirname(os.path.abspath(__file__))
def gz(n):
    with open(os.path.join(src, n), 'rb') as f: b = f.read()
    return base64.b64encode(gzip.compress(b, 9, mtime=0)).decode()
ver = json.load(open(os.path.join(src, 'package.json'), encoding='utf-8'))['version']
files = {'version': ver, 'asm': gz('pyodide.asm.js'), 'mjs': gz('pyodide.mjs'), 'wasm': gz('pyodide.asm.wasm'), 'std': gz('python_stdlib.zip'),
         'lock': open(os.path.join(src, 'pyodide-lock.json'), encoding='utf-8').read()}
tpl = open(os.path.join(here, 'jbpy.js'), encoding='utf-8').read()
open(out, 'w', encoding='utf-8').write(tpl.replace('/*__JBPY_FILES__*/', json.dumps(files)))
print('jbpy.js', ver, round(os.path.getsize(out) / 1048576, 1), 'MB')
