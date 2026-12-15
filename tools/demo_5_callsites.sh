#!/usr/bin/env bash
# Demo 5: the two QNX call sites in src/plat_qnx.c and what they do on the target.
source "$(dirname "$0")/demo_common.sh"
record demo_5_callsites
need_vm
say "Call site 1: camsim sends a pulse per frame, rvc blocks in MsgReceive (src/plat_qnx.c)"
host 'grep -n -E "MsgSendPulse\(|MsgReceive\(g_frame_att|TimerTimeout\(" src/plat_qnx.c'
say "On QNX: count of pulses received and receive timeouts, from the bench log"
qnx 'cd /data/rg && ./rguard-native bench --scenario F0_baseline --runs 5 --seed 42 --label demo --out /tmp/demo-cs.json 2>&1 | grep plat='
say "F3b: 8 storm threads at priority 57, above the compositor's 55. The pulse lifts rvc to the sender's 60"
qnx 'sh /data/rg/sample.sh rguard-native F3b_cpu_storm_hiprio 6 | tail -16'
say "Call site 2: HMI requests by MsgSend/MsgReceive, served by a thread that runs at the sender's priority"
host 'grep -n -E "MsgReceive\(g_hmi_att|MsgSend\(g_hmi_coid|MsgReply\(rcvid, EOK, NULL, 0\);" src/plat_qnx.c'
qnx 'sh /data/rg/sample.sh rguard-native F5_queue_flood 6 | tail -14'
say "The same rule in isolation (docs/codelab/code/ipc_demo.c)"
qnx 'cd /data/rg && ./ipc_demo'
