# Realme GT 2 Pro GKI 5.10 LTS Kernel (SM8450)

Custom Android 12 GKI 5.10 LTS (`5.10.274`) kernel for the **Realme GT 2 Pro** (`SM8450`), built with **KernelSU + SUSFS** and paired with [`dollbluesvanus0/coloros_port`](https://github.com/dollbluesvanus0/coloros_port).

## Supported Devices

- **RMX3300** (China)
- **RMX3301** (Global / India / Europe)
- **RE547F** / **RED8ACL1** / **RE54E4L1** / **RE58B2L1** / **ferrari** (Oplus / OrangeFox codenames)

## Features

- **GKI 5.10 LTS + KMI compatibility:** Built with AOSP Clang `r416183b` and Full LTO to match stock Android 12 GKI `boot.img` and vendor kernel modules.
- **KernelSU + SUSFS:** Official `tiann/KernelSU` with `simonpunk/susfs4ksu` root-hiding patches (`SUS_PATH`, `SUS_MOUNT`, `SUS_KSTAT`, `SPOOF_UNAME`, `HIDE_KSU_SUSFS_SYMBOLS`, `SPOOF_CMDLINE_OR_BOOTCONFIG`, `OPEN_REDIRECT`, `SUS_MAP`, `PRIORITY_UID_FILTER`, dmesg logging disabled by default).
- **`/proc/cmdline` & `/proc/bootconfig` sanitization:** Reports clean verified boot properties (`verifiedbootstate=green`, `vbmeta.device_state=locked`, `flash.locked=1`, `veritymode=enforcing`, `warranty_bit=0`) from early boot before `ksu_susfs` runs (while yielding to SUSFS runtime spoofing once active), and hides `mitigations=off` from `/proc/cmdline` output.
- **Networking & Filesystems:** TCP BBR + `fq` default qdisc, WireGuard, Netfilter TTL/HL, `IP_SET`, IPv6 NAT/MASQUERADE, TPROXY, Tmpfs xattr/POSIX ACL, and EROFS LZMA decompression.
- **Performance:** `init_on_alloc=0` and optional `mitigations=off` (enabled by default, hidden from `/proc/cmdline`).
- **AnyKernel3 packaging:** Produces a flashable `AnyKernel3-RealmeGT2Pro-*.zip`, matching `ksu_module_susfs-*.zip`, and `SHA256SUMS`.

## GitHub Actions Workflow Inputs

Trigger `.github/workflows/build-kernel.yml` via `workflow_dispatch` (or push to `oneplus/sm8450_5.10_lts`):

| Input | Default | Description |
| --- | --- | --- |
| `ksu_variant` | `official` | KernelSU variant: `official` (`tiann/KernelSU`), `next` (`KernelSU-Next`), or `none` (stock). |
| `ksu_ref` | `""` | Optional KernelSU tag/branch/commit (defaults to `2a60b28` when SUSFS is enabled). |
| `enable_susfs` | `true` | Apply SUSFS patches (requires `ksu_variant=official`). |
| `susfs_ref` | `784ac9e6` | Commit/ref in `simonpunk/susfs4ksu` (`gki-android12-5.10`). |
| `enable_susfs_log` | `false` | Enable SUSFS kernel dmesg logging (keep `false` for stealth/release builds). |
| `vendor_ref` | `oneplus/sm8450_b_16.0_oneplus_10_pro` | Branch/tag in `OnePlusOSS/android_kernel_modules_and_devicetree_oneplus_sm8450`. |
| `lto` | `full` | Clang LTO mode (`full`, `thin`, or `none`). |
| `kernel_suffix` | `""` | Optional suffix appended to `.scmversion`. |
| `disable_mitigations` | `true` | Append `mitigations=off` to kernel `CMDLINE`. |
| `build_image_lz4` | `false` | Also build and upload `Image.lz4`. |
| `create_release` | `true` | Publish AnyKernel3 ZIP, SUSFS module ZIP, and `SHA256SUMS` as a GitHub Release. |

> Non-SUSFS builds are automatically marked as `prerelease` so they never overwrite the `latest` release consumed by downstream ROM builds.

## Integration with `dollbluesvanus0/coloros_port`

The `latest` non-prerelease GitHub Release from this repository (`AnyKernel3-RealmeGT2Pro-KSU-SUSFS-*.zip` and `ksu_module_susfs-*.zip`) is consumed automatically by [`dollbluesvanus0/coloros_port`](https://github.com/dollbluesvanus0/coloros_port) to bundle the prebuilt GKI kernel and SUSFS KernelSU module into ColorOS port builds for Realme GT 2 Pro.
