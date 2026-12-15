#!/usr/bin/env bash
# Demo 2: the six roles of rguard running on QNX and their priorities.
source "$(dirname "$0")/demo_common.sh"
record demo_2_roles
need_vm
say "Start the harness on QNX (native build, no fault) and look at it with pidin"
qnx 'cd /data/rg && (./rguard-native bench --scenario F0_baseline --runs 8 --seed 42 --label demo --out /tmp/demo-roles.json >/tmp/demo-roles.log 2>&1 &) ; sleep 3; sh /data/rg/roles.sh rguard-native'
say "Priorities: bench 63, supervise 62, camsim 60, disp 58, rvc 55 (shown at 60 while it handles a camera pulse), ivi 10 (normal)"
qnx 'sleep 8; tail -2 /tmp/demo-roles.log'
