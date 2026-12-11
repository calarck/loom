# Loom IDE

**English** | 中文

Loom IDE is a lightweight, IDEA-style IDE built natively with **Qt 6 Widgets / C++20**.
There is no WebView and no JavaScript UI runtime. It is Node.js / Python first and
integrates ACP AI agents natively.

一个使用 **Qt 6 Widgets / C++20** 原生实现的、IDEA 风格的轻量 IDE。
无 WebView、无 JavaScript UI 运行时，Node.js / Python 优先，原生接入 ACP AI Agent。

> 开发中。当前为 M0 工作台骨架。

## 状态

- [x] CMake + Qt 6 Widgets 工程
- [x] Islands 风格主窗口（浅色/深色主题）
- [x] 多标签编辑器（每个标签独立编辑器、脏状态、关闭确认）
- [x] 文件打开/保存/另存为
- [x] 带行号的代码编辑器控件
- [x] Tree-sitter 语法高亮（C++ / Python / JavaScript）
- [x] 文件监听与外部修改冲突处理
- [x] 嵌入式查找/替换栏
- [x] 项目树、底部工具窗口、AI 助手面板（ACP）
- [x] 状态栏（行列、编码、语言、LSP、ACP）
- [x] Catch2 单元测试 + Qt Test UI 测试
- [x] LSP 客户端（Node.js / Python：诊断、补全、转到定义）
- [x] LSP 代码操作、格式化、查找引用、重命名
- [x] LSP Hover、文档符号、工作区符号
- [x] 多光标、代码折叠、编码检测/转换
- [x] Tree-sitter 增量解析、LSP 变更去抖
- [x] ACP Agent 任务（客户端、权限请求、对话面板）
- [x] ACP 任务持久化、消息队列、模型/模式选择
- [x] ACP 会话恢复（session/load）与子 Agent 事件
- [x] ACP diff 审查与 worktree 隔离
- [x] ACP 逐块接受/拒绝 diff
- [x] 内置终端（VT 仿真、PTY、滚动缓冲、选择复制）
- [x] Git 面板（状态、diff、提交、分支、日志）
- [x] Git Blame、冲突解决、按 hunk 暂存
- [x] 运行配置与控制台
- [x] DAP 调试框架（Python / debugpy）
- [x] Node.js 调试适配器（需 Node.js 22+）
- [x] MCP Server（stdio + HTTP/SSE + GUI 桥接，文件/搜索/Git + IDE 工具）
- [x] 全项目搜索 + Search Everywhere
- [x] 搜索索引、终端 damage 重绘、延迟启动、LSP 请求取消
- [x] 设置、键位预设、中文翻译
- [x] 欢迎页、最近项目、会话恢复
- [x] 项目信任 / 受限模式
- [x] 通知中心、高对比度主题、崩溃日志
- [x] CPack 打包与三平台 CI 配置
- [x] 插件代码 API（进程外）、图标/语言包、WASM 宿主（Wasmer）
- [x] 插件工具窗口扩展点
- [x] 分割编辑
- [x] 完整设置页（终端、语言服务器、Agent、MCP、更新）
- [x] 更新检查（打开下载页）
- [ ] 自动下载/安装更新
- [ ] 三平台 CI 实机验证与签名/公证
- [ ] 远程开发

规划文档：`/home/catkic/loom-ide-plan-v2-qt.md`（仓库外）。
项目手册：`docs/PROJECT.md`（架构、模块、测试、修改指南、优化清单）。

## 构建

需要 Qt 6.8+、CMake 3.24+、Ninja、C++20 编译器。

本机使用 conda 环境：

```bash
conda activate loom
cmake --preset dev
cmake --build --preset dev
```

运行：

```bash
./build/dev/loom
```

测试：

```bash
ctest --preset dev --output-on-failure
```

开发用自检：

```bash
QT_QPA_PLATFORM=offscreen ./build/dev/loom --smoke-test
QT_QPA_PLATFORM=offscreen ./build/dev/loom --syntax-smoke
QT_QPA_PLATFORM=offscreen ./build/dev/loom --translation-smoke
```

## 打包

```bash
cmake --preset dev
cmake --build --preset dev
cpack --config build/dev/CPackConfig.cmake -G TGZ
```

产物在 `build/dev/packages/loom-<version>-<platform>-<arch>.tar.gz`。

需要原生安装包时：

```bash
cmake --preset dev -DLOOM_NATIVE_PACKAGING=ON
cpack --config build/dev/CPackConfig.cmake
```

生成 NSIS（Windows）、DragNDrop（macOS）或 DEB（Linux）。

## 签名、公证与更新

- `LOOM_DEPLOY_QT=ON` 会在 Windows/macOS 上运行 `windeployqt` / `macdeployqt`。
- `LOOM_NATIVE_PACKAGING=ON` 启用平台原生 CPack 生成器。
- macOS 签名/公证由 `.github/workflows/ci.yml` 中的条件步骤完成，需要的 secrets：
  `MACOS_CERTIFICATE`、`MACOS_CERTIFICATE_PASSWORD`、`MACOS_SIGNING_IDENTITY`、
  `APPLE_ID`、`APPLE_APP_PASSWORD`、`APPLE_TEAM_ID`。
- Windows 签名需要 `WINDOWS_CERTIFICATE` 与 `WINDOWS_CERTIFICATE_PASSWORD`。
- 更新检查使用 Settings › Updates 中的 manifest URL（或 `LOOM_UPDATE_URL` 环境变量）。
  manifest 格式：

```json
{"version": "0.2.0", "url": "https://example.com/download", "notes": "Changes"}
```

当前更新流程只检查版本并打开下载页；自动下载/安装仍是后续工作。

## CI

`.github/workflows/ci.yml` 在 Ubuntu、macOS、Windows 三个平台运行：

1. 用 `environment.yml` 创建 conda 环境；
2. 配置、构建；
3. 运行全部测试（`QT_QPA_PLATFORM=offscreen`）；
4. 打包 TGZ 并上传构建产物。

无显示器环境可用：

```bash
QT_QPA_PLATFORM=offscreen ./build/dev/loom
```

## 平台说明

- **Linux / macOS**：需要 `libvterm`，PTY 使用 `forkpty`。
- **Windows**：需要 `libvterm`（vcpkg 或自行构建）和 Windows 10 1809+（ConPTY）；使用 MSVC 构建。
- 终端由 libvterm 负责 VT 解析，Loom 自绘单元格、处理键盘/鼠标/IME、滚动缓冲与 PTY。

## 目录

```text
src/
├── app/          # main
├── editor/       # 编辑器控件
└── workbench/    # 主窗口、主题
```

## License / 许可证

Loom IDE is licensed under the **GNU General Public License v3.0 or later**
(GPL-3.0-or-later). See [LICENSE](LICENSE) for the full text and
[NOTICE](NOTICE) for third-party components.

Loom IDE 采用 **GNU 通用公共许可证第 3 版或更高版本**（GPL-3.0-or-later），
完整文本见 [LICENSE](LICENSE)，第三方组件说明见 [NOTICE](NOTICE)。

本项目与 JetBrains、Qt Company 无从属关系；IntelliJ IDEA 与 Qt 分别是其权利人的商标。
Loom IDE is not affiliated with or endorsed by JetBrains or The Qt Company.
