# Recordings behind the demo video

These are the exact runs shown in the demo video, recorded on QNX 8.0 in QEMU (4 vCPU, 2048 MB) on 2026-12-15.
Each line is `seconds<TAB>kind<TAB>text`, where kind is `note` (caption), `cmd` (command typed) or `out` (output).
The video's terminal screens are redrawn from these files by a script; they are not screen captures.

| File | Video segment |
|---|---|
| boot.tsv | boot and `uname -a` |
| roles.tsv | roles and priorities (`pidin`) |
| f1.tsv | F1, 12 live runs |
| f4.tsv | F4, 20 live runs |
| f3b_posix.tsv | F3b, portable build |
| f3b_native.tsv | F3b, native build |
| pidin_f3b.tsv | `pidin` during F3b (compositor at 60) |
| pidin_f5.tsv | `pidin` during F5 |

`results/demo/demo_*.txt` are separate, earlier runs of `tools/demo_1_boot.sh` to `tools/demo_6_table.sh`, so their numbers differ from these. The measured tables come from `results/*.json` only.
