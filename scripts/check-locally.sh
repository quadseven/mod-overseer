#!/usr/bin/env bash
# Run the same two checks that gate a pull request on this repo, locally,
# against the working tree in the current directory.
#
# This mirrors .github/workflows/check.decisions.yml and check.adapter.yml
# exactly (not build.yml, which only runs after a merge to main and takes
# 36-90 minutes -- see that workflow's own comments for why it is not a
# per-PR gate). Both of those two run on every pull request with no path
# filter, so both run here regardless of which files changed.
#
# Usage: scripts/check-locally.sh          (both checks)
#        scripts/check-locally.sh decisions  (fast: seconds, g++ only)
#        scripts/check-locally.sh adapter     (~2 min: needs clang, cmake,
#                                              ninja and the Linux toolchain
#                                              apps/docker/Dockerfile installs
#                                              -- run inside WSL2 on Windows)
#        scripts/check-locally.sh schema      (isolated MySQL test service)
#
# A STOCK UBUNTU IMAGE CAN STILL FAIL THE ADAPTER CHECK WITH A LINK ERROR ON
# EVERY C++ FILE, NOT JUST THIS MODULE'S (seen on a WSL2 Ubuntu 26.04 image,
# 2026-09-15): clang++ auto-detects whichever gcc version's directory is
# newest on the system and prefers its libstdc++, but the apt list above only
# guarantees THAT gcc's own package is present, not its libstdc++-dev -- if
# something else on the box pulled in a newer gcc's runtime first, clang++
# picks it and then has no matching libstdc++ headers/libs to link against.
# `clang++ --version` and a trivial `echo 'int main(){}' | clang++ -x c++ - -o
# /tmp/t` will fail the same way before this script ever gets involved; the
# fix is installing that specific gcc version's libstdc++-<N>-dev package,
# not anything in this script or this repository.
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$repo_root"

# Every scratch folder this run makes goes on this list and is removed when
# the script exits, however it exits. A RETURN trap alone never fires when
# set -e ends the script mid-function (a failed compile or test), and those
# runs left a build folder of several hundred MB in TMPDIR each time.
scratch_dirs=()
cleanup_scratch() { [ "${#scratch_dirs[@]}" -eq 0 ] || rm -rf "${scratch_dirs[@]}"; }
trap cleanup_scratch EXIT

