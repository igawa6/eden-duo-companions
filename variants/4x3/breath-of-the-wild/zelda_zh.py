"""Simplified Chinese interface text and paged font for the two Zelda companions."""

import struct
from io import BytesIO
from pathlib import Path


PAGE_HEIGHT = 512
FONT_PATH = "dualscreen/zh-font"

COMMON = {
    "Back": "返回", "Map": "地图", "Close": "关闭", "All": "全部",
    "ON": "开启", "OFF": "关闭", "Loading": "载入中",
}

BOTW = COMMON | {
    "Active quest": "当前任务", "All chests found": "已找到全部宝箱",
    "Area unavailable": "区域未识别", "Available": "可制作", "Bow": "弓",
    "Breaking!": "即将损坏", "Buffs": "效果", "Champions": "英杰能力",
    "Chests remain": "仍有宝箱", "Chests unknown": "宝箱状态未知",
    "Choose a symbol, then tap the map": "选择标记，再点按地图",
    "Choose your adventure on the main screen": "请在主屏继续操作",
    "Clear": "清除", "Complete": "已完成", "Completed": "已完成",
    "Delete pin": "删除标记", "Done": "已完成", "Eat": "食用",
    "Elixirs": "药剂", "Equip": "装备", "Equip Rune": "装备符文",
    "Fixed tier": "固定等级", "Focus": "定位", "Food": "料理",
    "Hands full · Put away first": "手中已满，请先收起",
    "Hold ingredients": "手持材料", "Horse": "马匹", "Hyrule": "海拉鲁",
    "Ingredient options": "可用材料", "Ingredients · owned / needed": "材料 · 持有／所需",
    "Inventory": "袋子", "Koroks found": "已找到的克洛格",
    "Koroks not found": "未找到的克洛格", "Last death": "上次倒下",
    "Layers": "图层", "Long press to hold item": "长按可手持物品", "Main": "主线",
    "Map pins": "地图标记", "Map unavailable in this area": "此区域无地图",
    "Meals": "料理", "Minimap unavailable": "小地图暂不可用",
    "Missing": "缺少", "Nearest shrine": "最近的神庙", "Need": "所需",
    "No active quest": "暂无追踪任务", "No buffs": "暂无效果",
    "No food that restores hearts": "没有可恢复心数的料理",
    "No items available": "没有可用物品", "No items in this category": "本分类暂无物品",
    "No matching recipes": "没有匹配的食谱", "No owned gear helps": "没有适用的装备",
    "No quests in this view": "本分类暂无任务", "Now loading...": "正在载入…",
    "Pins": "标记", "Pins / stamps": "标记／印章", "Pouch": "袋子",
    "Put away": "收起", "Quest": "任务", "Quest data unavailable": "任务数据暂不可用",
    "Recipes": "食谱", "Release to equip": "松开即可装备", "Remaining": "待完成",
    "Remove": "移除", "Requires Breath of the Wild version 1.6.0 or 1.9.0": "需要游戏 1.6.0 或 1.9.0",
    "Rune": "符文", "Runes": "符文", "Set destination": "设为目的地",
    "Set secondary": "设为备用", "Settlements": "聚落", "Sheikah Runes": "希卡符文",
    "Sheikah Slate open on the main screen": "主屏已打开希卡之石",
    "Shield": "盾", "Shopping": "材料清单", "Show on map": "在地图上显示",
    "Shrine": "神庙", "Shrines": "神庙", "Side": "支线", "Stamps": "印章",
    "Tap an item to inspect": "点按物品查看详情", "Tap it again to stop placing": "再次点按可停止放置",
    "Targets": "目标", "The Sheikah Slate awaits.": "希卡之石正在等待",
    "The Sheikah Slate cannot connect": "无法连接希卡之石",
    "The Sheikah Slate is waking...": "希卡之石正在启动…",
    "Towers": "塔", "Trackers": "收集追踪", "Unequip": "卸下", "Weapon": "武器",
    "Your adventure continues on the main screen.": "请在主屏继续冒险",
    "Pinch to zoom · Drag to pan": "双指缩放 · 拖动平移",
    "Pinch to zoom · drag to pan": "双指缩放 · 拖动平移",
    "Main quest": "主线任务", "Side quest": "支线任务",
}

