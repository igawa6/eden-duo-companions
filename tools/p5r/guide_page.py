#!/usr/bin/env python3
"""Add the date-aware P5R perfect-schedule Guide page without game art assets.

The main P5R generators need the builder's extracted game files.  This final pass deliberately
uses only recipes already present in the generated manifest, so the route data can be
updated and tested without redistributing or reading Atlus assets.
"""
from __future__ import annotations

import copy
import datetime as dt
import itertools
import json
import shutil
import sys
from pathlib import Path
from typing import NoReturn

from p5r_paths import PACKAGE


HERE = Path(__file__).parent
SCHEDULE = HERE / "guide_schedule.json"
SCROLL_ARROW = "guide_scroll_arrow.png"
SCROLL_ARROW_FRAMES = HERE / "guide_arrow_frames.json"
SCROLL_ARROW_SIZE = (31, 44)
RED = "#FFE5191C"
BLACK = "#FF000000"
MENU_BACKGROUND = "#FF100C0E"
INK = "#FFFFFFFF"
DIM = "#FFAAA0A5"
GREY = "#FF3A3236"
BAR_Y = 972
GUIDE_PAGE_ID = 23
GUIDE_RECOVERY_ROUTE = 90
GUIDE_MIN_RUNTIME = 19  # Measures the full height of a wrapped label inside a scroll region.


def fail(message: str) -> NoReturn:
    raise SystemExit(f"guide page: {message}")


def game_date(month: int, day: int) -> dt.date:
    return dt.date(2016 if month >= 4 else 2017, month, day)


def schedule_dates(value: str) -> list[dt.date]:
    def parse_date(text: str) -> dt.date:
        month, day = (int(part) for part in text.split("/"))
        return game_date(month, day)

    if not isinstance(value, str):
        fail(f"invalid date {value!r}")
    try:
        if "&" in value:
            return [parse_date(part) for part in value.split("&")]
        first, separator, last = value.partition("-")
        start = parse_date(first)
        if not separator:
            return [start]
        end = parse_date(last)
    except ValueError as exc:
        fail(f"invalid date {value!r}: {exc}")
    if end < start:
        fail(f"date range {value!r} ends before it starts")
    return [start + dt.timedelta(days=offset) for offset in range((end - start).days + 1)]


def load_schedule() -> dict[int, dict[str, list[str]]]:
    rows = json.loads(SCHEDULE.read_text(encoding="utf-8"))
    if not isinstance(rows, list):
        fail("guide_schedule.json must contain a list")
    result: dict[int, dict[str, list[str]]] = {}
    for row in rows:
        if not isinstance(row, dict) or set(row) != {"date", "day", "night"}:
            fail(f"invalid schedule row: {row!r}")
        periods = {}
        for period in ("day", "night"):
            items = row[period]
            if isinstance(items, str):  # Older schedules stored a newline-separated list.
                items = items.splitlines()
            if not isinstance(items, list):
                fail(f"{row['date']} {period} must be an array of strings")
            if any(not isinstance(item, str) or not item.strip() or "\ufffd" in item for item in items):
                fail(f"{row['date']} has an empty or invalid {period} list item")
            periods[period] = items
        for date in schedule_dates(row["date"]):
            key = date.month * 100 + date.day
            if key in result:
                fail(f"duplicate date {date:%m/%d}")
            result[key] = periods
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


def list_text(items: list[str]) -> str:
    return "\n\n".join(item if item.lstrip().startswith("- ") else f"- {item}" for item in items)


