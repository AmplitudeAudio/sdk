#!/usr/bin/env bash
# Copyright (c) 2026-present Sparky Studios. All rights reserved.
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

# Runs every test group of the desktop runner in its own process, so a crash or a sanitizer report in one group does not
# hide the results of the others. Fails unless every group was run and passed.
#
# Usage: run_test_groups.sh <runner> <logs directory> [parallel jobs]
# Must be launched from the build directory, where the runner finds the generated assets.
# GROUP_TIMEOUT is the time limit of a group, in seconds.

set -uo pipefail

RUNNER=$1
LOGS=$2
JOBS=${3:-2}
export GROUP_TIMEOUT=${GROUP_TIMEOUT:-2400}

mkdir -p "$LOGS"
rm -f "$LOGS"/*.log "$LOGS"/*.passed

if ! TESTS=$("$RUNNER" -l); then
  echo "The runner could not list its tests."
  exit 1
fi

GROUPS_LIST=$(echo "$TESTS" | tr -d '\r' | sed -nE 's/^\[(.+)\]$/\1/p')
if [ -z "$GROUPS_LIST" ]; then
  echo "No test group found."
  exit 1
fi

run_group() {
  local runner=$1 logs=$2 group=$3
  local start=$SECONDS status=0

  echo "RUNNING $group"
  "$runner" -v -g "$group" > "$logs/$group.log" 2>&1 &
  local pid=$!

  # macOS has no timeout command.
  while kill -0 "$pid" 2> /dev/null; do
    if [ $((SECONDS - start)) -ge "$GROUP_TIMEOUT" ]; then
      echo "Stopped after $GROUP_TIMEOUT seconds." >> "$logs/$group.log"
      kill -9 "$pid"
      break
    fi
    sleep 0.2
  done

  wait "$pid" || status=$?

  if [ "$status" -eq 0 ]; then
    touch "$logs/$group.passed"
    echo "PASSED $group ($((SECONDS - start)) s)"
  else
    echo "FAILED $group (exit code $status, $((SECONDS - start)) s)"
  fi
}

export -f run_group

STATUS=0
echo "$GROUPS_LIST" | xargs -P "$JOBS" -I {} bash -c 'run_group "$@"' _ "$RUNNER" "$LOGS" {} || STATUS=1

while read -r group; do
  if [ -e "$LOGS/$group.passed" ]; then
    continue
  fi

  STATUS=1
  if [ ! -e "$LOGS/$group.log" ]; then
    echo "The group $group was not run."
    continue
  fi

  echo "::group::$group"
  grep -E "FAILED|TEST FAILURE|ERROR: |WARNING: ThreadSanitizer|runtime error:|SUMMARY: " "$LOGS/$group.log" | sort | uniq -c | head -50
  tail -n 60 "$LOGS/$group.log"
  echo "::endgroup::"
done <<< "$GROUPS_LIST"

rm -f "$LOGS"/*.passed
exit $STATUS
