"""Alternate canvas geometry shared by both editions."""


def add_wide_layout(manifest):
    """Keep the 8:7 source layout, adding 200 horizontal pixels on 4:3 panes."""
    extra = 200
    manifest["canvas_alt"] = {"w": 1440, "h": 1080, "when": "wide"}
    for page in manifest["pages"]:
        name = page["id"]
        widgets = page["widgets"]
        for widget in widgets:
            x, y, width, height = widget["rect"]
            if x == 0 and width == 1240 and widget["type"] == "rect":
                widget["rect_alt"] = [x, y, width + extra, height]

        # The ribbon is assembled from horizontal slices, labels and one tap rectangle
        # per tab. Each tab can grow through its middle slice without scaling its corners.
        nav_start = next((i for i, w in enumerate(widgets) if w["rect"][:3] == [0, 952, 1240]),
                         len(widgets))
        if nav_start < len(widgets):
            nav = nav_start
            for column, action in enumerate(("fview0", "fview4", "fview5", "fview1", "fview3")):
                end = next(i for i in range(nav, len(widgets)) if widgets[i].get("on_tap") == action)
                for widget in widgets[nav:end + 1]:
                    if "rect_alt" in widget:
                        continue
                    x, y, width, height = widget["rect"]
                    shift, growth = column * 40, 0
                    if widget.get("on_tap") == action:
                        growth = 40
                    elif "src_rect" in widget:
                        left, _, right, _ = widget["src_rect"]
                        if left != 0 and right == 1:
                            shift += 40
                        elif left != 0:
                            growth = 40
                    else:
                        shift += 20
                    widget["rect_alt"] = [x + shift, y, width + growth, height]
                nav = end + 1

        if name == "poketch":
            # The frame, LCD, all 40×30 taps and the fullscreen key are one unit.
            start = next(i for i, w in enumerate(widgets)
                         if w.get("src", "").endswith("/pkc_img_poketch_01_01"))
            end = next(i for i in range(start, nav_start) if widgets[i].get("on_tap") == "pkt_full1")
            centered = widgets[start:end + 1]
            centered_scrolls = {"sonar"}
        elif name == "poketch_full":
            end = next(i for i, w in enumerate(widgets) if w.get("on_tap") == "pkt_full0")
            centered = widgets[1:end + 1]
            centered_scrolls = {"sonarx"}
        elif name == "pokedex":
            centered = widgets[:nav_start]
            centered_scrolls = {s["id"] for s in page.get("scrolls", [])}
        else:
            continue

        # Preserve the original ratios for the LCD and the repeat pitch for each list.
        for obj in [*centered, *(s for s in page.get("scrolls", []) if s["id"] in centered_scrolls)]:
            if "rect_alt" not in obj:
                x, y, width, height = obj["rect"]
                obj["rect_alt"] = [x + extra // 2, y, width, height]
