#include "lz4accel.h"
#if defined(CONFIG_ARM64) && defined(CONFIG_KERNEL_MODE_NEON)
#include <asm/cputype.h>

#ifdef CONFIG_CFI_CLANG
static inline int
__cfi_liblz4_decompress_asm(uint8_t **dst_ptr, uint8_t *dst_begin,
			    uint8_t *dst_end, const uint8_t **src_ptr,
			    const uint8_t *src_end, bool dip)
{
	return _liblz4_decompress_asm(dst_ptr, dst_begin, dst_end,
				      src_ptr, src_end, dip);
}

static inline int
__cfi_liblz4_decompress_asm_noprfm(uint8_t **dst_ptr, uint8_t *dst_begin,
				   uint8_t *dst_end, const uint8_t **src_ptr,
				   const uint8_t *src_end, bool dip)
{
	return _liblz4_decompress_asm_noprfm(dst_ptr, dst_begin, dst_end,
					     src_ptr, src_end, dip);
}

#define _liblz4_decompress_asm		__cfi_liblz4_decompress_asm
#define _liblz4_decompress_asm_noprfm	__cfi_liblz4_decompress_asm_noprfm
#endif

static int liblz4_decompress_asm_select(uint8_t **dst_ptr, uint8_t *dst_begin,
					uint8_t *dst_end, const uint8_t **src_ptr,
					const uint8_t *src_end, bool dip)
{
	const unsigned int i = smp_processor_id();

	switch (read_cpuid_part_number()) {
	case ARM_CPU_PART_CORTEX_A53:
		WRITE_ONCE(liblz4_decompress_asm_fn[i],
			   _liblz4_decompress_asm_noprfm);
		return _liblz4_decompress_asm_noprfm(dst_ptr, dst_begin, dst_end,
						     src_ptr, src_end, dip);
	}
	WRITE_ONCE(liblz4_decompress_asm_fn[i], _liblz4_decompress_asm);
	return _liblz4_decompress_asm(dst_ptr, dst_begin, dst_end,
				      src_ptr, src_end, dip);
}

int (*liblz4_decompress_asm_fn[NR_CPUS])(uint8_t **dst_ptr, uint8_t *dst_begin,
	uint8_t *dst_end, const uint8_t **src_ptr,
	const uint8_t *src_end, bool dip)
__read_mostly = {
	[0 ... NR_CPUS-1]  = liblz4_decompress_asm_select,
};
#endif
