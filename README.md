# qnx-reverse-guard

The rear-view camera image must be on screen within 2.0 s of selecting reverse
(FMVSS No. 111, S5.5.3). This project shows that on QNX 8.0 the rear-view path
keeps that deadline while the infotainment software crashes, runs out of
memory, hogs the CPU or floods the compositor with messages, and measures the
same faults on a carefully configured Linux baseline.

> **Simulated data.** The camera is simulated: `camsim` produces synthetic
> frames. All timings are relative measurements under QEMU on one laptop.

Status: day 1 skeleton. Portable POSIX code, fault list and frozen thresholds
are in place; no QNX or Linux measurement yet.

* Design: [docs/architecture.md](docs/architecture.md)
* Faults and pass criteria: [docs/faults.md](docs/faults.md)
* Every number comes from one file, `results.json`, checked by
  `tools/check_results.py`.

## Build

```
make                      # Linux / MSYS2 host build -> build/host/rguard
make TARGET=qnx           # QNX SDP 8.0, after sourcing qnxsdp-env.sh
make test                 # unit test + results.json checker self-test
make smoke                # every scenario 5 times, then consistency check
```

Run a scenario: `build/host/rguard bench --scenario F1_ivi_crash --runs 100 --out results.json`

## License

MIT
