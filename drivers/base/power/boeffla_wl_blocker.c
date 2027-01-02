// SPDX-License-Identifier: GPL-2.0
/*
 * Boeffla Wakelock Blocker (v1.1.0 interface, RCU-hardened for 5.10 GKI)
 *
 * Exposes /sys/class/misc/boeffla_wakelock_blocker/:
 *   - wakelock_blocker         (RW, semicolon-separated user blocklist)
 *   - wakelock_blocker_default (RW, semicolon-separated default blocklist; empty by default)
 *   - version                  (RO, driver version string)
 *   - debug                    (RW, 0/1 ratelimited block logging)
 *
 * Default blocklist is intentionally empty so ColorOS/Android push
 * notifications and vendor wakeup behavior remain untouched unless
 * explicitly configured from userspace.
 */

#include <linux/ctype.h>
#include <linux/device.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/miscdevice.h>
#include <linux/mutex.h>
#include <linux/ratelimit.h>
#include <linux/rcupdate.h>
#include <linux/slab.h>
#include <linux/string.h>
#include <linux/sysfs.h>

#include "boeffla_wl_blocker.h"

#define BOEFFLA_WL_BLOCKER_VERSION	"1.1.0"
#define BOEFFLA_WL_MAX_LEN		1024

struct wl_blocker_state {
	struct rcu_head rcu;
	char search[];
};

static DEFINE_MUTEX(wl_blocker_mutex);
static char list_wl[BOEFFLA_WL_MAX_LEN];
static char list_wl_default[BOEFFLA_WL_MAX_LEN];
static struct wl_blocker_state __rcu *wl_blocker_state;
static bool wl_debug;

static bool wl_list_contains(const char *list, const char *name, size_t nlen)
{
	const char *p = list;

	while ((p = strchr(p, ';')) != NULL) {
		p++;
		if (!*p)
			break;
		if (strncmp(p, name, nlen) == 0 && p[nlen] == ';')
			return true;
	}
	return false;
}

bool boeffla_wl_is_blocked(const char *name)
{
	struct wl_blocker_state *state;
	bool blocked = false;
	size_t nlen;

	if (!name || !name[0])
		return false;

	rcu_read_lock();
	state = rcu_dereference(wl_blocker_state);
	if (unlikely(state)) {
		nlen = strnlen(name, BOEFFLA_WL_MAX_LEN + 1);
		if (nlen && nlen <= BOEFFLA_WL_MAX_LEN)
			blocked = wl_list_contains(state->search, name, nlen);
	}
	rcu_read_unlock();

	if (unlikely(blocked && READ_ONCE(wl_debug)))
		pr_info_ratelimited("boeffla_wl_blocker: blocked %s\n", name);

	return blocked;
}

static void append_wl_tokens(char *dst, size_t cap, size_t *pos,
			     const char *src)
{
	const char *p = src;

	while (*p) {
		const char *start;
		const char *end;
		size_t tlen;

		while (*p == ';' || isspace((unsigned char)*p))
			p++;
		if (!*p)
			break;

		start = p;
		while (*p && *p != ';')
			p++;
		end = p;
		while (end > start && isspace((unsigned char)end[-1]))
			end--;

		tlen = end - start;
		if (!tlen)
			continue;
		if (*pos + tlen + 2 > cap)
			break;

		if (*pos == 0)
			dst[(*pos)++] = ';';
		memcpy(dst + *pos, start, tlen);
		*pos += tlen;
		dst[(*pos)++] = ';';
	}
	if (*pos < cap)
		dst[*pos] = '\0';
}

