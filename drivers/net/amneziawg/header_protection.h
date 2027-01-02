/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _AWG_HEADER_PROTECTION
#define _AWG_HEADER_PROTECTION

#include "messages.h"

#include <linux/rwsem.h>
#include <linux/types.h>
#include <crypto/chacha.h>

struct awg_device;

enum header_protection_lengths {
	HEADER_PROTECTION_KEY_SIZE = CHACHA_KEY_SIZE,
	HEADER_PROTECTION_KEY_WORDS = CHACHA_KEY_SIZE / sizeof(u32),
	HEADER_PROTECTION_NONCE_SIZE = 12,
};

struct awg_chacha_state {
	u32 x[CHACHA_STATE_WORDS];
};

struct header_protection {
	u32 key[HEADER_PROTECTION_KEY_WORDS];
	struct rw_semaphore lock;
	bool has_protection;
};

bool awg_header_protection_init(struct awg_chacha_state *state,
				struct awg_device *dev, const u8 *nonce);
void awg_header_protection_set_key(struct header_protection *p,
				   const u8 key[HEADER_PROTECTION_KEY_SIZE]);
bool awg_header_protection_get_key(struct header_protection *p,
				   u8 key[HEADER_PROTECTION_KEY_SIZE]);

#endif /* _AWG_HEADER_PROTECTION */
