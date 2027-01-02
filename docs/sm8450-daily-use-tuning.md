# SM8450 Daily-Use Tuning & Maintenance Guide

This guide documents safe, **opt-in** runtime tuning for the Realme GT 2 Pro (`RMX3300`/`RMX3301`, `SM8450`, GKI `5.10.276` LTS) kernel, along with trade-offs for build options (`LTO`, `mitigations`, `-O3` vs `-O2`) and post-EOL security maintenance.

> **Principle:** Every aggressive knob ships disabled or neutral by default (`DAMON_RECLAIM` off, `boeffla_wl_blocker` empty, `disable_mitigations=false`, `CONFIG_KPM=n`). Opt in only after testing on your ROM and workload, and keep a way to remove `/data/adb/service.d/sm8450-tuning.sh` from recovery if an experiment misbehaves.

## 1. Opt-In `service.sh` Example (SukiSU / KernelSU)

Save the script below to `/data/adb/service.d/sm8450-tuning.sh` and run `chmod 755 /data/adb/service.d/sm8450-tuning.sh`. Uncomment only the blocks you explicitly want to test.

```sh
#!/system/bin/sh
# Safe opt-in daily-use tuning for Realme GT 2 Pro (SM8450 / 5.10.276)

# Wait for boot completion so vendor modules & sysfs nodes are settled.
while [ "$(getprop sys.boot_completed)" != "1" ]; do
  sleep 2
done
sleep 5

# ---------------------------------------------------------------------------
# 1. DAMON_RECLAIM (proactive cold-page reclamation)
# Kernel tuned defaults in mm/damon/reclaim.c:
#   sample_interval=20000 (20 ms)      aggr_interval=200000 (200 ms)
#   max_nr_regions=256                 min_age=120000000 (120 s)
#   quota_ms=5                         quota_sz=67108864 (64 MiB)
#   quota_reset_interval_ms=5000       wmarks_high/mid/low=200/100/50
# ---------------------------------------------------------------------------
# DAMON_DIR="/sys/module/damon_reclaim/parameters"
# if [ -d "$DAMON_DIR" ]; then
#   # Optional: slightly tighter age threshold for heavy multitasking
#   # echo 90000000 > "$DAMON_DIR/min_age"
#   echo Y > "$DAMON_DIR/enabled"
# fi

# ---------------------------------------------------------------------------
# 2. SSG (SamSung Generic) I/O scheduler (CONFIG_MQ_IOSCHED_SSG=y by default)
# Only change block queues that advertise "ssg" — do NOT touch zram/loop.
# ---------------------------------------------------------------------------
# for dev in /sys/block/sd*; do
#   [ -w "$dev/queue/scheduler" ] || continue
#   if grep -qw ssg "$dev/queue/scheduler"; then
#     echo ssg > "$dev/queue/scheduler"
#   fi
# done

# ---------------------------------------------------------------------------
# 3. Boeffla Wakelock Blocker v1.1.0 (empty by default)
# Exact semicolon-separated names (substring matching is disabled).
# Inspect top offenders first: cat /sys/kernel/debug/wakeup_sources
# WARNING: Do NOT block telephony, alarmtimer, qcom_rx_wakelock blindly,
# push-notification, Wi-Fi/BT voice, or fingerprint wakelocks on ColorOS.
# ---------------------------------------------------------------------------
# WL_NODE="/sys/class/misc/boeffla_wakelock_blocker/wakelock_blocker"
# if [ -w "$WL_NODE" ]; then
#   # Example only — verify with BetterBatteryStats / wakeup_sources first!
#   # printf 'hal_bluetooth_lock;NETLINK;' > "$WL_NODE"
#   :
# fi

# ---------------------------------------------------------------------------
# 4. TCP congestion control (kernel default: bbr + fq; westwood also built in)
# Useful to test on lossy mobile/Wi-Fi links: bbr | westwood | cubic
# ---------------------------------------------------------------------------
# if grep -qw bbr /proc/sys/net/ipv4/tcp_available_congestion_control; then
#   echo bbr > /proc/sys/net/ipv4/tcp_congestion_control
# fi
```

### Things **NOT** to Override on RMX3300 / ColorOS

- **Do not replace `zram_drv.c` / swap tuning blindly:** ColorOS loads vendor `oplus_bsp_hybridswap_zram.ko`.
- **Do not tune `schedutil` expecting standard behavior:** SM8450 ships vendor `sched_walt.ko`.
- **Do not spoof `oplusboot.verifiedbootstate`:** `oplus_security_guard` sends `SIGKILL` to `ksud`.
- **Do not block wakelocks blindly:** ColorOS FCM/IMS push notifications and VoLTE/VoWiFi can silently break if vendor wakelocks are suppressed.

## 2. Build Options & Trade-Offs

### `LTO` (`thin` vs `full` vs `none`)

| Mode | CFI / KMI | Build Speed & RAM | Notes |
| --- | --- | --- | --- |
| `thin` *(default)* | `CFI_CLANG=y`, KMI preserved | Fast, low OOM risk | Matches `build-38` release; best default for CI and daily use. |
| `full` | `CFI_CLANG=y`, KMI preserved | Slow, needs extra swap | Matches stock Android 12 GKI `boot.img`; marginally tighter cross-TU inlining. |
| `none` | `CFI_CLANG=n` | Fastest | Debug/bring-up only; **do not** use for daily driver builds. |