static int wl_blocker_update(char *target, const char *buf, size_t count)
{
	struct wl_blocker_state *new_state = NULL;
	struct wl_blocker_state *old_state;
	char tmp[BOEFFLA_WL_MAX_LEN];
	size_t len = count;
	size_t combined_cap;
	size_t pos = 0;

	while (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\r'))
		len--;
	if (len >= BOEFFLA_WL_MAX_LEN)
		return -EINVAL;

	memcpy(tmp, buf, len);
	tmp[len] = '\0';

	/* Reject embedded NUL bytes from userspace input. */
	if (strlen(tmp) != len)
		return -EINVAL;

	mutex_lock(&wl_blocker_mutex);

	combined_cap = strlen(list_wl_default) + strlen(list_wl) + len + 4;
	new_state = kzalloc(struct_size(new_state, search, combined_cap),
			    GFP_KERNEL);
	if (!new_state) {
		mutex_unlock(&wl_blocker_mutex);
		return -ENOMEM;
	}

	if (target == list_wl_default) {
		append_wl_tokens(new_state->search, combined_cap, &pos, tmp);
		append_wl_tokens(new_state->search, combined_cap, &pos, list_wl);
	} else {
		append_wl_tokens(new_state->search, combined_cap, &pos,
				 list_wl_default);
		append_wl_tokens(new_state->search, combined_cap, &pos, tmp);
	}

	if (pos == 0) {
		kfree(new_state);
		new_state = NULL;
	}

	strscpy(target, tmp, BOEFFLA_WL_MAX_LEN);
	old_state = rcu_dereference_protected(wl_blocker_state,
					      lockdep_is_held(&wl_blocker_mutex));
	rcu_assign_pointer(wl_blocker_state, new_state);

	mutex_unlock(&wl_blocker_mutex);

	if (old_state)
		kfree_rcu(old_state, rcu);

	return count;
}

static ssize_t wakelock_blocker_show(struct device *dev,
				     struct device_attribute *attr, char *buf)
{
	ssize_t ret;

	mutex_lock(&wl_blocker_mutex);
	ret = scnprintf(buf, PAGE_SIZE, "%s\n", list_wl);
	mutex_unlock(&wl_blocker_mutex);

	return ret;
}

static ssize_t wakelock_blocker_store(struct device *dev,
				      struct device_attribute *attr,
				      const char *buf, size_t count)
{
	return wl_blocker_update(list_wl, buf, count);
}

static ssize_t wakelock_blocker_default_show(struct device *dev,
					     struct device_attribute *attr,
					     char *buf)
{
	ssize_t ret;

	mutex_lock(&wl_blocker_mutex);
	ret = scnprintf(buf, PAGE_SIZE, "%s\n", list_wl_default);
	mutex_unlock(&wl_blocker_mutex);

	return ret;
}

static ssize_t wakelock_blocker_default_store(struct device *dev,
					      struct device_attribute *attr,
					      const char *buf, size_t count)
{
	return wl_blocker_update(list_wl_default, buf, count);
}

static ssize_t version_show(struct device *dev,
			    struct device_attribute *attr, char *buf)
{
	return scnprintf(buf, PAGE_SIZE, "%s\n", BOEFFLA_WL_BLOCKER_VERSION);
}

static ssize_t debug_show(struct device *dev,
			  struct device_attribute *attr, char *buf)
{
	return scnprintf(buf, PAGE_SIZE, "%d\n", READ_ONCE(wl_debug) ? 1 : 0);
}

static ssize_t debug_store(struct device *dev,
			   struct device_attribute *attr,
			   const char *buf, size_t count)
{
	bool val;
	int ret;

	ret = kstrtobool(buf, &val);
	if (ret)
		return ret;

	WRITE_ONCE(wl_debug, val);
	return count;
}

static DEVICE_ATTR_RW(wakelock_blocker);
static DEVICE_ATTR_RW(wakelock_blocker_default);
static DEVICE_ATTR_RO(version);
static DEVICE_ATTR_RW(debug);

static struct attribute *boeffla_wl_blocker_attrs[] = {
	&dev_attr_wakelock_blocker.attr,
	&dev_attr_wakelock_blocker_default.attr,
	&dev_attr_version.attr,
	&dev_attr_debug.attr,
	NULL,
};

ATTRIBUTE_GROUPS(boeffla_wl_blocker);

static struct miscdevice boeffla_wl_blocker_device = {
	.minor	= MISC_DYNAMIC_MINOR,
	.name	= "boeffla_wakelock_blocker",
	.groups	= boeffla_wl_blocker_groups,
};

static int __init boeffla_wl_blocker_init(void)
{
	int ret;

	ret = misc_register(&boeffla_wl_blocker_device);
	if (ret)
		pr_err("boeffla_wl_blocker: failed to register misc device (%d)\n",
		       ret);
	return ret;
}
late_initcall(boeffla_wl_blocker_init);
