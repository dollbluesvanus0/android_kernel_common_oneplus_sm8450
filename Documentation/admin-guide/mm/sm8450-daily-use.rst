SM8450 daily-use settings
========================

CPU frequency response
----------------------

The arm64 GKI configuration initializes schedutil with a 1000 microsecond
upward delay and a 10000 microsecond downward delay. These values apply to
policies running schedutil. Android PowerHAL or vendor governors can select
different settings at runtime. Reading rate_limit_us returns the smaller
of the two delays, and writing it sets both. Directional settings are
available through up_rate_limit_us and down_rate_limit_us.

Pressure-gated DAMON reclamation
-------------------------------

The default GKI configuration leaves DAMON_RECLAIM disabled at boot. Its
monitoring and reclaim parameters are available for explicit runtime
activation after device validation. CONFIG_DAMON_RECLAIM_DEFAULT_ENABLED
controls automatic startup in other configurations.

When enabled, monitoring activates below 10 percent free RAM and pauses
above 20 percent or below 5 percent. Pages must remain cold for 120 seconds
before becoming eligible. Each five-second quota window targets 5 milliseconds of
reclaim work and 64 MiB of attempted reclamation. Monitoring samples every
20 ms and aggregates every 200 ms, using at most 256 regions.

The parameters are available under /sys/module/damon_reclaim/parameters.
Set enabled to N before changing monitoring, quota, or watermark values,
then set enabled to Y to apply them. The damon_reclaim.enabled boot
parameter overrides the Kconfig default. Invalid intervals and watermark
ordering are rejected when enabling reclamation.

Secondary ZRAM compression
--------------------------

CI builds zram.ko and zsmalloc.ko and publishes them with Module.symvers
and kernel.release in the zram-modules artifact. Install matching modules
through the device's vendor_dlkm or ROM integration process. The
recomp_algorithm and recompress attributes appear when the replacement
ZRAM driver is loaded.

This driver uses 4 KiB swap slots in the arm64 GKI configuration. A ROM
using OnePlus hybrid-swap or its 64 KiB ZRAM driver requires a corresponding
vendor-driver port and ROM integration before replacing those modules.

Normal writes use the primary comp_algorithm selected by Android. The
secondary recomp_algorithm initially uses zstd and can be changed before
setting disksize. Each compressed page records its compressor so reads,
partial writes, discard, and writeback can handle mixed compressed data.

Userspace controls the cold-page policy. Write all to /sys/block/zram0/idle,
allow a suitable idle period, then write a decimal scan budget from 1 to
4096 to /sys/block/zram0/recompress. Each request scans that many slots from
a persistent cursor, wrapping at the end of the device. Busy slots and
pages accessed since idle marking are skipped. Compare mm_stat before and
after a full pass to assess compression savings for the actual workload.

The old page remains readable until compression and allocation succeed.
Failed or larger recompression results preserve the original data.
Successful slots remain recompressed if a later slot fails, and subsequent
requests continue from the cursor. Device reset releases both compressors
and resets the cursor.

Multi-generation LRU
--------------------

The MGLRU backport includes the Android common 5.10 implementation by
Yu Zhao and fixes for cgroup migration, writeback retries, scan accounting,
reclaim races, per-zone reclaim, and CMA eligibility. The administration
interface is described in Documentation/admin-guide/mm/multigen_lru.rst.

The Android 12 GKI default sets CONFIG_LRU_GEN=n. MGLRU changes the layouts
of mm_struct, lruvec, mem_cgroup, and other memory-management structures.
Its configuration requires vendor modules rebuilt against the same source
and configuration. Runtime disabling also requires matching modules.

For a kernel with matching rebuilt vendor modules, merge
arch/arm64/configs/sm8450_mglru.fragment into the arm64 configuration using
scripts/kconfig/merge_config.sh, then resolve dependencies with olddefconfig
and the intended toolchain. The fragment enables MGLRU at boot and disables
the OnePlus contiguous-PTE hugepage implementation, which uses a separate
LRU. CONFIG_LRU_GEN_STATS enables optional historical debug counters.

The base series is recorded in Android common commits
278f56801a165647f38e0306a7b2e8993634c554 through
fd1290ee6ccea0aa57f9734b661270a9090385ed. The later CMA fix is
a759d58f447b46c0f714d057baf5c7d48483eed5.
