#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build a companion's own captions, one message file per game language.

    tools/companion_text.py [--check] tools/<game>/companion_text.json

The JSON holds "package" (a directory in packages/), "languages" ({"es": ["USes", "EUes"]}: which
translation each {LANG} of the manifest's "msbt_lang" uses, English when not listed) and
"captions" ({"<caption>": {"en": "...", "es": "..."}}). The manifest reads a caption as
"msbt:ui#<caption>", with "ui": "file:assets/text/{LANG}.msbt". Every {LANG} gets a file, because
the runtime drops a whole language when one of its files is missing.
--check only verifies that the files and the manifest are up to date.

A page generator calls localize(manifest, "<game>") last: it moves every caption of
tools/<game>/companion_text.json found in the pages into those files.
"""
import json
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/botw"))
from build_text import msbt  # noqa: E402


# The languages with their own captions; the rest of the console's languages read the fallback.
LANGUAGES = {"AmericanEnglish": ["US", "USen"], "LatinAmericanSpanish": ["US", "USes"],
             "Spanish": ["EU", "EUes"]}


def localize(manifest, game, fit=False):
    """Point the captions in the pages at the message files (in place). A button cannot read one, so
    its caption becomes a label on it; fit shrinks that label to the button if a translation needs it."""
    spec = json.loads((ROOT / "tools" / game / "companion_text.json").read_text("utf-8"))
    ref = {v["en"]: "msbt:ui#" + k for k, v in spec["captions"].items()}
    tables = manifest.get("tables", {})
    named = {t for t, names in tables.items() if any(names) and all(n in ref for n in names if n)}
    for page in manifest["pages"]:
        widgets = []
        for w in page["widgets"]:
            widgets.append(w)
            if w.get("table") in named:
                names = tables[w.pop("table")]
                w.update(type="label", text_bind=w.pop("bind"),
                         text_map={str(i): ref[n] for i, n in enumerate(names) if n})
            elif w.get("text") in ref and w["type"] == "label":
                w["text_src"] = ref[w.pop("text")]
            elif w.get("text") in ref and w["type"] == "button":
                scale = w["text_scale"]
                keep = ("text_scale", "color", "need_bind", "hide_bind", "hide_eq", "keep_min", "keep_max")
                on = {"type": "label", "text_src": ref[w["text"]], "align": "center"}
                on.update({k: w[k] for k in keep if k in w})
                for k in ("rect", "rect_alt"):
                    if k in w:
                        x, y, rw, rh = w[k]
                        on[k] = [x + rw // 2, y + (rh - scale * 5) // 2, 0, 0]
                if fit:
                    on.update(wrap_width=w["rect"][2] - 30, max_lines=1, fit_text=True, text_min_scale=3)
                w["text"] = ""
                widgets.append(on)
        page["widgets"] = widgets
    for t in named:
        del tables[t]
    if tables == {}:
        manifest.pop("tables", None)
    manifest["msbt"] = {"ui": "file:assets/text/{LANG}.msbt"}
    manifest["msbt_lang"] = LANGUAGES
    manifest["msbt_lang_fallback"] = ["US", "USen"]
    return manifest


def main():
    check = "--check" in sys.argv[1:]
    spec = json.loads(pathlib.Path([a for a in sys.argv[1:] if a != "--check"][0]).read_text("utf-8"))
    captions = spec["captions"]
    package = ROOT / "packages" / spec["package"] / "dualscreen"
    manifest = (package / "manifest.json").read_text("utf-8")
    used = set(re.findall(r'"msbt:ui#([a-z0-9_]+)"', manifest))
    language = {lang: name for name, langs in spec["languages"].items() for lang in langs}
    errors = [f"caption not in the captions file: {k}" for k in sorted(used - captions.keys())]
    errors += [f"caption not used by the manifest: {k}" for k in sorted(captions.keys() - used)]
    errors += [f"{n}: no text for {k}" for k, v in captions.items()
               for n in ["en", *spec["languages"]] if n not in v]
    folders = sorted({pair[1] for pair in json.loads(manifest)["msbt_lang"].values()})
    errors += [f"{lang} is not in msbt_lang" for lang in sorted(language.keys() - set(folders))]
    for lang in folders if not errors else []:
        path = package / "assets/text" / f"{lang}.msbt"
        data = msbt({k: v[language.get(lang, "en")] for k, v in captions.items()})
        if not check:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
        elif not path.exists() or path.read_bytes() != data:
            errors.append(f"out of date: {path.relative_to(ROOT)}")
    print("\n".join(errors) or f"{spec['package']}: {len(captions)} captions, {len(folders)} languages")
    return bool(errors)


if __name__ == "__main__":
    sys.exit(main())
