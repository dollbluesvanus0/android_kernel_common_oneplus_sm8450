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
# 4. TCP congestion control & AQM
# Kernel default: bbr + fq; westwood/cubic and cake/pie/fq_pie also built in.
# ---------------------------------------------------------------------------
# if grep -qw bbr /proc/sys/net/ipv4/tcp_available_congestion_control; then
#   echo bbr > /proc/sys/net/ipv4/tcp_congestion_control
# fi
# Optional AQM alternative for bufferbloat on Wi-Fi/cellular: fq | cake | fq_pie
# echo fq_pie > /proc/sys/net/core/default_qdisc
```

### Opt-In Drivers & Filesystems Usage Notes

- **NTFS3 R/W (USB-OTG drives):** Mount with `mount -t ntfs3 -o uid=1023,gid=1023,fmask=0113,dmask=0002,iocharset=utf8 /dev/block/sdX1 /mnt/ntfs`. `CONFIG_NTFS3_64BIT_CLUSTER` is disabled so drives remain compatible with Windows `ntfs.sys`.
- **CIFS / SMB:** Only SMB2.1/3.x dialects are enabled (`CONFIG_CIFS_ALLOW_INSECURE_LEGACY=n`); pass `vers=3.1.1` (or `3.0`) when mounting NAS shares.
- **SquashFS / Btrfs / ISO9660 / UDF / EROFS ZSTD:** Built directly into the kernel (`CONFIG_EROFS_FS_ZIP_ZSTD=y`, `CONFIG_SQUASHFS_ZSTD=y`, `CONFIG_BTRFS_FS=y`, `CONFIG_ISO9660_FS=y`, `CONFIG_UDF_FS=y`).
- **AmneziaWG + WireGuard:** Both `amneziawg` and `wireguard` are built in simultaneously without symbol conflicts (`ip link add awg0 type amneziawg` alongside `type wireguard`).
- **DriveDroid CD-ROM:** LUN sysfs nodes expose `cdrom` (RW, must be toggled while no backing image is open; otherwise returns `-EBUSY`) and `forced_eject` (WO), supporting DVD ISOs up to 4–8 GB.
- **Xbox Bluetooth Gamepads (`hid-xpadneo` v0.9.8):** Built in ahead of `hid-microsoft` for automatic Bluetooth rumble, trigger rumble, battery reporting, and profile switching (USB Xbox controllers continue using `xpad`).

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

Because upstream Linux 5.10 LTS is EOL and AOSP `android12-5.10-lts` sits at `5.10.276` (`d5c0b800f887`, with Dec 2026 patches through `5d61024e7d2e` fully cherry-picked):

1. **Maintain the committed KMI baseline (`android/kmi_baseline_symvers.gz`):** Generated via `python3 scripts/check-kmi-crc.py --current out/vmlinux.symvers --write-baseline android/kmi_baseline_symvers.gz` from stock `d85e1afb` (`14,733` symbols, `4,379` vendor KMI symbols tracked). CI enforces it strictly by default (`--strict --ignore-prefix ZSTD_` for the zstd 1.5.2 lowercase export rename) on `lto=thin`/`full`, with `baseline_symvers_url` override and automatic `kernel-diagnostics-*` artifact fallback.
2. **Track AOSP ASB & `android12-5.10-lts` monthly:** Review new commits past `5d61024e7d2e8ef69dfa5406dd20dc91c28b7f95` (2026-12-21) focusing on memory corruption, `mm/`, `net/`, `fs/`, `binder`, USB gadget, and arm64 fixes.
3. **Avoid ABI breaks:** Never change fields inside exported structs listed in `android/abi_gki_aarch64.xml` unless an unused `ANDROID_KABI_RESERVE()` slot is safely repurposed with inline helpers. Keep `CONFIG_VLAN_8021Q`, `CONFIG_IPVLAN` (`IPVLAN_L3S`/`NET_L3_MASTER_DEV`), `CONFIG_NF_TABLES`, `CONFIG_MPTCP`, `CONFIG_BRIDGE_NETFILTER`, `CONFIG_TLS_DEVICE`, `CONFIG_PID_NS`, and `CONFIG_USER_NS` disabled.
4. **Gate every PR/release with CI checks:**
   - `scripts/check-kmi-crc.py --baseline android/kmi_baseline_symvers.gz --current out/vmlinux.symvers --symbol-list android/abi_gki_aarch64_oplus --symbol-list android/abi_gki_aarch64_qcom --strict --ignore-prefix ZSTD_` (note: `make Image` produces `out/vmlinux.symvers`, while `make modules` produces `out/Module.symvers`).
   - Zero stray `trace_printk` calls across all custom/backported paths and clean `out/System.map` `__trace_printk_fmt` check.
   - Verify `CONFIG_DEBUG_FS_ALLOW_ALL=y`, `CONFIG_KFENCE_SAMPLE_INTERVAL=500`, `CONFIG_MAGIC_SYSRQ_DEFAULT_ENABLE=0x0`, `CONFIG_KPM` off, `CONFIG_KSU_SUSFS_ENABLE_LOG` off, and all forbidden KMI-breaking configs off.
5. **Keep pinned SHAs current deliberately:** Bump `susfs4ksu`, `shirkneko/SukiSU` (`builtin`), `OnePlusOSS` SM8450 modules, and GitHub Action 40-char SHAs together in reviewed PRs rather than floating branches.
