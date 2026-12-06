#!/bin/bash
# The language layer's runs on Linux: build, self-test, shot runs, frame times. Steps, in order, as arguments:
#   configure                     cmake with BEDROCK_DEV_TOOLS=ON into $BUILD
#   build:<tag>                   builds the target bedrock; log to $OUT/build_<tag>.log
#   keep:<name>                   the binary copied to $BUILD/<name>
#   selftest:<tag>[:<binary>]     the self-test; log to $OUT/selftest_<tag>.log
#   shots:<tag>:<pct>[:<binary>]  the shot run with the text check; pictures to $SHOTS/<tag>_<pct>, its
#                                 output to $SHOTS/<tag>_<pct>.log
#   frames:<tag>[:<binary>]       after "probe:on": two windows painted 200 times each, three rounds;
#                                 the lines go to $OUT/frames.txt
#   probe:on / probe:off          the frame-time probe into the tree or out of it (frames_probe.py), build
#   lang:<file>:<code>            a language file to $BUILD/lang/<code>.tsv (beside the program)
#   set:NAME=VALUE / unset:NAME   the environment of the steps after it (BEDROCK_LANG=pseudo,
#                                 BEDROCK_TEXT_LIST=1, FONTCONFIG_FILE=...)
# From the environment: SRC (the tree), BUILD, SHOTS, OUT (folders), JOBS (8), and for the shot runs
# SCREEN (a Qt offscreen screen file: scripts/i18n/screen_5120x1440.json) and SLOWCLOCK (slowclock.so,
# built from scripts/i18n/slowclock.c) - without them the run still works, but windows are clamped to the
# small offscreen screen above 100 % and the clocks in the pictures differ from run to run.
set -u
: "${SRC:?the source tree}" "${BUILD:?the build folder}" "${SHOTS:?the pictures folder}" "${OUT:?the logs folder}"
JOBS=${JOBS:-8}
HERE=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$BUILD" "$SHOTS" "$OUT"
extra=()

build() {
    (cd "$BUILD" && cmake --build . --target bedrock -j"$JOBS") > "$OUT/build_$1.log" 2>&1
    local rc=$?
    echo "$(date +%T) build $1 exit $rc, errors $(grep -c ' error' "$OUT/build_$1.log"), warnings $(grep -c 'warning:' "$OUT/build_$1.log")"
    [ $rc -eq 0 ] || grep -E ' error' "$OUT/build_$1.log" | head -30
    return $rc
}

platform() {
    if [ -n "${SCREEN:-}" ] && [ -f "$SCREEN" ]; then echo "offscreen:configfile=$SCREEN"; else echo offscreen; fi
}

for step in "$@"; do
    IFS=: read -ra p <<< "$step"
    case "${p[0]}" in
        configure)
            (cd "$BUILD" && cmake "$SRC" -DCMAKE_BUILD_TYPE=Release -DBEDROCK_DEV_TOOLS=ON) > "$OUT/cmake.log" 2>&1 ||
                { echo "cmake failed"; tail -20 "$OUT/cmake.log"; exit 1; } ;;
        build)
            build "${p[1]}" || exit 1 ;;
        keep)
            cp "$BUILD/bedrock" "$BUILD/${p[1]}" && echo "kept ${p[1]}" ;;
        set)
            extra+=("${step#set:}") ;;
        unset)
            kept=()
            for v in ${extra[@]+"${extra[@]}"}; do [ "${v%%=*}" = "${p[1]}" ] || kept+=("$v"); done
            extra=(${kept[@]+"${kept[@]}"}) ;;
        lang)
            mkdir -p "$BUILD/lang" && cp "${p[1]}" "$BUILD/lang/${p[2]}.tsv" && echo "language file ${p[2]}" ;;
        selftest)
            log=$OUT/selftest_${p[1]}.log
            (cd "$BUILD" && env ${extra[@]+"${extra[@]}"} QT_QPA_PLATFORM=offscreen "./${p[2]:-bedrock}" --selftest) > "$log" 2>&1
            rc=$?
            echo "$(date +%T) selftest ${p[1]}: exit $rc, passed $(grep -c '\[PASS\]' "$log"), failed $(grep -c '\[FAIL\]' "$log"), $(grep -c '=== Self-test PASSED ===' "$log") PASSED line" ;;
        shots)
            dir=$SHOTS/${p[1]}_${p[2]}
            rm -rf "$dir"; mkdir -p "$dir"
            clock=()
            [ -n "${SLOWCLOCK:-}" ] && [ -f "$SLOWCLOCK" ] && clock=(LD_PRELOAD="$SLOWCLOCK" FAKE_EPOCH=1793260810)
            (cd "$BUILD" && env ${clock[@]+"${clock[@]}"} ${extra[@]+"${extra[@]}"} BEDROCK_TEXT_CHECK=1 \
                BEDROCK_SHOT_SCALE="${p[2]}" QT_QPA_PLATFORM="$(platform)" \
                timeout 1500 "./${p[3]:-bedrock}" --screenshot "$dir") > "$dir.log" 2>&1
            rc=$?
            echo "$(date +%T) shots ${p[1]} ${p[2]} % exit $rc, pngs $(ls "$dir"/*.png 2>/dev/null | wc -l), text check findings: $(grep -E '^TEXTCHECK (CUT|CLIPPED|OVERLAP|SPLIT)' "$dir.log" | cut -d' ' -f2 | sort | uniq -c | tr -s ' \n' ' ')" ;;
        probe)
            if [ "${p[1]}" = on ]; then python3 "$HERE/frames_probe.py" "$SRC" || exit 1
            else python3 "$HERE/frames_probe.py" "$SRC" undo || exit 1; fi
            build "probe_${p[1]}" || exit 1 ;;
        frames)
            dir=$SHOTS/_frames
            for round in 1 2 3; do
                rm -rf "$dir"; mkdir -p "$dir"
                (cd "$BUILD" && env ${extra[@]+"${extra[@]}"} BEDROCK_SHOT_ONLY=frames BEDROCK_LANG_FRAMES=1 \
                    BEDROCK_SHOT_SCALE=100 QT_QPA_PLATFORM="$(platform)" \
                    timeout 600 "./${p[2]:-bedrock}" --screenshot "$dir") 2>&1 | grep '^FRAMES' |
                    sed "s/^/${p[1]} round $round: /"
            done | tee -a "$OUT/frames.txt"
            rm -rf "$dir" ;;
        *) echo "unknown step $step"; exit 2 ;;
    esac
done
echo "all done $(date +%T)"
