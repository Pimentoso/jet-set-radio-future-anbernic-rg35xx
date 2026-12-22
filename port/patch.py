from pathlib import Path
import sys

diagnostics = sys.argv[1:] == ['--diagnostics']
root = Path('build/diagnostics' if diagnostics else 'build/work')


def replace(file, old, new):
    p = root / file
    s = p.read_text()
    assert old in s, old
    p.write_text(s.replace(old, new))


replace('build.py', "elif target != ANDROID:", "elif target not in (ANDROID, 'aarch64-linux-gnu'):")
replace('build.py', "'-lvulkan'", "'-lGLESv2', '-ldl', '-pthread'")
# Jet2 keeps its SDL3 event window, while display.c owns the physical screen.
replace('host/sdlwindow.cpp', 'const SDL_WindowFlags api = SDL_WINDOW_VULKAN;', 'const SDL_WindowFlags api = 0;')
replace('host/sdlwindow.cpp', 'if (!SDL_Init(SDL_INIT_VIDEO))', '''
    SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "dummy", SDL_HINT_OVERRIDE);
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (!SDL_Init(SDL_INIT_VIDEO))''')
replace('host/sdlwindow.cpp', 'g_window && SDL_GetKeyboardFocus() == g_window', 'g_window != nullptr')
replace('build.py', 'android_includes() if target == ANDROID', 'android_includes() if target == "aarch64-linux-gnu"')
replace('build.py', "NDK / 'sysroot/usr/include/c++/v1'", "Path('/usr/lib/llvm-20/include/c++/v1')")
replace('build.py', "return [f'-I{own}', '-idirafter', str(X64_FUNCS / 'android')]", "return [f'-I{own}']")
replace('build.py', "'-lGLESv2'", "'display.o', '-L/usr/local/lib', '-L.', '-ltranslate', '-lGLESv2'")
replace('host/pads.cpp', 's.lt = trigger(SDL_GAMEPAD_AXIS_LEFT_TRIGGER);', '''
    if ((s.buttons & (1 << START)) &&
        SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_GUIDE)) {
        SDL_Event quit = {};
        quit.type = SDL_EVENT_QUIT;
        SDL_PushEvent(&quit);
    }
    s.lt = trigger(SDL_GAMEPAD_AXIS_LEFT_TRIGGER);''')
# Linux AArch64 mappings may be above the 47-bit limit assumed by Jet2.
replace('host/posix/memory.cpp', '1ull << (47 - 16)', '1ull << (48 - 16)')
replace('host/gpu.h', 'Device * CreateVulkan(', 'Device * CreateGLES(')
replace('host/device.cpp', 'gpu::CreateVulkan(', 'gpu::CreateGLES(')
replace('host/device.cpp', 'Vulkan could not be started. Jet2 needs a graphics card with Vulkan 1.1: try updating its driver. The log says what was missing.', 'Cannot start OpenGL ES 3. Check SDL video and the GPU driver.')

from cache import apply
apply(root / 'host')
replace('host/sound.cpp','if (s_gpLoaded && !s_gpFailed) {','if (XboxDsp() && s_gpLoaded && !s_gpFailed) {')
p=root / 'host/device.cpp'
s=p.read_text()
a=s.index('\tTarget * front = ColourTarget(s_frontSurface);')
b=s.index('\tg_gpu->EndFrame(',a)
s=s[:a]+'''    // MGameGL only queries the front buffer descriptor. It never samples its pixels.
'''+s[b:]
p.write_text(s)

# Retain the original Xbox inputs without Jet2's controller shortcuts.
for shortcut in ('FreeCamInput(pad);', 'HudInput(pad);', 'MusicSkipInput(p);'):
    replace('host/input.cpp', '\t\t' + shortcut + '\n', '')

# Use a separate program for the boost ghost. Ordinary textures need one
# bilinear fetch and never use the two rings of blur samples.
replace('host/xd3d.h', 'constexpr int PIXEL_OPAQUE', 'constexpr int PIXEL_BLUR = 0x800;\nconstexpr int PIXEL_OPAQUE')
replace('host/device.cpp', 'gpu::Shader * pixel = PixelShader(pixelKey);', '''for (int i = 0; i < 4; ++i)
        if (blur[i][0] != 0) pixelKey[4 + i] |= PIXEL_BLUR;
    gpu::Shader * pixel = PixelShader(pixelKey);''')
replace('host/shaders.cpp', 'if (dimension != 3 && dimension != 6)\n\t\t\tAdd(s, "float4 Fetch', r'''if (dimension != 3 && dimension != 6 && !(key[4 + i] & PIXEL_BLUR))
            Add(s, "float4 Fetch%d(float2 uv) { return texture%d.Sample(sampler%d, uv); }\n", i, i, i);
        else if (dimension != 3 && dimension != 6)
            Add(s, "float4 Fetch''')


if not diagnostics:
    import release
    release.apply(root, replace)
