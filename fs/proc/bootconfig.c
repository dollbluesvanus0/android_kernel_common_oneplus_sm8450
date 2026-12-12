// SPDX-License-Identifier: GPL-2.0
/*
 * /proc/bootconfig - Extra boot configuration
 */
#include <linux/fs.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/printk.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/bootconfig.h>
#include <linux/slab.h>
#include <linux/string.h>

static char *saved_boot_config;

#ifdef CONFIG_KSU_SUSFS_SPOOF_CMDLINE_OR_BOOTCONFIG
extern struct static_key_false susfs_is_fake_cmdline_or_bootconfig_buffer_set;
extern void susfs_spoof_cmdline_or_bootconfig(struct seq_file *m);

struct bootconfig_spoof_rule {
	const char *prefix;
	size_t prefix_len;
	const char *replacement;
};

static const struct bootconfig_spoof_rule bootconfig_spoof_rules[] = {
	{
		.prefix = "androidboot.verifiedbootstate = ",
		.prefix_len = sizeof("androidboot.verifiedbootstate = ") - 1,
		.replacement = "androidboot.verifiedbootstate = \"green\"",
	},
	{
		.prefix = "androidboot.vbmeta.device_state = ",
		.prefix_len = sizeof("androidboot.vbmeta.device_state = ") - 1,
		.replacement = "androidboot.vbmeta.device_state = \"locked\"",
	},
	{
		.prefix = "androidboot.flash.locked = ",
		.prefix_len = sizeof("androidboot.flash.locked = ") - 1,
		.replacement = "androidboot.flash.locked = \"1\"",
	},
	{
		.prefix = "androidboot.veritymode = ",
		.prefix_len = sizeof("androidboot.veritymode = ") - 1,
		.replacement = "androidboot.veritymode = \"enforcing\"",
	},
	{
		.prefix = "androidboot.warranty_bit = ",
		.prefix_len = sizeof("androidboot.warranty_bit = ") - 1,
		.replacement = "androidboot.warranty_bit = \"0\"",
	},
};

static const char *find_bootconfig_replacement(const char *line, size_t line_len)
{
	size_t i;

	for (i = 0; i < ARRAY_SIZE(bootconfig_spoof_rules); i++) {
		if (line_len >= bootconfig_spoof_rules[i].prefix_len &&
		    !strncmp(line, bootconfig_spoof_rules[i].prefix,
			     bootconfig_spoof_rules[i].prefix_len))
			return bootconfig_spoof_rules[i].replacement;
	}
	return NULL;
}

static void show_sanitized_bootconfig(struct seq_file *m, const char *buf)
{
	const char *p = buf;

	while (*p) {
		const char *nl = strchr(p, '\n');
		size_t line_len = nl ? (size_t)(nl - p) : strlen(p);
		const char *rep = find_bootconfig_replacement(p, line_len);

		if (rep)
			seq_puts(m, rep);
		else
			seq_write(m, p, line_len);

		if (nl) {
			seq_putc(m, '\n');
			p = nl + 1;
		} else {
			break;
		}
	}
}
#endif

static int boot_config_proc_show(struct seq_file *m, void *v)
{
#ifdef CONFIG_KSU_SUSFS_SPOOF_CMDLINE_OR_BOOTCONFIG
	if (static_branch_likely(&susfs_is_fake_cmdline_or_bootconfig_buffer_set)) {
		if (saved_boot_config) {
			susfs_spoof_cmdline_or_bootconfig(m);
			return 0;
		}
	}
	if (saved_boot_config)
		show_sanitized_bootconfig(m, saved_boot_config);
#else
	if (saved_boot_config)
		seq_puts(m, saved_boot_config);
#endif
	return 0;
}

/* Rest size of buffer */
#define rest(dst, end) ((end) > (dst) ? (end) - (dst) : 0)

/* Return the needed total length if @size is 0 */
static int __init copy_xbc_key_value_list(char *dst, size_t size)
{
	struct xbc_node *leaf, *vnode;
	char *key, *end = dst + size;
	const char *val;
	char q;
	int ret = 0;

	key = kzalloc(XBC_KEYLEN_MAX, GFP_KERNEL);
	if (!key)
		return -ENOMEM;

	xbc_for_each_key_value(leaf, val) {
		ret = xbc_node_compose_key(leaf, key, XBC_KEYLEN_MAX);
		if (ret < 0)
			break;
		ret = snprintf(dst, rest(dst, end), "%s = ", key);
		if (ret < 0)
			break;
		dst += ret;
		vnode = xbc_node_get_child(leaf);
		if (vnode) {
			xbc_array_for_each_value(vnode, val) {
				if (strchr(val, '"'))
					q = '\'';
				else
					q = '"';
				ret = snprintf(dst, rest(dst, end), "%c%s%c%s",
					q, val, q, xbc_node_is_array(vnode) ? ", " : "\n");
				if (ret < 0)
					goto out;
				dst += ret;
			}
		} else {
			ret = snprintf(dst, rest(dst, end), "\"\"\n");
			if (ret < 0)
				break;
			dst += ret;
		}
	}
out:
	kfree(key);

	return ret < 0 ? ret : dst - (end - size);
}

static int __init proc_boot_config_init(void)
{
	int len;

	len = copy_xbc_key_value_list(NULL, 0);
	if (len < 0)
		return len;

	if (len > 0) {
		saved_boot_config = kzalloc(len + 1, GFP_KERNEL);
		if (!saved_boot_config)
			return -ENOMEM;

		len = copy_xbc_key_value_list(saved_boot_config, len + 1);
		if (len < 0) {
			kfree(saved_boot_config);
			return len;
		}
	}

	proc_create_single("bootconfig", 0, NULL, boot_config_proc_show);

	return 0;
}
fs_initcall(proc_boot_config_init);
