# AGENTS.md

## 项目
Loom IDE：Qt 6 Widgets + C++20 的原生桌面 IDE。无 WebView、无 JavaScript UI。

## 构建与测试
```bash
conda activate loom
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

## 代码规范
- C++20，120 列，`.clang-format` 为准。
- 头文件使用 `#pragma once`。
- 类型 `PascalCase`；函数 `camelCase`；成员 `m_camelCase`；常量 `kPascalCase`。
- 每个 `QObject` 必须有明确 parent，或用智能指针管理生命周期。
- 禁止在 UI 线程做阻塞 I/O、`sleep`、等待子进程。
- 模块之间只通过公共接口通信，不 include 其他模块的私有头文件。
- 热路径避免全局大 QSS、重复字体度量和无缓存绘制。

## 许可证头
新文件必须包含：
```cpp
// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors
```

## 修改规则
- 只改任务涉及的文件；需要跨模块时先说明理由。
- 不新增依赖，除非任务明确批准。
- 先写失败测试，再写实现（核心逻辑）。
- 完成后运行 clang-format、构建和测试，并贴出结果。
