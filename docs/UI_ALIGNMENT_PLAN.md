# Loom UI 高保真对齐计划

> 目标：让熟悉 OpenIDEA / IntelliJ IDEA 的用户在 Loom 中获得一致的布局、密度、颜色层级和交互习惯。
> 本文档描述范围、差距、阶段、验收标准和度量方式。
> 最后更新：2026-12-08

---

## 1. 目标与定义

### 1.1 目标

在相同窗口尺寸、缩放和主题下，Loom 与 OpenIDEA 的：

- 布局结构一致；
- 固定尺寸指标一致；
- 颜色语义和层级一致；
- 工具窗口行为一致；
- 键盘与鼠标交互习惯一致。

### 1.2 非目标

- **不做像素级 1:1 复刻**：Qt Widgets 与 WebView/CSS 的字体渲染、阴影、滚动条、动画不可能完全一致。
- **不复制品牌资产**：不使用 OpenIDEA 或 IntelliJ IDEA/JetBrains 的名称、Logo 及专有资源；工作台图标复用 OpenIDEA 打包的 Apache-2.0 expui 图标集，来源见 `resources/icons/README.md`。
- **不照搬 Web 实现**：不引入 WebView、React、CSS 运行时。
- **不追求动态跟随上游**：以 OpenIDEA 0.1.58 的设计契约为基线，后续按需同步。

### 1.3 “高保真”的可量化定义

| 维度 | 目标 |
|---|---|
| 语义 token 覆盖 | OpenIDEA 设计文档中列出的语义 token 100% 有 Loom 对应项 |
| 固定布局指标 | 误差 0 px（100% 缩放） |
| 主要区域边界 | 误差 ≤ 1 px |
| 截图结构差异 | 1440×900 下差异像素 ≤ 3%，且所有主要矩形边缘 ≤ 1 px |
| 工具窗口交互 | IDEA 常用行为清单 100% 通过 |
| 键盘可达性 | 所有可见动作可用键盘完成 |
| 性能回归 | 启动/按键基准退化 ≤ 10% |

---

## 2. 参考基线

来源：`/home/catkic/Documents/projects/qt/openidea-main`（Apache-2.0）。

| 参考 | 用途 |
|---|---|
| `DESIGN.md` | 设计规则、组件规格、Do/Don't |
| `PRODUCT.md` | 用户、原则、无障碍要求 |
| `src/styles/tokens.css` | 颜色、排版、间距、组件 metrics |
| `src/workbench/toolwindows/ToolWindows.tsx` | 工具窗口布局、条纹、面板、拖放 |
| `src/workbench/toolwindows/store.ts` | 工具窗口状态、可见性、尺寸、布局快照 |
| `src/workbench/toolwindows/stripes.ts` | 条纹尺寸与命名显示 |
| `src/workbench/toolwindows/layouts.ts` | 命名布局保存/恢复 |
| `src/workbench/TitleBar.tsx` / `StatusBar.tsx` | 标题栏与状态栏 |
| `src/workbench/EditorArea.tsx` | 编辑器区域与标签 |
| `src/ui/` | 基础组件原语 |
| `src/platform/keymaps/` | IDEA/VS Code/Eclipse 等键位 |

---

## 3. 当前状态与差距

