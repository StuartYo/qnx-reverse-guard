id: qnx-pulses-priority-inheritance
title: Pulses and Priority Inheritance on QNX 8.0, Measured in QEMU
summary: Send pulses and messages between threads with QNX native message passing, measure pulse wake-up latency, and watch a server thread take on its client's priority.
categories: qnx, ipc, real-time
tags: intermediate
difficulty: 2
status: draft
authors: Hua-I Yu
feedback_link: https://github.com/qnx/codelabs/issues

<!-- DRAFT. 2026-12-15: ipc_demo.c was built with qcc (SDP 8.0) and run on
     the QNX 8.0 QEMU quick start image; the output block below is that run
     (results/evidence/qnx-ipc_demo.txt). The setup steps in "Run the target
     image in QEMU" and "Copy and run it" were NOT run as written: we booted
     the image with our own QEMU command and ssh key (tools/qnx_vm.sh,
     tools/qnx_image/prepare.sh). "TO CONFIRM" marks those steps. -->

# Pulses and Priority Inheritance on QNX 8.0, Measured in QEMU

## Overview
Duration: 2:00

### What you will build
A small C program, `ipc_demo`, that runs on the QNX 8.0 quick start target
image in QEMU. It has a server thread and a few client threads in one
process:

* **Part 1** sends 1,000 pulses. Each pulse carries the time it was sent in
  its 64-bit value, so the server can print how long it took to wake up.
* **Part 2** sends one message from a priority-10 client and one from a
  priority-40 client. The server prints the priority it is running at while
  it handles each one.

### What you will learn
* How `name_attach()` and `name_open()` connect a client to a server without
  hard-coded IDs
* Why a server created with `name_attach()` must answer `_IO_CONNECT`
* The difference between a pulse (`MsgSendPulse()`, does not block) and a
  message (`MsgSend()`, blocks until `MsgReply()`)
* How QNX message passing runs the receiving thread at the sender's priority,
  and why that matters for real-time systems

### Prerequisites
* A myQNX account with a QNX SDP 8.0 non-commercial licence (see the
  "Get a non-commercial QNX license" codelab)
* QNX SDP 8.0 installed on an Ubuntu host, or on Ubuntu in WSL
* Basic C

---

## Run the target image in QEMU
Duration: 10:00

If you have not done this before, follow one of the official codelabs first:
"Setting up QSTI with QEMU on Ubuntu" or "How to Run the Quick Start Target
Image (QSTI) on QEMU using Windows Subsystem for Linux (WSL)".

In short (from the QSTI getting started page):

1. Install the package `com.qnx.qnx800.quickstart.qemu` from the QNX Software Center.
2. Unpack the image:
    ```bash
    unpack_qemu_image.sh
    ```
3. Set up the SDP environment, from your SDP installation (typically `~/qnx800`):
    ```bash
    source qnxsdp-env.sh
    ```
4. From the `qemu` folder, start the target:
    ```bash
    mkqnximage --run
    ```
5. From another terminal in the same folder, get the target's IP address:
    ```bash
    mkqnximage --getip
    ```
6. TO CONFIRM: log in on the serial console as `root`. The image's
   accounts have passwords; take them from the QSTI documentation.

---

## Build the program
Duration: 3:00

Download [`ipc_demo.c`](code/ipc_demo.c) and build it for x86_64 with the
QNX compiler driver (`qcc` reference):

```bash
qcc -Vgcc_ntox86_64 -o ipc_demo ipc_demo.c
```

---

## Copy and run it on the target
Duration: 3:00

TO CONFIRM: the official way to copy a binary to the quick start target
(ssh/scp settings of the image). Fill in from the QSTI documentation after
testing.

Run it as root on the target:

```
./ipc_demo
```

Output of one run on the QNX 8.0 QEMU quick start image (4 vCPU, KVM, on a
Windows laptop through WSL2, 2026-12-15):

```
part 1: pulse wake-up latency (1000 pulses, sender at priority 20)
  1000 pulses: p50 12.0 us, p99 46.2 us, max 100.2 us
part 2: priority inheritance on MsgSend
  request from a priority-10 client, server thread runs at 10
  request from a priority-40 client, server thread runs at 40
```

---

## Part 1: pulses
Duration: 5:00

Walk through `server()` and `pulser()`:

* `name_attach(NULL, "ipc_demo", 0)` creates a channel and registers the name.
* `name_open("ipc_demo", 0)` sends an `_IO_CONNECT` message to that channel.
  The server must reply with `MsgReply(rcvid, EOK, NULL, 0)`, or the client
  waits forever. This is the most common first-day mistake.
* `MsgSendPulse(coid, -1, CODE_STAMP, (long)now_ns())`: priority `-1` means
  "the calling thread's priority"; the value is a 64-bit `long`, enough for a
  nanosecond timestamp.
* `MsgReceive()` returns `0` for a pulse (its return type is `rcvid_t`).
* Pick pulse codes between `_PULSE_CODE_MINAVAIL` and `_PULSE_CODE_MAXAVAIL`;
  negative codes belong to the kernel (for example `_PULSE_CODE_DISCONNECT`).

Note on the numbers: QEMU runs on a host operating system, so read them as
relative values on your machine, not as hardware latency.

---

## Part 2: priority inheritance
Duration: 5:00

Walk through `requester()`:

* `MsgSend()` blocks the client until the server calls `MsgReply()`.
* While the server thread handles a message, it runs at the sender's
  priority. The priority-10 request is served at 10, the priority-40 request
  at 40.
* Why it matters: a low-priority client cannot make the server do work at a
  high priority and delay something urgent, and an urgent client is not stuck
  behind a server that was idling at a low priority.

---

## Try it yourself
Duration: 5:00

* Start a busy thread at priority 30 during part 2. Which request still gets
  served promptly, and why?
* Change the pulse sender's priority to 5 and run part 1 again.
* Run two copies of the program. What does `name_attach()` do when the name is
  already taken?

---

## Summary
Duration: 1:00

You connected threads by name, sent pulses and messages, measured pulse
wake-up time, and saw priority inheritance in action. Next: the QNX SDP 8.0
library reference pages for `MsgSendPulse()`, `MsgReceive()`,
`name_attach()` and `TimerTimeout()`.
