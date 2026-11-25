#!/usr/bin/env python3
"""Add the date-aware P5R perfect-schedule Guide page without new art assets.

The main P5R generators need the builder's extracted game files.  This final pass deliberately
uses only recipes already present in the generated manifest, so the condensed route data can be
updated and tested without redistributing or reading Atlus assets.
"""
from __future__ import annotations

import copy
import datetime as dt
import json
import sys
from pathlib import Path


HERE = Path(__file__).parent
SCHEDULE = HERE / "guide_schedule.json"
RED = "#FFE5191C"
INK = "#FFFFFFFF"
DIM = "#FFAAA0A5"
GREY = "#FF3A3236"
BAR_Y = 972


def fail(message: str) -> None:
    raise SystemExit(f"guide page: {message}")


def load_schedule() -> dict[int, dict[str, str]]:
    rows = json.loads(SCHEDULE.read_text(encoding="utf-8"))
    if not isinstance(rows, list):
        fail("guide_schedule.json must contain a list")
    result: dict[int, dict[str, str]] = {}
    for row in rows:
        if set(row) != {"date", "day", "night"}:
            fail(f"invalid schedule row: {row!r}")
        try:
            month, day = (int(part) for part in row["date"].split("/"))
            parsed = dt.date(2000, month, day)
        except (AttributeError, TypeError, ValueError) as exc:
            fail(f"invalid date {row.get('date')!r}: {exc}")
        key = parsed.month * 100 + parsed.day
        if key in result:
            fail(f"duplicate date {row['date']}")
        for period in ("day", "night"):
            text = row[period]
            if not isinstance(text, str) or not text.strip():
                fail(f"{row['date']} has an empty {period} recommendation")
            if "..." in text or "\ufffd" in text:
                fail(f"{row['date']} has clipped or invalid {period} text")
            if len(text) > 420:
                fail(f"{row['date']} {period} recommendation is too long")
        result[key] = row
    first, last = dt.date(2016, 4, 9), dt.date(2017, 2, 3)
    expected = set()
    day = first
    while day <= last:
        expected.add(day.month * 100 + day.day)
        day += dt.timedelta(days=1)
    if set(result) != expected:
        missing = sorted(expected - set(result))
        extra = sorted(set(result) - expected)
        fail(f"schedule coverage mismatch; missing={missing[:8]} extra={extra[:8]}")
    return result


def image(src: str, rect: list[int], **extra) -> dict:
    return {"type": "image", "src": src, "rect": rect, "color": INK, **extra}


def label(x: int, y: int, text: str = "", scale: int = 5, color: str = INK, **extra) -> dict:
    return {
        "type": "label",
        "rect": [x, y, extra.pop("width", 0), scale * 8],
        "text": text,
        "text_scale": scale,
        "color": color,
        "align": extra.pop("align", "left"),
        **extra,
    }


def value(x: int, y: int, bind: str, suffix: str = "", **extra) -> dict:
    return {
        "type": "value",
        "rect": [x, y, 0, 48],
        "bind": bind,
        "text": suffix,
        "text_scale": 6,
        "color": INK,
        "align": "left",
        **extra,
    }


def rect_of(widget: dict) -> list[int]:
    rect = widget.get("rect")
    return rect if isinstance(rect, list) and len(rect) == 4 else [-1, -1, -1, -1]


def add_derived(manifest: dict, name: str, **definition) -> str:
    rows = manifest.setdefault("derived", [])
    for row in rows:
        if row.get("name") == name:
            row.clear()
            row.update(name=name, **definition)
            return name
    rows.append({"name": name, **definition})
    return name


