# 本地档案管理

私有资料位于主工作目录下的 `.local/`。原始交接文档、硬件证据、日志、磁盘备份和固件实验产物按原字节保留。原始资料只读，认证材料不纳入归档。

`.local/handoff/` 保存原始交接，`.local/manifests/` 保存原始路径到项目相对路径的映射、字节数、SHA-256、例外及补充清单。`.local/artifacts/` 保存各阶段构建和验收记录。完整的文件清单和现场恢复操作保存在本地交接资料中。

Git 忽略此目录。其他机器或 Worktree 需要显式访问主工作区归档或使用已校验的副本。可用 `git check-ignore -v .local/handoff/HANDOFF.md` 核对忽略规则。恢复试验按 [Phase 1B](../phase1a/PHASE1B.md) 的独立介质和物理恢复前置条件执行。
