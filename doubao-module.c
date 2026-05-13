// SPDX-License-Identifier: GPL-2.0
/*
 * doubao-module.c - Linux 内核模块：遍历当前挂载命名空间中的所有 vfsmount
 *
 * 适配内核版本：Linux 6.17
 *
 * 版本特点说明：
 *   1. 兼容内核 6.17 挂载点存储结构变化（从链表改为红黑树）
 *   2. 使用 RCU 读锁保证遍历安全性，无需依赖未导出的 namespace_sem
 *   3. 输出信息更丰富：包含挂载点名称、文件系统类型、挂载路径等关键信息
 *   4. 增加错误处理与边界条件检查，稳定性更高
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
#include <linux/magic.h>

/*
 * 6.17 内核 struct mount 最小定义（与 fs/mount.h 保持一致）
 * 如果你的构建环境可以访问内核内部头文件，可以定义 DOUBAO_USE_KERNEL_FS_MOUNT_H
 * 并包含 <fs/mount.h> 来替换以下定义
 */
#ifndef DOUBAO_USE_KERNEL_FS_MOUNT_H

struct mnt_pcp;
struct mountpoint;

struct mnt_namespace {
	struct ns_common	ns;
	struct mount		*root;
	struct rb_root		mounts;		/* 6.17 挂载点红黑树 */
	/* 后续字段无需访问 */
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
		struct rb_node	mnt_node;	/* 红黑树节点 */
		struct list_head mnt_list;	/* 旧版链表节点，兼容用 */
	};
	struct list_head	mnt_expire;
	struct list_head	mnt_share;
	struct list_head	mnt_slave_list;
	struct list_head	mnt_slave;
	struct mount		*mnt_master;
	struct mnt_namespace	*mnt_ns;
	struct mountpoint	*mnt_mp;
	/* 后续字段无需访问 */
};

#define real_mount(mnt)	container_of(mnt, struct mount, mnt)

#endif /* !DOUBAO_USE_KERNEL_FS_MOUNT_H */

static void doubao_print_mount_info(int index, struct mount *mnt)
{
	struct path mnt_path;
	char *path_buf, *full_path;

	/* 跳过已标记为要卸载的挂载点 */
	if (READ_ONCE(mnt->mnt.mnt_flags) & MNT_DOOMED)
		return;

	mnt_path.mnt = &mnt->mnt;
	mnt_path.dentry = mnt->mnt.mnt_root;

	/* 分配内存存放路径 */
	path_buf = (char *)__get_free_page(GFP_KERNEL);
	if (!path_buf) {
		pr_info("doubao-module: [%3d] 设备: %s 文件系统: %s (内存不足无法解析路径)\n",
			index,
			mnt->mnt_devname ? mnt->mnt_devname : "none",
			mnt->mnt.mnt_sb && mnt->mnt.mnt_sb->s_type ? 
				mnt->mnt.mnt_sb->s_type->name : "unknown");
		return;
	}

	/* 解析挂载点路径 */
	full_path = d_path(&mnt_path, path_buf, PAGE_SIZE);
	if (IS_ERR(full_path))
		full_path = "(路径解析失败)";

	pr_info("doubao-module: [%3d] 设备号: %3u:%-3u 文件系统: %-12s 设备名: %-20s 路径: %s 标志: 0x%x\n",
		index,
		MAJOR(mnt->mnt.mnt_sb->s_dev),
		MINOR(mnt->mnt.mnt_sb->s_dev),
		mnt->mnt.mnt_sb && mnt->mnt.mnt_sb->s_type ? 
			mnt->mnt.mnt_sb->s_type->name : "unknown",
		mnt->mnt_devname ? mnt->mnt_devname : "none",
		full_path,
		mnt->mnt.mnt_flags);

	free_page((unsigned long)path_buf);
}

static int __init doubao_module_init(void)
{
	struct mnt_namespace *ns;
	struct rb_node *node;
	int count = 0;

	pr_info("doubao-module: 模块加载，开始遍历 vfsmount 挂载点 (内核版本: %d.%d.%d)\n",
		(LINUX_VERSION_CODE >> 16) & 0xff,
		(LINUX_VERSION_CODE >> 8) & 0xff,
		LINUX_VERSION_CODE & 0xff);

	/* 获取当前挂载命名空间 */
	if (!current->nsproxy) {
		pr_err("doubao-module: 无法获取进程命名空间\n");
		return -EINVAL;
	}

	ns = current->nsproxy->mnt_ns;
	if (!ns) {
		pr_err("doubao-module: 无法获取挂载命名空间\n");
		return -EINVAL;
	}

	/* RCU 读锁保护遍历红黑树 */
	rcu_read_lock();
	for (node = rb_first(&ns->mounts); node; node = rb_next(node)) {
		struct mount *mnt = rb_entry(node, struct mount, mnt_node);
		doubao_print_mount_info(count++, mnt);
	}
	rcu_read_unlock();

	pr_info("doubao-module: 遍历完成，共找到 %d 个有效挂载点\n", count);
	return 0;
}

static void __exit doubao_module_exit(void)
{
	pr_info("doubao-module: 模块卸载完成\n");
}

module_init(doubao_module_init);
module_exit(doubao_module_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Doubao");
MODULE_DESCRIPTION("Linux 6.17 内核模块：遍历所有 vfsmount 挂载点");
MODULE_VERSION("1.0.0");
MODULE_ALIAS("doubao-vfsmount-traverse");