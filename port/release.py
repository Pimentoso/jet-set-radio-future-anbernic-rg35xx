"""Remove developer instrumentation from the disposable release source tree."""
from pathlib import Path
import re


def apply(root, replace):
    # The upstream controller recorder also snapshots saves, before main().
    # Disable it in the executable, including when started without the launcher.
    (root / 'host/inputlog.cpp').write_text("""#include "inputlog.h"
void InputLogPad(int, LogPad &) {}
DWORD InputLogMask(DWORD mask) { return mask; }
void InputLogFrame() {}
LogPad InputLogShown(int) { return {}; }
bool InputLogCopy(const char *, FILE *, size_t) { return false; }
bool InputReplaying() { return false; }
""")
    # Keep normal controller teardown and fatal messages, without retaining
    # a flight recorder, rotating logs, saving crash reports or installing
    # handlers for deliberate test crashes.
    log = root / 'host/log.cpp'
    text = log.read_text()
    machine = text[text.index('#ifdef _WIN32\n// A value of the registry'):text.index('// A time as the logs')]
    log.write_text(text[:text.index('// The last lines logged')] + machine + r'''
void HostLog(const char *, ...) {}
void HostEvent(const char *, ...) {}
void HostGameEvent(const char *, ...) {}
void HostFrameRecord() {}
void HostRecentLog(FILE *) {}
void HostDumpThread(void *) {}
void HostDumpOtherThreads() {}
void HostKeepCrashFilter() {}
extern "C" void HostLogLine(const char *) {}
extern "C" void HostLogStack(const char *) {}
void HostInputEnd();
void HostLogEnded(const char *) { HostInputEnd(); }
void HostFatal(const char *format, ...) {
    va_list args;
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
    fputc('\n', stderr);
    ExitProcess(1);
}
''')

    for key, name in [(12, 'dump'), (10, 'burst')]:
        replace('host/sdlwindow.cpp', f'\t\tif (key == VK_F{key}) g_{name}Requested = true;\n', '')

    # Strip the call sites too, especially the per-draw and per-frame work.
    device = root / 'host/device.cpp'
    text = device.read_text()

    def cut(start, end, replacement=''):
        nonlocal text
        a = text.index(start)
        b = text.index(end, a)
        text = text[:a] + replacement + text[b:]

    cut('\tstatic const bool view = getenv("JSRF_HDRVIEW")', '\tg_gpu->EndFrame(')
    cut('\tTestFrame();', '\tHostLogWhere();')
    cut('\tHostFrameRecord();', '\tHostPumpMessages();')
    cut('\t// a frame that took longer than two refreshes', '\n}\n\n// Two things every renderer')
    cut('\t\ts_stats.draws++;', '\t\tif (r.copyTo)')
    cut('\t\t// DEBUG: JSRF_SKIP=', '\t\tg_gpu->Submit(d);')
    cut('static bool Dumping() {', 'static void DumpDraw(', 'static bool Dumping() { return false; }\n\n')
    cut('void HostShaderFailed(', '// Shaders compile on worker threads', r'''void HostShaderFailed(const std::string &, const char *errors) {
    fprintf(stderr, "Shader failed: %.1500s\n", errors);
}

''')
    device.write_text(text)
    replace('host/device.cpp', '\ts_frameStats.made++;', '')
    replace('host/device.cpp', '\tg_spentCount[SPENT_COMPILE]++;', '')
    textures = root / 'host/textures.cpp'
    lines = textures.read_text().splitlines(keepends=True)
    textures.write_text(''.join(line for line in lines if not any(x in line for x in
                           ('start = HostSeconds();', 'g_spent[', 'g_spentCount['))))

    # Compile test-only environment reads as absent. Keep runtime settings,
    # storage overrides and network configuration. Never touch the submodule.
    debug = set('''AUTO BACKGROUND BLOCKING BOUNDS BURST CAPTURE COVER COVER_OUT CRASH
        DUMP EXIT FILES GLOBALDUMP GUARD HASHLOG HDRVIEW HUD INPUTLOG MODEL_TEST MOUSE
        MUSICONLY NET_KEEP NET_NORELAUNCH NET_MISSION NOBC NODYNAMIC NOPUSH ONLY PROFILE PROFILE_SKIP RECORD
        REPLAY REPLAY_HANDOVER REPORT SETTING SHOT SKIP SLOW SOUNDDUMP SOUNDSTATS START
        TARGETLOG TEXDUMP TOWER TOWER_RAILS TRACE VIEW VKDEBUG WALLS'''.split())
    def disable(match):
        key = match[1]
        return '((char *)nullptr)' if key in debug or key.startswith('TEST_') else match[0]

    for folder in ('host', 'src'):
        for source in (root / folder).rglob('*.cpp'):
            data = source.read_text(encoding='latin-1')
            updated = re.sub(r'\bgetenv\("JSRF_(\w+)"\)', disable, data)
            if updated != data:
                source.write_text(updated, encoding='latin-1')
