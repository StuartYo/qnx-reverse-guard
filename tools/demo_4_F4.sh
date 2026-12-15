#!/usr/bin/env bash
# Demo 4: fault F4, the display process is killed (SIGKILL) during every backing event.
source "$(dirname "$0")/demo_common.sh"
record demo_4_F4
need_vm
say "F4: the display driver is killed between 200 ms before and 500 ms after reverse. Drop budget 15 frames"
qnx 'cd /data/rg && RG_VERBOSE=1 ./rguard-native bench --scenario F4_display_restart --runs 20 --seed 42 --label qnx-native-qemu --out /tmp/demo-F4.json 2>&1 | grep -E "event|F4_|plat="'
qnx 'grep -o "\"restarts\": {[^}]*}" /tmp/demo-F4.json'
