// SPDX-License-Identifier: GPL-2.0
/*
 * kimi-module.c - Linux kernel module to iterate over all vfsmounts
 * For kernel 6.17
 */

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/fs.h>
#include <linux/mount.h>
#include <linux/seq_file.h>
#include <linux/nsproxy.h>
#include <linux/proc_ns.h>
#include <linux/slab.h>

static int __init kimi_module_init(void)
{
	struct mnt_namespace *ns;
	struct mount *mnt;
	int count = 0;

	pr_info("kimi-module: starting vfsmount iteration\n");

	/*
	 * Get the current task's mount namespace.
	 * In kernel 6.17, current->nsproxy->mnt_ns holds the namespace.
	 */
	ns = current->nsproxy->mnt_ns;
	if (!ns) {
		pr_err("kimi-module: failed to get mount namespace\n");
		return -EINVAL;
	}

	/*
	 * Iterate over all mounts in the namespace using list_for_each_entry.
	 * The mount list is protected by namespace_sem (read lock).
	 */
	down_read(&namespace_sem);

	list_for_each_entry(mnt, &ns->list, mnt_list) {
		struct path mnt_path;
		char *buf, *path_str;

		/* Skip unmounted or dying mounts */
		if (mnt->mnt.mnt_flags & MNT_DOOMED)
			continue;

		mnt_path.mnt = &mnt->mnt;
		mnt_path.dentry = mnt->mnt.mnt_root;

		buf = (char *)__get_free_page(GFP_KERNEL);
		if (!buf)
			continue;

		path_str = d_path(&mnt_path, buf, PAGE_SIZE);
		if (IS_ERR(path_str)) {
			free_page((unsigned long)buf);
			continue;
		}

		pr_info("kimi-module: [%d] dev=%d:%d path=%s flags=0x%x\n",
			count++,
			MAJOR(mnt->mnt.mnt_sb->s_dev),
			MINOR(mnt->mnt.mnt_sb->s_dev),
			path_str,
			mnt->mnt.mnt_flags);

		free_page((unsigned long)buf);
	}

	up_read(&namespace_sem);

	pr_info("kimi-module: total vfsmounts found: %d\n", count);
	return 0;
}

static void __exit kimi_module_exit(void)
{
	pr_info("kimi-module: exiting\n");
}

module_init(kimi_module_init);
module_exit(kimi_module_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Kimi");
MODULE_DESCRIPTION("Iterate over all vfsmounts in kernel 6.17");