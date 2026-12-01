#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Replay validation of the native Obsidian v20 port against the v20 captures
# under build-phase129-reference (not versioned). Usage:
#   validate_obsidian_v20.sh <obsidian_v20_tests.exe>
# Prints one line per capture and a final count.
cd "$(dirname "$0")/../../.."
B=$1
R=build-phase129-reference
pass=0; fail=0
run() { # label stage dir
  local out
  out=$($B --stage "$2" $3/v20-build.jsonl $3/v20-exit.jsonl $3/v20-pairs.log 2>&1)
  if echo "$out" | grep -q '^PASS'; then pass=$((pass+1)); echo "PASS $1"; else fail=$((fail+1)); echo "FAIL $1: $(echo "$out" | grep -E 'DIFF|divergence|FAIL|CRASH|rror' | head -2 | tr '\n' ' ' | cut -c1-200)"; fi
}
for d in $R/stage-chain/s* $R/stage-river/s*; do [ -d "$d" ] && run "$(basename $(dirname $d))/$(basename $d)" 'Level_make_all@Item_add_pickups(LEVEL)' $d; done
for d in $R/stage-few/*-L*; do [ -d "$d" ] && run "stage-few/$(basename $d)" "Level_make_all@function Level_build_it(LEVEL, SEEDS)#${d##*-L}" $d; done
for d in $R/stage-map/s*; do [ -d "$d" ] && run "stage-map/$(basename $d)" 'Level_build_it@Item_add_pickups(LEVEL)' $d; done
for d in $R/stage-mon3/s*; do [ -d "$d" ] && run "stage-mon3/$(basename $d)" 'Level_build_it@Monster_make_battles(LEVEL, SEEDS)' $d; done
for n in get_levels:'ob_invoke_hook("get_levels")' themes:'Level_choose_themes()' after_themes:'ob_invoke_hook("get_levels_after_themes")' plan:'Episode_plan_game()' title:'Title_generate()' full:'function Level_build_it(LEVEL, SEEDS)'; do
  run "stage-make/s777-${n%%:*}" "Level_make_all@${n#*:}" $R/stage-make/s777-${n%%:*}
done
D=$R/stage-setup/s777-end
if $B --setup-random $D/v20-build.jsonl $D/v20-exit.jsonl $D/v20-pairs.log 2>&1 | grep -q '^PASS'; then pass=$((pass+1)); echo "PASS setup-random"; else fail=$((fail+1)); echo "FAIL setup-random"; fi
echo "TOTAL: $pass passed, $fail failed"
