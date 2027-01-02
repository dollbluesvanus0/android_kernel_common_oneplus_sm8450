/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Boeffla Wakelock Blocker interface for drivers/base/power/wakeup.c.
 *
 * Keeps struct wakeup_source layout untouched for Android GKI KMI safety.
 */
#ifndef _BOEFFLA_WL_BLOCKER_H
#define _BOEFFLA_WL_BLOCKER_H

#include <linux/types.h>

#ifdef CONFIG_BOEFFLA_WL_BLOCKER
bool boeffla_wl_is_blocked(const char *name);
#else
static inline bool boeffla_wl_is_blocked(const char *name)
{
	return false;
}
#endif

#endif /* _BOEFFLA_WL_BLOCKER_H */
