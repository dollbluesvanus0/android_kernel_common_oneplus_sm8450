# Realme GT 2 Pro GKI 5.10 LTS Kernel (SM8450)

Custom Android 12 GKI 5.10 LTS (`5.10.276`) kernel for the **Realme GT 2 Pro** (`SM8450`), built with **SukiSU-Ultra + SUSFS v2.4.0** by default and paired with [`dollbluesvanus0/coloros_port`](https://github.com/dollbluesvanus0/coloros_port).

> **EOL Notice (`5.10.276`):** Linux 5.10 LTS has reached upstream end-of-life, and AOSP `android12-5.10-lts` remains at `SUBLEVEL = 276` (`d5c0b800f887`). Keep `disable_mitigations=false` for daily-driver builds and periodically cherry-pick Android Security Bulletin (ASB) / `android12-5.10-lts` fixes past `5.10.276`. See [docs/sm8450-daily-use-tuning.md](docs/sm8450-daily-use-tuning.md) for maintenance guidance.

## Supported Devices

- **RMX3300** (China)
- **RMX3301** (Global / India / Europe)
- **RE547F** / **RED8ACL1** / **RE54E4L1** / **RE58B2L1** / **ferrari** (Oplus / OrangeFox codenames)

## Features

- **GKI 5.10.276 LTS + KMI Compatibility:** Built with AOSP Clang `r416183b`, `LTO: thin` by default (matching `build-38`, faster builds, lower OOM risk while preserving `CFI_CLANG` and KMI; `full` and `none` remain selectable), pinned `OnePlusOSS` SM8450 companion modules (`835109f6cf48dbae09b68ef072bfecbf48e15064`), and pinned GitHub Actions SHAs.
- **SukiSU-Ultra + SUSFS v2.4.0 (Default):**
  - Default `ksu_variant=sukisu` clones active Forgejo [`shirkneko/SukiSU`](https://git.nya.shirkneko.top:20003/shirkneko/SukiSU.git) branch `builtin` pinned at `6ab9d65343882dca2c70ffa2555cc227823cf31b` (2027-01-01) directly via `git` (no `curl | bash`, no broken `setup.sh`).
  - Why Forgejo `builtin` instead of GitHub `builtin` (`4bec532d`): GitHub `builtin` defines `ksu_su_compat_enabled` as `bool`, which is ABI-incompatible with this tree's `static_key_true` inline hooks (`fs/exec.c`, `fs/open.c`, `fs/stat.c`).
  - `CONFIG_KPM=n` is forced explicitly for SukiSU builds to avoid unnecessary instability and attack surface (`KPM` defaults to `y` in Forgejo `builtin` Kconfig).
  - Synced with `simonpunk/susfs4ksu` (`gki-android12-5.10`) at `ce00156362275b24b1f65965af32120c4ba3ad90` (2027-01-02; kernel patches byte-identical to WildKernels-pinned `f04b9e96ff82dad507406146abe8435c5fc9d11b`), including compile-time symbol hiding (`--ksu-susfs-symbol-hide` in `scripts/kallsyms.c`), `selinux_hide` `READ_ONCE`/`WRITE_ONCE`, isolated-process `sus_path` fix, and preserved `SUSFS_LOGI_RL`/`SUSFS_LOGE_RL` no-op macros + `calculate_f_flags_wrapper()`.
  - `ksu_variant=official` (`tiann/KernelSU`, default `v3.3.2` with fallback `patches/10_enable_susfs_for_ksu_v3.3.2.patch`) and `ksu_variant=none` (stock) remain selectable.
- **`/proc/cmdline` Sanitization:** Strips `init_on_alloc=0`, `mitigations=off`, `kasan=off`, `kfence.sample_interval=0`, `schedstats=disable`, and `msm_rtb.filter=0x0` from `/proc/cmdline`, with optional runtime SUSFS override via `susfs_spoof_cmdline_if_cmdline_format()` (rejects bootconfig-format buffers containing newlines or `" = "`). Does **not** spoof `oplusboot.verifiedbootstate`, and leaves `fs/proc/bootconfig.c` free of early-boot spoofing.
- **Performance & Daily-Use Upgrades (KMI-Safe):**
  - **Linux 6.6 LTS `lib/zstd` 1.5.2 + EROFS ZSTD:** Upgraded `lib/zstd/` from legacy 1.3.x to Linux 6.6 LTS zstd 1.5.2 across all in-tree callers (`crypto/zstd`, F2FS, SquashFS, Btrfs, IncFS, pstore, `decompress_unzstd`) with zero collision against vendor `crypto_zstdn.ko`, plus backported `CONFIG_EROFS_FS_ZIP_ZSTD=y` alongside `EROFS_FS_ZIP_LZMA=y` (with MicroLZMA retry fix).
  - **Linux 6.1 Arm Optimized Routines (`arch/arm64/lib/`):** Backported modern `memcpy.S` (with unified `memmove`), `strlen.S`, `strcmp.S`, `strncmp.S`, `memchr.S`, and `memcmp.S` preserving `BTI_C`, `__pi_*` aliases, MTE/`KASAN_HW_TAGS`, and exact `EXPORT_SYMBOL` sets.
  - **ARM64 NEON `zlib_inflate` & LZ4 Dispatch:** Pure AArch64 NEON `zlib_adler32_neon` (`BTI_C`, `may_use_simd()`-guarded `<=64 KiB` chunks) + 64-bit unaligned match copies in `inffast.c`, plus `WRITE_ONCE`/`READ_ONCE`-hardened, `may_use_simd()`-guarded LZ4 ARM64 NEON dispatch.
  - **Filesystems:** Backported Paragon **NTFS3 R/W** driver from Linux 5.15.227 (`NTFS3_FS`, `NTFS3_LZX_XPRESS`, `NTFS3_FS_POSIX_ACL`; `NTFS3_64BIT_CLUSTER=n` for Windows compatibility, legacy `NTFS_FS=n`), **CIFS/SMB2.1–3.x** (`CIFS`, `CIFS_XATTR`, `CIFS_ALLOW_INSECURE_LEGACY=n`), **SquashFS** (`XATTR`, `ZLIB`/`LZ4`/`ZSTD`/`XZ`, `FILE_DIRECT`, `DECOMP_MULTI_PERCPU`), **Btrfs** (`BTRFS_FS`, `BTRFS_FS_POSIX_ACL`, `RAID6_PQ_BENCHMARK=n`), **ISO9660/Joliet/ZISOFS**, **UDF**, Tmpfs xattr/POSIX ACL, and F2FS LZ4HC/ZSTD.
  - **USB-OTG, HID & VPN Drivers:**
    - **DriveDroid CD-ROM (`f_mass_storage.c`):** Sysfs/ConfigFS `cdrom` and `forced_eject` LUN controls with 4–8 GB DVD ISO sector cap support (stock non-CD-ROM behavior unchanged by default).
    - **`hid-xpadneo` v0.9.8 (`CONFIG_HID_XPADNEO=y`):** In-tree Xbox Bluetooth gamepad driver ordered ahead of `hid-microsoft` without modifying `hid-microsoft.c`.
    - **AmneziaWG (`CONFIG_AMNEZIAWG=y`, `AMNEZIAWG_DEBUG=n`):** In-tree AmneziaWG coexisting built-in alongside `CONFIG_WIREGUARD=y` with zero duplicate global symbols (`awg_*` namespacing, genl family `"amneziawg"`).
    - **USB-Serial & USB-Ethernet:** `USB_SERIAL` (`GENERIC`, `CP210X`, `FTDI_SIO`, `CH341`, `PL2303`), `USB_ACM`, `USB_NET_RNDIS_HOST`, and `USB_NET_SMSC95XX`.
  - **Boeffla Wakelock Blocker v1.1.0 (RCU-hardened):** `CONFIG_BOEFFLA_WL_BLOCKER=y` with an empty default blocklist so ColorOS notifications and vendor wakeups stay untouched until explicitly configured via `/sys/class/misc/boeffla_wakelock_blocker/wakelock_blocker`. Zero `struct wakeup_source` layout change.
  - **DAMON Reclaim Tuned Defaults:** `sample_interval=20000` (20 ms), `aggr_interval=200000` (200 ms), `max_nr_regions=256`, `enabled=false` (opt-in from userspace).
  - **Full AOSP `android12-5.10-lts` Dec 2026 Parity (`5d61024e7d2e`):** All 26 non-merge post-`5.10.276` commits cherry-picked (`skb_zerocopy` shared-frag propagation, `IPV6_ADDRFORM` removal, `xfrm` RCU netdev ref, `l2tp` `refcount_inc_not_zero`, `f_uac1/2` rate-list bounds + `kfree` fix, `fwnode_init` field initialization, `scmi-regulator` `of_node` leak, `arm_scmi` 32-bit sensor config, `coresight etm4x` fixes, `hdmi-codec` notification, `trace_marker` `stream_open`, TCP ehash/lhash2 via `android_kabi_reserved1`, and `mm/damon` + `tracing/histograms` fixes).
  - **Power, Crypto & Networking:** `CONFIG_WQ_POWER_EFFICIENT_DEFAULT=y`, ARM64 CE/NEON crypto (`SHA1`, `SHA512`, `SHA3`, `GHASH`, `AES_CE_CCM`, `AES_NEON_BLK`, `CHACHA20_NEON`, `POLY1305_NEON`, `NHPOLY1305_NEON`, `CRCT10DIF_ARM64_CE` + `CRC_T10DIF`), TCP `bbr` + `fq` defaults plus `TCP_CONG_WESTWOOD=y`, `NET_SCH_CAKE`, `NET_SCH_PIE`/`FQ_PIE`, `MACVLAN`, WireGuard + AmneziaWG, TTL/HL, `IP_SET`, IPv6 NAT/MASQUERADE, `TPROXY`, `CONNBYTES`, `IP_NF_MATCH_AH`, `TCPOPTSTRIP`, `IP_NF_MATCH_RPFILTER`, `XT_MATCH_ADDRTYPE`, `XT_MATCH_RECENT`, and `XT_TARGET_CHECKSUM`.
- **CI Diagnostics & Guardrails:**
  - Always uploads `kernel-diagnostics-*` (`out/.config`, `out/vmlinux.symvers`, `out/Module.symvers` if present, `out/System.map`, `out/include/config/kernel.release`).
  - Enforces strict default KMI CRC gating via `scripts/check-kmi-crc.py` against the committed `android/kmi_baseline_symvers.gz` baseline (generated from stock `d85e1afb` `vmlinux.symvers`, 14,733 symbols / 4,379 vendor KMI symbols tracked from `android/abi_gki_aarch64_oplus` + `android/abi_gki_aarch64_qcom`, using `--strict --ignore-prefix ZSTD_` for the zstd 1.5.2 lowercase rename; supports `baseline_symvers_url` override and automatic `kernel-diagnostics-*` artifact fallback; skips strict CFI baseline only on `lto=none`).
  - Verifies zero stray `trace_printk`/`trace_puts`/`ftrace_vprintk` calls across all custom/backported kernel paths (`fs/susfs.c`, `fs/proc/{cmdline,bootconfig}.c`, `boeffla_wl_blocker.c`, `wakeup.c`, `mm/damon/reclaim.c`, `lz4accel.c`, `hid-xpadneo.c`, `f_mass_storage.c`, `storage_common.c`, `drivers/net/amneziawg/`, `fs/ntfs3/`, `lib/zstd/`, `lib/zlib_inflate/`, `fs/erofs/`) and checks `__trace_printk_fmt` in `out/System.map`.

## Evaluated & Intentionally Disabled / Deferred

- **TCP BBRv2 / BBRv3:** Blocked by frozen GKI 5.10 KMI ABI (`ICSK_CA_PRIV_SIZE = 104` bytes; BBRv1 already fills 104/104 bytes, and `struct inet_connection_sock`, `struct tcp_sock`, and `struct tcp_congestion_ops` are frozen in `android/abi_gki_aarch64.xml`).
- **`CONFIG_VLAN_8021Q`:** Explicitly kept **OFF** — `include/linux/netdevice.h:2055` inserts `struct vlan_info __rcu *vlan_info` into `struct net_device`, breaking frozen GKI KMI CRCs.
- **`CONFIG_IPVLAN` (`IPVLAN_L3S` / `NET_L3_MASTER_DEV`):** Explicitly kept **OFF** — `CONFIG_IPVLAN=y` + `CONFIG_NETFILTER=y` silently enables hidden `CONFIG_IPVLAN_L3S` (`def_bool y`), which runs `select NET_L3_MASTER_DEV` (`drivers/net/Kconfig:236-240`), inserting `#ifdef` fields into frozen `struct net_device`, `struct net`, `struct sock`, and `struct sk_buff` (verified to break 2,660 CRCs / 448 vendor KMI symbols by `scripts/check-kmi-crc.py`). `CONFIG_MACVLAN=y` remains enabled and KMI-safe.
- **`CONFIG_NF_TABLES`, `CONFIG_MPTCP`, `CONFIG_BRIDGE_NETFILTER`, `CONFIG_TLS_DEVICE`:** Explicitly kept **OFF** (and asserted disabled in CI) to preserve frozen GKI networking struct layouts and KMI CRCs.
- **`CONFIG_PID_NS` / `CONFIG_USER_NS`:** Kept disabled (`# CONFIG_PID_NS is not set`, `USER_NS` off) due to inline header changes (`pid_namespace.h`, `uidgid.h`, `cred.h`, `projid.h`, `seq_file.h`) and expanded unprivileged attack surface on EOL 5.10.
- **`CONFIG_NTFS3_64BIT_CLUSTER` & `CONFIG_CIFS_ALLOW_INSECURE_LEGACY`:** Kept disabled (`=n`) so NTFS3 volumes stay mountable by Windows `ntfs.sys` and CIFS refuses legacy SMB1/2.0 dialects.
- **`drivers/char/random.c`:** Already carries the backported BLAKE2s + ChaCha20 RNG in `5.10.276`.
- **`arch/arm64/Makefile` `-mtune`:** Unchanged. Line 56 already uses `$(call cc-option,-mtune=cortex-a710,$(call cc-option,-mtune=cortex-a78,))`, so Clang 12 (`r416183b`) automatically falls back to `-mtune=cortex-a78` (or none) if `cortex-a710` is unsupported.

## Bootloop & KMI Stability Lessons

Do **not** regress these invariants when modifying this tree:

- Keep `CONFIG_DEBUG_FS_ALLOW_ALL=y` (never enable `DEBUG_FS_DISALLOW_MOUNT`).
- Keep `CONFIG_KFENCE_SAMPLE_INTERVAL=500`, `CONFIG_MAGIC_SYSRQ_DEFAULT_ENABLE=0x0`, `CONFIG_HZ_250=y`, `CONFIG_DEBUG_LIST=y`, `CONFIG_PAGE_OWNER=y`, `CONFIG_KASAN_HW_TAGS=y`, and `CONFIG_SCHEDSTATS=y` (runtime overhead stays disabled via `CMDLINE`: `init_on_alloc=0 kasan=off kfence.sample_interval=0 schedstats=disable msm_rtb.filter=0x0`).
- **Never** spoof `oplusboot.verifiedbootstate` in `/proc/cmdline` (`oplus_security_guard` SIGKILLs `ksud`).
- **Never** add early-boot `/proc/bootconfig` spoofing (`fs/proc/bootconfig.c` must remain untouched).
- **Never** modify MGLRU (`struct page`, `mm_types.h`, `mmzone.h`, `memcontrol.h`, `page-flags-layout.h`), `drivers/block/zram/zram_drv.c`, or `kernel/sched/cpufreq_schedutil.c` — RMX3300 relies on vendor `oplus_bsp_hybridswap_zram.ko` and `sched_walt.ko`.

## GitHub Actions Workflow Inputs

Trigger `.github/workflows/build-kernel.yml` via `workflow_dispatch` (or push to `oneplus/sm8450_5.10_lts`):

| Input | Default | Description |
| --- | --- | --- |
| `ksu_variant` | `sukisu` | `sukisu` (SukiSU-Ultra + built-in SUSFS), `official` (`tiann/KernelSU`), or `none` (stock). |
| `ksu_repo` | `""` | Optional git URL override (defaults to Forgejo `shirkneko/SukiSU` or GitHub `tiann/KernelSU`). |
| `ksu_ref` | `""` | Optional commit/tag/branch (defaults to `6ab9d65343882dca2c70ffa2555cc227823cf31b` for `sukisu`, `v3.3.2` for `official`+SUSFS). |
| `enable_susfs` | `true` | Enable SUSFS v2.4.0 root hiding (ignored when `ksu_variant=none`). |
| `susfs_ref` | `ce00156362275b24b1f65965af32120c4ba3ad90` | Commit SHA/ref in `simonpunk/susfs4ksu` (`gki-android12-5.10`). |
| `enable_susfs_log` | `false` | Enable SUSFS kernel dmesg logging (keep `false` for stealth/release builds). |
| `vendor_ref` | `835109f6cf48dbae09b68ef072bfecbf48e15064` | Commit SHA/branch/tag in `OnePlusOSS/android_kernel_modules_and_devicetree_oneplus_sm8450` (`NE2210/11/13_16.0.3.520`). |
| `lto` | `thin` | Clang LTO mode (`thin`, `full`, or `none`). |
| `kernel_suffix` | `""` | Optional suffix appended to `.scmversion`. |
| `disable_mitigations` | `false` | Append `mitigations=off` to kernel `CMDLINE` (fixed on `push` so it defaults to `false`). |
| `build_image_lz4` | `false` | Also build and upload `Image.lz4`. |
| `create_release` | `true` | Publish AnyKernel3 ZIP, SUSFS module ZIP, and `SHA256SUMS` as a GitHub Release. |
| `baseline_symvers_url` | `""` | Optional HTTPS URL to a baseline `Module.symvers`/`vmlinux.symvers` (plain or `.gz`); overrides committed `android/kmi_baseline_symvers.gz`. |

> Non-SUSFS builds are automatically marked as `prerelease` so they never overwrite the `latest` release consumed by downstream ROM builds.

## Integration with `dollbluesvanus0/coloros_port`

> **Filename change notice:** Default builds now publish **`AnyKernel3-RealmeGT2Pro-SukiSU-SUSFS-*.zip`** instead of `AnyKernel3-RealmeGT2Pro-KSU-SUSFS-*.zip`. Downstream workflows (including [`dollbluesvanus0/coloros_port`](https://github.com/dollbluesvanus0/coloros_port)) should match `AnyKernel3-RealmeGT2Pro-*-SUSFS-*.zip` or `AnyKernel3-RealmeGT2Pro-*.zip` rather than hardcoding `KSU-SUSFS`. `ksu_module_susfs-*.zip` and `SHA256SUMS` asset names are unchanged.
