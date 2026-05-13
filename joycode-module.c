#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/mount.h>
#include <linux/path.h>
#include <linux/dcache.h>
#include <linux/fs.h>
#include <linux/nsproxy.h>
#include <linux/ns_common.h>
#include <linux/mnt_namespace.h>
#include <linux/rculist.h>
#include <linux/seq_file.h>
#include <linux/proc_fs.h>

MODULE_LICENSE("GPL");
MODULE_AUTHOR("JoyCode");
MODULE_DESCRIPTION("遍历所有VFS挂载点的内核模块");
MODULE_VERSION("1.0");

// 遍历挂载点的回调函数
static void print_mount_info(struct vfsmount *mnt, struct path *path)
{
    char *path_buf;
    char *mnt_path;
    
    path_buf = (char *)__get_free_page(GFP_KERNEL);
    if (!path_buf)
        return;
        
    mnt_path = d_path(path, path_buf, PAGE_SIZE);
    if (!IS_ERR(mnt_path)) {
        printk(KERN_INFO "JoyCode Module: Mount Point - %s, Device - %s, FS Type - %s\n",
               mnt_path,
               mnt->mnt_sb->s_id,
               mnt->mnt_sb->s_type->name);
    }
    
    free_page((unsigned long)path_buf);
}

// 遍历所有挂载点的主要函数
static void traverse_all_mounts(void)
{
    struct mnt_namespace *ns;
    struct mount *mnt;
    struct path path;
    unsigned int seq;
    
    printk(KERN_INFO "JoyCode Module: 开始遍历所有VFS挂载点...\n");
    
    // 获取当前进程的挂载命名空间
    ns = current->nsproxy->mnt_ns;
    if (!ns) {
        printk(KERN_ERR "JoyCode Module: 无法获取挂载命名空间\n");
        return;
    }
    
    // 使用RCU锁保护遍历过程
    rcu_read_lock();
    retry:
    seq = read_seqbegin(&ns->seq);
    
    // 遍历命名空间中的所有挂载点
    list_for_each_entry_rcu(mnt, &ns->list, mnt_list) {
        if (mnt->mnt.mnt_root) {
            path.mnt = &mnt->mnt;
            path.dentry = mnt->mnt.mnt_root;
            print_mount_info(&mnt->mnt, &path);
        }
    }
    
    if (read_seqretry(&ns->seq, seq))
        goto retry;
        
    rcu_read_unlock();
    
    printk(KERN_INFO "JoyCode Module: 遍历完成\n");
}

// 模块初始化函数
static int __init joycode_module_init(void)
{
    printk(KERN_INFO "JoyCode Module: 初始化模块...\n");
    traverse_all_mounts();
    return 0;
}

// 模块退出函数
static void __exit joycode_module_exit(void)
{
    printk(KERN_INFO "JoyCode Module: 模块卸载\n");
}

module_init(joycode_module_init);
module_exit(joycode_module_exit);