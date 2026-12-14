# Loom IDE 项目手册

> 面向后续修改、扩展与性能优化的工程指南。
> 最后更新：2026-12-08 · 对应提交：`f4bec5e`

- 代码仓库：`/home/catkic/Documents/projects/qt/loom`
- 产品规划：`/home/catkic/loom-ide-plan-v2-qt.md`（仓库外）
- 许可证：GPL-3.0-or-later
- 技术栈：C++20、Qt 6 Widgets、CMake、Tree-sitter、libvterm

---

## 1. 项目速览

Loom 是一个用 Qt 6 / C++ 原生实现的 IDEA 风格 IDE。没有 WebView、没有 JavaScript UI 运行时。

核心能力：

| 领域 | 状态 |
|---|---|
| 工作台 / 主题 / 设置 / 键位 / i18n | 可用 |
| 多标签 / 分割编辑 / 多光标 / 折叠 | 可用 |
| Tree-sitter 高亮（C++/Python/JS） | 可用，增量解析 |
| LSP（Node.js / Python） | 可用，含补全、诊断、Hover、符号、重构等 |
| DAP 调试（Python debugpy、Node.js） | 可用 |
| 终端（VT 仿真 + PTY） | 可用 |
| Git（状态、diff、提交、分支、日志、Blame、hunk 暂存、冲突解决） | 可用 |
| ACP Agent（任务、权限、worktree、diff 审查、会话恢复） | 可用 |
| MCP Server（stdio / HTTP / SSE / GUI 桥） | 可用 |
| 搜索 / Search Everywhere / 搜索索引 | 可用 |
| 插件（声明式、进程外代码、WASM via Wasmer） | 骨架可用 |
| 远程开发 / 数据库 / HTTP 客户端 | 未实现 |

---

## 2. 快速命令

```bash
conda activate loom
cd /home/catkic/Documents/projects/qt/loom

# 构建
cmake --preset dev
cmake --build --preset dev

# 运行
./build/dev/loom
./build/dev/loom path/to/file.py

# 测试
ctest --preset dev --output-on-failure

# 无显示器自检
QT_QPA_PLATFORM=offscreen ./build/dev/loom --smoke-test
QT_QPA_PLATFORM=offscreen ./build/dev/loom --syntax-smoke
QT_QPA_PLATFORM=offscreen ./build/dev/loom --translation-smoke

# 性能基准（也是 CTest 门禁）
QT_QPA_PLATFORM=offscreen ./build/dev/loom_editor_bench
QT_QPA_PLATFORM=offscreen ./build/dev/loom_editor_bench --check

# 打包
cpack --config build/dev/CPackConfig.cmake -G TGZ
# 原生安装包
cmake --preset dev -DLOOM_NATIVE_PACKAGING=ON
cpack --config build/dev/CPackConfig.cmake

# MCP stdio（有运行中的 GUI 时自动桥接，否则 headless）
./build/dev/loom --mcp-stdio --project /path/to/project
```

---

## 3. 目录结构

