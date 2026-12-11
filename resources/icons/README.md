# Loom 图标集

工作台图标位于本目录，在 `resources/resources.qrc` 中以 `:/icons/<name>.svg`
的形式注册，由 `IconRegistry` 按名称加载。浅色主题使用 `<name>.svg`，深色与高
对比度主题优先使用 `<name>_dark.svg`。

## 来源

`expui/` 下的图标来自 **OpenIDEA**（https://github.com/l0ng-ai/openidea），
Copyright 2026 OpenIDEA contributors，Apache License 2.0。OpenIDEA 的图标本身
是 IntelliJ Platform "new UI"（expui）图标集，复制自 JetBrains 开源仓库
[intellij-community](https://github.com/JetBrains/intellij-community)
（Apache-2.0），Copyright 2000-2026 JetBrains s.r.o. and contributors。上游
提交与文件清单见 OpenIDEA 的 `THIRD_PARTY_LICENSES.md`。

每个被复制的 SVG 都保留了原始的 Apache-2.0 版权头。

## 文件对应

| Loom 名称 | OpenIDEA / expui 路径 |
| --- | --- |
| `folder` | `nodes/folder` |
| `file` | `fileTypes/text` |
| `new` | `general/add` |
| `open`, `openFolder` | `nodes/folder` |
| `undo` | `general/undo` |
| `redo` | `general/redo` |
| `find` | `toolwindows/find` |
| `search` | `general/search` |
| `replace` | `actions/replace` |
| `run` | `run/run` |
| `stop` | `run/stop` |
| `debug` | `run/debug` |
| `terminal` | `toolwindows/terminal` |
| `git` | `toolwindows/vcs` |
| `structure` | `toolwindows/structure` |
| `settings` | `general/settings` |
| `mcp` | `nodes/plugin` |
| `more` | `general/moreHorizontal` |
| `up` | `general/chevronUp` |
| `down` | `general/chevronDown` |
| `back` | `general/left` |
| `forward` | `general/right` |
| `refresh` | `general/refresh` |
| `close` | `general/close` |
| `split-right` | `general/splitVertically` |
| `split-down` | `general/splitHorizontally` |
| `warning` | `status/warning` |
| `error` | `status/error` |
| `info` | `status/info` |

## 文件类型图标

`fileTypes/` 下的图标同样来自 OpenIDEA / intellij-community 的 expui
`fileTypes/` 集合（Apache-2.0），由 `IconRegistry::fileIcon()` 按扩展名或文件名
选用；没有对应图标时回退到代码绘制的带标签文档图标。

| 扩展名 / 文件名 | 图标 |
| --- | --- |
| `py`, `pyi`, `pyw` | `fileTypes/python` |
| `json`, `jsonc` | `fileTypes/json` |
| `js`, `mjs`, `cjs` | `fileTypes/javaScript` |
| `jsx` | `fileTypes/jsx` |
| `ts` | `fileTypes/typeScript` |
| `tsx` | `fileTypes/tsx` |
| `c` | `fileTypes/c` |
| `h` | `fileTypes/h` |
| `cc`, `cpp`, `cxx`, `hpp`, `hh`, `hxx` | `fileTypes/cpp` |
| `md`, `markdown` | `fileTypes/markdown` |
| `rst` | `fileTypes/rst` |
| `txt` | `fileTypes/text` |
| `log` | `fileTypes/log` |
| `toml` | `fileTypes/toml` |
| `yaml`, `yml` | `fileTypes/yaml` |
| `xml` | `fileTypes/xml` |
| `html`, `htm` | `fileTypes/html` |
| `css` | `fileTypes/css` |
| `scss` | `fileTypes/scss` |
| `sh`, `bash`, `zsh`, `fish` | `fileTypes/shell` |
| `sql` | `fileTypes/sql` |
| `java` | `fileTypes/java` |
| `kt`, `kts` | `fileTypes/kotlin` |
| `rs` | `fileTypes/rust` |
| `cs` | `fileTypes/Csharp` |
| `swift` | `fileTypes/swiftLang` |
| `go` | `fileTypes/go` |
| `rb` | `fileTypes/ruby` |
| `php` | `fileTypes/php` |
| `lua` | `fileTypes/lua` |
| `dart` | `fileTypes/dart` |
| `cmake` | `fileTypes/cmake` |
| `lock` | `fileTypes/lock` |
| `env` | `fileTypes/dotenv` |
| `pdf` | `fileTypes/pdf` |
| `xls`, `xlsx` | `fileTypes/xlsx` |
| `gradle` | `fileTypes/gradle` |
| `csv`, `tsv` | `fileTypes/csv` |
| `png`, `jpg`, `jpeg`, `gif`, `webp`, `svg` | `fileTypes/image` |
| `zip`, `gz`, `tar` | `fileTypes/archive` |
| `vue` | `fileTypes/vue` |
| `CMakeLists.txt` | `fileTypes/config` |
| `Dockerfile` | `fileTypes/docker` |
| `Makefile` | `fileTypes/makefile` |
| `.gitignore`, `.gitattributes` | `fileTypes/gitignore` |
| `pyproject.toml` | `fileTypes/pyprojectToml` |
| `requirements.txt` | `fileTypes/requirements` |
| `Pipfile` | `fileTypes/pipenv` |
| `LICENSE` | `fileTypes/license` |

## Loom 原创图标

以下文件不是从 OpenIDEA 复制的，而是 Loom 自己绘制、风格对齐 expui 的图标，
以 GPL-3.0-or-later 授权（与本项目一致）：

- `expui/save.svg`, `expui/save_dark.svg`
- `expui/ai.svg`, `expui/ai_dark.svg`
- `fileTypes/xlsx.svg`, `fileTypes/xlsx_dark.svg`
- `loom.svg`（应用图标）

## 品牌说明

本目录只复用 Apache-2.0 的开源图标。OpenIDEA 与 IntelliJ IDEA 的名称、Logo
等品牌资产并未被复制，Loom 与这两者也没有隶属关系。