def main() -> None:
    if len(sys.argv) != 2:
        fail("usage: guide_page.py <dualscreen dir>")
    root = Path(sys.argv[1])
    path = root / "manifest.json"
    manifest = json.loads(path.read_text(encoding="utf-8"))
    schedule = load_schedule()
    pages = [page for page in manifest["pages"] if page.get("id") != "guide"]

    rule_src = None
    banner_src = None
    nav_src = None
    bar_template = None
    for page in pages:
        if page.get("id") == "field":
            bar_template = [copy.deepcopy(w) for w in page["widgets"] if rect_of(w)[1] >= BAR_Y]
        for widget in page.get("widgets", []):
            rect = rect_of(widget)
            if widget.get("type") != "image":
                continue
            if rect == [0, 0, 1240, 10]:
                rule_src = rule_src or widget.get("src")
            if rect[0:2] == [0, 24] and rect[2:] in ([760, 92], [600, 100]):
                banner_src = banner_src or widget.get("src")
            if (rect[1] >= BAR_Y and widget.get("on_tap") == "ui.open" and
                    str(widget.get("payload")) == "20"):
                nav_src = nav_src or widget.get("src")
    if not all((rule_src, banner_src, nav_src, bar_template)):
        fail("could not locate reusable rule, banner, navigation, or bar art")

    # Guide gets its own native page ID, so opening it stops any lazy menu reader that was active.
    # The date values are intentionally always published; Guide does not run the calendar reader.
    manifest.setdefault("actions", {}).pop("page.guide", None)
    page_binds = [
        bind for bind in manifest.setdefault("page_binds", [])
        if not (bind.get("point") == "ui.page" and bind.get("equals") == 23)
    ]
    page_binds.append({
        "point": "ui.page",
        "equals": 23,
        "when_equal": {"page": "guide", "transition": "fade", "duration_ms": 180},
        "ready_bind": "!ui.pb.lost",
    })
    manifest["page_binds"] = page_binds
    outputs = manifest.setdefault("module_outputs", [])
    for output in ("date.ready", "date.month", "date.day", "date.weekday", "date.phase"):
        if output not in outputs:
            outputs.append(output)
    date_key = add_derived(manifest, "guide.date.key", terms=[["date.month", 100], ["date.day", 1]])
    is_day = add_derived(manifest, "guide.is_day", cmp="lt", a="date.phase", b=5)
    is_night = add_derived(manifest, "guide.is_night", cmp="ge", a="date.phase", b=5)

    # Split the old MAP slot into GUIDE and MAP.  This makes the new page reachable from every
    # live page without crowding or reordering the native eight-command camp-menu grid.
    def middle_nav() -> list[dict]:
        result = []
        for x, width, title, action, payload, gate in (
            (320, 140, "GUIDE", "ui.open", "23", "date.ready"),
            (472, 140, "MAP", "ui.open", "20", "map.ready"),
        ):
            enabled = {"on_tap": action, "need_bind": gate}
            if payload is not None:
                enabled["payload"] = payload
            result += [
                image(nav_src, [x, 982, width, 84], color=RED, **enabled),
                label(x + width // 2, 1009, title, 5, align="center", **enabled),
                image(nav_src, [x, 982, width, 84], color=GREY,
                      hide_bind=gate, keep_max=0),
                label(x + width // 2, 1009, title, 5, DIM, align="center",
                      hide_bind=gate, keep_max=0),
            ]
        return result

    for page in pages:
        if page.get("id") == "waiting":
            continue
        kept = []
        for widget in page.get("widgets", []):
            x, y, width, _ = rect_of(widget)
            # Old 292 px MAP slot, or this script's prior 140 px GUIDE/MAP slots.
            if y >= BAR_Y and x >= 320 and x + max(width, 0) <= 612:
                continue
            kept.append(widget)
        page["widgets"] = kept + middle_nav()

    # Header and two large, phase-aware recommendation columns.  Text is static and selected by
    # the numeric date key, keeping the module independent from third-party guide prose/data.
    guide = [
        image(rule_src, [0, 0, 1240, 10], color=RED),
        image(banner_src, [0, 24, 760, 92], color=RED),
        label(36, 53, "GUIDE", 7),
        label(1208, 48, "PERFECT SCHEDULE", 4, RED, align="right"),
        label(1208, 82, bind_text="live.date", scale=5, align="right", need_bind="date.ready"),
        label(40, 150, "BEST COURSE FOR", 4, DIM),
        value(322, 142, "date.month", "/", need_bind="date.ready"),
        value(386, 142, "date.day", "", need_bind="date.ready"),
        image(rule_src, [32, 208, 560, 4], color=RED),
        image(rule_src, [648, 208, 560, 4], color=RED),
        label(48, 230, "DAY", 6, DIM, hide_bind=is_day, keep_max=0),
        label(48, 230, "DAY - CURRENT", 6, RED, need_bind=is_day),
        label(664, 230, "NIGHT", 6, DIM, hide_bind=is_night, keep_max=0),
        label(664, 230, "NIGHT - CURRENT", 6, RED, need_bind=is_night),
    ]
    for key in range(101, 1232):
        month, day = divmod(key, 100)
        try:
            date = dt.date(2016 if month >= 4 else 2017, month, day)
        except ValueError:
            continue
        row = schedule.get(key)
        if row is None:
            if date < dt.date(2016, 4, 9):
                day_text = "- The linked perfect-schedule route begins on April 9."
                night_text = "- No route step is listed before the opening day."
            else:
                day_text = "- The perfect-schedule route is complete after February 3."
                night_text = "- Continue the remaining story and farewell events."
        else:
            day_text, night_text = row["day"], row["night"]
        gate = {"hide_bind": date_key, "keep_min": key, "keep_max": key}
        guide += [
            label(48, 300, day_text, 4, width=520, wrap_width=520, max_lines=17, **gate),
            label(664, 300, night_text, 4, width=520, wrap_width=520, max_lines=17, **gate),
        ]
    guide += [
        image(rule_src, [32, 900, 1176, 3], color=RED),
        label(40, 922, "Condensed route based on Alyookid's linked Steam guide.", 3, DIM),
        label(1200, 922, "Route coverage: 4/9 - 2/3", 3, DIM, align="right"),
    ]

    # Reuse the established bar chrome.  Its old middle slot is replaced, while MENU returns to
    # the hub.  The mini-player keeps the field music action; its BACK naturally returns to field.
    bar = []
    for widget in bar_template:
        x, y, width, _ = rect_of(widget)
        if y >= BAR_Y and x >= 320 and x + max(width, 0) <= 612:
            continue
        cloned = copy.deepcopy(widget)
        if cloned.get("on_tap") == "ui.open" and str(cloned.get("payload")) in {"20", "21"}:
            cloned["payload"] = "1"
        bar.append(cloned)
    guide += bar + middle_nav()
    pages.append({"id": "guide", "title": "GUIDE", "widgets": guide})
    manifest["pages"] = pages
    path.write_text(json.dumps(manifest, ensure_ascii=False, separators=(",", ":")) + "\n",
                    encoding="utf-8")
    print(f"guide: {len(schedule)} route dates, {len(guide)} widgets")


if __name__ == "__main__":
    main()
