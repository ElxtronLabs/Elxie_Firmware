#!/usr/bin/env bash
# PC tests for the companion profile link service (profile.beginLink / profile.link logic).
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
source_dir="$here/../../src"
build="$(mktemp -d)"
trap 'rm -f "$build/test_link" "$build/compiler.log"; rmdir "$build"' EXIT
for mode in disabled explicit_disabled enabled zero fixture simulated; do
    flags=()
    case "$mode" in
        explicit_disabled) flags=(-DELXIE_DEV_BUILD=1 -DELXIE_DEV_MOCK_CARD_ID=-1) ;;
        enabled) flags=(-DELXIE_DEV_BUILD=1 -DELXIE_DEV_MOCK_CARD_ID=31 -DEXPECT_DEV_MOCK_CARD=1) ;;
        zero) flags=(-DELXIE_DEV_BUILD=1 -DELXIE_DEV_MOCK_CARD_ID=0 -DEXPECT_DEV_MOCK_CARD=1) ;;
        fixture) flags=(-DELXIE_SYNC_FIXTURE=1 -DELXIE_DEV_MOCK_CARD_ID=31) ;;
        simulated) flags=(-DELXIE_SIM_PROFILES=1 -DELXIE_DEV_MOCK_CARD_ID=31) ;;
    esac
    "${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -no-pie \
        "${flags[@]}" -I"$source_dir" "$here/test_link.cpp" "$source_dir/profiles/ProfileLinkService.cpp" \
        -o "$build/test_link"
    echo "Profile link configuration: $mode"
    "$build/test_link"
done
# A configured mock without development opt-in, or a reserved/out-of-range pattern,
# must fail compilation instead of silently weakening the normal build.
for flags in '-DELXIE_DEV_MOCK_CARD_ID=31' \
             '-DELXIE_DEV_BUILD=0 -DELXIE_DEV_MOCK_CARD_ID=31' \
             '-DELXIE_DEV_BUILD=1 -DELXIE_DEV_MOCK_CARD_ID=7' \
             '-DELXIE_DEV_BUILD=1 -DELXIE_DEV_MOCK_CARD_ID=32'; do
    read -r -a options <<< "$flags"
    if "${CXX:-g++}" -std=c++17 "${options[@]}" -I"$source_dir" -fsyntax-only \
        "$here/test_link.cpp" >"$build/compiler.log" 2>&1; then
        echo "Unsafe mock card configuration compiled: $flags" >&2
        exit 1
    fi
done
# Development touch cards: enrollment and switching through the real link service.
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -no-pie \
    -DELXIE_DEV_BUILD=1 -DELXIE_DEV_TOUCH_CARDS=1 -I"$source_dir" "$here/test_touch.cpp" \
    "$source_dir/profiles/ProfileLinkService.cpp" "$source_dir/profiles/TouchCardInput.cpp" -o "$build/test_link"
"$build/test_link"
# Touch cards without development opt-in must fail compilation.
for flags in '-DELXIE_DEV_TOUCH_CARDS=1' '-DELXIE_DEV_BUILD=0 -DELXIE_DEV_TOUCH_CARDS=1'; do
    read -r -a options <<< "$flags"
    if "${CXX:-g++}" -std=c++17 "${options[@]}" -I"$source_dir" -fsyntax-only \
        "$here/test_touch.cpp" >"$build/compiler.log" 2>&1; then
        echo "Unsafe touch card configuration compiled: $flags" >&2
        exit 1
    fi
done
echo "Profile link service tests passed"