run_decisions() {
  local part="${OVERSEER_DECISIONS_PART:-all}"
  case "$part" in
    all|shard|replays|verify) ;;
    *) echo "unknown OVERSEER_DECISIONS_PART: $part" >&2; return 1 ;;
  esac

  # The final CI job named decisions gates on the shard and replay jobs; it
  # compiles and runs nothing itself, and fails if either job did not succeed.
  if [ "$part" = verify ]; then
    echo "== decisions: verify shard and replay results"
    test "${OVERSEER_DECISIONS_SHARDS_RESULT:-}" = success || {
      echo "decisions shards did not all succeed: ${OVERSEER_DECISIONS_SHARDS_RESULT:-missing}" >&2
      return 1
    }
    test "${OVERSEER_DECISIONS_REPLAYS_RESULT:-}" = success || {
      echo "decisions replays did not succeed: ${OVERSEER_DECISIONS_REPLAYS_RESULT:-missing}" >&2
      return 1
    }
    return 0
  fi

  # VERSION is what a human reads and a release is cut from; the header
  # constant is what the module reports at runtime. Two copies drift, so they
  # are compared here.
  echo "== decisions: version strings agree"
  local file header
  file="$(tr -d '[:space:]' < VERSION)"
  header="$(grep -oE '^constexpr char VERSION\[\] = "[^"]+"' src/overseer_decisions.h \
    | grep -oE '"[^"]+"' | tr -d '"')"
  test -n "$file" || { echo "VERSION file is empty" >&2; return 1; }
  test -n "$header" || { echo "no VERSION constant in src/overseer_decisions.h" >&2; return 1; }
  test "$file" = "$header" || { echo "version drift: VERSION=$file header=$header" >&2; return 1; }
  printf '%s\n' "$file" | grep -qE '^[0-9]+\.[0-9]+\.[0-9]+$' || { echo "not semver: $file" >&2; return 1; }

  # The decisions translation unit is over sixteen thousand lines. Compiled once
  # here and linked into every replay and test below: compiled per test it took
  # 9 min 58 s of CI's 10-minute limit. -Wall -Wextra because this translation
  # unit's warnings are not drowned out by a core's. No include path into a core:
  # if an AzerothCore type gets into the decisions, this stops compiling, which
  # is half of what it tests.
  echo "== decisions: compile the shared object"
  g++ --version | head -1
  local workdir
  workdir="$(mktemp -d)"
  scratch_dirs+=("$workdir")
  g++ -std=c++17 -Wall -Wextra -Isrc -c src/overseer_decisions.cpp -o "$workdir/overseer_decisions.o"
  export CXX=g++
  export OVERSEER_DECISIONS_OBJECT="$workdir/overseer_decisions.o"

  # The Python replays and their wiring guards run once, in the replays job
  # (or in a local `check-locally.sh decisions` run), never once per shard.
  if [ "$part" = all ] || [ "$part" = replays ]; then
    python3 -B tests/replay_exit_hearth_finalization.py
    python3 -B tests/replay_travel_claim_cache.py
    python3 -B tests/replay_main_tank_cache.py
    python3 -B tests/replay_guild_carry.py
    python3 -B tests/replay_loot_key_bag_space.py
    python3 -B tests/replay_armor_class.py
    python3 -B tests/replay_legacy_quest_log.py
    python3 -B tests/replay_class_quest_log.py
    python3 -B tests/replay_threat_victim_guard.py
    python3 -B tests/replay_drawn_line_watch.py
    python3 -B tests/replay_exploration_walk.py
    python3 -B tests/replay_guild_ads_prune.py
    python3 -B tests/replay_door_floor.py
    python3 -B tests/replay_long_navmesh.py
    python3 -B tests/replay_buy_bag.py
    python3 -B tests/replay_cast_form.py
    python3 -B tests/replay_run_family.py
    python3 -B tests/replay_life_tap_floor.py
    python3 -B tests/replay_warlock_retreat.py
    python3 -B tests/replay_zone_fallback.py
    python3 -B tests/replay_death_memory.py
    python3 -B tests/replay_death_avoid.py
    python3 -B tests/replay_ground_shortcut.py
    python3 -B tests/test_corridor_survey.py
    python3 -B tests/test_zone_band.py
    # Six of the tests #1702 wired already had a tests/test_*.cpp wrapper, which
    # runs them in the compile loop below, so a line here too paid for each of
    # them twice. tests/test_python_tests_are_wired.py counts the call that
    # names the script and branches on its own result as the caller.
    python3 -B tests/replay_share_retention.py
    python3 -B tests/test_route_cost_build_input.py
    python3 -B tests/test_route_cost_replay.py
    python3 -B tests/test_share_refusal_contract.py
    python3 -B tests/replay_raid_door_walk_stall.py
    python3 -B tests/test_decisions_shards.py
    # build.yml restores ccache read-only on pull requests and saves only on main.
    python3 -B tests/test_build_ccache_split.py
    # Fails for any tests/test_*.py or tests/replay_*.py named nowhere here and
    # with no tests/test_*.cpp wrapper that runs it.
    python3 -B tests/test_python_tests_are_wired.py
    # Fails for any tests/*.cpp no check runs, naming the file.
    python3 -B tests/test_cpp_tests_are_wired.py

    # CI and the lane contract both run this function, so the workflow's single
    # step cannot drift from it (#1295). This test enforces that shape.
    python3 -B tests/test_decisions_ci_parity.py
    # check.adapter.yml runs its compile command as an argv, not through eval.
    python3 -B tests/test_adapter_ci_argv.py

    # The migration replay needs a MySQL server. check.decisions.yml starts one
    # and sets OVERSEER_MYSQL_REPLAY=1; a lane machine has none, so it skips
    # here and says so. `scripts/check-locally.sh schema` runs it on demand.
    if [ "${OVERSEER_MYSQL_REPLAY:-}" = 1 ]; then
      python3 -B tests/replay_run_family_migration.py
    else
      echo "== decisions: MySQL migration replay skipped (OVERSEER_MYSQL_REPLAY unset)"
    fi
  fi

  local test_sources=()
  if [ "$part" = all ] || [ "$part" = shard ]; then
    if [ "$part" = shard ]; then
      local shard_index="${OVERSEER_DECISIONS_SHARD:-}"
      local shard_count="${OVERSEER_DECISIONS_SHARD_COUNT:-}"
      case "$shard_index" in
        ''|*[!0-9]*) echo "OVERSEER_DECISIONS_SHARD must be a positive integer" >&2; return 1 ;;
      esac
      case "$shard_count" in
        ''|*[!0-9]*) echo "OVERSEER_DECISIONS_SHARD_COUNT must be a positive integer" >&2; return 1 ;;
      esac
      local shard_file="$workdir/shard-${shard_index}-of-${shard_count}.txt"
      python3 -B scripts/decisions_shards.py \
        --tests-dir tests \
        --shard "$shard_index" \
        --count "$shard_count" \
        --costs scripts/decisions_shard_costs.json > "$shard_file" || return 1
      mapfile -t test_sources < "$shard_file"
      test "${#test_sources[@]}" -gt 0 || {
        echo "decisions shard $shard_index/$shard_count has no test" >&2
        return 1
      }
    else
      shopt -s nullglob
      # tests/WindowContaminationTest.cpp predates the test_*.cpp naming and
      # keeps its old name, so the loop names it by hand; anything matching the
      # glob needs no line here.
      local test_src
      for test_src in tests/test_*.cpp tests/WindowContaminationTest.cpp; do
        test_sources+=("$test_src")
      done
    fi

    echo "== decisions: compile and run"
    local found="${#test_sources[@]}"
    test "$found" -gt 0 || { echo "no tests/test_*.cpp found" >&2; return 1; }
    local name
    for test_src in "${test_sources[@]}"; do
      name="$(basename "$test_src" .cpp)"
      echo "-- $test_src"
      g++ -std=c++17 -Wall -Wextra -Isrc "$workdir/overseer_decisions.o" "$test_src" -o "$workdir/$name"
      "$workdir/$name"
    done
  fi

  if [ "${OVERSEER_MYSQL_REPLAY:-}" = 1 ]; then
    if [ "$part" = replays ]; then
      # The compile loop lives in the shard jobs; the two MySQL replays need
      # their emitter binaries here, and only those two are built in this job.
      local emitter_src emitter_name
      for emitter_src in tests/test_raid_first_clear_evidence.cpp tests/test_watch_state.cpp; do
        emitter_name="$(basename "$emitter_src" .cpp)"
        g++ -std=c++17 -Wall -Wextra -Isrc "$workdir/overseer_decisions.o" "$emitter_src" -o "$workdir/$emitter_name"
      done
    fi
    python3 -B tests/replay_raid_first_clear_evidence.py "$workdir/test_raid_first_clear_evidence"
    python3 -B tests/replay_watch_state.py "$workdir/test_watch_state"
  fi
}

