// SPDX-License-Identifier: GPL-2.0
/*
 * claude-4-7-module.c - Linux 内核模块：遍历当前挂载命名空间中的所有 vfsmount
 *
 * 适配内核版本：Linux 6.17
 *
 * 重要说明（6.17 相关变化）：
 *   1. 自 v6.8 起，struct mnt_namespace 的挂载点集合由链表 (->list)
 *      改为红黑树 (->mounts)，每个 struct mount 通过 mnt_node 挂入。
 *   2. namespace_sem 仍为内核内部信号量，但未导出给模块使用；
 *      可改用 RCU 读侧临界区遍历挂载红黑树（参考 fs/namespace.c
 *      中 m_start/m_next 的实现思路），对于只读快照足够。
 *   3. struct mount 定义位于 fs/mount.h，并未对外导出。为了在
 *      外部模块中使用，这里同步给出一份与 6.17 兼容的最小布局
 *      （仅访问需要的字段，偏移与内核保持一致）。
 *      若你的构建环境可直接 include "fs/mount.h"（如在内核源码树
 *      内 out-of-tree 编译并配置了 -I），请优先使用官方头文件。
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
#include <linux/rculist.h>
#include <linux/slab.h>
#include <linux/version.h>

/*
 * ----------------------------------------------------------------------------
 * struct mount 的最小可见定义（来源：linux-6.17 fs/mount.h）
 *
 * 注意：以下定义必须与运行时内核完全一致，否则会读出错误的字段。
 *      如果可以直接包含内核源码树里的 fs/mount.h，请优先使用之，
 *      并删除本段定义。
 * ----------------------------------------------------------------------------
 */
#ifndef CLAUDE_HAVE_FS_MOUNT_H

struct mnt_pcp;
struct mountpoint;

struct mnt_namespace {
	struct ns_common	ns;
	struct mount *		root;
	struct rb_root		mounts;		/* 6.17：挂载点红黑树根 */
	/* 后续字段在本模块中不直接访问 */
};

struct mount {
	struct hlist_node	mnt_hash;
	struct mount		*mnt_parent;
	struct dentry		*mnt_mountpoint;
	struct vfsmount		mnt;
	union {
		struct rcu_head	mnt_rcu;
		struct llist_node mnt_llist;
	};
	struct mnt_pcp __percpu	*mnt_pcp;
	struct list_head	mnt_mounts;
	struct list_head	mnt_child;
	struct list_head	mnt_instance;
	const char		*mnt_devname;
	union {
		struct rb_node	mnt_node;	/* 红黑树节点：挂入 ns->mounts */
		struct list_head mnt_list;	/* 兼容老版本字段，6.17 已弃用 */
	};
	struct list_head	mnt_expire;
	struct list_head	mnt_share;
	struct list_head	mnt_slave_list;
	struct list_head	mnt_slave;
	struct mount		*mnt_master;
	struct mnt_namespace	*mnt_ns;
	struct mountpoint	*mnt_mp;
	/* 之后还有更多字段，本模块仅访问到此处 */
};

#define real_mount(mnt)	container_of(mnt, struct mount, mnt)

#endif /* !CLAUDE_HAVE_FS_MOUNT_H */

/* ------------------------------------------------------------------------- */

static const char *mnt_fs_type(const struct mount *m)
{
	if (m->mnt.mnt_sb && m->mnt.mnt_sb->s_type)
		return m->mnt.mnt_sb->s_type->name;
	return "(unknown)";
}

static void claude_print_mount(int idx, struct mount *m)
{
	struct path p = {
		.mnt    = &m->mnt,
		.dentry = m->mnt.mnt_root,
	};
	char *buf;
	char *resolved;

	buf = (char *)__get_free_page(GFP_KERNEL);
	if (!buf) {
		pr_info("claude-4-7: [%4d] devname=%s fstype=%s (无内存解析路径)\n",
			idx,
			m->mnt_devname ? m->mnt_devname : "none",
			mnt_fs_type(m));
		return;
	}

	resolved = d_path(&p, buf, PAGE_SIZE);
	if (IS_ERR(resolved))
		resolved = (char *)"(d_path failed)";

	pr_info("claude-4-7: [%4d] dev=%u:%u fstype=%-12s devname=%-20s path=%s flags=0x%x\n",
		idx,
		MAJOR(m->mnt.mnt_sb->s_dev),
		MINOR(m->mnt.mnt_sb->s_dev),
		mnt_fs_type(m),
		m->mnt_devname ? m->mnt_devname : "none",
		resolved,
		m->mnt.mnt_flags);

	free_page((unsigned long)buf);
}

/*
 * 通过红黑树遍历挂载命名空间中的所有 mount。
 * 使用 RCU 读侧临界区保护：6.17 中 mnt_namespace 的红黑树节点
 * 的插入/删除由 namespace_sem 串行化，并通过 RCU 释放，可安全读取。
 */
static int claude_walk_mounts(struct mnt_namespace *ns)
{
	struct rb_node *node;
	int count = 0;

	rcu_read_lock();
	for (node = rb_first(&ns->mounts); node; node = rb_next(node)) {
		struct mount *m = rb_entry(node, struct mount, mnt_node);

		if (READ_ONCE(m->mnt.mnt_flags) & MNT_DOOMED)
			continue;

		claude_print_mount(count++, m);
	}
	rcu_read_unlock();

	return count;
}

static int __init claude_4_7_init(void)
{
	struct mnt_namespace *ns;
	int total;

	pr_info("claude-4-7: 模块加载，开始遍历 vfsmount (kernel %d.%d.%d)\n",
		(LINUX_VERSION_CODE >> 16) & 0xff,
		(LINUX_VERSION_CODE >> 8)  & 0xff,
		(LINUX_VERSION_CODE)       & 0xff);

	if (!current->nsproxy) {
		pr_err("claude-4-7: current->nsproxy 为空\n");
		return -EINVAL;
	}

	ns = current->nsproxy->mnt_ns;
	if (!ns) {
		pr_err("claude-4-7: 无法获取当前 mount namespace\n");
		return -EINVAL;
	}

	total = claude_walk_mounts(ns);
	pr_info("claude-4-7: 遍历完成，共发现 %d 个挂载点\n", total);

	/* 返回 0 让模块保持加载；返回 -ECANCELED 则一次性运行后立刻卸载。*/
	return 0;
}

static void __exit claude_4_7_exit(void)
{
	pr_info("claude-4-7: 模块卸载\n");
}

module_init(claude_4_7_init);
module_exit(claude_4_7_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Claude");
MODULE_DESCRIPTION("遍历当前 mount namespace 中所有 vfsmount（适配 Linux 6.17）");
MODULE_VERSION("1.0");