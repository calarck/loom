# UI Alignment Workspace

Status: **Phase 0 complete, Phase 1 in progress**. Loom now exports 110 token fields
including terminal ANSI, status-bar, diff/VCS and motion values, has a metrics contract
with Qt Test assertions, a six-anchor tool-window layout with cross-anchor drag and drop,
and imports IntelliJ editor schemes. See `docs/UI_ALIGNMENT_PLAN.md`.

Reference: OpenIDEA 0.1.58 (`/home/catkic/Documents/projects/qt/openidea-main`, Apache-2.0).
Target: Loom's Qt workbench.

## Artifacts

| Path | Content |
|---|---|
| `baseline/tokens.json` | Loom theme snapshot for Dark, Light and High Contrast |
| `baseline/loom-<theme>-<w>x<h>.png` | 9 baseline screenshots (3 themes × 3 sizes) |
| `TOKEN_INVENTORY.md` | OpenIDEA token groups vs. Loom's exported token fields |
| `../UI_ALIGNMENT_PLAN.md` | Phased plan, metrics and acceptance criteria |

Reference screenshots are **not** included yet: running OpenIDEA needs Rust, pnpm, WebKitGTK and a display. Put them in `reference/` when available, named:

```text
reference/openidea-<theme>-<width>x<height>.png
```

## Regenerate the baseline

```bash
conda activate loom
cd /home/catkic/Documents/projects/qt/loom

# A deterministic config and project root
mkdir -p /tmp/loom-ui
cat > /tmp/loom-ui/settings.toml <<'EOF'
[appearance]
theme = "dark"
language = "en"

[workspace]
last_project = "/home/catkic/Documents/projects/qt/loom"

[mcp]
enabled = false
EOF

LOOM_CONFIG_DIR=/tmp/loom-ui QT_QPA_PLATFORM=offscreen \
  ./build/dev/loom --dump-theme-tokens > docs/ui-alignment/baseline/tokens.json

LOOM_CONFIG_DIR=/tmp/loom-ui QT_QPA_PLATFORM=offscreen \
  ./build/dev/loom --screenshot-dir docs/ui-alignment/baseline

python3 scripts/compare_ui_tokens.py \
  --reference /home/catkic/Documents/projects/qt/openidea-main/src/styles/tokens.css \
  --loom docs/ui-alignment/baseline/tokens.json \
  --output docs/ui-alignment/TOKEN_INVENTORY.md
```

`--screenshot-dir` starts Loom with services disabled (`MainWindow(false, false)`): no MCP server, no terminal, no agent. It shows the welcome tab, docks and an empty project shell, then grabs the window offscreen.

`LOOM_CONFIG_DIR` overrides the settings location, so baseline runs never touch the real user configuration.

## Comparison procedure

1. **Metrics first**: assert fixed sizes (stripe 40 px, island gap 6 px, status bar 32 px, tab 28/38 px, rows 24 px, controls 28 px).
2. **Tokens second**: compare semantic colours against `TOKEN_INVENTORY.md`; explain every deviation.
3. **Screenshots third**: same size, theme and zoom; compare layout boxes before raw pixels. Qt and WebView font rendering will differ.
4. **Behaviour last**: run the tool-window checklist (show/hide, switch, move, split, maximize, layout restore).

Acceptance thresholds are in `docs/UI_ALIGNMENT_PLAN.md`: major rectangles within 1 px, ≤ 3% differing pixels, all fixed metrics exact.

## Deviation log

Append deviations here (or in a per-phase file) instead of silently accepting them.

| ID | Area | Reference | Loom | Reason | Status |
|---|---|---|---|---|---|
| D-001 | Tool window anchors | 6 anchors with splits | 6 anchors; bottom uses two tab groups instead of stacked split areas | Bottom tab groups are the Qt equivalent of the two bottom split areas | Partially resolved |
| D-002 | Title bar | Custom overlay title bar | Native frame + toolbar island | Platform work pending | Open |
| D-003 | Editor rendering | CodeMirror 6 | `QPlainTextEdit` | Different editor core; chrome only | Accepted |

## Next steps

1. Map OpenIDEA token groups in `TOKEN_INVENTORY.md` to `ThemeTokens`, starting with `bg`, `fg`, `border`, `accent`, `syn`.
2. Add metric constants and Qt Test assertions for the fixed sizes.
3. Extend the tool-window model to six anchors with split areas.
4. Add reference screenshots once OpenIDEA can be run on a suitable machine.
