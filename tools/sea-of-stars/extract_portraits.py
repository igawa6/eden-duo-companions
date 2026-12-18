"""Collect character portraits from the user's extracted Switch assets."""
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parent
PORTRAITS = {
    "valere": "valere", "zale": "zale", "garl": "garl", "serai": "Serai",
    "reshan": "Reshan", "bst": "Bst", "moraine": "MasterMoraine", "artificer": "Artificer",
    "valere-kid": "valere-kid", "zale-kid": "zale-kid", "garl-kid": "garl-kid",
}
OPTIONAL = {"valere-circus": "valereDLCThroes", "zale-circus": "zaleDLCThroes"}


def extract():
    import UnityPy
    from make_charts import BASE, PATCH, catalog
    directory = ROOT / "portraits"
    directory.mkdir(exist_ok=True)
    for source, files in ((BASE, PORTRAITS), (PATCH, OPTIONAL)):
        paths = catalog(source)
        specs = {}
        for key, name in files.items():
            basename = f"dialog-portrait-{name}.png".lower()
            match = next(((p, b) for p, b in paths.items()
                          if p.rsplit("/", 1)[-1].lower() == basename), None)
            if match:
                specs[key] = match
        for bundle in set(b for _, b in specs.values()):
            try:
                env = UnityPy.load(str(source / "Switch" / bundle))
            except (OSError, ValueError):
                if source == PATCH:
                    continue
                raise
            sprites = {path: ref for path, ref in env.container.items()
                       if path in {p for p, b in specs.values() if b == bundle}
                       and ref.deref().type.name == "Sprite"}
            for key, (path, ref_bundle) in specs.items():
                if bundle != ref_bundle or path not in sprites:
                    continue
                try:
                    original = sprites[path].deref().read().image.convert("RGBA")
                except (OSError, ValueError, TypeError):
                    if source == PATCH:
                        continue
                    raise
                if not original.getbbox() or original.getextrema()[0] == (204, 204):
                    continue
                left, top, right, bottom = original.getbbox()
                image = original.crop((left, top, right, bottom))
                image.thumbnail((120, 120), Image.Resampling.NEAREST)
                square = Image.new("RGBA", (120, 120))
                square.alpha_composite(image, ((120 - image.width) // 2, (120 - image.height) // 2))
                square.save(directory / (key + ".png"), optimize=True)
    missing = [key for key in PORTRAITS if not (directory / (key + ".png")).is_file()]
    if missing:
        raise ValueError(f"Missing base portraits: {missing}")


if __name__ == "__main__":
    extract()