def guide_text(schedule: dict[int, dict[str, list[str]]]) -> tuple[dict, dict, dict]:
    dates, days, evenings = {}, {}, {}
    for key in range(101, 1232):
        month, day = divmod(key, 100)
        try:
            date = game_date(month, day)
        except ValueError:
            continue
        row = schedule.get(key)
        if row is not None:
            day_items = row["day"] or ["No scheduled activity."]
            evening_items = row["night"] or ["No scheduled activity."]
        elif date < dt.date(2016, 4, 9):
            day_items = ["The linked perfect-schedule route begins on April 9."]
            evening_items = ["No route step is listed before the opening day."]
        else:
            day_items = ["The perfect-schedule route is complete after February 3."]
            evening_items = ["Continue the remaining story and farewell events."]
        dates[key] = f"BEST COURSE FOR {month}/{day}"
        days[key] = list_text(day_items)
        evenings[key] = list_text(evening_items)
    return dates, days, evenings


def image(src: str, rect: list[int], **extra) -> dict:
    return {"type": "image", "src": src, "rect": rect, "color": INK, **extra}


def box(rect: list[int], bg: str, frame: str = "#00000000", **extra) -> dict:
    return {"type": "rect", "rect": rect, "bg": bg, "color": frame, **extra}


def label(x: int, y: int, text: str = "", scale: int = 5, color: str = INK, **extra) -> dict:
    return {
        "type": "label",
        "rect": [x, y, extra.pop("width", 0), extra.pop("height", scale * 8)],
        "text": text,
        "text_scale": scale,
        "color": color,
        "align": extra.pop("align", "left"),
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


def set_page_backgrounds(manifest: dict) -> None:
    manifest["background"] = BLACK
    menu_backdrops = {"menu.background", "menu.backdrop.slab", "menu.backdrop.hero"}
    for page in manifest["pages"]:
        widgets = page["widgets"]
        # Expose the black canvas under the Menu hub and submenu controls.
        widgets[:] = [widget for widget in widgets if widget.get("id") not in menu_backdrops]
        for widget in widgets:
            if widget.get("type") == "map" and widget.get("bg") == MENU_BACKGROUND:
                widget["bg"] = BLACK
            if widget.get("type") == "image" and widget.get("color") in (
                MENU_BACKGROUND, "#FF0B0809",  # full-width navigation bar
            ):
                widget["color"] = BLACK


def add_guide_session_routes(manifest: dict) -> None:
    outputs = manifest.setdefault("module_outputs", [])
    for name in ("save.loaded", "guide.recover", "guide.visible", "guide.date"):
        if name not in outputs:
            outputs.append(name)

    # Game-data readiness can drop in movies, in dialogue gaps, and during transitions.
    # Route 71 has no page bind and leaves the current page in place.
    derived = manifest["derived"]
    if not any(d["name"] == "ui.pb.game" for d in derived):
        next(d for d in derived if d["name"] == "ui.pb.pg")["name"] = "ui.pb.game"
    add_derived(
        manifest, "ui.pb.pg",
        expr=f"guide.recover ? {GUIDE_RECOVERY_ROUTE} : "
             "(!save.loaded ? (oled.hold_page ? 71 : 10) : "
             "(ui.pb.game == 10 ? 71 : ui.pb.game))",
    )
    # Keep an open Guide in place through story/field switches and dialogue choices. The
    # binds arm again when leaving the Guide, so they won't override a manual page change.
    auto_blocked = add_derived(manifest, "guide.auto_blocked",
                               expr="guide.visible || oled.hold_page")
    field_blocked = add_derived(manifest, "guide.field_auto_blocked",
                                expr=f"{auto_blocked} || pdrv.busy")
    page_binds = manifest["page_binds"]
    page_binds[:] = [
        b for b in page_binds
        if not (b.get("point") == "ui.pb.pg" and b.get("equals") == GUIDE_RECOVERY_ROUTE)
    ]
    for bind in page_binds:
        if bind.get("point") != "ui.pb.pg":
            continue
        if bind.get("equals") == 10:
            bind.pop("ready_bind", None)
        elif bind.get("equals") == 20:
            bind["ready_bind"] = f"!{field_blocked}"
        elif bind.get("equals") in {40, 70}:
            bind["ready_bind"] = f"!{auto_blocked}"
    page_binds.append({
        "point": "ui.pb.pg", "equals": GUIDE_RECOVERY_ROUTE,
        "when_equal": {"page": "guide", "transition": "fade", "duration_ms": 250},
    })


def add_oled_protection(manifest: dict, root: Path) -> None:
    active, message, hold_page = "oled.active", "oled.message", "oled.hold_page"
    elapsed = "oled.elapsed_ms"
    outputs = manifest["module_outputs"]
    if message in outputs:
        outputs.remove(message)
    for output in (active, elapsed, hold_page):
        if output not in outputs:
            outputs.append(output)

    # Suppress automatic navigation while the overlay is up, preserving the page and its scroll.
    blocked = {
        None: hold_page,
        "!oled.active": hold_page,
        "!pdrv.busy": add_derived(manifest, "oled.drive_blocked", expr=f"pdrv.busy || {hold_page}"),
        "!ui.pb.lost": add_derived(manifest, "oled.menu_blocked", expr=f"ui.pb.lost || {hold_page}"),
    }
    for bind in manifest["page_binds"]:
        # These routes already account for OLED in the point value. Keep their edge detectors
        # armed through protection so a save loaded under the overlay can open the Guide on tap.
        if bind.get("point") == "ui.pb.pg" and bind.get("equals") in {10, GUIDE_RECOVERY_ROUTE}:
            continue
        ready = bind.get("ready_bind")
        if ready in blocked:
            bind["ready_bind"] = f"!{blocked[ready]}"

    action = "oled.dismiss"
    manifest["actions"][action] = {
        "kind": "module", "action": "oled_dismiss", "argument": 0,
        "enabled_bind": active, "haptic": "off",
    }
    width, height = manifest["canvas_w"], manifest["canvas_h"]
    canvas = [0, 0, width, height]
    y = height // 2 - 16
    backdrop_fade, text_fade = 300, 250
    fade_out = text_fade + 4000
    text_end = fade_out + text_fade
    image_widgets = []
    preload = []
    animation = PACKAGE / "dualscreen" / "oled"
    timing = animation / "animation.json"
    animation_ms = 0
    if timing.exists():
        settings = json.loads(timing.read_text(encoding="utf-8"))
        frame_width, frame_height = settings["size"]
        delays = settings["delays_ms"]
        if (not delays or any(type(value) is not int or value <= 0
                              for value in (frame_width, frame_height, *delays))):
            fail("OLED animation needs positive frame dimensions and durations")
        animation_ms = sum(delays)
        sources = []
        for index in range(len(delays)):
            name = f"frame-{index:04}.png"
            src = animation / name
            if not src.is_file():
                fail(f"missing OLED animation frame {src}")
            dest = root / "oled" / name
            if dest.resolve() != src:
                dest.parent.mkdir(exist_ok=True)
                shutil.copyfile(src, dest)
            sources.append(f"file:oled/{name}")
        scale = min(1.0, width / frame_width, height / frame_height)
        w = max(1, round(frame_width * scale))
        h = max(1, round(frame_height * scale))
        thresholds = [
            {"le": end - 1, "src": source}
            for end, source in zip(itertools.accumulate(delays), sources)
        ]
        image_widgets.append(image(
            "", [(width - w) // 2, (height - h) // 2, w, h], id="oled.animation",
            bind="oled.animation_ms", need_bind="oled.animation_visible", src_thresholds=thresholds,
        ))
        # Runtime 19 can warm images through transparent widgets on the starting page.
        preload = [image(src, [0, 0, 1, 1], id=f"oled.preload.{i}", color="#00000000")
                   for i, src in enumerate(sources)]

    cycle_length = text_end + (2 * animation_ms if animation_ms else 5000)
    phase = add_derived(manifest, "oled.phase",
                        expr=f"{elapsed} < {backdrop_fade} ? -1 : "
                             f"({elapsed} - {backdrop_fade}) % {cycle_length}")
    started = add_derived(manifest, "oled.text_started", cmp="ge", a=phase, b=0)
    before_fade = add_derived(manifest, "oled.text_before_fade", cmp="lt", a=phase, b=fade_out)
    add_derived(manifest, message, all_nonzero=[started, before_fade])
    if animation_ms:
        add_derived(manifest, "oled.animation_visible", cmp="ge", a=phase, b=text_end)
        add_derived(manifest, "oled.animation_ms", expr=f"({phase} - {text_end}) % {animation_ms}")
    overlay = [
        box(canvas, BLACK, id="oled.backdrop",
            anim={"bind": active, "from": "fade", "ms": backdrop_fade, "box": canvas}),
        label(width // 2, y, "OLED Protection. Tap to resume.", 4, "#FFE2E2E2",
              align="center", id="oled.message",
              anim={"bind": message, "from": "fade", "ms": text_fade, "box": [0, y, width, 40]},
              **({"need_bind": "!oled.animation_visible"} if animation_ms else {})),
        *image_widgets,
        box(canvas, "#00000000", id="oled.tap", need_bind=active, input_block=True, on_tap=action),
    ]
    for i, page in enumerate(manifest["pages"]):
        widgets = [
            widget for widget in page["widgets"] if not widget.get("id", "").startswith("oled.")
        ]
        for widget in widgets:
            # Eden paints the Item drop-target highlights after the normal widget stack.
            if widget.get("highlight_color") or widget.get("highlight_src"):
                widget["hide_bind"] = active
        page["widgets"] = widgets + (preload if i == 0 else []) + overlay


def main() -> None:
    if len(sys.argv) != 2:
        fail("usage: guide_page.py <dualscreen dir>")
    root = Path(sys.argv[1])
    path = root / "manifest.json"
    manifest = json.loads(path.read_text(encoding="utf-8"))
    manifest["min_runtime"] = max(manifest.get("min_runtime", 0), GUIDE_MIN_RUNTIME)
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
    actions = manifest.setdefault("actions", {})
    actions.pop("page.guide", None)
    current_flag = "guide.current_only"
    current_view = f"@flag:{current_flag}"
    toggle_action = "guide.toggle_current"
    manifest.setdefault("flags", {}).setdefault(current_flag, 0)
    actions[toggle_action] = {"kind": "flag", "flag": current_flag}
    page_binds = [
        bind for bind in manifest.setdefault("page_binds", [])
        if not (bind.get("point") == "ui.page" and bind.get("equals") == GUIDE_PAGE_ID)
    ]
    # Keep the existing field and story-scene edges. Only their destinations change.
    for bind in page_binds:
        if bind.get("point") == "ui.pb.pg" and bind.get("equals") in {20, 70}:
            bind["when_equal"]["page"] = "guide"
    page_binds.append({
        "point": "ui.page",
        "equals": GUIDE_PAGE_ID,
        "when_equal": {"page": "guide", "transition": "fade", "duration_ms": 180},
        "ready_bind": "!ui.pb.lost",
    })
    manifest["page_binds"] = page_binds
    outputs = manifest.setdefault("module_outputs", [])
    for output in ("date.ready", "date.month", "date.day", "date.weekday", "date.phase",
                   "guide.arrow.tick"):
        if output not in outputs:
            outputs.append(output)
    date_key = add_derived(manifest, "guide.date.key", terms=[["date.month", 100], ["date.day", 1]])
    is_day = add_derived(manifest, "guide.is_day", cmp="lt", a="date.phase", b=5)
    is_night = add_derived(manifest, "guide.is_night", cmp="ge", a="date.phase", b=5)
    both_view = add_derived(manifest, "guide.show_both", cmp="eq", a=current_view, b=0)
    both_ready = add_derived(manifest, "guide.both_ready", all_nonzero=[both_view, "date.ready"])
    current_ready = add_derived(manifest, "guide.current_ready",
                                all_nonzero=[current_view, "date.ready"])
    current_key = add_derived(manifest, "guide.current.key", terms=[[date_key, 2], [is_night, 1]])
    arrow_cells = json.loads(SCROLL_ARROW_FRAMES.read_text(encoding="utf-8"))
    arrow_frame = add_derived(manifest, "guide.arrow.frame",
                              expr=f"guide.arrow.tick % {len(arrow_cells)}")
    arrow_w, arrow_h = SCROLL_ARROW_SIZE
    sprite_w, sprite_h = 2 * arrow_w, 2 * arrow_h
    composites = manifest.setdefault("composites", {})
    for name in tuple(composites):
        if name.startswith("guide.arrow."):
            del composites[name]
    # Each composite downsamples a 2x source cell to the displayed size. The native clock
    # still advances the original GIF timeline once per 40 ms.
    for cell in dict.fromkeys(arrow_cells):
        composites[f"guide.arrow.{cell}"] = {
            "w": arrow_w, "h": arrow_h,
            "layers": [{"src": f"file:{SCROLL_ARROW}", "rect": [0, 0, arrow_w, arrow_h],
                        "src_px": [0, cell * sprite_h, sprite_w, sprite_h]}],
        }
    arrow_sources = [f"composite:guide.arrow.{cell}" for cell in arrow_cells]

    # Split the old MAP slot into GUIDE and MAP.  This makes the new page reachable from every
    # live page without crowding or reordering the native eight-command camp-menu grid.
    def middle_nav() -> list[dict]:
        result = []
        for x, width, title, action, payload, gate in (
            (320, 140, "GUIDE", "ui.open", str(GUIDE_PAGE_ID), "date.ready"),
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
            # The hub's field-state BACK goes to the default page. Its battle and analysis
            # buttons keep using their own game-state gates and destinations.
            if (page.get("id") == "live" and 0 <= x < 320 and y >= BAR_Y and
                    widget.get("on_tap") == "ui.open" and str(widget.get("payload")) == "20"):
                widget["payload"] = str(GUIDE_PAGE_ID)
            kept.append(widget)
        page["widgets"] = kept + middle_nav()

    # A single date-keyed label keeps the month, separator and day together in the game font.
    dates, days, evenings = guide_text(schedule)
    guide = [
        image(rule_src, [0, 0, 1240, 10], color=RED),
        image(banner_src, [0, 24, 760, 92], color=RED),
        label(36, 53, "GUIDE", 7),
        label(1208, 41, "PERFECT SCHEDULE", 5, RED, align="right"),
        label(1208, 78, bind_text="guide.date", scale=6, align="right", need_bind="date.ready"),
        label(40, 146, scale=7, text_bind=date_key, text_map=dates, need_bind="date.ready"),
        box([618, 215, 4, 674], "#FF574C53", need_bind=both_view),
    ]
    for caption, visible, fill in (("CURRENT TIME ONLY", both_view, "#FFC81724"),
                                   ("SHOW BOTH", current_view, GREY)):
        guide.append({
            "type": "button", "rect": [820, 132, 388, 64], "text": caption,
            "text_scale": 5, "align": "center", "color": INK, "bg": fill,
            "border": 2, "on_tap": toggle_action, "need_bind": visible,
        })

    scrolls = []
    inset = 24

    def objectives(x: int, width: int, scroll_id: str, key: str,
                   entries: dict[int, str], visible: str, *, scale: int, line_gap: int) -> list[dict]:
        # Use the renderer's measured text height so short lists stay still. Only the list is
        # clipped and moved by a swipe, with the header above it and no scrollbar or track.
        scrolls.append({
            "id": scroll_id,
            "rect": [x + 2, 291, width - 4, 596],
            "pad": 24,
            "show_bind": visible,
            "reset_bind": key,
        })
        # Leave room beside the wrapped text, inside the swipe area, for the fixed arrow.
        arrow_slot = 32
        arrow_x = x + width - inset - arrow_slot
        text_width = arrow_x - (x + inset) - 8
        offset, limit = f"@scroll:{scroll_id}", f"@scroll_max:{scroll_id}"
        direction = add_derived(manifest, f"{scroll_id}.scroll_arrow",
                                expr=f"{limit} <= 0 ? 0 : ({offset} < {limit} ? 1 : 2)")
        arrow_rect = [arrow_x + (arrow_slot - arrow_w) // 2, 849 - arrow_h // 2, arrow_w, arrow_h]
        animation = {"bind": arrow_frame, "src_names": arrow_sources, "need_bind": visible,
                     "hide_bind": direction}
        return [
            label(x + inset, 323, scale=scale, width=text_width, height=0, wrap_width=text_width,
                  line_gap=line_gap, repeat=1, auto_w=True, scroll=scroll_id,
                  outline="#30FFFFFF", outline_px=1,
                  text_bind=key, text_map=entries, need_bind=visible),
            image(arrow_sources[0], arrow_rect, **animation, keep_min=1, keep_max=1),
            image(arrow_sources[0], arrow_rect, **animation, keep_min=2, keep_max=2,
                  flip_x=True, flip_y=True),
        ]

    panel_width = 566
    for x, title, phase, entries, header, accent in (
        (32, "DAY", is_day, days, "#FF443124", "#FFFFCB78"),
        (642, "EVENING", is_night, evenings, "#FF293651", "#FFB8CAFF"),
    ):
        guide += [
            box([x, 215, panel_width, 674], BLACK, header, need_bind=both_view),
            box([x, 215, panel_width, 76], header, need_bind=both_view),
            box([x, 215, panel_width, 4], accent, need_bind=both_view),
            label(x + inset, 238, title, 7, accent, need_bind=both_view),
            label(x + panel_width - inset, 245, "CURRENT", 4, accent, align="right",
                  need_bind=both_ready, hide_bind=phase, keep_min=1),
            *objectives(x, panel_width, f"guide.{title.lower()}", date_key, entries, both_ready,
                        scale=5, line_gap=13),
        ]

    # The combined key changes on a date change or a Day/Evening transition. Both the selected
    # text and the scroll reset use it, so the new list appears at the top automatically.
    current_entries = {2 * key: text for key, text in days.items()}
    current_entries.update({2 * key + 1: text for key, text in evenings.items()})
    guide += [
        box([32, 215, 1176, 674], BLACK, GREY, need_bind=current_view),
        box([32, 215, 1176, 4], RED, need_bind=current_view),
        label(32 + inset, 238, scale=7, text_bind=is_night, text_map={0: "DAY", 1: "EVENING"},
              need_bind=current_ready),
        *objectives(32, 1176, "guide.current", current_key, current_entries, current_ready,
                    scale=6, line_gap=14),
    ]
    guide += [
        image(rule_src, [32, 900, 1176, 3], color=RED),
        label(40, 922, "Route adapted from Alyookid's Steam guide.", 4, DIM),
        label(1200, 922, "Route coverage: 4/9 - 2/3", 4, DIM, align="right"),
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
    # Queue the small frames together so the first loop is not waiting for each crop on demand.
    guide += [image(src, [0, 0, 1, 1], color="#00000000") for src in dict.fromkeys(arrow_sources)]
    pages.append({"id": "guide", "title": "GUIDE", "scrolls": scrolls, "widgets": guide})
    manifest["pages"] = pages
    set_page_backgrounds(manifest)
    add_guide_session_routes(manifest)
    add_oled_protection(manifest, root)
    arrow_source = PACKAGE / "dualscreen" / SCROLL_ARROW
    arrow_target = root / SCROLL_ARROW
    if arrow_target.resolve() != arrow_source:
        shutil.copyfile(arrow_source, arrow_target)
    path.write_text(json.dumps(manifest, ensure_ascii=False, separators=(",", ":")) + "\n",
                    encoding="utf-8")
    print(f"guide: {len(schedule)} route dates, {len(guide)} widgets")


if __name__ == "__main__":
    main()