```text
loom/
├── CMakeLists.txt              # 构建、依赖、打包
├── CMakePresets.json           # dev / release
├── environment.yml             # CI 用 conda 环境
├── AGENTS.md                   # AI/贡献者编码规则
├── README.md                   # 用户入口
├── NOTICE                      # 第三方归属
├── docs/
│   ├── PROJECT.md              # 本文件
│   └── adr/0003-editor-core.md  # 编辑器选型记录
├── resources/
│   ├── resources.qrc
│   ├── syntax/{cpp,python,javascript}/highlights.scm
│   ├── translations/loom_zh_CN.ts
│   └── node-dap-adapter.js      # Node.js DAP ↔ CDP 适配器
├── src/
│   ├── app/                    # main、崩溃处理
│   ├── core/                   # 共享类型、语言识别、路径过滤、diff/冲突解析
│   ├── editor/                 # CodeEditor、EditorArea、分割容器、语法高亮、查找栏
│   ├── workbench/              # MainWindow、Theme、SettingsDialog、Welcome
│   ├── keymap/                 # ActionRegistry 与键位预设
│   ├── settings/               # TOML 设置服务
│   ├── lsp/                    # JSON-RPC、LSP 客户端/管理、URI
│   ├── dap/                    # DAP 客户端与调试面板
│   ├── acp/                    # ACP 客户端、任务模型、AI 面板
│   ├── mcp/                    # MCP stdio/HTTP/桥、工具
│   ├── terminal/               # PTY、libvterm 屏幕、渲染、面板
│   ├── vcs/                    # Git 服务/面板、diff 审查、冲突解决
│   ├── run/                    # 运行配置与面板
│   ├── search/                 # 全项目搜索、Search Everywhere
│   ├── plugin/                 # 插件发现、代码宿主、WASM
│   ├── notifications/          # 通知服务与面板
│   └── update/                 # 更新检查
├── tests/
│   ├── unit/                   # Catch2
│   ├── ui/                     # Qt Test
│   ├── bench/                  # 编辑器基准
│   └── fixtures/               # mock LSP/DAP/ACP、WASM、示例
└── third_party/                # Tree-sitter 运行时与语法
```

---

## 4. 架构总览

### 4.1 依赖方向

```mermaid
flowchart TB
    APP[app/main]
    WB[workbench]
    ED[editor]
    CORE[core]
    LSP[lsp]
    DAP[dap]
    ACP[acp]
    MCP[mcp]
    TERM[terminal]
    VCS[vcs]
    RUN[run]
    SEARCH[search]
    PLG[plugin]
    SET[settings]
    NOTIF[notifications]

    APP --> WB
    WB --> ED
    WB --> LSP
    WB --> DAP
    WB --> ACP
    WB --> MCP
    WB --> TERM
    WB --> VCS
    WB --> RUN
    WB --> SEARCH
    WB --> PLG
    WB --> SET
    WB --> NOTIF
    ED --> CORE
    LSP --> CORE
    ACP --> CORE
    MCP --> CORE
    VCS --> CORE
    SEARCH --> CORE
    PLG --> CORE
    SET --> CORE
```

约定：

1. `core/` 不依赖 Widgets 之外的业务模块。
2. 协议客户端（LSP/DAP/ACP/MCP）不依赖具体 UI。
3. 功能模块通过 `MainWindow` 组装，不互相 include 私有头文件。
4. 外部进程统一通过 `QProcess`，UI 线程不做阻塞 I/O。

### 4.2 启动流程

1. `main()` 先判断 `--mcp-stdio`：走 MCP 桥或 headless MCP。
2. 创建 `QApplication`，加载 `SettingsService`。
3. 安装崩溃处理器，应用主题与翻译。
4. 构造 `MainWindow`：创建全部面板、菜单、动作、主题、插件、编辑器。
5. `window.show()`。
6. `QTimer::singleShot(0, ...)` 延迟执行：
   - 项目信任判定；
   - 启动 MCP HTTP 服务；
   - 恢复会话或显示欢迎页；
   - 启动终端（仅受信任项目）。
7. 处理命令行文件参数。

### 4.3 线程与进程

| 执行体 | 用途 |
|---|---|
| UI 主线程 | 窗口、编辑器、文档模型、协议消息分发 |
| `QThreadPool` / `QtConcurrent` | 搜索、索引、外部文件读取、WASM 执行 |
| LSP `QProcess` | 每个语言服务器一个进程，异步读写 |
| DAP `QProcess` | 调试适配器 |
| ACP `QProcess` | 每个 Agent 一个进程 |
| MCP `QTcpServer` / stdio 线程 | HTTP 请求与 stdio 读取 |
| PTY | `forkpty`（Unix）或 ConPTY 读取线程（Windows） |

原则：UI 线程单次阻塞不超过约 4 ms；重活交给线程池或子进程。

---

## 5. 核心子系统

### 5.1 编辑器

关键文件：

