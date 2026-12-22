"""Run inside the build image against a disposable copy of Jet2."""
import os
from pathlib import Path
import sys

sys.path.insert(0, os.getcwd())
import build as jet

target = 'aarch64-linux-gnu'
jet.SYSROOTS[target] = Path('/')
jet.tool = lambda name: '/usr/lib/llvm-20/bin/' + name
jet.target_flags = lambda t: ['--target=' + target, '-mcpu=cortex-a53', '-g0', '-DNDEBUG']
jet.fetch.HEADERS = Path('/src/.local/headers/include')
jet.XDK_INCLUDE = Path('/sdk')
jet.WINDOWS_ONLY.update(['gpu_vulkan.cpp', 'dxc.cpp'])
jet.EXE = 'jsrf'
jet.VARIANT = ''
jet.BUILD.mkdir(exist_ok=True)
(jet.BUILD / "errors.txt").unlink(missing_ok=True)
jet.OUT.mkdir(parents=True, exist_ok=True)
jet.sync_shadow()
jet.virtual_aliases()
objs = jet.compile_game(dict(os.environ), target)
jet.link_posix(dict(os.environ), target, objs)