| 区域 | OpenIDEA | Loom 现状 | 差距 |
|---|---|---|---|
| 设计 token | 1742 行 `tokens.css`，完整语义层 | `Theme.cpp` 中约 60 个 token | 大 |
| 主题 | Islands Light/Dark、High Contrast、Solarized ×2、可导入 IntelliJ 主题 | Dark/Light/High Contrast，插件覆盖 | 中 |
| 工具窗口锚点 | left / left-split / bottom / bottom-split / right-split / right | 左栈、右栈、底部标签 | 大 |
| 工具窗口行为 | 显示/隐藏、切换、移动、分割、最大化、取消停靠、布局保存 | 显示/隐藏、切换 | 大 |
| 条纹 | 左右条纹、可调宽度、名称显示、拖放、更多菜单 | 左右条纹，固定宽度 | 中 |
| 底部工具区 | 独立区域与分割 | 单一 `QTabWidget` | 中 |
| 组件原语 | 完整 `src/ui/` 设计系统 | Qt 默认控件 + QSS | 中 |
| 标题栏 | 自绘 Overlay 标题栏、工具栏 | 原生窗口框架 + 工具栏岛屿 | 中 |
| 状态栏 | 可贡献 widget | QLabel 状态项 | 小 |
| 编辑器外观 | CodeMirror 6 + 自定义主题 | `QPlainTextEdit` + 自绘 gutter | 中（不追求内核一致） |
| 标签栏 | 28px 标签 / 38px 栏、预览、固定、着色 | `QTabWidget` 默认样式 | 中 |
| 设置/对话框 | 大量页面与统一原语 | 8 页设置，部分原生对话框 | 中 |
| 欢迎页 | 完整欢迎工作台 | 基础欢迎 tab | 中 |
| 图标 | 统一 registry | 插件图标包 + Qt 标准图标 | 中 |
| 动效 | 80/140/220 ms | 无 | 低（后置） |
| 无障碍 | aria、焦点管理、高对比度 | accessible name 基础 | 中 |

---

## 4. 总体策略

1. **先结构，后皮肤**：先对齐布局网格和工具窗口模型，再调颜色和控件细节。
2. **Token 单一来源**：所有颜色和固定尺寸必须来自 `Theme` token，禁止组件内硬编码。
3. **行为优先于像素**：工具窗口行为、焦点、快捷键先对齐，再做像素微调。
4. **可回归**：每个阶段都有自动化断言和截图基线。
5. **独立品牌**：沿用 Islands 视觉语言，但保持 Loom 自己的名称与图标体系。

---

## 5. 阶段计划

### Phase 0：基线与环境（1 周）

任务：

- 固定参考版本：OpenIDEA 0.1.58。
- 建立截图矩阵：1440×900、1920×1080、900×600；Dark/Light/High Contrast；100%/125%/200% 缩放。
- 增加 Loom 截图工具：`QT_QPA_PLATFORM=offscreen` + `QWidget::grab()` 输出 PNG。
- 增加 token 导出：`Theme::tokens()` → JSON 快照。
- 记录当前基准：启动时间、按键 P95、内存。

验收：

- [ ] `docs/ui-alignment/baseline/` 下有当前 Loom 截图和 token JSON。
- [ ] 截图脚本可重复运行。
- [ ] 与 OpenIDEA 参考截图的对比模板就绪。

### Phase 1：设计 Token 对齐（2 周）

任务：

- 从 `tokens.css` 提取完整语义 token 清单，按类别映射：
  - surfaces：app、island、elevated、popup、hover、selected、current-line；
  - lines：border、border-strong、control-edge；
  - text：strong、default、secondary、muted、faint、gutter；
  - accent/link/status/VCS/diff/syntax；
  - metrics：行高、控件高、标签、条纹、工具栏、状态栏、间距、圆角。
- `ThemeTokens` 扩展到覆盖全部类别。
- 保持 JSON 主题格式，允许插件覆盖。
- 在 Dark/Light/High Contrast 三套主题中给出所有 token 值。
- 增加 token 完整性测试：任何 token 缺失即失败。

验收：

- [ ] token 覆盖率 100%。
- [ ] 组件中无颜色/尺寸字面量（CI grep 检查）。
- [ ] 三套主题截图无明显不可读区域。

### Phase 2：工作台布局网格（3 周）

任务：

- 对齐 Islands 框架：
  - 窗口框架底色；
  - 岛屿圆角 10px、间距 6px（紧凑模式 8px/4px）；
  - 左右条纹 40px（按当前对齐截图；OpenIDEA 参考为 58px）；
  - 标题栏/工具栏 40px；
  - 状态栏 32px。
