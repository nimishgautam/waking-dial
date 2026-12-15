#!/usr/bin/env bash
set -euo pipefail

cd -- "$(dirname -- "${BASH_SOURCE[0]}")"
root=$PWD
sdk_version=4.44
pebble=${PEBBLE:-"$root/.venv/bin/pebble"}
python=${PYTHON:-python3}
export XDG_DATA_HOME=${XDG_DATA_HOME:-"$root/.venv/share"}

case "${1:-build}" in
    setup)
        uv venv --python 3.12 .venv
        UV_CACHE_DIR="$root/.venv/cache" uv pip install --python .venv/bin/python -r requirements.txt
        "$pebble" sdk install "$sdk_version"
        ;;
    check)
        work=$(mktemp -d)
        trap 'rm -rf -- "$work"' EXIT
        PYTHONPATH=. "$python" -B tests/zones_test.py
        "$python" tools/generate_agenda_palette.py "$work/agenda_palette.h"
        build_model_test() {
            "$python" tools/generate_zones.py "$work/day_zones.h" "$1"
            "${CC:-cc}" -std=c99 -Wall -Wextra -Werror -pedantic -Isrc/c -I"$work" \
                src/c/{model,day,agenda,pulse,weather,settings}.c tests/model_test.c -o "$work/model-test"
        }
        build_model_test resources/day-zones.json
        "$work/model-test" --live
        build_model_test tests/day-zones.json
        "$work/model-test"
        ;;
    build)
        headers=$("$pebble" sdk include-path emery --sdk "$sdk_version")
        sdk=$(cd -- "$headers/../../../.." && pwd)
        project="$root/build/waking-dial"
        mkdir -p "$project"/src/{c,js}
        cp -- wscript package.json "$project/"
        cp -- src/c/*.[ch] "$project/src/c/"
        "$python" tools/generate_zones.py "$project/src/c/day_zones.h"
        "$python" tools/generate_agenda_palette.py "$project/src/c/agenda_palette.h"
        cat src/js/{calendar,pebble-js-app,settings,weather}.js >"$project/src/js/pebble-js-app.js"
        (
            cd -- "$project"
            # Waf can build native C directly with the SDK toolchain.
            export PATH="$sdk/toolchain/arm-none-eabi/bin:$PATH"
            export NODE_PATH="$sdk/node_modules"
            export NOCLIMB=1
            "$sdk/.venv/bin/python" "$sdk/sdk-core/pebble/waf" configure
            "$sdk/.venv/bin/python" "$sdk/sdk-core/pebble/waf" build
        )
        bundle="$project/build/waking-dial.pbw"
        "$python" tests/check_bundle.py "$bundle" package.json
        output="$root/build/Waking Dial.pbw"
        staged=$(mktemp "$root/build/.pbw.XXXXXX")
        trap 'rm -f -- "$staged"' EXIT
        cp -- "$bundle" "$staged"
        chmod 644 "$staged"
        mv -f -- "$staged" "$output"
        printf 'Ready: %s\n' "$output"
        ;;
    *)
        printf '%s\n' 'Usage: ./build.sh [setup|check|build]' >&2
        exit 2
        ;;
esac