| 文件 | 职责 |
|---|---|
| `src/editor/CodeEditor.*` | `QPlainTextEdit` 子类：行号、诊断、补全、Hover、查找栏、折叠、多光标、断点 |
| `src/editor/EditorArea.*` | 标签页、文档注册表、打开/保存、文件监听、编码、会话信号 |
| `src/editor/EditorAreaContainer.*` | 多 pane 分割、活动 pane 路由 |
| `src/editor/TreeSitterHighlighter.*` | Tree-sitter 增量解析与高亮 span |
| `src/editor/SyntaxLanguage.*` | 语法/查询注册表 |
| `src/editor/FindReplaceBar.*` | 嵌入式查找/替换 |

文档模型要点：

- 文本以 `QString`（UTF-16）交给 Qt；LSP 位置默认也是 UTF-16，因此行列直接映射。
- Tree-sitter 使用 UTF-8 字节偏移；`TreeSitterHighlighter` 内部做 UTF-16 列转换。
- 编码检测/保存支持 UTF-8、UTF-8 BOM、UTF-16 LE/BE、UTF-32 LE/BE、GB18030。
- 大文件（> 20 MB）进入只读模式，关闭 LSP/语法/撤销；> 200 MB 拒绝打开。

编辑器选型：见 `docs/adr/0003-editor-core.md`。当前基准：

```json
{"open10kLinesMs": 25.13, "keyMedianMs": 0.29, "keyP95Ms": 0.54, "keyMaxMs": 1.15, "largeOpenMs": 1906.40, "largeSizeMb": 20.0}
```

### 5.2 LSP

| 文件 | 职责 |
|---|---|
| `lsp/JsonRpcTransport.*` | `QProcess`、Content-Length / newline 分帧 |
| `lsp/LspClient.*` | 生命周期、请求/通知、能力、文档同步、所有 LSP 特性 |
| `lsp/LspManager.*` | 服务器发现、项目根识别、按语言路由、状态 |
| `lsp/Uri.*` | 本地路径 ↔ `file://` URI |

已实现能力：诊断、补全、定义、Hover、文档符号、工作区符号、代码操作、格式化、引用、重命名、增量文档同步、请求取消。

服务器发现：

- Python：`basedpyright-langserver` → `pyright-langserver` → `ty`
- JS/TS：`vtsls` → `typescript-language-server`
- 项目本地：`node_modules/.bin`、`.venv/bin`、`venv/bin`
- 设置页可覆盖 `lsp.servers.python` / `lsp.servers.javascript`

### 5.3 DAP 调试

| 文件 | 职责 |
|---|---|
| `dap/DapClient.*` | DAP 请求/响应/事件、断点、栈、作用域、变量 |
| `dap/DebugPanel.*` | 调试 UI：栈、变量树、控制台 |
| `resources/node-dap-adapter.js` | 把 DAP 翻译为 V8 Inspector CDP |

- Python：`debugpy.adapter`
- Node.js：内置 DAP 适配器，要求 Node.js 22+（全局 WebSocket）
- 断点：编辑器 gutter，`F9` 风格的 `Ctrl+F8` 动作

### 5.4 ACP Agent

| 文件 | 职责 |
|---|---|
| `acp/AcpClient.*` | ACP JSON-RPC、会话、权限、文件代理、模型/模式、session/load |
| `acp/AcpPanel.*` | Agent 选择、任务、对话、队列、diff 审查入口 |
| `acp/AgentTask.*` | 任务序列化模型 |
| `acp/AgentTaskStore.*` | 任务持久化 |

- 传输：newline-delimited JSON-RPC。
- 内置 Agent 命令在 `AcpPanel::populateAgents()`。
- 可用 `LOOM_ACP_AGENT="program args"` 添加自定义 Agent。
- 任务保存在 `<project>/.loom/agent/tasks/*.json`。
- worktree 任务在 `<project>.worktrees/<task>`，分支 `agent/<task>`。
- 权限请求通过对话框；文件读写受工作区沙箱限制。

### 5.5 MCP Server