- 重做中心布局为网格模型：
  - 左侧工具区（可上下分割）；
  - 编辑器岛屿；
  - 右侧工具区（可上下分割）；
  - 底部工具区（可左右分割）。
- 用 `QSplitter` + 自定义 `DockArea` 实现六个锚点：
  `left`、`left-split`、`bottom`、`bottom-split`、`right-split`、`right`。
- 每个区域同一时间只显示一个工具窗口；区域可折叠为 0。
- 尺寸记忆：每个锚点独立尺寸，最小尺寸按内容类型限制。

验收：

- [ ] 六个锚点都可显示/隐藏。
- [ ] 区域尺寸可拖动并持久化。
- [ ] 同一窗口最小尺寸下编辑器不被挤没。
- [ ] 固定 metrics 断言通过。

### Phase 3：工具窗口行为（3 周）

任务：

- 工具窗口状态模型：
  - id、锚点、可见性、视图模式（dock pinned / dock unpinned / undock）、激活状态；
  - 每个锚点主区域/分割区域的活动窗口。
- 行为：
  - 点击条纹按钮：切换显示/隐藏；
  - 激活时条纹按钮高亮；
  - 右键菜单：隐藏、移动、视图模式、布局重置；
  - 拖动条纹按钮到另一侧：移动工具窗口；
  - 最大化工位窗口 / 还原；
  - 取消停靠（浮动窗口）；
  - 保存/恢复/重命名/删除命名布局。
- 条纹：
  - 宽度拖动（44–96px）；
  - 名称显示开关；
  - “更多”溢出按钮；
  - 拖放目标反馈。
- 键盘：
  - `Alt+1` Project、`Alt+7` Structure、`Alt+F12` Terminal、`Alt+9` Git 等 IDEA 习惯。

验收：

- [ ] 行为清单全部通过。
- [ ] 布局保存后重启可恢复。
- [ ] 条纹拖放、最大化、浮动有 UI 测试。

### Phase 4：组件原语对齐（3 周）

任务：

- 按 `src/ui/` 实现 Loom 版本：
  - Button（primary/secondary/ghost/icon）
  - Input / SearchField
  - Chip
  - Tree / List / Table 行高与选择样式
  - Tabs（编辑器标签、工具窗口标签）
  - Menu / Popup / Tooltip / Balloon
  - Dialog 框架与 footer
  - Progress / Badge / Banner
- 使用 `QProxyStyle` + 少量 QSS，避免全局大样式表。
- 焦点环、悬停、按下、禁用、选中状态全部对齐。
- 高对比度下保证边框可见。

验收：

- [ ] 组件画廊截图与参考对照。
- [ ] 键盘焦点在所有状态可见且顺序合理。
- [ ] 组件无硬编码颜色。

### Phase 5：编辑器外观与标签（2 周）

任务：

- 编辑器标签栏：
  - 28px 标签 / 38px 栏；
  - 选中/非选中/悬停样式；
  - 脏标记；
  - 预览标签（斜体或标记）；
  - 固定/着色/拆分指示。
- 面包屑、状态栏编辑器项、查找栏、补全弹窗、Hover 弹窗样式。
- Gutter：行号、断点、折叠、Git 标记的宽度与颜色。
- 编辑器配色与主题 token 对齐。

验收：

- [ ] 标签栏 metrics 断言通过。
- [ ] 查找、补全、Hover、诊断的视觉状态与参考一致。

### Phase 6：对话框、设置与欢迎页（2 周）

任务：

- 设置对话框：
  - 左侧分类树、右侧页面、搜索框；
  - 统一表单行高和控件；
  - 页面分组与说明文字。
- Welcome 页：
  - 最近项目、打开、克隆、新建；
  - 与 Islands 布局一致。
- 通用对话框：信任、权限、冲突解决、Diff 审查。

