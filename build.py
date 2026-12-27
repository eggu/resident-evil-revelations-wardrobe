#!/usr/bin/env python3
"""Build dist/RERev.Wardrobe.asi (i686 MinGW) and run the host tests. MinHook and Dear ImGui are in vendor/."""
from pathlib import Path
import hashlib
import json
import os
import shutil
import subprocess
from concurrent.futures import ThreadPoolExecutor

root = Path(__file__).resolve().parent
prefix = '-ffile-prefix-map=' + str(root.parent) + '=.'  # reproducible builds without the local checkout path
build = root / 'build'
build.mkdir(exist_ok=True)
dist = root / 'dist'
dist.mkdir(exist_ok=True)
vendor = root / 'vendor'
mini, imgui = vendor / 'minhook', vendor / 'imgui'
tests = ('test_rerev', 'test_arc', 'test_live', 'test_parts', 'test_tints', 'test_hook_chain', 'test_cache_evict', 'test_shape', 'test_presets', 'test_lang')


def host_test(test):
    subprocess.run(['c++', '-std=c++17', '-Wall', '-Wextra', str(root / f'tests/{test}.cpp'), str(root / 'src/lang.cpp'), '-o', str(build / test)], check=True)
    subprocess.run([str(build / test)], check=True, cwd=root)


pool = ThreadPoolExecutor(os.cpu_count())
list(pool.map(host_test, tests))
objects = []
for source in [mini / 'src/buffer.c', mini / 'src/hook.c', mini / 'src/trampoline.c', mini / 'src/hde/hde32.c']:
    out = build / (source.stem + '.o')
    subprocess.run(['i686-w64-mingw32-gcc', '-O2', prefix, '-c', '-I' + str(mini / 'include'), str(source), '-o', str(out)], check=True)
    objects.append(str(out))
# Phases 1-3 (costume mods; select screen models; live textures, Parts, Repaint): the RE5 Wardrobe modules not ported
# yet are not_ported.cpp's stubs.
sources = [root / f'src/{n}.cpp' for n in ['main', 'selection', 'redirect', 'panel', 'overlay', 'cache', 'live_textures', 'live_shape', 'parts', 'tints', 'chara_sel', 'body_shape', 'presets', 'lang', 'not_ported']] + [
    imgui / n for n in ['imgui.cpp', 'imgui_draw.cpp', 'imgui_tables.cpp', 'imgui_widgets.cpp', 'backends/imgui_impl_dx9.cpp', 'backends/imgui_impl_win32.cpp']]
flags = ['-std=c++17', '-O2', prefix, '-Wall', '-Wextra', '-mstackrealign', '-msse2', '-mfpmath=sse',
         '-I' + str(imgui), '-I' + str(imgui / 'backends'), '-I' + str(mini / 'include')]


def compile_source(source):
    out = build / (source.stem + '.o')
    subprocess.run(['i686-w64-mingw32-g++', *flags, '-c', str(source), '-o', str(out)], check=True)
    return str(out)


objects = list(pool.map(compile_source, sources)) + objects
asi = dist / 'RERev.Wardrobe.asi'
subprocess.run(['i686-w64-mingw32-g++', '-shared', '-static', '-Wl,--no-insert-timestamp', '-Wl,--image-base,0x64a00000', *objects,
                '-ld3d9', '-ldinput8', '-ldxguid', '-ldwmapi', '-limm32', '-lgdi32', '-o', str(asi)], check=True)
shutil.copy2(root / 'RERev.Wardrobe.ini', dist / 'RERev.Wardrobe.ini')
(build / 'build-report.json').write_text(json.dumps({'asi_sha256': hashlib.sha256(asi.read_bytes()).hexdigest()}, indent=2) + '\n')
print(asi)