| 文件 | 职责 |
|---|---|
| `mcp/McpServer.*` | JSON-RPC 分发、工具注册、stdio 模式 |
| `mcp/McpWorkspace.*` | 文件/搜索/Git 工具 |
| `mcp/McpHttpServer.*` | 本地 HTTP `POST /mcp`、SSE `GET /mcp`、Bearer token、discovery |
| `mcp/McpStdioBridge.*` | `--mcp-stdio` → 运行中 GUI 的 HTTP 桥 |

- GUI 启动时监听 `127.0.0.1:26371` 起（冲突则顺延/随机）。
- discovery：`<config>/loom/mcp/server.json`。
- IDE 工具：`get_current_file`、`get_all_open_file_paths`、`open_file_in_editor`、`get_file_problems`、`get_project_problems`。
- headless 工具：文件、目录树、文本/正则搜索、文件名搜索、创建文件、Git 状态/diff。

### 5.6 终端

| 文件 | 职责 |
|---|---|
| `terminal/PtyProcess.*` | Unix `forkpty` / Windows ConPTY |
| `terminal/VtScreen.*` | libvterm 封装、屏幕、滚动缓冲、颜色、输入编码 |
| `terminal/TerminalView.*` | 自绘单元格、光标、选择、键盘/鼠标/IME、damage 重绘 |
| `terminal/TerminalPanel.*` | 工具窗口封装 |

- VT 解析交给 libvterm，渲染和 PTY 由 Loom 实现。
- Windows ConPTY 分支已实现但未在实机验证。

### 5.7 Git

| 文件 | 职责 |
|---|---|
| `vcs/GitService.*` | 异步 `git` 子进程队列、状态、diff、日志、分支、Blame、任意命令 |
| `vcs/GitPanel.*` | Changes / Log / Blame、分支、提交、hunk 暂存、冲突解决入口 |
| `vcs/GitBranchWidget.*` | 编辑器顶部 Git 分支控件（当前分支、领先/落后箭头、Rebased 风格弹窗入口） |
| `vcs/GitBranchesPopup.*` | 可搜索的分支/标签树与分支操作页（检出、合并、变基、拉取/推送、比较等） |
| `vcs/GitBranchModel.*` | 上游跟踪状态解析、分支名匹配等纯逻辑 |
| `vcs/DiffReviewDialog.*` | Agent 改动审查、逐文件/逐 hunk 接受或回滚 |
| `vcs/ConflictResolutionDialog.*` | Ours/Theirs/Both 冲突选择 |

- 不使用 libgit2，全部通过 `git` 子进程，避免链接许可证问题。
- hunk 暂存：`git apply --cached`（取消暂存加 `--reverse`）。

### 5.8 搜索

| 文件 | 职责 |
|---|---|
| `search/SearchService.*` | 异步全项目搜索、trigram 索引、取消 |
| `search/SearchPanel.*` | 搜索/替换 UI、结果树 |
| `search/SearchEverywhereDialog.*` | 动作 + 文件聚合搜索 |

索引策略：

- 对 ≤ 1 MB 的文本文件建立 trigram → 文件 ID 索引。
- 搜索前校验文件列表与 mtime；不新鲜则回退全量扫描。
- 超过内存上限的文件标记为不完整，始终参与候选。

### 5.9 插件

| 文件 | 职责 |
|---|---|
| `plugin/PluginManager.*` | 扫描、解析 `plugin.toml`、启用状态、语言/图标/主题贡献、命令执行 |
| `plugin/PluginHost.*` | 进程外插件（newline JSON-RPC） |
| `plugin/WasmPluginHost.*` | WASI WASM（通过 `wasmer` CLI） |
| `plugin/PluginToolWindowWidget.*` | 插件工具窗口 |

插件类型：

- 声明式：主题 token、图标、语言扩展。
- 代码：`[runtime]` + `[[commands]]`。
- WASM：`[wasm] module = "plugin.wasm"` + `[[commands]]`。
- UI：`[[tool_windows]]`。

### 5.10 设置、键位、主题、i18n

| 文件 | 职责 |
|---|---|
| `settings/Settings.*` | TOML 读写、全局单例 |
| `keymap/ActionRegistry.*` | 动作元数据、IDEA/VS Code 预设、覆盖 |
| `workbench/SettingsDialog.*` | 设置页 |
| `workbench/Theme.*` | 颜色 token、Light/Dark/High Contrast、插件覆盖 |
| `resources/translations/loom_zh_CN.ts` | 中文翻译 |