验收：

- [ ] 设置页所有控件使用统一原语。
- [ ] Welcome 页在空项目/有最近项目两种状态截图通过。

### Phase 7：平台细节与无障碍（1 周）

任务：

- macOS：原生菜单栏、窗口按钮、Command 键位标签。
- Windows：窗口按钮、文件对话框、高 DPI。
- Linux：Wayland/X11 焦点和拖放。
- 无障碍：
  - 所有图标按钮有 accessible name；
  - Tab 顺序；
  - 对话框焦点返回；
  - 高对比度模式。

验收：

- [ ] 键盘-only 完成“打开项目→搜索→编辑→运行”。
- [ ] 高对比度截图无不可读文本。

### Phase 8：回归与发布门禁（持续）

任务：

- 自动化：
  - token 完整性；
  - metrics 断言；
  - 截图基线（允许阈值）；
  - 工具窗口行为测试；
  - 性能基准。
- 人工：
  - 10 屏截图审查；
  - IDE 老用户可用性走查。
- 文档：
  - `docs/ui-alignment/README.md` 记录 token 映射与偏差。
  - 偏差必须写明原因（平台、Qt 渲染、字体等）。

验收：

- [ ] CI 中新增对齐测试全绿。
- [ ] 偏差清单无未解释项。

---

## 6. 工作分解与文件影响

| 工作 | 主要文件 |
|---|---|
| Token 扩展 | `src/workbench/Theme.h/.cpp`、`resources/themes/*.json` |
| 布局网格 | `src/workbench/MainWindow.h/.cpp`、新增 `src/workbench/DockArea.*` |
| 工具窗口模型 | 新增 `src/workbench/ToolWindowModel.*`、`ToolWindowManager.*` |
| 条纹 | 新增 `src/workbench/ToolWindowStripe.*` |
| 组件原语 | 新增 `src/workbench/components/` |
| 编辑器标签 | `src/editor/EditorArea.*`、`EditorAreaContainer.*` |
| 设置/欢迎 | `src/workbench/SettingsDialog.*`、`WelcomeWidget.*` |
| 测试 | `tests/ui/test_ui_alignment.cpp`、`tests/ui/test_tool_windows.cpp` |

---

## 7. 度量与验收

### 7.1 自动断言

- Token 快照：所有语义 token 存在且类型正确。
- Metrics 断言：使用 Qt Test 遍历控件，检查固定高度/宽度。
- 工具窗口行为：显示/隐藏、切换、分割、移动、最大化、布局恢复。
- 截图基线：结构差异阈值 + 主要矩形边界容差。

### 7.2 对比矩阵

| 维度 | 取值 |
|---|---|
| 窗口尺寸 | 1440×900、1920×1080、900×600 |
| 主题 | Dark、Light、High Contrast |
| 缩放 | 100%、125%、200% |
| 工具窗口 | 全隐藏、项目+AI、终端+Git、最大化、浮动 |
| 编辑状态 | 空、单文件、多标签、分割、含诊断 |

### 7.3 偏差登记

每个未对齐项记录：

- 项目；
- 参考值；
- Loom 值；
- 原因（Qt 渲染、平台、字体、暂缓）；
- 是否可接受。

---

## 8. 风险与对策

| 风险 | 影响 | 对策 |
|---|---|---|
| 追求像素级导致无限返工 | 进度失控 | 采用结构对比 + 容差，不追字体渲染 |
| 上游 OpenIDEA 变化 | 基线漂移 | 固定 0.1.58 基线，定期同步 |
| Qt 样式表性能 | 卡顿 | 少量 QSS + 自绘岛屿，避免全局大样式表 |
| 工具窗口模型复杂 | 回归多 | 先建模型与行为测试，再接 UI |
| 品牌/许可混淆 | 法律风险 | 不复制品牌资产，保留 Apache-2.0 归属 |
| 三平台差异 | 体验不一致 | 每阶段至少 Linux 实机 + CI 矩阵 |

