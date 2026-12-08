#!/usr/bin/env python3
"""Compare OpenIDEA's CSS design tokens with Loom's exported theme tokens."""

import argparse
import json
import re
from collections import defaultdict
from pathlib import Path

CSS_VARIABLE = re.compile(r"(--[A-Za-z0-9_-]+)\s*:\s*([^;]+);")


def parse_css(path):
    text = Path(path).read_text(encoding="utf-8")
    return {match.group(1): match.group(2).strip() for match in CSS_VARIABLE.finditer(text)}


def parse_loom(path):
    data = json.loads(Path(path).read_text(encoding="utf-8"))
    variants = data.get("variants", [])
    if not variants:
        return {}, {}

    first = variants[0]
    tokens = {}
    for group in ("ui", "syntax"):
        for key, value in first.get(group, {}).items():
            tokens[f"{group}.{key}"] = value
    return tokens, first.get("name", "unknown")


def reference_group(name):
    parts = name.lstrip("-").split("-")
    return parts[0]


def closest_reference(loom_key, reference_names):
    key = loom_key.split(".", 1)[-1].lower().replace("_", "-")
    direct = [name for name in reference_names if key in name.lower()]
    if direct:
        return sorted(direct, key=len)[:3]

    aliases = {
        "frame": ["bg-frame"],
        "island": ["bg-island", "bg-app"],
        "elevated": ["bg-elev"],
        "text": ["fg"],
        "textmuted": ["fg-muted"],
        "accent": ["accent"],
        "border": ["border"],
        "selection": ["bg-selected"],
        "editorbackground": ["bg-app"],
        "editortext": ["fg"],
        "editorcurrentline": ["bg-current-line"],
        "editorgutter": ["fg-gutter"],
    }
    names = aliases.get(key, [])
    return [f"--{name}" for name in names if f"--{name}" in reference_names]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--reference", required=True, help="OpenIDEA src/styles/tokens.css")
    parser.add_argument("--loom", required=True, help="Loom tokens JSON from --dump-theme-tokens")
    parser.add_argument("--output", help="Write markdown here instead of stdout")
    args = parser.parse_args()

    reference = parse_css(args.reference)
    loom_tokens, loom_variant = parse_loom(args.loom)
    reference_names = sorted(reference)

    groups = defaultdict(list)
    for name in reference_names:
        groups[reference_group(name)].append(name)

    lines = []
    lines.append("# UI Token Inventory")
    lines.append("")
    lines.append("Generated from:")
    lines.append("")
    lines.append(f"- Reference: `{args.reference}` (OpenIDEA)")
    lines.append(f"- Loom: `{args.loom}` (variant `{loom_variant}`)")
    lines.append("")
    lines.append("## Summary")
    lines.append("")
    lines.append("| Metric | Count |")
    lines.append("|---|---|")
    lines.append(f"| OpenIDEA CSS variables | {len(reference)} |")
    lines.append(f"| Loom exported token fields | {len(loom_tokens)} |")
    lines.append(f"| Reference groups | {len(groups)} |")
    lines.append("")

    lines.append("## OpenIDEA token groups")
    lines.append("")
    lines.append("| Group | Count | Sample |")
    lines.append("|---|---|---|")
    for group, names in sorted(groups.items(), key=lambda item: (-len(item[1]), item[0])):
        sample = ", ".join(f"`{name}`" for name in names[:3])
        lines.append(f"| `{group}` | {len(names)} | {sample} |")
    lines.append("")

    lines.append("## Loom exported tokens")
    lines.append("")
    lines.append("| Loom token | Value | Closest OpenIDEA reference |")
    lines.append("|---|---|---|")
    for key, value in sorted(loom_tokens.items()):
        closest = closest_reference(key, reference_names)
        closest_text = ", ".join(f"`{name}`" for name in closest) if closest else "—"
        lines.append(f"| `{key}` | `{value}` | {closest_text} |")
    lines.append("")

    lines.append("## Suggested Phase 1 batches")
    lines.append("")
    priorities = [
        ("Surfaces", ["bg", "island", "floating"]),
        ("Text and lines", ["fg", "border", "focus"]),
        ("Accent and status", ["accent", "link", "status", "vcs", "diff"]),
        ("Editor and syntax", ["syn", "gutter", "editor"]),
        ("Terminal", ["terminal", "ansi", "palette"]),
        ("Chrome metrics", ["h", "w", "radius", "space", "font", "fs", "fw", "dur", "z", "shadow"]),
        ("Tool windows", ["stripe", "toolbar", "titlebar", "island"]),
    ]
    for label, prefixes in priorities:
        names = []
        for prefix in prefixes:
            names.extend(groups.get(prefix, []))
        lines.append(f"- **{label}**: {len(names)} reference tokens")
    lines.append("")

    lines.append("## Notes")
    lines.append("")
    lines.append("- Names are matched heuristically; semantic mapping is a manual decision.")
    lines.append("- Loom currently exports only the tokens listed above, so most groups are unmapped.")
    lines.append("- Regenerate after changing `ThemeTokens` or `tokens.css`.")
    lines.append("")

    output = "\n".join(lines)
    if args.output:
        Path(args.output).write_text(output, encoding="utf-8")
        print(f"wrote {args.output}")
    else:
        print(output)


if __name__ == "__main__":
    main()