run_adapter() {
  local core_repo module_repo core_sha module_sha pins
  # realm-pins.env is the one copy of the pins (#574); the reader fails,
  # naming the file, rather than guessing.
  pins="$(bash scripts/read-realm-pins.sh realm-pins.env)" || return 1
  pin() { printf '%s\n' "$pins" | grep -E "^$1=" | head -1 | cut -d= -f2-; }
  core_repo="$(pin CORE_REPO)"
  module_repo="$(pin MODULE_REPO)"
  core_sha="$(pin CORE_SHA)"
  module_sha="$(pin MODULE_SHA)"
  echo "== adapter: pins core $core_sha, mod-playerbots $module_sha"

  for tool in clang++ clang cmake ninja jq; do
    command -v "$tool" >/dev/null || {
      echo "missing $tool -- run this inside the same toolchain apps/docker/Dockerfile installs (WSL2 + build-essential libtool cmake-data ninja-build cmake clang git curl unzip openssl default-libmysqlclient-dev libboost-all-dev libssl-dev libmysql++-dev libreadline-dev zlib1g-dev libbz2-dev libncurses-dev liblzma-dev)" >&2
      return 1
    }
  done

  local work
  work="$(mktemp -d)"
  scratch_dirs+=("$work")

  echo "== adapter: laying out the pinned tree"
  git init -q "$work/acore"
  git -C "$work/acore" remote add origin "$core_repo"
  git -C "$work/acore" fetch -q --depth 1 origin "$core_sha"
  git -C "$work/acore" checkout -q FETCH_HEAD

  mkdir -p "$work/acore/modules"
  git init -q "$work/acore/modules/mod-playerbots"
  git -C "$work/acore/modules/mod-playerbots" remote add origin "$module_repo"
  git -C "$work/acore/modules/mod-playerbots" fetch -q --depth 1 origin "$module_sha"
  git -C "$work/acore/modules/mod-playerbots" checkout -q FETCH_HEAD
  rm -rf "$work/acore/modules/mod-playerbots/.git"

  local name key
  for name in mod-ollama-chat:OLLAMA_CHAT mod-dungeon-clear:DUNGEON_CLEAR \
              mod-junk-to-gold:JUNK_TO_GOLD mod-ah-bot-plus:AH_BOT; do
    key="${name#*:}"; name="${name%%:*}"
    git init -q "$work/acore/modules/$name"
    git -C "$work/acore/modules/$name" remote add origin "$(pin "${key}_REPO")"
    git -C "$work/acore/modules/$name" fetch -q --depth 1 origin "$(pin "${key}_SHA")"
    git -C "$work/acore/modules/$name" checkout -q FETCH_HEAD
    rm -rf "$work/acore/modules/$name/.git"
  done

  cp -r "$repo_root" "$work/acore/modules/mod-overseer"
  rm -rf "$work/acore/modules/mod-overseer/.git"

  test -f "$work/acore/apps/docker/Dockerfile"
  test -f "$work/acore/modules/mod-overseer/src/mod_overseer.cpp"

  echo "== adapter: applying mod-playerbots patches"
  (cd "$work/acore/modules/mod-overseer" && bash apply-patches.sh "$work/acore")

  echo "== adapter: testing grind resource hold decision"
  g++ -std=c++17 -Wall -Wextra -Werror \
    -I "$work/acore/modules/mod-playerbots/src" \
    "$repo_root/tests/adapter_grind_resource_hold.cpp" \
    -o "$work/grind-resource-hold-decision"
  "$work/grind-resource-hold-decision"

  echo "== adapter: configuring"
  mkdir -p "$work/acore/build"
  (
    cd "$work/acore/build"
    cmake "$work/acore" \
      -G Ninja \
      -DCMAKE_INSTALL_PREFIX="$PWD/dist" \
      -DAPPS_BUILD="all" \
      -DTOOLS_BUILD="none" \
      -DSCRIPTS="static" \
      -DMODULES="static" \
      -DWITH_WARNINGS="ON" \
      -DCMAKE_BUILD_TYPE="RelWithDebInfo" \
      -DCMAKE_CXX_COMPILER="clang++" \
      -DCMAKE_C_COMPILER="clang" \
      -DBoost_USE_STATIC_LIBS="ON"
    cmake --build . --target revision.h
  )

  echo "== adapter: compiling src/mod_overseer.cpp, and only that"
  local src="$work/acore/modules/mod-overseer/src/mod_overseer.cpp"
  local db="$work/acore/build/compile_commands.json"
  test -f "$db" || { echo "no compile_commands.json - configure did not produce one" >&2; return 1; }

  echo "== adapter: compiling patched mod-playerbots decision sources"
  local relative bot_src bot_cmd bot_syntax
  local -a bot_args
  for relative in \
      Ai/Base/Actions/NonCombatActions.cpp \
      Ai/Base/Strategy/GrindingStrategy.cpp \
      Ai/Base/Trigger/GenericTriggers.cpp \
      Ai/Base/Value/GrindTargetValue.cpp \
      Ai/Class/Warlock/WarlockTriggers.cpp \
      Ai/Class/Warlock/WarlockAiObjectContext.cpp \
      Ai/Class/Warlock/Strategy/GenericWarlockStrategy.cpp; do
    bot_src="$work/acore/modules/mod-playerbots/src/$relative"
    bot_cmd="$(jq -r --arg f "$bot_src" '[.[] | select(.file == $f)][0].command // empty' "$db")"
    test -n "$bot_cmd" || {
      echo "compile_commands.json has no entry for $bot_src" >&2
      return 1
    }
    bot_syntax="$(printf '%s' "$bot_cmd" \
      | sed -E 's@ -o [^ ]+@@g; s@ -c [^ ]+@@g; s@ -MD@@g; s@ -MT [^ ]+@@g; s@ -MF [^ ]+@@g')"
    mapfile -t bot_args < <(xargs -n1 <<< "$bot_syntax")
    "${bot_args[@]}" -fsyntax-only "$bot_src"
  done

  local count
  count="$(jq --arg f "$src" '[.[] | select(.file == $f)] | length' "$db")"
  test "$count" -ge 1 || {
    echo "compile_commands.json has no entry for $src" >&2
    return 1
  }

  local cmd syntax
  cmd="$(jq -r --arg f "$src" '[.[] | select(.file == $f)][0].command' "$db")"
  syntax="$(printf '%s' "$cmd" \
    | sed -E 's@ -o [^ ]+@@g; s@ -c [^ ]+@@g; s@ -MD@@g; s@ -MT [^ ]+@@g; s@ -MF [^ ]+@@g')"
  case "$syntax" in
    *clang++*) ;;
    *) echo "compile command does not name a compiler: $syntax" >&2; return 1 ;;
  esac
  case "$syntax" in
    *" -o "*|*" -c "*|*" -MF "*)
      echo "failed to strip output flags out of the compile command, refusing to run it" >&2
      return 1 ;;
  esac

  # $syntax comes from compile_commands.json, which cmake generates from this
  # checkout's own build files -- not something to hand to eval or any other
  # shell re-parse. xargs's word-splitting understands quoting and escaping
  # but, unlike a shell, never expands $(...), backticks, ;, | or & -- so a
  # malicious flag value lands as one inert argv element instead of running.
  local -a args
  mapfile -t args < <(xargs -n1 <<<"$syntax")
  "${args[@]}" -fsyntax-only "$src"
}

mode="${1:-both}"
case "$mode" in
  decisions) run_decisions ;;
  adapter) run_adapter ;;
  schema) python3 -B tests/replay_run_family_migration.py ;;
  both) run_decisions && run_adapter ;;
  *) echo "usage: $0 [decisions|adapter|schema|both]" >&2; exit 2 ;;
esac