### `disable_mitigations` (`false` vs `true`)

- **`false` *(default)*:** Keeps CPU Spectre/Meltdown/SSBD hardware mitigations enabled. Recommended for daily use on EOL Linux 5.10 where unpatched browser/app JavaScript or untrusted code may run on-device.
- **`true`:** Appends `mitigations=off` to `CONFIG_CMDLINE` (still hidden from `/proc/cmdline`). Can improve syscall-heavy microbenchmarks slightly at the cost of reduced speculative-execution isolation. Only toggle on via `workflow_dispatch` if you explicitly accept that security trade-off.

### `CONFIG_PID_NS` & `CONFIG_USER_NS`

Both stay disabled (`# CONFIG_PID_NS is not set`, `USER_NS` off):
- `struct pid_namespace` and `struct user_namespace` appear in `android/abi_gki_aarch64.xml` without `#ifdef` fields inside the structs themselves, but inline helpers in `include/linux/{pid_namespace,uidgid,cred,projid,seq_file}.h` change when enabled.
- Without a full Clang `r416183b` build verified via `scripts/check-kmi-crc.py`, zero CRC drift cannot be proven, and `USER_NS` substantially widens the unprivileged kernel attack surface on an EOL 5.10 tree.

### `CONFIG_KPM`

SukiSU-Ultra's Forgejo `builtin` branch defaults `CONFIG_KPM=y`. This repository forces `CONFIG_KPM=n` in CI because upstream's own Kconfig notes it may affect system stability and is unnecessary for standard SukiSU + SUSFS usage.

## 3. Benchmarking `-O3` vs `-O2` (Before Changing `KBUILD_CFLAGS`)

Global `-O3` is **not** enabled because Clang `-O3` increases kernel image size, I-cache pressure, and ThinLTO compile time, and may interact unexpectedly with `CFI_CLANG` or vendor hooks. Only adopt `-O3` (or selective per-file `-O3`) if measured on-device:

1. Build two kernels from the **exact same commit**, `lto=thin`, and `disable_mitigations=false`: one stock `-O2` and one test branch with `-O3`.
2. Verify KMI equivalence first using `scripts/check-kmi-crc.py` against the `-O2` `kernel-diagnostics` `Module.symvers`.
3. Hold ambient temperature (~25 C), brightness, battery level (70–90%), and flight mode constant; cool down 5 minutes between runs; run 3 iterations per metric and compare medians:
   - **Image size & boot time:** `Image` bytes and `systemd-analyze`/dmesg timestamp to `sys.boot_completed=1`.
   - **CPU & memory:** Geekbench 6 single/multi-core and `hackbench`/`sysbench` memory latency.
   - **Storage & decompression:** `fio` random 4K read/write on `/data` and cold app launch latency (`am start -W` across 5 apps, dropping caches between runs).
   - **Battery & thermals:** 30-minute idle drain (screen off) and sustained load throttling curve (big-core frequency & skin/SoC temperature).
4. Keep `-O3` only if real-world latency/throughput improves past run-to-run noise without higher idle drain or earlier thermal throttling.

## 4. Post-EOL 5.10 ASB Maintenance Checklist

Because upstream Linux 5.10 LTS is EOL and AOSP `android12-5.10-lts` sits at `5.10.276` (`d5c0b800f887`):

1. **Establish a KMI baseline once:** Download `Module.symvers` from a known-good build's `kernel-diagnostics-*` artifact and host it (or pass its HTTPS URL as `baseline_symvers_url`).
2. **Track AOSP ASB & `android12-5.10-lts` monthly:** Review new commits past the last cherry-picked SHA (`5d61024e7d2e8ef69dfa5406dd20dc91c28b7f95` as of 2026-12-21) focusing on memory corruption, `mm/`, `net/`, `fs/`, `binder`, and arm64 fixes.
3. **Avoid ABI breaks:** Never change fields inside exported structs listed in `android/abi_gki_aarch64.xml` unless an unused `ANDROID_KABI_RESERVE()` slot is safely repurposed with inline helpers.
4. **Gate every PR/release with CI checks:**
   - `scripts/check-kmi-crc.py --baseline ... --current out/Module.symvers --symbol-list android/abi_gki_aarch64_oplus --symbol-list android/abi_gki_aarch64_qcom` (strict fail on removed symbol or CRC mismatch).
   - Zero stray `trace_printk` calls in custom/patched files and clean `out/System.map` `__trace_printk_fmt` check.
   - Verify `CONFIG_DEBUG_FS_ALLOW_ALL=y`, `CONFIG_KFENCE_SAMPLE_INTERVAL=500`, `CONFIG_KPM` off, and `CONFIG_KSU_SUSFS_ENABLE_LOG` off.
5. **Keep pinned SHAs current deliberately:** Bump `susfs4ksu`, `shirkneko/SukiSU` (`builtin`), `OnePlusOSS` SM8450 modules, and GitHub Action 40-char SHAs together in reviewed PRs rather than floating branches.