TOTK = COMMON | {
    "MODULE INFO": "伴侣诊断", "build_ok": "版本识别", "manager": "数据管理器",
    "int flags": "整数标记", "tables plausible": "数据表检查", "player actor": "林克状态",
    "pouch partition": "背包数据", "hearts flags": "心数数据", "position": "坐标",
    "rupees": "卢比", "stamina wheels": "精力槽", "batteries": "电池", "hearts": "心数",
    "Requires game version 1.4.3": "需要游戏 1.4.3",
    "This game version is not supported by the companion.": "当前游戏版本与伴侣包不兼容。",
    "1 = yes, 0 = no. Read-only companion for TotK 1.4.3. Pictures, font and item text come from the art pack you build from your own game with tools/totk/make_art.py (read from the user: folder, art/). Offsets and flag names: TotK Native (MIT, see NOTICE-TotKNative.txt).":
        "1 表示识别成功，0 表示未识别。伴侣包适用于游戏 1.4.3，仅读取游戏数据。地图和物品素材从本机素材包加载。",
}

TOTK_LABELS = {
    "ui.status": "状态", "ui.map": "地图", "ui.items": "背包", "ui.info": "信息",
    "ui.auto": "自动", "ui.sky": "天空", "ui.ground": "地面", "ui.depths": "地底",
    "ui.recenter": "归位", "ui.waiting": "正在读取游戏数据…",
    "ui.nopos": "当前位置暂不可用",
}


def apply_font(manifest):
    manifest.update(font="file:zh-font/metrics.mfnt",
                    font_atlas="file:zh-font/page-{p}.png", font_page_h=PAGE_HEIGHT)


def localize(manifest, translations, labels=None):
    apply_font(manifest)
    for page in manifest["pages"]:
        for widget in page["widgets"]:
            if widget.get("text") in translations:
                widget["text"] = translations[widget["text"]]
                widget.pop("italic", None)
                widget.pop("slant_deg", None)
            if labels and widget.get("bind_text") in labels:
                widget["text"] = labels[widget.pop("bind_text")]
            if isinstance(widget.get("text_map"), dict):
                widget["text_map"] = {
                    key: translations.get(value, value) if isinstance(value, str) else value
                    for key, value in widget["text_map"].items()
                }


