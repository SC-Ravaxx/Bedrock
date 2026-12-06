#!/bin/bash
# A machine for the language layer's proofs, on an Ubuntu older than the build needs (24.04 has OpenCV 4.6;
# the build wants 4.10 with dnn): a docker image of Ubuntu 26.04 with what README.md's "Linux" section names,
# Tesseract (developer builds link it), Pillow for shots_proof.py, and the fonts. Steps, as arguments:
#   image            starts dockerd if none answers, builds the image bedrock-i18n (some minutes)
#   slowclock        builds $WORK/out/slowclock.so (linux_runs.sh's SLOWCLOCK) in the image
#   run '<command>'  runs a command in the image: the repository and $WORK mounted at the same paths,
#                    the working folder $WORK, JOBS=4
# From the environment: REPO (the clone, default: the repository this script is in), WORK (the folder for
# trees, builds, pictures and logs - outside the repository; default $HOME/i18nwork).
# The CJK fonts (fonts-noto-cjk) are in the image but out of fontconfig's path, so that English pictures are
# drawn without them; a run that wants them sets FONTCONFIG_FILE=/opt/cjk/fonts-cjk.conf.
# Then, per proof (see NOTES.md, "This machine"):
#   python3 scripts/i18n/trees.py $REPO <commit> $WORK/trees/plain $WORK/trees/wrapped
#   linux_setup.sh run 'SRC=$WORK/trees/plain BUILD=$WORK/build_base ... bash $REPO/scripts/i18n/linux_runs.sh ...'
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
REPO=${REPO:-$(cd "$HERE/../.." && pwd)}
WORK=${WORK:-$HOME/i18nwork}
IMAGE=bedrock-i18n
mkdir -p "$WORK/out"

for step in "$@"; do
    case "$step" in
        image)
            if ! docker info > /dev/null 2>&1; then
                (nohup dockerd > "$WORK/out/dockerd.log" 2>&1 &)
                for _ in $(seq 30); do docker info > /dev/null 2>&1 && break; sleep 1; done
            fi
            ctx=$(mktemp -d)
            cat > "$ctx/Dockerfile" << 'EOF'
FROM ubuntu:26.04
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends build-essential cmake ninja-build pkg-config \
    qt6-base-dev libopencv-dev libzstd-dev libx11-dev libxcomposite-dev libxext-dev libxfixes-dev libxcb1-dev \
    libtesseract-dev tesseract-ocr-eng libleptonica-dev python3 python3-pil fontconfig fonts-dejavu-core \
    fonts-liberation fonts-noto-cjk git
RUN mkdir -p /opt/cjk && mv /usr/share/fonts/opentype/noto /opt/cjk/ && fc-cache -f && \
    printf '<?xml version="1.0"?>\n<!DOCTYPE fontconfig SYSTEM "fonts.dtd">\n<fontconfig>\n<include>/etc/fonts/fonts.conf</include>\n<dir>/opt/cjk</dir>\n<cachedir>/tmp/fc-cjk</cachedir>\n</fontconfig>\n' > /opt/cjk/fonts-cjk.conf
EOF
            docker build --network host -t "$IMAGE" "$ctx" > "$WORK/out/image.log" 2>&1
            rm -rf "$ctx"
            docker run --rm "$IMAGE" bash -c 'echo "OpenCV $(pkg-config --modversion opencv4), Qt $(pkg-config --modversion Qt6Core), Tesseract $(pkg-config --modversion tesseract), $(gcc --version | head -1)"' ;;
        slowclock)
            "$0" run "gcc -shared -fPIC -O2 -o $WORK/out/slowclock.so $REPO/scripts/i18n/slowclock.c -ldl && echo slowclock.so built" ;;
        run)
            ;;
        *)
            if [ "${prev:-}" = run ]; then
                docker run --rm --network host -v "$REPO:$REPO" -v "$WORK:$WORK" -w "$WORK" -e JOBS=4 -e REPO="$REPO" \
                    -e WORK="$WORK" "$IMAGE" bash -c "$step"
            else
                echo "unknown step $step"; exit 2
            fi ;;
    esac
    prev=$step
done
