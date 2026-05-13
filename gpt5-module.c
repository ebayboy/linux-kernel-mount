// SPDX-License-Identifier: GPL-2.0
/*
 * gpt5-module.c - 遍历当前挂载命名空间中的所有 vfsmount
 * 目标内核：Linux 6.17
 */

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/fs.h>
#include <linux/mount.h>
#include <linux/path.h>
#include <linux/dcache.h>
#include <linux/namei.h>
#include <linux/nsproxy.h>
#include <linux/sched.h>
#include <linux/rbtree.h>
#include <linux/rcupdate.h>
#include <linux/slab.h>
#include <linux/version.h>

/*
 * 说明：
 * 1) Linux 6.17 中 mnt_namespace 使用红黑树 mounts 管理挂载点。
 * 2) struct mount/fs/mount.h 非 UAPI 头，外部模块不可直接稳定包含。
 * 3) 这里给出与 6.17 对齐的最小字段布局，仅访问必需字段。
 */
struct mnt_pcp;
struct mountpoint;

struct mnt_namespace {
	struct ns_common ns;
	struct mount *root;
	struct rb_root mounts;
};

struct mount {
	struct hlist_node mnt_hash;
	struct mount *mnt_parent;
	struct dentry *mnt_mountpoint;
	struct vfsmount mnt;
	union {
		struct rcu_head mnt_rcu;
		struct llist_node mnt_llist;
	};
	struct mnt_pcp __percpu *mnt_pcp;
	struct list_head mnt_mounts;
	struct list_head mnt_child;
	struct list_head mnt_instance;
	const char *mnt_devname;
	union {
		struct rb_node mnt_node;
		struct list_head mnt_list;
	};
	struct list_head mnt_expire;
	struct list_head mnt_share;
	struct list_head mnt_slave_list;
	struct list_head mnt_slave;
	struct mount *mnt_master;
	struct mnt_namespace *mnt_ns;
	struct mountpoint *mnt_mp;
};

static const char *gpt5_fs_name(const struct mount *m)
{
	if (m->mnt.mnt_sb && m->mnt.mnt_sb->s_type)
		return m->mnt.mnt_sb->s_type->name;
	return "unknown";
}

static void gpt5_print_mount(int idx, struct mount *m)
{
	struct path p = {
		.mnt = &m->mnt,
		.dentry = m->mnt.mnt_root,
	};
	char *buf;
	char *path_str;

	buf = (char *)__get_free_page(GFP_KERNEL);
	if (!buf) {
		pr_info("gpt5-module: [%4d] fstype=%s devname=%s (no memory for path)\n",
			idx, gpt5_fs_name(m), m->mnt_devname ? m->mnt_devname : "none");
		return;
	}

	path_str = d_path(&p, buf, PAGE_SIZE);
	if (IS_ERR(path_str))
		path_str = "(d_path failed)";

	pr_info("gpt5-module: [%4d] dev=%u:%u fstype=%-12s devname=%-20s path=%s flags=0x%x\n",
		idx,
		MAJOR(m->mnt.mnt_sb->s_dev),
		MINOR(m->mnt.mnt_sb->s_dev),
		gpt5_fs_name(m),
		m->mnt_devname ? m->mnt_devname : "none",
		path_str,
		m->mnt.mnt_flags);

	free_page((unsigned long)buf);
}

static int gpt5_walk_mounts(struct mnt_namespace *ns)
{
	struct rb_node *node;
	int count = 0;

	rcu_read_lock();
	for (node = rb_first(&ns->mounts); node; node = rb_next(node)) {
		struct mount *m = rb_entry(node, struct mount, mnt_node);

		if (READ_ONCE(m->mnt.mnt_flags) & MNT_DOOMED)
			continue;

		gpt5_print_mount(count++, m);
	}
	rcu_read_unlock();

	return count;
}

static int __init gpt5_module_init(void)
{
	struct mnt_namespace *ns;
	int total;

	pr_info("gpt5-module: load, start iterating vfsmounts (kernel %d.%d.%d)\n",
		(LINUX_VERSION_CODE >> 16) & 0xff,
		(LINUX_VERSION_CODE >> 8) & 0xff,
		LINUX_VERSION_CODE & 0xff);

	if (!current->nsproxy)
		return -EINVAL;

	ns = current->nsproxy->mnt_ns;
	if (!ns)
		return -EINVAL;

	total = gpt5_walk_mounts(ns);
	pr_info("gpt5-module: done, mounts=%d\n", total);
	return 0;
}

static void __exit gpt5_module_exit(void)
{
	pr_info("gpt5-module: unload\n");
}

module_init(gpt5_module_init);
module_exit(gpt5_module_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("GPT5");
MODULE_DESCRIPTION("Traverse all vfsmounts in current mount namespace for Linux 6.17");
MODULE_VERSION("1.0.0");