def enlarge_botw_text(manifest):
    """Use upright, larger Chinese on the 4-inch display within each existing text area."""
    prominent = {
        "botw.ready.left.page", "botw.ready.quest.name", "botw.ready.sensor.text",
        "botw.ready.area", "botw.ready.marker.name_key", "botw.inventory.title",
        "botw.inventory.selected.pause.description", "botw.inventory.selected.pause.name",
        "botw.quest.selected.name", "botw.quest.selected.description_clean",
    }
    measured = {
        "botw.inventory.selected.pause.effect", "botw.inventory.selected.modifier_text",
        "botw.quick.selected.modifier_message", "botw.quick.selected.modifier_text",
        "botw.inventory.selected.recovery.label", "botw.inventory.selected.recovery.extra_text",
        "botw.recipes.selected.description_clean", "botw.quick.selected.description_clean",
    }

    def has_chinese(text):
        return isinstance(text, str) and any("\u3400" <= char <= "\u9fff" for char in text)

    for page in manifest["pages"]:
        for widget in page["widgets"]:
            if widget["type"] == "map" and page["id"] in {"map", "tracker_map"}:
                widget["label_style"]["text_scale"] = 4
            if widget["type"] != "label" or widget.get("text_role") == "numeral_readout":
                continue
            binding = widget.get("bind_text") or widget.get("text_bind", "")
            dynamic = binding.startswith("botw.") and not binding.endswith((
                ".time", ".timer", ".clock.text", ".rupees.text", ".distance", ".distance_text",
                ".stock", ".power", ".heal_text", ".count_text", ".display",
            ))
            variants = widget.get("text_map", {}).values()
            localized = has_chinese(widget.get("text")) or any(
                has_chinese(value) or isinstance(value, str) and value.startswith("msbt:")
                for value in variants
            )
            if not (localized or dynamic):
                continue
            widget.pop("italic", None)
            widget.pop("slant_deg", None)
            if binding in measured:
                continue
            if page["id"] == "inventory" and widget.get("text") == "食谱":
                widget["rect"][1] = 839
                widget["text_center_h"] = 100
            if widget.get("text_center_h", 0) >= 75 and widget.get("max_lines") == 1:
                minimum = 7
            elif binding in prominent or widget.get("id") in {"i14_rune_empty_label", "full_map_1"}:
                minimum = 6
            else:
                minimum = 5
            height = widget.get("text_center_h", 0)
            lines = max(1, widget.get("max_lines", 1))
            if height:
                minimum = min(minimum, (height - 2 * (lines - 1)) // (5 * lines))
            scale = widget["text_scale"] = max(widget["text_scale"], minimum)
            if height and lines > 1:
                gap = (height - 5 * scale * lines) // (lines - 1)
                widget["line_gap"] = min(widget.get("line_gap", 3 * scale), max(0, gap))
            if binding in {"botw.ready.quest.name", "botw.inventory.selected.pause.name",
                           "botw.quest.selected.name"}:
                widget["fit_text"] = False  # These titles have room to wrap at the larger size.


def font_assets(font_file, *, compact=False, extra_points=()):
    """Build a Unicode MFNT and lazily loaded PNG pages from Noto Sans SC."""
    from PIL import Image, ImageDraw, ImageFont
    from fontTools.ttLib import TTFont

    face = ImageFont.truetype(str(font_file), 28, layout_engine=ImageFont.Layout.BASIC)
    source = TTFont(font_file, lazy=True)
    supported = source.getBestCmap()
    if "fvar" in source and [axis.axisTag for axis in source["fvar"].axes] == ["wght"]:
        face.set_variation_by_axes([600])
    source.close()
    points = set(range(0x20, 0x180)) | set(range(0x2000, 0x2070))
    points |= set(range(0x2190, 0x2200)) | set(range(0x3000, 0x3030))
    points |= set(range(0x3400, 0xA000)) | set(range(0xFF00, 0xFFF0))
    points.update(extra_points)
    points.intersection_update(supported)
    ui_ink = set(range(0x20, 0x180))
    for string in (*BOTW.values(), *TOTK.values(), *TOTK_LABELS.values()):
        ui_ink.update(map(ord, string))
    # Keep common text together so a full item description fits in the font cache.
    # The compact atlas has room for both GB 2312 levels in the first 16 pages.
    frequent = bytes(range(0xB0, 0xF8 if compact else 0xD8))
    frequent_order = {
        ord(letter): index for index, letter in enumerate(
            b"".join(bytes((lead, trail)) for lead in frequent for trail in range(0xA1, 0xFF))
            .decode("gb2312", errors="ignore"))
    }
    ordered = sorted(points, key=lambda cp: (0, cp) if cp in ui_ink
                     else (1, frequent_order[cp]) if cp in frequent_order else (2, cp))
    ascent = face.getmetrics()[0]
    cell, cols, pad = (34, 30, 1) if compact else (44, 28, 2)
    rows = PAGE_HEIGHT // cell
    capacity = cols * rows
    assets = {f"{FONT_PATH}/OFL.txt": Path(__file__).with_name("noto-sans-sc-OFL.txt").read_bytes()}
    records = bytearray((max(points) - 0x20 + 2) * 14)
    for start in range(0, len(ordered), capacity):
        page = start // capacity
        alpha = Image.new("L", (cols * cell, PAGE_HEIGHT))
        draw = ImageDraw.Draw(alpha)
        for i, cp in enumerate(ordered[start:start + capacity]):
            char = chr(cp)
            left, top, right, bottom = face.getbbox(char, anchor="ls")
            advance = max(1, round(face.getlength(char)))
            w, h = (0, 0) if char.isspace() else (right - left, bottom - top)
            x, y = (i % cols) * cell + pad, (i // cols) * cell + pad
            if w and h:
                if max(w, h) > cell - 2 * pad:
                    raise ValueError(f"Font glyph larger than its cell: U+{cp:04X}")
                draw.text((x - left, y - top), char, font=face, anchor="ls", fill=255)
            struct.pack_into("<HHHHhhH", records, (cp - 0x20 + 1) * 14,
                             x, y + page * PAGE_HEIGHT, w, h, left, -top, advance)
        rgba = Image.new("RGBA", alpha.size, "white")
        rgba.putalpha(alpha)
        buffer = BytesIO()
        rgba.save(buffer, "PNG", optimize=True)
        assets[f"{FONT_PATH}/page-{page}.png"] = buffer.getvalue()
    header = bytearray(0x60)
    header[:4] = b"MFNT"
    struct.pack_into("<II", header, 0x1c, ascent, len(records) // 14)
    struct.pack_into("<I", header, 0x28, len(header))
    assets[f"{FONT_PATH}/metrics.mfnt"] = bytes(header + records)
    return assets