### 5.11 通知、更新、崩溃

- `notifications/NotificationService.*`：通知历史、动作回调、MCP SSE 广播。
- `notifications/NotificationsPanel.*`：通知工具窗口。
- `update/UpdateChecker.*`：manifest URL、版本比较、打开下载页。
- `app/CrashHandler.*`：信号/未处理异常写 `<config>/loom/logs/crash.log`。

---

## 6. 数据与配置

### 6.1 设置文件

路径：`<GenericConfigLocation>/loom/settings.toml`

Linux 通常为 `~/.config/loom/settings.toml`。

| 键 | 含义 |
|---|---|
| `appearance.theme` | `dark` / `light` / `high-contrast` |
| `appearance.language` | `en` / `zh_CN` |
| `editor.font_family` | 编辑器字体 |
| `editor.font_size` | 编辑器字号 |
| `editor.tab_size` | Tab 宽度 |
| `terminal.font_size` | 终端字号 |
| `lsp.servers.<language>` | 语言服务器可执行文件覆盖 |
| `agents.use_worktree` | 新 Agent 任务默认使用 worktree |
| `mcp.enabled` | 是否启动 MCP HTTP 服务 |
| `mcp.port` | MCP 起始端口 |
| `updates.url` | 更新 manifest URL |
| `keymap.preset` | `idea` / `vscode` |
| `keymap.overrides.<action>` | 用户快捷键覆盖 |
| `recent_projects` | 最近项目 |
| `plugins.enabled` | 启用的插件 ID |
| `project_trust.<path>` | `trusted` / `restricted` |
| `project_sessions.<path>.open_files` | 会话恢复文件 |
| `project_sessions.<path>.active_file` | 会话恢复活动文件 |

### 6.2 项目内数据

```text
<project>/.loom/
├── agent/tasks/*.json       # ACP 任务历史
└── plugins/                # 项目级插件

<project>.worktrees/<task>/  # Agent worktree（项目目录旁）
```

### 6.3 其他运行时文件

| 文件 | 用途 |
|---|---|
| `<config>/loom/mcp/server.json` | MCP HTTP 端口/token/PID |
| `<config>/loom/logs/crash.log` | 崩溃日志 |
| `<tmp>/loom/node-dap-adapter-<hash>.js` | 运行时释放的 Node 调试适配器 |

---

## 7. 协议速查

| 协议 | 分帧 | 用途 | 主要实现 |
|---|---|---|---|
| LSP | `Content-Length` | 语言智能 | `lsp/` |
| DAP | `Content-Length` | 调试 | `dap/` |
| ACP | newline JSON | AI Agent | `acp/` |
| MCP stdio | newline JSON | 工具服务器 | `mcp/McpServer` |
| MCP HTTP | HTTP POST + SSE | 工具服务器 | `mcp/McpHttpServer` |

统一约定：

- JSON-RPC 2.0。
- LSP 位置：0-based 行、UTF-16 列。
- DAP 位置：1-based 行。
- 所有自定义路径先做工作区沙箱校验。

---

## 8. 测试

| 测试目标 | 框架 | 覆盖 |
|---|---|---|
| `loom_unit_tests` | Catch2 | 设置、diff、冲突、插件、语言识别、URI、语法 |
| `loom_lsp_tests` | Qt Test | LSP 全流程、取消、Hover、符号 |
| `loom_dap_tests` | Qt Test | DAP 会话、栈、变量 |
| `loom_acp_tests` | Qt Test | ACP 权限、模型/模式、会话恢复、子 Agent |
| `loom_git_tests` | Qt Test | 状态、diff、提交、分支、日志、Blame、hunk 暂存 |
| `loom_node_debug_tests` | Qt Test | 真实 Node 断点/变量 |
| `loom_terminal_tests` | Qt Test | VT 屏幕、真实 shell echo |
| `loom_mcp_tests` | Qt Test | MCP 工具、路径沙箱、自定义工具 |
| `loom_mcp_http_tests` | Qt Test | HTTP 认证、工具列表、SSE |
| `loom_search_tests` | Qt Test | 字面量/正则/大小写/索引/文件列表 |
| `loom_plugin_tests` | Qt Test | 进程外插件、WASM 宿主 |
| `loom_editor_bench` | 自研基准 | 按键 P95 门禁 |
| `loom_ui_tests` | Qt Test | 标签、编码、折叠、多光标、分割、查找 |