---

## 9. 工作量估算

| 阶段 | 估计 |
|---|---|
| Phase 0 基线 | 1 周 |
| Phase 1 Token | 2 周 |
| Phase 2 布局网格 | 3 周 |
| Phase 3 工具窗口行为 | 3 周 |
| Phase 4 组件原语 | 3 周 |
| Phase 5 编辑器外观 | 2 周 |
| Phase 6 对话框/欢迎 | 2 周 |
| Phase 7 平台/无障碍 | 1 周 |
| Phase 8 回归 | 持续 |
| **合计** | **约 17 周（4 个月）** |

AI 高频编码可并行部分工作，乐观估计 10–12 周；审查与截图对比仍是瓶颈。

---

## 10. 完成定义

- [ ] 所有语义 token 映射完成。
- [ ] 固定布局指标 0 px 误差。
- [ ] 六个工具窗口锚点与分割可用。
- [ ] 工具窗口移动/最大化/浮动/布局保存可用。
- [ ] 组件原语统一，无硬编码颜色。
- [ ] 三套主题、三种窗口尺寸、两档缩放截图审查通过。
- [ ] 键盘-only 主流程通过。
- [ ] 对齐测试与现有 13 个测试套件全部通过。
- [ ] 偏差清单无未解释项。
- [ ] 未复制 OpenIDEA/JetBrains 品牌资产。

---

## 11. 执行进展

### 2026-12-08

已完成：

- **Phase 0**：截图与 token 基线工具。
  - `--dump-theme-tokens`
  - `--screenshot-dir`（3 主题 × 3 尺寸）
  - `LOOM_CONFIG_DIR` 隔离配置
- **Phase 1（部分）**：`ThemeTokens` 扩展到 57 个语义 UI token，`SyntaxColors` 扩展到 39 个语法 token；导出字段共 96 个。
  - 覆盖 bg / fg / border / accent / status / VCS / diff / syn 的主要分组。
  - 剩余：OpenIDEA 490 个变量中的功能专属调色板（项目色、火焰图、数据库、覆盖率、图表、启动画面、窗口按钮等）。
- **Phase 2（部分）**：`ThemeMetrics` 固定尺寸契约 + Qt Test 断言。
- **Phase 3（部分）**：六锚点结构。
  - left / left-split：Project / Structure
  - bottom / bottom-split：问题/搜索/引用/通知 与 终端/运行/Git/调试
  - right-split / right：MCP / AI Assistant
  - 条纹按钮可切换和隐藏各区域。
- **Phase 4/5（部分）**：
  - 编辑器与工具窗口标签栏 28px 标签 / 38px 栏。
  - 条纹按钮 11px 字体，状态栏 12px。
  - 标签 hover/selected 使用独立 token。
- **Phase 3 续（2026-12-08）**：
  - 工具窗口可在六锚点之间移动，布局自动持久化。
  - 命名布局：保存、恢复、重命名、删除、恢复默认。
  - 条纹宽度可在 44–96px 之间拖动并持久化。
  - 左右条纹新增“更多工具窗口”溢出菜单。
  - 条纹按钮支持拖放：拖动到另一侧条纹即可移动。
  - 剩余：更深层的拖放反馈与组件原语迁移。
- **Phase 4 续（2026-12-08）**：
  - 新增组件工厂 `workbench/components/Ui`：统一按钮、工具按钮、输入框、复选框、单选框、下拉框、数值框、进度条、标签、树、列表、菜单、对话框与按钮盒。
  - 设置页、欢迎页、搜索、Git、ACP 面板开始迁移。
  - 搜索面板加入不确定进度条。
  - 统一 QSS：primary/secondary/ghost 按钮、输入框、复选框、下拉框、数值框、进度条、标签角色、树、列表、菜单、对话框。
  - 补充焦点、禁用、hover、选中状态。
  - 剩余：迁移所有面板，补充 Tooltip 内容与更多控件状态。
