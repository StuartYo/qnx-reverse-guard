# Codelab plan (for the "Best Codelab / Tutorial" bonus prize)

Status 2026-11-07: outline and first draft only. **No step has been run yet**
(no QNX SDP on the development machine). Every command in the draft is taken
from an official QNX or Microsoft page listed below; anything without such a
source is marked `TO CONFIRM` and is not presented as a command.

## Topic

"Pulses and priority inheritance on QNX 8.0, measured in QEMU."

Why this topic: the official codelab list (github.com/qnx/codelabs, `markdown/`
folder, read 2026-11-07) has 18 codelabs covering setup, ports, AI tools,
cameras on Raspberry Pi and graphics. None of them teaches QNX message
passing, pulses or priority inheritance, which are what makes QNX different
from Linux and what this project relies on. The codelab stands on its own: it
does not need the rear-view project.

## Format

Same as the official codelabs (claat Markdown): metadata header (`id`,
`title`, `summary`, `categories`, `tags`, `difficulty`, `status`, `authors`,
`feedback_link`), then `##` steps with `Duration:`. Draft:
[pulses-and-priority-inheritance.md](pulses-and-priority-inheritance.md).
Program: [code/ipc_demo.c](code/ipc_demo.c) (front-end checked with
libclang, not compiled yet).

## Steps (target total about 35 minutes)

1. Overview: what you build, what you learn, prerequisites (5 min read)
2. Get a licence and the SDP: point to the official licence codelab (0 min here)
3. Run the QNX 8.0 quick start target image in QEMU: point to the official
   Ubuntu and WSL codelabs, plus `mkqnximage --run` / `--getip`
4. Build `ipc_demo.c` with `qcc -Vgcc_ntox86_64`
5. Copy it to the target and run it (TO CONFIRM: official copy method)
6. Part 1: read the pulse wake-up latency numbers; explain `MsgSendPulse()`,
   64-bit pulse value, `name_attach()` / `name_open()`, `_IO_CONNECT`
7. Part 2: watch the server thread take the sender's priority; explain why
   this is what keeps a low-priority client from blocking urgent work
8. Try it yourself: change priorities, add a busy thread, compare
9. Summary and links

## Sources (each command in the draft traces to one of these)

| Used for | Source | Checked |
|---|---|---|
| licence | QNX codelab `get-non-commercial-qnx-license` (github.com/qnx/codelabs) | listed 2026-11-07, not read |
| QEMU on WSL, root login `root`/`root` | QNX codelab `qsti-qemu-on-wsl` | read 2026-11-07 |
| package `com.qnx.qnx800.quickstart.qemu`, `unpack_qemu_image.sh`, `source qnxsdp-env.sh`, `mkqnximage --run`, `mkqnximage --getip` | qnx.com/developers/docs/qnxeverywhere/com.qnx.doc.target_images/topic/qsti_qemu/getting_started.html | read 2026-11-07 |
| `qcc -Vgcc_ntox86_64 -o myfile myfile.c` | qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.utilities/topic/q/qcc.html | read 2026-11-07 |
| `MsgReceive()` returns `rcvid_t`, 0 for a pulse | qnx.com/developers/docs/8.0/.../lib_ref/topic/m/msgreceive.html | read 2026-11-07 |
| `MsgSendPulse(int coid, int priority, int code, long value)`, priority -1 | qnx.com/developers/docs/8.0/.../lib_ref/topic/m/msgsendpulse.html | read 2026-11-07 |
| `name_attach()` | qnx.com/developers/docs/8.0/.../lib_ref/topic/n/name_attach.html | search result 2026-11-07, read before publishing |
| `TimerTimeout()` | qnx.com/developers/docs/8.0/.../lib_ref/topic/t/timertimeout.html | search result 2026-11-07 |
| `wsl --install` | learn.microsoft.com/en-us/windows/wsl/install (linked from the QNX WSL codelab) | via QNX codelab |

## Before submitting

* Run every step on a clean WSL Ubuntu, paste real output, replace all `TO CONFIRM`.
* Timings in the codelab are "what you might see in QEMU", never a performance claim.
* Hosting: the bonus needs a link. Options: a page in this repo, or a pull
  request to github.com/qnx/codelabs (their readme says contribution
  guidelines are "coming soon"). Decide later; submitting anything is his call.