运行单个测试：

```bash
./build/dev/loom_git_tests
./build/dev/loom_ui_tests folding
```

Mock 服务器/Agent：

- `tests/fixtures/mock_lsp.py`
- `tests/fixtures/mock_dap.py`
- `tests/fixtures/mock_acp_agent.py`
- `tests/fixtures/wasm/echo.wat` / `echo.wasm`

---

## 9. 常见修改指南

### 9.1 新增一种语言

1. 在 `third_party/` 放入 Tree-sitter grammar（参考 `third_party/README.md`）。
2. `CMakeLists.txt` 添加 grammar target 并链接。
3. `src/editor/SyntaxLanguage.cpp`：
   - 声明 `extern "C" const TSLanguage* tree_sitter_<lang>(void);`
   - 在 `grammarForId()` 注册。
4. `resources/syntax/<lang>/highlights.scm` 添加查询并加入 `resources.qrc`。
5. `src/core/LanguageDetector.cpp` 注册扩展名、显示名、LSP languageId。
6. `src/lsp/LspManager.cpp` 添加服务器候选与项目根标记。
7. 在 `loom_unit_tests` 增加语法 span 测试。

### 9.2 新增动作 / 快捷键

1. 在 `MainWindow::createActions()` 创建 `QAction` 并连接。
2. 调用 `m_actionRegistry->registerAction(id, action, category, defaults)`。
3. 加进菜单或工具栏。
4. 如需预设键位，在 `ActionRegistry::presetShortcuts()` 的 IDEA/VS Code 表中添加。
5. 设置页会自动列出该动作。

### 9.3 新增设置项

1. `src/settings/Settings.h` 加字段。
2. `Settings.cpp` 的 `load()` / `save()` 读写 TOML。
3. `SettingsDialog` 加控件和页面。
4. 在消费者处读取 `SettingsService::instance().settings()`。
5. `test_settings.cpp` 增加往返断言。

### 9.4 新增工具窗口

1. 在 `MainWindow::createCentralArea()` 创建 widget。
2. `m_toolWindowTabs->addTab(widget, tr("Name"))`。
3. 若依赖项目路径，在构造函数和 `openFolderPath()` 中更新。
4. 如需要，在 `applyProjectTrust()` 中根据受限模式禁用。

### 9.5 新增 LSP 能力

1. `LspClient` 加 `requestX()` 与 signal。
2. 解析响应为 `core/EditorTypes.h` 中的类型。
3. `LspManager` 加转发方法与 signal 重发。
4. `MainWindow` 连接 signal 并更新 UI。
5. Mock LSP 加对应响应，测试中验证。
6. 使用 `sendCancellableRequest()`，避免请求堆积。

### 9.6 新增 MCP 工具

1. `MainWindow::registerIdeTools()` 或 `McpWorkspace::toolDefinitions()` / `callTool()` 添加。
2. 提供 JSON Schema。
3. 路径参数必须经过工作区沙箱。
4. `loom_mcp_tests` 增加调用断言。

### 9.7 新增插件贡献

1. 在 `plugin.toml` 定义新表（参考 `[theme]`、`[[languages]]`、`[[commands]]`、`[[tool_windows]]`）。
2. `PluginManager::reload()` 解析到 `PluginInfo`。
3. 在 `applyLanguageContributions()` 或 `MainWindow::refreshPluginContributions()` 应用。
4. 能力（capability）需要加入 `info.capabilities`，设置页会提示用户。

---

## 10. 性能与优化

### 10.1 已完成的优化

