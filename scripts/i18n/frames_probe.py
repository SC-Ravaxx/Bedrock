# The frame-time probe, for a measurement only - never committed: after blueprints.png and whats_new.png the
# window is painted 200 times and the time and the lookups of one painting are printed (FRAMES ...);
# BEDROCK_SHOT_ONLY=frames runs just those two stretches. A run without BEDROCK_LANG_FRAMES is unchanged.
#   python3 scripts/i18n/frames_probe.py <tree>         put it in
#   python3 scripts/i18n/frames_probe.py <tree> undo    take it out
import os
import sys

root = sys.argv[1]
undo = len(sys.argv) > 2 and sys.argv[2] == 'undo'
BEGIN, END = '    // FRAMES-PROBE-BEGIN\n', '    // FRAMES-PROBE-END\n'


def block(handle, direct, name):
    return (BEGIN +
            '    if (DEV_ENV("BEDROCK_LANG_FRAMES")) {\n'
            '        bool framesOk = true;\n'
            '        const int rounds = 200;\n'
            f'        for (int i = 0; i < 20; i++) grab({handle}, {direct}, framesOk);\n'
            '        const unsigned long long lookedUp = SCMiner::Lang::lookups();\n'
            '        const auto framesStart = std::chrono::steady_clock::now();\n'
            f'        for (int i = 0; i < rounds; i++) grab({handle}, {direct}, framesOk);\n'
            '        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - framesStart).count() / rounds;\n'
            f'        std::printf("FRAMES {name}: %.3f ms a frame over %d, %.1f lookups a frame\\n", ms, rounds,\n'
            '                    (double)(SCMiner::Lang::lookups() - lookedUp) / rounds);\n'
            '        std::fflush(stdout);\n'
            '    }\n' + END)


def edit(rel, pairs):
    path = os.path.join(root, rel)
    src = open(path, encoding='utf-8', newline='').read()
    while BEGIN in src:
        a = src.index(BEGIN)
        b = src.index(END, a) + len(END)
        src = src[:a] + src[b:]
    src = src.replace('#include "Lang.h"  // frames probe\n#include <chrono>  // frames probe\n', '')
    if not undo:
        for anchor, add in pairs:
            if src.count(anchor) != 1:
                sys.exit(f'{rel}: anchor {anchor[:60]!r} found {src.count(anchor)} times')
            src = src.replace(anchor, anchor + add)
        first = src.index('#include')
        src = src[:first] + '#include "Lang.h"  // frames probe\n#include <chrono>  // frames probe\n' + src[first:]
    open(path, 'w', encoding='utf-8', newline='').write(src)
    print(('undone ' if undo else 'patched ') + rel)


edit('src/dev/ShotsBlueprints.cpp', [
    ('    if (gui.craftingHandle()) shoot(gui.craftingHandle(), "blueprints.png", true);\n',
     block('gui.craftingHandle()', 'true', 'blueprints')),
])
main = open(os.path.join(root, 'src/dev/ShotsMainWindow.cpp'), encoding='utf-8', newline='').read()
anchor = next((line + '\n' for line in main.split('\n') if '"whats_new.png"' in line and 'shoot(' in line), None)
if anchor is None:
    sys.exit('no whats_new.png shot found')
handle = anchor.split('shoot(')[1].split(',')[0].strip()
direct = 'true' if anchor.rstrip().endswith('true);') else 'false'
edit('src/dev/ShotsMainWindow.cpp', [(anchor, block(handle, direct, 'whats_new'))])
edit('src/dev/DevShots.cpp', [
    ('        if (std::string(only) == "news") {\n            run.shootNews();\n            return 0;\n        }\n',
     BEGIN + '        if (std::string(only) == "frames") {\n            run.shootMainWindow();\n'
     '            run.shootMainCards();\n            run.shootBlueprints();\n            return 0;\n        }\n' + END),
])
