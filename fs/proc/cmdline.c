// SPDX-License-Identifier: GPL-2.0
#include <linux/fs.h>
#include <linux/init.h>
#include <linux/jump_label.h>
#include <linux/kernel.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/string.h>

#ifdef CONFIG_KSU_SUSFS_SPOOF_CMDLINE_OR_BOOTCONFIG
extern struct static_key_false susfs_is_fake_cmdline_or_bootconfig_buffer_set;
extern bool susfs_spoof_cmdline_if_cmdline_format(struct seq_file *m);

struct cmdline_spoof_rule {
	const char *prefix;
	size_t prefix_len;
	const char *replacement;
};

static const struct cmdline_spoof_rule cmdline_spoof_rules[] = {
	{
		.prefix = "androidboot.verifiedbootstate=",
		.prefix_len = sizeof("androidboot.verifiedbootstate=") - 1,
		.replacement = "androidboot.verifiedbootstate=green",
	},
	{
		.prefix = "androidboot.vbmeta.device_state=",
		.prefix_len = sizeof("androidboot.vbmeta.device_state=") - 1,
		.replacement = "androidboot.vbmeta.device_state=locked",
	},
	{
		.prefix = "androidboot.flash.locked=",
		.prefix_len = sizeof("androidboot.flash.locked=") - 1,
		.replacement = "androidboot.flash.locked=1",
	},
	{
		.prefix = "androidboot.veritymode=",
		.prefix_len = sizeof("androidboot.veritymode=") - 1,
		.replacement = "androidboot.veritymode=enforcing",
	},
	{
		.prefix = "androidboot.warranty_bit=",
		.prefix_len = sizeof("androidboot.warranty_bit=") - 1,
		.replacement = "androidboot.warranty_bit=0",
	},
};

static const char *find_cmdline_replacement(const char *tok, size_t tok_len)
{
	size_t i;

	for (i = 0; i < ARRAY_SIZE(cmdline_spoof_rules); i++) {
		if (tok_len >= cmdline_spoof_rules[i].prefix_len &&
		    !strncmp(tok, cmdline_spoof_rules[i].prefix,
			     cmdline_spoof_rules[i].prefix_len))
			return cmdline_spoof_rules[i].replacement;
	}
	return NULL;
}

struct cmdline_strip_rule {
	const char *token;
	size_t token_len;
};

static const struct cmdline_strip_rule cmdline_strip_rules[] = {
	{
		.token = "mitigations=off",
		.token_len = sizeof("mitigations=off") - 1,
	},
	{
		.token = "init_on_alloc=0",
		.token_len = sizeof("init_on_alloc=0") - 1,
	},
	{
		.token = "kasan=off",
		.token_len = sizeof("kasan=off") - 1,
	},
	{
		.token = "kfence.sample_interval=0",
		.token_len = sizeof("kfence.sample_interval=0") - 1,
	},
	{
		.token = "schedstats=disable",
		.token_len = sizeof("schedstats=disable") - 1,
	},
	{
		.token = "msm_rtb.filter=0x0",
		.token_len = sizeof("msm_rtb.filter=0x0") - 1,
	},
};

static bool is_stripped_cmdline_token(const char *tok, size_t tok_len)
{
	size_t i;

	for (i = 0; i < ARRAY_SIZE(cmdline_strip_rules); i++) {
		if (tok_len == cmdline_strip_rules[i].token_len &&
		    !strncmp(tok, cmdline_strip_rules[i].token,
			     cmdline_strip_rules[i].token_len))
			return true;
	}
	return false;
}
#endif

static int cmdline_proc_show(struct seq_file *m, void *v)
{
#ifdef CONFIG_KSU_SUSFS_SPOOF_CMDLINE_OR_BOOTCONFIG
	const char *p = saved_command_line;
	bool emitted = false;

	if (static_branch_unlikely(&susfs_is_fake_cmdline_or_bootconfig_buffer_set) &&
	    susfs_spoof_cmdline_if_cmdline_format(m)) {
		seq_putc(m, '\n');
		return 0;
	}

	while (*p) {
		const char *tok;
		const char *rep;
		size_t tok_len;

		while (*p == ' ' || *p == '\t')
			p++;
		if (!*p)
			break;

		tok = p;
		while (*p && *p != ' ' && *p != '\t')
			p++;
		tok_len = p - tok;

		if (is_stripped_cmdline_token(tok, tok_len))
			continue;

		if (emitted)
			seq_putc(m, ' ');
		emitted = true;

		rep = find_cmdline_replacement(tok, tok_len);
		if (rep)
			seq_puts(m, rep);
		else
			seq_write(m, tok, tok_len);
	}
#else
	seq_puts(m, saved_command_line);
#endif
	seq_putc(m, '\n');
	return 0;
}

static int __init proc_cmdline_init(void)
{
	proc_create_single("cmdline", 0, NULL, cmdline_proc_show);
	return 0;
}
fs_initcall(proc_cmdline_init);
