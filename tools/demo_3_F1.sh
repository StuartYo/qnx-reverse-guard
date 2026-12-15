#!/usr/bin/env bash
# Demo 3: fault F1, the infotainment process crash-loops during every backing event.
source "$(dirname "$0")/demo_common.sh"
record demo_3_F1
need_vm
say "F1: ivi calls abort() every time it starts, the watchdog restarts it. 20 backing events, deadline 2000 ms"
qnx 'cd /data/rg && RG_VERBOSE=1 ./rguard-native bench --scenario F1_ivi_crash --runs 20 --seed 42 --label qnx-native-qemu --out /tmp/demo-F1.json 2>&1 | grep -E "event|F1_|plat="'
qnx 'grep -o "\"restarts\": {[^}]*}" /tmp/demo-F1.json'