- Tree-sitter 增量解析（复用旧树 + `ts_tree_edit`）。
- LSP 文档同步去抖 + 请求取消。
- 搜索 trigram 索引与 mtime 失效校验。
- 终端 damage 区域重绘、局部光标刷新。
- 启动延迟：终端/MCP/会话恢复放到首帧后。
- 文件监听 mtime 去重。
- 编辑器按可视区域绘制（QPlainTextEdit 自身）。
- 大文件关闭 LSP/语法/撤销。

### 10.2 基准结果

| 场景 | 结果 | 目标 |
|---|---|---|
| 10k 行打开 | ~25 ms | < 300 ms |
| 按键 P95 | ~0.54 ms | < 8 ms |
| 按键最大 | ~1.15 ms | < 16 ms |
| 20 MB 只读打开 | ~1.9 s | 100 MB < 2 s（未达标） |

### 10.3 后续优化清单

1. **虚拟化大文件查看器**：mmap + 仅渲染可见行，替换 `QPlainTextEdit` 的大文件模式。
2. **持久化搜索索引**：当前索引每次会话重建；可落盘 SQLite。
3. **多服务器 LSP 聚合**：同一文档多个服务器（类型检查 + lint）结果合并。
4. **Inlay Hints**：需要自研 `EditorView` 的 inline 渲染。
5. **内存基准**：启动、多标签、多 LSP 的 RSS 基线与 CI 门禁。
6. **更完整的基准**：启动、LSP 延迟、搜索、终端吞吐、Git 大仓库。
7. **项目树忽略规则**：`QFileSystemModel` 目前不做 `.gitignore` 过滤。
8. **LSP 补全增强**：snippet、resolve、自动触发。
9. **终端高级特性**：多标签、搜索、超链接、shell integration、完整鼠标模式。
10. **Git 远程操作**：fetch/pull/push、合并/变基 UI。
11. **ACP 任务恢复**：`session/load` 已接入客户端，UI 的完整恢复流程仍可完善。

---

## 11. 已知限制与技术债

- Windows ConPTY 与 macOS 构建未在当前环境实机验证。
- WASM 插件通过外部 `wasmer` CLI，不是嵌入式运行时；ABI 是 stdin/stdout JSON。
- 自动更新只检查版本并打开下载页，不自动下载/安装。
- MCP HTTP 只提供请求/响应与 SSE 通知，不含完整 OAuth/会话协商。
- ACP 子 Agent 字段按 RFD 尽力兼容。
- 中文翻译未覆盖全部字符串。
- 无障碍只做了基础 accessible name，未做屏幕阅读器验证。
- 大文件模式仍是 `QPlainTextEdit`，未达到 100 MB 目标。
- Node.js 调试要求 Node.js 22+。
- libvterm 是外部依赖；Windows 需要 vcpkg/conda 提供。

---

## 12. 代码规范与提交

参见 `AGENTS.md`：

- C++20，120 列，`.clang-format`。
- 头文件 `#pragma once`。
- 类型 `PascalCase`，函数 `camelCase`，成员 `m_camelCase`。
- 新文件加 SPDX 头：
  ```cpp
  // SPDX-License-Identifier: GPL-3.0-or-later
  // Copyright (C) 2026 The Loom IDE contributors
  ```
- 不在 UI 线程阻塞。
- 小步提交，提交信息说明改动范围。

---

## 13. 参考

- 产品规划：`/home/catkic/loom-ide-plan-v2-qt.md`
- 编辑器 ADR：`docs/adr/0003-editor-core.md`
- UI 高保真对齐计划：`docs/UI_ALIGNMENT_PLAN.md`
- 第三方来源：`third_party/README.md`
- ACP：<https://agentclientprotocol.com>
- MCP：<https://modelcontextprotocol.io>
- LSP：<https://microsoft.github.io/language-server-protocol/>
- DAP：<https://microsoft.github.io/debug-adapter-protocol/>
- Qt：<https://doc.qt.io/qt-6/>
- Tree-sitter：<https://tree-sitter.github.io/tree-sitter/>
