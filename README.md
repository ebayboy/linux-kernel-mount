# Linux 内核模块 - VFS 挂载点遍历

本项目包含多个 Linux 内核模块，用于遍历和显示当前挂载命名空间中的所有 VFS 挂载点。所有模块均适配 Linux 内核版本 6.17。

## 项目背景

从 Linux 内核 v6.8 开始，`struct mnt_namespace` 的挂载点集合管理方式发生了重大变化：从链表结构改为红黑树结构（`->mounts`）。本项目中的模块针对这一变化进行了适配，展示了如何在内核 6.17 中正确遍历挂载点。

## 模块列表

### 1. claude-4-7-module.ko

- **特点**：详细注释，完整说明内核 6.17 的结构变化
- **功能**：遍历挂载命名空间中的所有 vfsmount，输出挂载点信息
- **技术**：使用 RCU 读锁保证遍历安全性，无需依赖未导出的 `namespace_sem`

### 2. doubao-module.ko

- **特点**：增强的错误处理和边界条件检查
- **功能**：输出更丰富的挂载信息（名称、文件系统类型、挂载路径等）
- **技术**：兼容红黑树存储结构，稳定性更高

### 3. glm5-module.ko

- **特点**：简洁实现，代码清晰
- **功能**：基础挂载点遍历与计数
- **技术**：适配内核 6.17 的命名空间访问方式

### 4. gpt5-module.ko

- **特点**：最小字段布局定义，对齐内核 6.17
- **功能**：高效遍历挂载点红黑树
- **技术**：使用 RCU 保护机制

### 5. joycode-module.ko

- **特点**：使用 `/proc` 接口输出信息
- **功能**：遍历所有 VFS 挂载点并格式化输出
- **技术**：集成 seq_file 机制

### 6. kimi-module.ko

- **特点**：轻量级实现
- **功能**：挂载点计数与基本信息展示
- **技术**：适配内核 6.17 命名空间结构

## 系统要求

- Linux 内核版本：6.17
- 内核头文件：linux-headers-$(uname -r)
- 构建工具：make, gcc

## 编译与安装

### 编译所有模块

```bash
make
```

### 编译单个模块

```bash
make claude-4-7-module.ko
make doubao-module.ko
make glm5-module.ko
make gpt5-module.ko
make joycode-module.ko
make kimi-module.ko
```

### 清理构建产物

```bash
make clean
```

### 安装模块到系统

```bash
sudo make install
```

## 使用方法

### 加载模块

```bash
sudo insmod claude-4-7-module.ko
sudo insmod doubao-module.ko
sudo insmod glm5-module.ko
sudo insmod gpt5-module.ko
sudo insmod joycode-module.ko
sudo insmod kimi-module.ko
```

### 查看模块输出

```bash
# 查看内核日志
dmesg | tail

# 实时监控内核日志
dmesg -w
```

### 卸载模块

```bash
sudo rmmod claude_4_7_module
sudo rmmod doubao_module
sudo rmmod glm5_module
sudo rmmod gpt5_module
sudo rmmod joycode_module
sudo rmmod kimi_module
```

## 技术要点

### 内核 6.17 的关键变化

1. **挂载点存储结构**：`mnt_namespace->mounts` 从链表改为红黑树
2. **遍历方式**：需要使用红黑树遍历接口（`rb_first`, `rb_next`）
3. **并发保护**：使用 RCU 读锁代替 `namespace_sem`（未导出）

### struct mount 最小定义

由于 `fs/mount.h` 未对外导出，模块中包含了与内核 6.17 兼容的最小字段布局：

```c
struct mnt_namespace {
    struct ns_common    ns;
    struct mount        *root;
    struct rb_root      mounts;    /* 红黑树根节点 */
};

struct mount {
    struct hlist_node   mnt_hash;
    struct mount        *mnt_parent;
    struct dentry       *mnt_mountpoint;
    struct vfsmount     mnt;
    struct rb_node      mnt_node;  /* 红黑树节点 */
    /* ... */
};
```

## 注意事项

1. **内核版本兼容性**：这些模块专为 Linux 6.17 设计，可能不兼容其他版本
2. **安全性**：仅用于学习和调试目的，不建议在生产环境使用
3. **权限要求**：加载/卸载模块需要 root 权限
4. **内核日志**：加载模块后可通过 `dmesg` 查看输出信息

## 许可证

所有模块采用 GPL-2.0 许可证

## 参考资料

- Linux 内核源码：`fs/namespace.c`
- 内核文档：`Documentation/filesystems/vfs.rst`
- 红黑树实现：`lib/rbtree.c`