- **Phase 3/4/5 续（2026-12-08 第二批）**：
  - 工具窗口浮动（Float）与还原；布局管理对话框。
  - 组件新增表格、Badge、Chip、Banner、Breadcrumb；更多面板迁移。
  - 编辑器新增面包屑栏。
  - 修复打开文件时文档尚未注册，导致状态栏/面包屑读到空路径的问题。
  - 剩余：底部 ↔ 侧边跨锚点拖放、查找栏/补全/Hover 弹窗的完整原语迁移、终端 ANSI、主题导入、图标 registry、动效。
- **Phase 2 续（无边框窗口，2026-12-08）**：
  - Linux/Windows 使用无边框窗口，工具栏岛屿兼作 40px 标题栏。
  - 自绘最小化/最大化/关闭按钮，支持拖动与窗口边缘缩放。
  - 项目名显示在标题栏。
  - macOS 保留原生标题栏与交通灯。
  - 剩余：macOS 自绘标题栏、窗口阴影与高 DPI 细节。

- **Phase 3/4/5 续（2026-12-09）**：
  - 工具窗口锚点扩展到 `bottom` / `bottom-split`，与左右锚点共用同一套条目、移动、浮动和布局持久化逻辑。
  - 底部标签可拖到左右条纹，条纹按钮可拖到底部标签区；底部左右分栏之间也可互拖。
  - 终端 ANSI 16 色改为主题 token，终端与运行控制台随主题切换。
  - 状态栏 token 与 Git 分支指示；diff 视图使用 diff/VCS token 高亮新增、删除、修改、冲突行。
  - Settings › Appearance 支持导入 IntelliJ `.icls` / `.xml` / `.json` 编辑器配色，导入结果保存为 token 覆盖。
  - 新增语义图标 registry：插件图标 → 内置资源 → Qt 标准图标回退。
  - 项目树按扩展名生成文件类型图标（`.py`、`.json`、`.cpp`、`.md`、`.xlsx` 等），不再依赖系统 MIME 关联。
  - 新增动效契约（80/140/220 ms）与 reduced-motion 开关（设置或 `LOOM_REDUCED_MOTION`），用于工具窗口显示与跨锚点移动。
  - AI 对话面板改为会话流布局：用户消息右对齐气泡、Agent 回复带角色标题、工具/思考/日志为紧凑弱化行；输入区改为带边框的 composer，模型/模式/工作区选项收进底栏，Enter 发送、Shift+Enter 换行。
  - AI 面板空状态对齐参考设计：居中显示 “New conversation”、蓝色文本主操作 “New Session” 和说明文字；composer 只在会话开始后出现。
  - AI 面板头部压缩：Agent 选择器限宽，任务历史行在没有任务时隐藏，操作按钮统一为 24×24 图标按钮，模型/模式改用紧凑下拉。
  - 底部工具窗口合并为单一容器，默认高度为窗口的 1/6；Terminal / Run / Git / Debug 入口移到左侧条纹底部，Problems / References / Search / Notifications 收进条纹底部的“更多”菜单。

- **Diff 查看器并排视图（2026-12-14）**：
  - 新增 `DiffViewer`：默认并排（Side by Side）视图，一个按钮切换 Unified，统一视图保留原始 patch。
  - 并排视图按行对齐删除与新增（相邻的删除/新增配成 Modified 行），左右各有行号栏，垂直滚动同步，行背景使用 diff token 着色。
  - `DiffParser` 新增 `buildSideBySideRows`，记录每行左右行号、行类型与所属 hunk。
  - Git 面板的两处 diff 与 Diff 审查对话框都改用 `DiffViewer`；按 hunk 暂存改用 `DiffViewer::currentHunkIndex()`。
  - 双击 Commit 工具窗口的变更文件、或 Git Log 详情中的变更文件，会在编辑器区的可复用 Diff 标签中打开完整对比。
  - Git Log 详情的文件列表按 Git 状态着色（A/M/D/R/U）。
  - `EditorArea` 新增 `openWidgetTab`，用于 Diff 等非编辑器辅助标签；标签关闭后按需重建。

- **Git Log 工具窗口（2026-12-14）**，参考 Rebased 的 Git 工具窗口：
  - 三分栏：分支树（Local / Remote / Tags，点击过滤日志）、提交图列表、详情面板。
  - 提交图：按父提交关系计算 lane，绘制分支连线、提交圆点、分支/远程/标签装饰和短哈希；算法独立在 `CommitGraph` 中并有单元测试。
  - 详情面板：提交标题、作者/日期/哈希、完整提交信息、按目录分组的变更文件树（状态着色）。
  - 详情面板不再内嵌 diff：单击文件即可在编辑器查看该文件 diff，双击提交在编辑器查看完整提交 diff。
  - `GitService` 新增父提交、分支引用、提交详情与单文件 diff 查询。

- **Git 工具窗口对齐（2026-12-14）**，参考 Rebased（基于 IntelliJ 平台的 Git 客户端）：
  - Commit 与 Git 拆分为独立工具窗口：Commit 停靠左侧（`commitPanel`），Git 停靠底部，各有条纹按钮。
  - Commit 工具窗口重排为 IntelliJ 布局：变更区（工具栏 + 可勾选变更树）在上，提交信息、作者和提交操作在下；diff 不再内嵌预览，单击或双击在编辑器标签中查看。
  - 变更树保留 View staged / Stage Hunk / Stage File / Mark Resolved 操作；多 hunk 文件点击 Stage Hunk 时弹出 hunk 选择菜单。
  - 变更树按目录分组，区分 Changes / Unversioned Files，使用 VCS token 着色；组节点可全选/全不选。
  - 工具栏：Refresh、Rollback、Show Diff、Group by Directory、Commit Options。
  - 提交操作支持仅提交勾选文件与 Commit / Commit and Push；`GitService` 仍支持 Amend、Sign Off 参数。
  - 变更区与提交信息区之间用垂直分隔条，提交信息输入框高度可拖动调节。
  - Commit 条纹按钮位于 Structure 下方，与 Project/Structure 同组。
  - 提交信息区新增 AI 生成按钮：勾选文件后可用，弹窗选择 ACP Agent 与模型，生成结果填入提交信息；受限模式下禁用。
  - Commit 工具窗口条纹图标改用 IntelliJ 的 commit 图形（圆点 + 横线），与其余工具窗口图标统一为单色 16×16。

- **编辑器顶部 Git 分支控件（2026-12-14）**，参考 Rebased 的主工具栏 Git 控件：
  - 面包屑栏右侧新增分支控件（`GitBranchWidget`），与 Git 面板共享 `GitService`：显示分支图标、当前分支名和领先/落后箭头。
  - 点击弹出 Rebased 风格分支弹窗（`GitBranchesPopup`）：顶部搜索框与 Fetch 按钮，树中列出常用 Git 操作、Local / Remote / Tags 分组。
  - 分支行显示上游分支与领先/落后提交数；当前分支加粗；搜索使用 IntelliJ 风格的子串/子序列匹配。
  - 选中分支进入二级操作页：检出、从该分支新建、与当前比较 diff、与工作区比较、合并、变基、更新、推送、拉取、重命名与删除。
  - `GitService` 的分支引用新增 upstream / ahead / behind 字段，解析独立在 `GitBranchModel` 中并有单元测试。

待继续：

- Diff 查看器的 hunk 导航与忽略空白选项。
- Git Log 的提交过滤、搜索和多选比较。
- 组件原语迁移的全部面板。
- 对话框、欢迎页、无障碍与截图审查。
- 参考截图（需要可运行 OpenIDEA 的机器）。
