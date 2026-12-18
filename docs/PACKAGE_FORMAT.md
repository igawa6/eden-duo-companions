# Package format

A package contains `package.json`, `dualscreen/manifest.json`, an optional per-build data file,
optional package files, and an optional native module. This reference is derived from the parser
code. Parse functions are named so you can read the exact behaviour, and every example is copied
from a real package.

Parser locations (all in the [Eden Duo](https://github.com/igawa6/eden-duo) repository, under
`src/core/mods/` unless noted):

- `mod_manifest.cpp`: `ParseManifestJson`, `ParseGate`, `ParseColor`, `ParseNumber`,
  `ParseValueType`, `ParseWidgetType`, `ParsePoints`, `ParseDerived`, `ParseScrollRegion`,
  `ParseWidgetAnim`, `ParseMapWidgetExtras`, `ParseMapAreasJson`, `ParseHaptics`, `ParseNav`,
  `ParseImageStyleKeys`, `ParseChartSpec`, `ParsePageBindTarget`, `PackageMinRuntime`,
  `ModRuntime::Discover`
- `mod_settings.cpp`: `ParseSettings`, `ApplySettings` (the built-in `@settings` page)
- `mod_expr.cpp`: `CompileExpr` (derived `expr`); `mod_nav.cpp`: `Nav::ParseChord`
- `mod_sources.cpp`, `mod_romfs_sources.cpp`, `mod_user_source.cpp`, `mod_sysfont_source.cpp`:
  asset sources (`base:`, `aoc:`, `user:`, `sysfont:`)
- `mod_nx_runtime.cpp`: `NxAssets::ParseManifestExtras`, `ParseMsbtConfig`
- `mod_guest_bridge.cpp`: `ResolveCallArg`
- `mod_module.cpp`: `GameModule::Load`
- `mod_load_plan.cpp`: `DiscoverModLoadPlan`, `ParseWrites`
- `mod_input_tokens.h`: `InputTokens::ParseChord`, `ParseStick` (action `button` / `button_neg`
  chords and stick vectors, runtime 20)
- `mod_host_values.h`/`.cpp`: `@device.*` / `@perf.*` values (runtime 21), `@screen.*` pane
  geometry (runtime 25)
- `mod_view_default.h`: pan/zoom bound views and `pan_bounds` (`ClampPanAxis`, runtime 21)
- `mod_redraw.cpp`: `SelectCanvasAspect`, `ModRuntime::SelectCanvas` / `ApplyCanvasVariant`
  (`canvas_alt`, runtime 25; `canvas_wide` and `@screen.canvas_alt`, runtime 26)
- `mod_actions.cpp`: `ParseButton` (adds `L3` / `R3` / `StickL` / `StickR`, runtime 25)
- Android (`src/android/.../utils/DualScreenPackageInstaller.kt`):
  `DualScreenPackageInstaller.validateExtractedPackage`

## 1. Layout

```
<TITLEID>.dsmod.zip
├── package.json                      archive identity (installer, builder, min_runtime)
└── dualscreen/                       asset root; file: paths are relative to this
    ├── manifest.json                 pages, widgets, actions, derived values, ...
    ├── <BUILD16>.json                per-build data: points, symbols, spies, patches
    ├── ...                           optional package files
    └── modules/<platform>/<TITLEID>.so
```

- **Per-build data file.** `Discover` takes the running build ID in upper-case hex, trims
  trailing zeros (never below 16 characters), and keeps the first 16 characters. It then tries
  these files in order and uses the first that parses:
  1. `<BUILD16>.json`
  2. the lower-case form
  3. `data.json`
- **Android ZIP limits.** The installer enforces:
  - the file name `<TITLEID>.dsmod.zip` or `<TITLEID>-<Name>-<X.Y.Z>.dsmod.zip` (upper-case title
    ID matching the game; `Name` is 1–64 characters of `[A-Za-z0-9_]`, and the version must equal
    `package.json`'s);
  - only `package.json` and `dualscreen/…` at the top level;
  - nothing under `dualscreen/modules/` except `<platform>/<TITLEID>.so`;
  - at most 512 MiB compressed, 1 GiB expanded, 512 MiB per entry and 10 000 entries;
  - at most 4 MiB each for `package.json` and `manifest.json`; from runtime 27, up to 8 MiB when
    the package declares `min_runtime` 27 or higher (§6). Data files are not checked here; the
    runtime checks them when it loads the package;
  - zip-slip, `..` and duplicate-entry checks.

## 2. `package.json`

The core runtime reads **only** `min_runtime` from this file (`PackageMinRuntime`). Everything
else is checked by the Android installer and by this repository's
`tools/build_dualscreen_package.py`.

| Key | Type | Rule |
|---|---|---|
| `format` | int | Must be `1` |
| `type` | string | Must be `"dual-screen-mod"` |
| `title_id` | string | 16 upper-case hex characters; must equal the game |
| `name` | string | Not blank; at most 256 characters |
| `version` | string | `MAJOR.MINOR.PATCH[-+suffix]` |
| `requires_module` | bool | Informational here; the value that counts is the one in `manifest.json` |
| `module` | object | Must **deep-equal** `manifest.json`'s `module` (see §3.2) |
| `min_runtime` | int or digit string | Oldest runtime this package works with |

A declarative-only package (Link's Awakening):

```json
{"format":1,"type":"dual-screen-mod","title_id":"01006BB00C6F0000",
 "name":"Link's Awakening dual screen","version":"0.10.12"}
```

A package with a native module (Persona 5 Royal; hash shortened here):

```json
"requires_module": true,
"module": {"abi": 1,
  "build_ids": ["D4B150B29A931CD381E2A30318FC299F2B0EE36D000000000000000000000000"],
  "libraries": {"linux-x86_64": {"path": "modules/linux-x86_64/01005CA01580E000.so",
                                  "sha256": "4bc5d69e…7b57"}, "android-arm64-v8a": {…}}},
"min_runtime": 11
```

The asset-free Metroid Dread package declares `"min_runtime": 12` in its manifest, because its
map data comes from the module's data extension (§3.12). The Mario Kart 8 Deluxe package declares
`"min_runtime": 13`, because its theme and row-format toggles are press-and-hold gestures (§3.5).
The Super Mario Bros. Wonder package declares `"min_runtime": 15`; its HUD numbers use the
outlined, rising text keys that runtime 15 shipped (§3.14). See §6 for which runtime added which key.

## 3. `manifest.json`: top level

**The Since column** in the tables below gives the runtime version that added a key. A blank
cell means runtime 13 or earlier. A package that uses a key from runtime N should declare
`"min_runtime": N` (§6).

### 3.1 Scalars (`ParseManifestJson`)

| Key | Type | Default | Since | Notes |
|---|---|---|---|---|
| `format` | uint | 1 | | Anything else: the package is skipped |
| `name` | string | `"dual screen mod"` | | Also names the persisted-flags file (§3.18) |
| `title_id` | string | — | | Optional for a declarative package; **required** with `module` |
| `min_runtime` | uint / digit string | — | 11 | See §6 and [ARCHITECTURE.md §4](ARCHITECTURE.md#4-runtime-version-and-min_runtime) |
| `canvas_w`, `canvas_h` | uint | 0 (panel size) | | Logical canvas; stretched to the panel |
| `canvas_alt` | object | — | 25 | `{"w", "h", "when": "portrait" (default) \| "narrow"}`: a second canvas size the runtime switches to when it fits the companion pane better than `canvas_w`/`canvas_h` (`SelectCanvasAspect`). "portrait" switches only in a pane taller than wide; "narrow" also switches in a pane narrower, in aspect, than the default canvas while still wider than tall (a Simulated side-by-side column). Debounced ~150 ms. Absent, or a malformed object (missing/zero `w`/`h`), means no alternate canvas — behaviour is unaffected. See §3.5 / §3.6 `rect_alt` |
| `canvas_wide` | object | — | 26 | `{"w", "h"}`: an alternate canvas for panes wider than the default, sharing the one alternate slot and the same `rect_alt` / `wrap_width_alt` keys as `canvas_alt`. Chosen only when the pane is strictly wider than `canvas_w`/`canvas_h` **and** its aspect is above the geometric mean of the default and alternate aspects (`pw²·dh·ah > ph²·dw·aw`; ties keep the default). For a 1240x1080 default and a 1440x1080 alternate the threshold is about 1.237:1, so 5:4, 4:3, 16:10 and 16:9 panes get it, while 8:7, square and portrait panes never do. Debounced like `canvas_alt`. Ignored (logged) when `w`/`h` or `canvas_w`/`canvas_h` are zero, or when the alternate is not wider in aspect than the default; if both `canvas_alt` and `canvas_wide` are given, `canvas_alt` wins when it parses into a usable alternate, otherwise `canvas_wide` is used. Runtime 25 and older ignore the key, so a package keeps its `min_runtime` and older hosts show the default canvas. On Android in Automatic mode the companion pane is fixed to 8:7, so the wide canvas shows on real 4:3 screens and Custom panes. Runtime 26 also accepts `canvas_alt` with `"when": "wide"` as an alias with the same checks, but runtime 25 reads that as portrait: use `canvas_wide` |
| `background` | colour | — | | |
| `poll_hz` | uint | 60 | | Legacy; the tick is fixed at 60 Hz |
| `anim_hz` | number | 60 | | 1–240. At ≥60, animations publish every tick |
| `font`, `font_atlas` | image source | "" | | Long spellings `font_metrics_src`, `font_atlas_src` are used only if the short key is empty |
| `font_page_h` | uint px | 0 | 17 | Paged font atlas: with `{p}` in `font_atlas`, the atlas is split into pages of this many rows (≤65535). See §3.14 |
| `debug_page` | bool | false | | Adds a built-in `__debug` page |
| `flags` | object | — | | Initial runtime flags (bool or number). `gpu_composite: true` enables the quad compositor |
| `persist_flags` | string array | — | 15 | Runtime flags saved on change and restored at load (§3.18) |
| `settings` | array | — | 17 | Rows of the built-in `@settings` page (§3.18) |
| `tables` | object | — | | name → string array, used by value widgets' `table` |
| `sprite_map` | object | — | | key → image source, used by `src_bind` |
| `preload` | string array | — | 22 | Picture sources (any image source prefix, §3.11), decoded once right after the package loads, behind the first page's own requests; up to 1024 |
| `haptics` | bool / object | — | | `ParseHaptics` |
| `nav` | bool / object | on with `min_runtime` ≥ 17, else off | 17 | Controller navigation of the second screen (§3.17) |
| `enforce`, `enforce_gate` | array / object | — | | Periodic actions (§3.9) |
| `module_tick_hidden` | bool | unset | 15 | Tick the native module while the second screen is hidden (`true`) or not (`false`). Unset: the module's own flag decides ([MODULE_GUIDE.md §1.2](MODULE_GUIDE.md#12-lifecycle-and-threads)). A non-bool value throws |
| `load_plan`, `load_plan_module` | string | — | | Load-time patches (`DiscoverModLoadPlan`); runtime 19 accepts metadata ≤4 MiB, runtime 27 ≤8 MiB for a package with `min_runtime` ≥27, while the plan itself stays ≤1 MiB. Runtime 18 limits discovery metadata to 1 MiB |
| `module_outputs` | array | — | | **Ignored by the runtime.** It only documents a module's output names |
| `_about`, `_note`, `_*` | any | — | | Ignored (comments) |

A manifest with no pages (and no `debug_page`) is rejected with "has no pages".

**`preload`** (runtime 22). Decoding is queued once `PumpNxAssets` has run a second tick, so it
never races the first page's own requests on the single decode worker:

```json
"preload": ["file:img/hud_frame.png", "romfs:/textures/gui/icon_atlas.bntx#icons"]
```

### 3.2 `module` (`GameModule::Load`)

This block is read from `manifest.json`, not from `package.json`.

| Key | Rule |
|---|---|
| `abi` | Must equal `EDEN_DSMOD_MODULE_ABI_VERSION` (1). The extensions, including runtime 12's data extension, are negotiated separately and do not change this number |
| `build_ids` | 1–256 strings, each 16 or 64 hex characters. The running build ID must **start with** one of them |
| `libraries.<platform>.path` | Must be exactly `modules/<platform>/<TITLEID>.so` |
| `libraries.<platform>.sha256` | 64 hex characters, matching the file. The Android installer additionally requires lower case |
| `texture_readback` | Since runtime 24: `true` lets the module use the texture readback extension (MODULE_GUIDE §2.7); the host offers it only when the module exports it **and** this key is `true`. A value that is not a boolean refuses the module. Declare `"min_runtime": 24` when the companion depends on it |

- **Platform names:** `linux-x86_64`, `linux-aarch64`, `android-arm64-v8a`, `android-x86_64`. The
  package builder currently accepts only `linux-x86_64` and `android-arm64-v8a`.
- **Missing module.** If `requires_module` is true and `module` is absent, loading fails.
- **Failures do not stop the page.** A module that fails to load still lets the pages render. The
  host publishes `module_ready`, `module_error`, `module_error_message` and `build_match`, so a
  page can show why.

### 3.3 Value types

| Kind | Parser | Accepts |
|---|---|---|
| Colour | `ParseColor` | Unsigned int `0xAARRGGBB`, or string `"#AARRGGBB"` / `"AARRGGBB"`. Six hex digits or fewer get alpha FF. Anything bad falls back silently |
| Number | `ParseNumber` | JSON integer, or string: decimal, `"0x…"`, or signed (`"-0x2C"`). A JSON float gives 0 |
| Gate | `ParseGate` | `"name"` or `"!name"`. Open when the named int/float value exists and is non-zero (negated with `!`). A missing value counts as closed |

**Names.** A gate or bind is a single name with no expression syntax. Build compound conditions
as derived values. Persona 5 Royal, for example, gates a scroll region on a derived value whose
name happens to contain `+`:

```json
{"name": "ui.and.item.ready+ui.iv.0", "all_nonzero": ["item.ready", "ui.iv.0"]}
```

Names that binds, derived values and `$refs` can use:

| Namespace | Since | Holds |
|---|---|---|
| (bare names) | | Points, derived values, sequence outputs, spy values, and module outputs |
| `@flag:<name>` | | Runtime flags |
| `@sel:<group>` | | The selected payload of a `select_group`. Since runtime 16 it is published before the tick's taps run, so an `enabled_bind` sees the selection as it was before the tap |
| `@map_sel:<group>` | | The selected map marker |
| `@last:<group>` | | The last selection in a group |
| `@scroll:<id>`, `@scroll_max:<id>`, `@scroll_count:<id>`, `@scroll_first:<id>` | | Scroll-region state |
| `@scroll_x:<id>`, `@scroll_max_x:<id>` | 22 | Two-axis scroll region: x offset / largest x offset (§3.6). Absent on a region whose `axes` does not include `x` |
| `@drag`, `@drag_payload`, `@drag_x`, `@drag_y`, `@drag_hover` | | Drag state. Since runtime 16, on the tick a drag is dropped they describe the dropped drag while its drop action runs (`@drag_x` / `@drag_y` = the release point) |
| `@map_tap_x`, `@map_tap_y` | | The last map tap position (float and int) |
| `@map_tap_seq` | 14 | Bumped on every map tap, so a reader can tell a new tap from the last one. Modules can read all three `@map_tap_*` values through `get_i64` / `get_f64` |
| `@map_view_cx:<area>`, `_cy`, `_ppw`, `_x`, `_y`, `_w`, `_h` | 20 | A map widget's view as last drawn: world centre, canvas px per world unit, and the widget's canvas rect, one tick behind. Lets a package place something over a world point the way the map draws it (screen = rect centre + (world − centre) × ppw, y up). A module reads the same fields through `get_i64` / `get_f64` too (MODULE_GUIDE.md §1.3) |
| `@map_view_rot:<area>` | 22 | The area's `view_rotate_bind` turn, degrees clockwise, as last drawn (0 on an untouched or north-up map) |
| `@clock.hour`, `.minute`, `.second`, `.day`, `.month`, `.year`, `.wday`, `.epoch` | 16 | Device local time (`wday`: Sunday = 0; `epoch`: Unix seconds, UTC). Change at most once a second. Published only when the manifest or data file mentions them: any string or key containing `@clock.` or `@game.`, or a `countdown` entry |
| `@game.seconds` | 16 | Whole seconds since the emulated system started. Same publishing rule as `@clock.*` |
| `@device.battery_present`, `@device.battery_pct`, `@device.charging` | 21 | Device battery: present (1/0), level 0–100 (−1 when unknown or absent), charging (1/0). Read at most once a second on Android, every 10 s elsewhere. Published only when the manifest or data file mentions `@device.` (same rule as `@clock.*`) |
| `@perf.fps`, `@perf.speed_pct`, `@perf.frametime_ms`, `@perf.frametime_x10` | 21 | Game FPS, emulation speed in percent, host time per emulated frame excluding waits (ms), and `frametime_ms` × 10 rounded (a `value` widget draws integers only). Computed over 500 ms windows, so they change at most twice a second; nothing is published before the first window. Published only when the manifest or data file mentions `@perf.`. A module reads every `@device.*` / `@perf.*` value through `get_i64` / `get_f64` regardless of whether the manifest names them (MODULE_GUIDE.md §1.3) |
| `@screen.pane_w`, `@screen.pane_h` | 25 | The companion pane's own size in panel pixels (not the logical `canvas_w`/`canvas_h`): `AuxRouting::width`/`height`, the same values Fit letterboxes into. Updated every tick, no interval to wait out. Published only when the manifest or data file mentions `@screen.`; a module reads them through `get_i64` regardless |
| `@screen.orientation`, `@screen.mode` | 25 | Text values: `orientation` is `"landscape"` (pane width ≥ height) or `"portrait"`; `mode` is `"physical"` (a real second display) or `"simulated"` (Stage 1 single-window dual screen). Read-only, best effort — `mode` reflects the *requested* dual-screen setting, not whether a real second display happened to win over it on this exact frame. Same publishing rule as `@screen.pane_w`; a module reads them through `get_text` (`@device.*` / `@perf.*` / `@screen.pane_*` have no `get_text` answer) |
| `@screen.canvas_alt` | 26 | 1 while the manifest's alternate canvas (`canvas_alt` or `canvas_wide`) is the one drawn, else 0. It is published only when the manifest or data file mentions `@screen.`. It is the committed (debounced) choice, set in the same tick as the `rect_alt` swap, so a widget gated on it directly (`hide_bind` / `need_bind` naming `@screen.canvas_alt`, which is what makes the manifest name it) always agrees with the rects on screen; a derived value built from it, and a module reading it with `get_i64`, follow about one tick later. Use it for a twin Image whose picture must differ on the alternate canvas. Always answered to a module's `get_i64`; older runtimes answer nothing, so a gate on it falls back to the default layout |
| `@nav.active`, `@nav.index`, `@nav.count`, `@nav.x`, `@nav.y`, `@nav.w`, `@nav.h` | 17 | Controller focus state (§3.17) |
| `@chart:<key>` | 17 | Number of samples a chart widget has taken (§3.16) |
| `@<counter>` | | Button-action counters |
| `@fade:<name>` | | Fade progress |
| `view_custom:<key>` | | Custom view state |
| `@view_zoom:<id>`, `@view_pan_x:<id>`, `@view_pan_y:<id>` | 22 | A `pan_zoom` widget's view as drawn (zoom; pan in widget px at zoom 1, already clamped to `pan_bounds`), next to `view_custom:<id>`. A module reads them from `sample()` too, one tick behind (MODULE_GUIDE.md §1.3) |
| `@view_touch_x:<id>`, `@view_touch_y:<id>` | 25 | The live finger of a `pan_zoom` gesture on that widget, in canvas px, while one is down -- for drawing an effect under the finger, not for panning (read-only). Absent (not published; a module's `get_i64` / `get_f64` fall back to its default) once the finger lifts or the gesture is cancelled. A module reads them the same one-tick-behind way as `@view_pan_x:<id>` / `@view_pan_y:<id>` |
| `@view_touch_down:<id>` | 25 | 1 while a finger is down on that `pan_zoom` widget's gesture, else 0 -- always published/answered, unlike `@view_touch_x:<id>` / `@view_touch_y:<id>` above, so a reader can tell "no finger" from "finger at 0,0" |

### 3.4 Pages

| Key | Type | Default | Since | Notes |
|---|---|---|---|---|
| `id` | string | "" | | Target for `page` actions and `page_binds`. Ids starting with `@` are reserved for built-in pages (`@settings`) |
| `title` | string | "" | | |
| `widgets` | array | — | | Drawn in order |
| `scrolls` | array | — | | Scroll regions (`ParseScrollRegion`) |
| `mirror` | [x,y,w,h] floats | — | | Shows a normalised crop of the game frame instead of widgets |
| `no_auto_leave` | bool | false | | `page_binds` never navigate away from this page |
| `nav_order` | string array | — | 17 | Controller focus order, as widget ids (§3.17) |
| `anim_groups` | object array | — | 27 | Shared widget animations by area. Each entry is an `anim` object (see the widget `anim` row: `bind` required, `group`, `from`, `ms`, `easing`, `dist`, `box_alt`) plus a required sized `box` `[x, y, w, h]`. Every widget of the page without its own `anim` whose `rect` lies inside `box` (edges included; an unsized label by its anchor point; an unsized rect or image never) takes the entry as its `anim`. The first matching entry wins, and an own `anim` always wins. Members form one anim group whose box is the entry's `box` (on the alternate canvas: `box_alt`, or `box` grown to hold the members, below). `group` defaults to the `bind`, so two entries with the same bind (and no `group`) share one group: they open and close together, with the box and motion of the entry taken by the first such widget of the page. An entry without a sized box or a bind is skipped with a warning. Membership is fixed at load: group members are picked by their default canvas rects (`rect`, not `rect_alt`), and `box_alt` applies on the alternate canvas. An older runtime ignores `anim_groups`: the widgets get no `anim`, so they appear without motion and the entry's `bind` no longer hides them (give them a `need_bind` or `hide_bind` on the same point, or declare `"min_runtime": 27`). |

```json
"anim_groups": [
  {"group": "card", "bind": "mo.card", "from": "bottom", "dist": 10, "ms": 267,
   "easing": "ease_in_out", "box": [20, 125, 1200, 665]}
]
```

Every widget inside the card rises 10 px and fades in over 267 ms when `mo.card` turns on. This is one entry instead of an `anim` on each widget.

On the alternate canvas (since runtime 27). When the manifest's `canvas_alt` is the active canvas, members draw at their `rect_alt`, which can lie outside `box`. The group then uses the entry's `box_alt` `[x, y, w, h]` if it has a sized one. Without it, the group box is `box` grown to hold every sized member's current rect, so no sized member is clipped; an unsized label that moves is not measured, so give `box_alt` for a group with one. `dist` grows whichever box is used, as on the default canvas. Membership does not change on a canvas switch: it is picked once from `rect` and `box`. The box is worked out again on every canvas switch.

```json
"anim_groups": [
  {"group": "card", "bind": "mo.card", "from": "bottom", "dist": 10,
   "box": [20, 125, 1200, 665], "box_alt": [10, 110, 700, 1150]}
]
```

### 3.5 Widgets

`type` is parsed by `ParseWidgetType`. The valid types are `rect`, `label`, `value`, `bar`,
`button`, `pips`, `image`, `map` and, since runtime 17, `chart` (§3.16). **An unknown or missing
type becomes `label` silently**, so a `chart` on an older runtime is an empty label that draws
nothing. Lists and repetition are not separate types: `repeat` and `scroll` are keys that work on
any widget.

**Common keys**

| Key | Default | Since | Meaning |
|---|---|---|---|
| `rect` | — | | `[x, y, w, h]` in canvas pixels (exactly 4 numbers) |
| `rect_alt` | unset | 25 | `[x, y, w, h]`: this widget's rect while the manifest's `canvas_alt` (or, runtime 26, `canvas_wide`) is the active canvas; unset keeps `rect` on both canvases. Swapped in and out atomically on a canvas switch (`ApplyCanvasVariant`); module state and the current page are untouched. Only the rect (and `wrap_width_alt`) change: animation `origin` and `repeat_dx`/`row_dy` keep their default-canvas values, and so does a widget's own `anim` `box`, so for those use twin widgets gated on `@screen.canvas_alt`. An `anim_groups` entry (runtime 27) has its own `box_alt` for the group box on the alternate canvas. There is no `src_alt`; a picture that must differ on the alternate canvas also needs a twin |
| `id` | "" | | Target for anims, `origin`, `view_reset` and `nav_order`; names a chart's buffer |
| `text`, `bind` | "" | | Literal text; published value |
| `color`, `bg` | `#FFE6ECF2`, 0 | | Foreground and background |
| `text_scale` | 3 | | Integer glyph scale |
| `fit_text`, `text_min_scale` | false, 1 | 18 | For a single-line label with `wrap_width`, reduce glyph scale to fit, down to the minimum; existing `max_lines` ellipsis then applies |
| `text_center_h` | 0 | 18 | Center the rendered label lines inside this height in canvas pixels; 0 disables it |
| `align` | left | | `left`, `center`, `right` |
| `on_tap` | — | | Action name |
| `on_hold`, `hold_ms` | —, 600 | 13 | `on_hold` is an action run once when a single finger rests on the widget for `hold_ms` milliseconds (absent or ≤ 0 means 600). The target is the topmost visible `on_hold` widget under the first finger, chosen independently of `on_tap`: a large `on_hold` area under small buttons gets the hold while the buttons keep their taps. An `input_block` above it blocks the hold. It is not armed during a page transition; through runtime 15 it was also not armed on a draggable widget with a payload (runtime 16 allows hold and drag on one widget, §3.13). Moving more than the 12 px tap slop, a second finger, a drag, a page transition or any page change cancels it. The lift that ends a fired hold is not a tap. A still finger on a map or scroll list can hold; after the hold fires the finger may still pan or scroll. `{i}` is substituted in repeat templates, as for `on_tap` |
| `on_swipe_left`, `on_swipe_right` | — | 14 | Action run once when a finger that landed on the widget travels sideways and lifts (§3.13) |
| `on_swipe_up`, `on_swipe_down` | — | 15 | The same on the vertical axis (§3.13) |
| `swipe_px` | 60 | 14 | Minimum swipe travel in canvas px (≤ 0 means 60) |
| `hide_bind`, `keep_min`, `keep_max`, `hide_eq`, `need_bind` | — | | Visibility. `hide_eq` must be an integer; a string there **throws** |
| `tap_block`, `input_block` | false | | Absorb touches |
| `x_bind`, `y_bind`, `x_scale`, `y_scale` | — | | Offset the widget by a published value |
| `anim` | — | | Animation (`ParseWidgetAnim`): `bind` (required gate), `group`, `from` (right/left/top/bottom/fade/`widget:<id>`), `ms` (≤5000), `easing` (`linear`, `ease_in`, `ease_out`, `ease_in_out`; `back_out` since 27; an older runtime warns and uses its default easing), `box`, `box_alt` (since 27; `[x, y, w, h]`: the box while the manifest's `canvas_alt` is the active canvas, as `rect_alt` is the rect there; unset or unsized: `box` grown to hold every sized member's rect on that canvas), `dist` (since 27; px, 0–4096, default 0): a right/left/top/bottom slide travels `dist` px instead of the whole box and fades in as it travels. The group box grows by `dist` on the side it comes from, so the clip and redraw cover the travel. `fade` and `widget:` ignore it, and an older runtime slides the whole box. With `back_out`, a right/left/top/bottom slide passes its rest by up to about 10% of the group box and comes back, but the group is still clipped to its box, so the overshoot is cut at the box edge unless the `box` leaves room for it; a `fade` is clamped to full opacity and shows no overshoot. A `widget:<id>` group lerps its clip from the origin widget's rect to the group box, and the clip never leaves the group box: an overshooting easing is clamped, so there is no overshoot there either |
| `haptic` | — | | Per-widget haptic override |
| `outline`, `outline_px` | none, 2 | 15 | Game-font text: an outline ring of `outline_px` px (0–12) in the `outline` colour (§3.14) |
| `rise` | 0 | 15 | Game-font text: digit *i* is drawn *i* × `rise` px higher (−8 to 8) (§3.14) |
| `color_markup` | false | 14 | Label/value: `{c:#AARRGGBB}…{/c}` colour spans in the text (§3.14) |
| `outline_copy` | false | 15 | Label/value: this widget is an outline or shadow copy of another (§3.14) |
| `auto_w`, `pad` | false, 0 | 17 | Label/button: the width follows the text plus `pad` px on each side (§3.14) |
| `slant_deg`, `italic` | 0, false | 22 | Game-font and built-in text: lean the glyphs forward by `slant_deg` degrees (`italic: true` = 9°), sheared about the baseline (§3.14) |

**Per type**

| Type | Extra keys |
|---|---|
| `value` | `names` (index → string), `table`, `pad`, `div`, `mul`, `add`, `suffix`, `max_bind` / `max` / `max_const`, `max_sep`; `group`, `group_sep` (17, §3.14) |
| `label` | `bind_text` (string point), `text_src` (`msbt:<alias>#<label>`), `text_bind` + `text_map` (int → text or `msbt:`), `wrap_width` (since 25, also `wrap_width_alt`: the same width while the manifest's `canvas_alt` is the active canvas, swapped in and out alongside `rect_alt` by the same canvas switch and restored on the return — §3.5 `rect_alt`; unset keeps the literal `wrap_width` on both canvases), `max_lines`, `line_gap`, `icon_style`; with `auto_w` (17), `bg` and `pill` draw a box or capsule behind the text |
| `rect` | `frame` (outline px, default 2), `pulse` |
| `button` | `pill`; `border` (outline px, default 3, since 15), `text_inset` (a left-aligned caption's inset, default 12, since 15) |
| `bar` | `bind`, `max_bind` / `max`; `frame` (outline px in `color`, default 2, `0` = none, since 15); `fill_dir`, `image` (16, §3.15) |
| `pips` | `bind`, `max_bind` / `max`; `gap` (px between pips, since 15; default −1 = 8 for sprite pips, a third of a drawn pip); `tint`, `tint_bind`, `tint_colors` (16, §3.15) |
| `image` | `src`, `src_bind`, `src_names`, `src_thresholds` (`[{le, src}]`), `src_format` (printf of the value), `src_rect` (normalised UV), `empty_src`, `empty_rect`, `fill_bind`, `flip_x`, `flip_y`, `spin` (deg/s), `shake`; `rotate`, `rotate_bind`, `pivot`, `scale_bind`, `tint`, `tint_bind`, `tint_colors`, `fill`, `slice` (16, §3.15) `src_hold` (25; bool, default true: while a new `src`/`src_bind` picture is still decoding the widget keeps drawing its previous picture, cross-fading if `src_fade_ms`; false = draws nothing until the new picture lands and nothing if it fails, for identity-changing widgets such as list rows bound to a different item, where the old picture would show the wrong item). |
| `map` | `area`, `area_bind`, `room_bind`, marker keys (`marker_x_bind`, `marker_y_bind`, `marker_icon`, …), actor keys, `follow_window`, `label_offset` (15). Map-only (`ParseMapWidgetExtras`): `groups`, `label_style`, `on_map_tap`, `on_marker_tap`, `marker_hit_px`, `marker_tap_groups`; `image_bind`, `overlays`, `view_rect_*_bind`, `view_rect_pad` (14). See §3.12 |
| `chart` | `bind`, `samples`, `interval_ms`, `style`, `min`, `max`, `color`, `bg` (17, §3.16) |
| any | Pan/zoom: `pan_zoom`, `min_zoom`, `max_zoom`, `view_idle_ms`; on a non-map `pan_zoom` widget, `view_zoom_bind`, `view_cx_bind`, `view_cy_bind`, `view_reset_bind` (15, §3.15); image `pan_bounds` (21, §3.15) |
| any | Repeat: `repeat`, `repeat_bind`, `repeat_div`, `repeat_dx`, `repeat_dy`, `repeat_cols`, `repeat_row_dy`, `pack`. `{i}` becomes the element index (see below) |
| any | Scroll: `scroll`, set to a region id or an inline region object; `scroll_follow` (22, §3.6) |
| any | Drag and drop: `payload` (also `"$tap"`, 22, §3.6 — the tap point relative to the widget's content), `select_group`, `draggable`, `drag_scale`, `drop_action`, `accept_group`, `highlight_src`, `highlight_color`, `drag_under_*` |

**`{i}` in repeat templates.** `{i}` is the element index, and `{i+N}` / `{i-N}` the index offset
by a constant (a payload that also encodes a tab: `"{i+1000}"`). Since runtime 17 it is replaced in every string field of a
repeat template, except three that cannot vary per element: `scroll` (it places the template),
the page-level `anim` group, and the map widget's shared extras (`groups`, `overlays`,
`label_style` and the tap keys). A page's `anim_groups` (runtime 27, §3.4) does not change this: a repeat template joins a group by its own `rect`, and every element shares that one group, so it cannot make a group per row. Earlier runtimes replace it only in a subset:

| Runtime | Fields where `{i}` is replaced |
|---|---|
| ≤ 14 | `text`, `bind`, `max_bind`, `bind_text`, `x_bind`, `y_bind`, `src`, `src_bind`, `fill_bind`, `on_tap`, `on_hold`, the swipe actions, `id`, `hide_bind`, `need_bind`, `payload`, `select_group`, `accept_group`, `drop_action`, `highlight_src`, `drag_under_src`, `text_src`, `text_bind`, and `keep_min` / `keep_max` in the `{i}` form |
| 15 | adds `src_names`, `empty_src`, `suffix`, `max_sep`, `table` and the `text_map` values |
| 16 | adds `rotate_bind`, `scale_bind`, `tint_bind` and a bar's `image` |
| 17 | adds `names`, `hidden_icons`, `src_thresholds` sources, `src_format`, `group_sep`, `area`, `area_bind`, `room_bind`, the marker and actor keys and the `view_*_bind` keys |

Real examples:

```json
{"type":"rect","rect":[0,0,1240,1080],"bg":"#FF12100C"}                       // StoryOfSeasonsFoMT
{"type":"value","rect":[330,160,0,0],"bind":"geo","text_scale":7,"color":"#FFF2E7A8"}  // HollowKnight
{"type":"value","bind":"missile","max_bind":"missile_max","max_sep":" / ","need_bind":"map_ready"} // MetroidDread (excerpt)
{"type":"value","bind":"dungeon","table":"dungeon_names","align":"center"}  // LinksAwakening (excerpt)
{"type":"bar","rect":[480,340,500,40],"bind":"soul","max_bind":"max_mp","color":"#FF3EC6E0","bg":"#FF1C2733"} // DSModTest
{"type":"image","src":"module:p5r:Q","rect":[0,0,1240,10]}                   // Persona5Royal
{"type":"map","rect":[40,90,1160,880],"area_bind":"map_zone","room_bind":"scene_name","area":"Crossroads"} // HollowKnight (excerpt)
```

The `//` comments are annotations for this document. JSON itself has no comments, so use
`_note` keys in a real manifest.

A repeated, scrolling list (Persona5Royal, `m_skill` page). The widget draws 10 rows, 92 px
apart, inside the region `mem_ui.skm`:

```json
{"type":"image","src":"module:p5r:17P","rect":[24,132,462,84],"repeat":10,"repeat_dy":92,"scroll":"mem_ui.skm"}
```

### 3.6 Scroll regions (`ParseScrollRegion`)

| Key | Default | Notes |
|---|---|---|
| `id`, `rect` | **required** | If missing, the region is skipped with a warning |
| `count_bind` | "" | Number of rows |
| `row_h`, `cols`, `pad` | 0, 1, 0 | |
| `show_bind`, `reset_bind` | — | Gate; a value whose change resets the scroll position |
| `fling`, `friction` | true, 0.135 | Friction is clamped to 0.0001–0.99 |
| `bar`, `bar_track`, `bar_w` | 0, 0, 6 | Scrollbar colours (0 = none) and width |
| `axes` | `"y"` | Runtime 22. `"x"`, `"y"` or `"xy"`: which axes a finger drags the content on. An unrecognised string warns and keeps `"y"` |
| `lock_axis` | false | Runtime 22, with `axes: "xy"`: a two-axis drag follows only the axis it started along, so a frozen header row or label column stays readable |
| `content_w`, `content_h` | 0, 0 | Runtime 22. Content extent in canvas px on that axis, replacing the `row_h` × rows computation — lets one element wider or taller than the rect (a module-rendered pane picture) scroll over its full extent |
| `content_w_bind`, `content_h_bind` | — | Runtime 22. The same, read from a published value (a live content size) instead of a fixed number |
| `rect_alt` | unset | Runtime 25. `[x, y, w, h]`: this region's `rect` while the manifest's `canvas_alt` (or, runtime 26, `canvas_wide`) is the active canvas; unset keeps `rect` on both canvases. Swapped in and out atomically on a canvas switch (`ApplyCanvasVariant`), same as a widget's own `rect_alt` (§3.5) — everything the region's rect drives (clip, scrollbar track, hit-testing, content/max offset, `scroll_follow`, two-axis scroll) recomputes from it; the published `@scroll:<id>` offset is untouched by the swap and simply clamps to whichever rect is active. `repeat_cols` / `repeat_dx` / `repeat_row_dy` on a template inside the region are unaffected — only the viewport moves |

```json
{"id":"mem_ui.skm","rect":[24,132,472,640],"count_bind":"roster.count","row_h":92,
 "bar":"#FFE5191C","bar_track":"#33FFFFFF","bar_w":6,"show_bind":"roster.ready"}   // Persona5Royal
```

The region publishes `@scroll:<id>` and related values (§3.3), plus `@scroll_x:<id>` /
`@scroll_max_x:<id>` when `axes` includes `x`.

**Two-axis scroll regions (runtime 22).** Without `content_w[_bind]` / `content_h[_bind]`, the x
or y extent is whatever the region's templates span (each template's own offset plus
`(n − 1) × repeat_dx` / `repeat_dy`, or its grid columns/rows). `reset_bind` resets both axes;
`follow_bind` keeps following a row on y only. `fling` and `friction` apply to both axes, and a
finger landing on a gliding region stops both. A two-axis region draws a horizontal scrollbar
thumb along its bottom edge in addition to the usual vertical one on its right edge (`bar_track`
behind both; `bar_src` game-art is vertical-only). A region with an `x` axis owns horizontal
drags, so `on_swipe_left` / `on_swipe_right` never arm over it. Controller navigation
(`nav_order` / geometric) still only scrolls rows on y.

A repeat template inside a two-axis region can be told to follow only one of the region's axes
with the widget key `scroll_follow` (§3.5): `"y"` for a frozen label column, `"x"` for a frozen
header row; the default `"xy"` follows both. A tappable widget's `payload` may also be the
literal string `"$tap"`, which hands its action the tap point relative to the widget's content —
inside a scroll region, relative to the region's content origin (its rect plus the current
offsets); elsewhere relative to the widget's rect — instead of a fixed payload. It is packed as
one integer, `x` in the high 32 bits and `y` in the low 32, both signed.

A two-axis region, illustrative (not from a shipped package):

```json
{"scrolls":[{"id":"fs.prices","rect":[160,300,1060,700],"axes":"xy","lock_axis":true,
             "content_w_bind":"fs.prices.w","content_h_bind":"fs.prices.h",
             "bar":"#80FFFFFF","bar_track":"#33000000","bar_w":6}]}
{"type":"image","src":"module:fs:prices/pane","rect":[160,300,2400,1800],
 "scroll":"fs.prices","on_tap":"fs.prices.cell","payload":"$tap"}
{"type":"image","src":"module:fs:prices/header","rect":[160,240,2400,60],
 "scroll":"fs.prices","scroll_follow":"x"}
{"type":"image","src":"module:fs:prices/stations","rect":[20,300,140,1800],
 "scroll":"fs.prices","scroll_follow":"y"}
```

### 3.7 Actions (`actions`, name → object)

Every action has `kind`, and may have `enabled_bind` (a gate; the action is skipped while it is
closed) and `haptic`. **An unknown or missing `kind` drops the action silently.**

Action values (`value`, `argument`) may be an integer, a float, a bool, `"$payload"` (the
dragged or selected widget's payload), `"$<name>"` (any published value, e.g. `$map_x` or
`$@flag:x`), or a number string.

| Kind | Keys | Real example |
|---|---|---|
| `button` | `button` (A B X Y L R ZL ZR Plus Minus DUp DDown DLeft DRight; since runtime 25 also `L3` / `R3` (aliases `StickL` / `StickR`), the virtual stick clicks; a stick shove `LX+`, `LY-`, `RX+`, …; since runtime 15 a two-button chord such as `"L+R"`, all pressed on the same tick; since runtime 20 an arbitrary stick vector or diagonal alias, and chords mixing sticks with buttons — see below), `frames` (4), `repeat`, `counter`, `target`, `modulo`, `delta`, `button_neg` (the same chord syntax), `gap` (18 ticks), `hold_map` | `{"kind":"button","button":"Minus","frames":8}` (HollowKnight) |
| `page` | `page`, `transition` (slide_up, slide_down, grow, shrink, fade, none), `duration_ms` (≤2000), `easing` (as for `anim`; `back_out` since runtime 27 is clamped here, so the transition reaches its end early and holds, with no overshoot), `shadow`, `origin`. Since runtime 17, `page` may be `"@settings"` (the built-in settings page) or `"@back"` (the page shown when `@settings` opened; §3.18) | `{"kind":"page","page":"map","transition":"fade","duration_ms":200,"easing":"ease_in"}` (LinksAwakening) |
| `module` | `action` (string passed to the module's `on_action`), `argument`. Since runtime 16, a module that returns false (or throws) **refuses** the action: the `refused` haptic plays and nothing after it runs | `{"kind":"module","action":"calendar_select","argument":"$payload","enabled_bind":"calendar.ready"}` (Persona5Royal) |
| `flag` / `set_value` | `flag`, `value` (omit to toggle), `cycle` | `{"kind":"flag","flag":"pin_panel"}` (LinksAwakening) |
| `write` | `point`, `value`, `swap_point` | `{"kind":"write","point":"equip_x","value":"$payload","swap_point":"equip_y"}` (LinksAwakening) |
| `slot_write` | `slot`, `count`, `free_value`, `select`, `writes[{point,value}]` | LinksAwakening map pins: finds a free slot and writes x/y/kind |
| `call` | `fn` (`"$Symbol"` or an address), `args` | `{"kind":"call","fn":"$MaxHealth","args":["$hero_instance"]}` (HollowKnight) |
| `sequence` | `sequence` (a name in `sequences`) | `{"kind":"sequence","sequence":"hud_on"}` (MetroidDread) |
| `view_reset` | `view` (widget id) | `{"kind":"view_reset","view":"dread_map"}` (MetroidDread) |
| `view_zoom_step` | `view` (widget id, like `view_reset`), `factor` (> 1 zooms in, < 1 zooms out; <= 0 or missing refuses the action). Since runtime 25. Steps the view's zoom about its OWN current centre -- the same anchor math a pinch of that size would apply, centred on the view -- clamped to the widget's own zoom limits and, for a map, its follow bounds, or for an image, its `pan_bounds` | `{"kind":"view_zoom_step","view":"sandrock_map","factor":1.25}` (MyTimeAtSandrock) |
| `restart_module` | none. Since runtime 27. Starts a native module again after it failed, for a "Try again" button on the page a `module_error` page bind shows (§3.8). The action only sets a flag. A restart runs on a later tick when `module_error` is set and no module instance is running, and not while the module host is busy: it waits while the game is inside a guest call, a spy is armed, or the emulator is pausing or resuming, and runs on its own as soon as that ends. A package that installs guest hooks through the mailbox (a load plan) cannot restart its module: the press is dropped with a log line and the error stays until the game is restarted. A restart that runs clears `module_error` and loads the module again. If that works it re-arms the `module_error` bind, decodes a module font that never loaded, and leaves the error page: back to the page that bind switched away from, else the first page. This leave step runs even if the player is no longer on the error page: the runtime switches to that page from whichever page is shown. If it fails again, the error page stays and shows the new `module_error_message`. Does nothing unless the module failed (no module, or a healthy one, drops the press with a log line). At most one restart per 60 ticks; a press inside that gap waits, and nothing restarts without a press. Older runtimes drop the unknown kind, so declare `"min_runtime": 27` | `{"kind":"restart_module"}` (no shipped package yet) |
| `map_select` | `group`, `value` | No example in a shipped package |

- **Input chords and stick vectors (runtime 20, `mod_input_tokens.h`).** A `button` /
  `button_neg` value is tokens joined by `+`, all pressed on the same tick (`InputTokens::ParseChord`).
  A token is a named button, a single-axis shove (`LX+`, `LY-`, `RX+`, `RY-`), a normalized
  diagonal alias combining both axes of one stick written as one token (`LX+LY-`, `RX-RY+`, …),
  or an arbitrary analog vector `LStick(x, y)` / `RStick(x, y)` (each axis a decimal number; the
  vector is clamped to the unit disk, direction preserved, if it is longer than 1). A `+` right
  after an axis name is read as that axis's sign, not a chord separator, so a positive axis
  followed immediately by another token needs a doubled `+`: `"LX++A"` parses (stick `LX+`
  chorded with button `A`); `"LX+A"` does not (one broken token); `"A+LX+"` does (the `+` there
  is unambiguous). Writing to the same stick twice in one chord is rejected. A chord that does
  not parse is logged once and the whole action is skipped whenever it runs.

  ```json
  {"kind":"button","button":"RStick(0.6,-0.8)","frames":10}
  {"kind":"button","button":"LX++A","frames":6}
  ```

  Both examples are illustrative; no shipped package uses them yet.
- **Guest calls under NCE.** `call` and `sequence` run guest code through a breakpoint bridge that
  only works with the Dynarmic CPU backend. Under NCE (the Android default) they are disabled,
  and a warning is logged.
- **Call arguments** (`ResolveCallArg`):

  | Form | Means |
  |---|---|
  | plain string | Parsed as a number |
  | `$L` | Lua state |
  | `$ret` | Result of the previous call |
  | `$#slot` | A saved slot |
  | `$"literal"` | A staged string |
  | `$@symbol` | `main` + the symbol's offset |
  | `$&addr` | A published address |
  | `$name` | A published int |

### 3.8 `page_binds` (V10)

`page_binds` is an array. Each entry has `point` and `equals` (both required), plus optional
`ready_bind`, `when_equal` and `when_not_equal`. Each target (`ParsePageBindTarget`) takes the
same keys as a `page` action. A bind fires on the edge into or out of `equals`.

```json
{"point":"any_menu_open","equals":1,"when_equal":{"page":"standby"},"when_not_equal":{"page":"map"}}  // LinksAwakening
{"point":"state.mode","equals":0,"when_equal":{"page":"waiting","transition":"fade","duration_ms":250}} // Persona5Royal
```

Since runtime 27 a `restart_module` action (§3.7) re-arms a bind on `module_error` after it starts the module again, so the bind fires again if the module fails later.

```json
{"point":"module_error","equals":1,"when_equal":{"page":"error"}}   // page_binds, runtime 27 (illustrative)
"actions": {"retry": {"kind":"restart_module"}}
{"type":"button","rect":[300,400,0,48],"text":"Try again","align":"center","auto_w":true,"pad":18,"on_tap":"retry"} // on the "error" page
```

### 3.9 `flags`, `enforce`, `haptics`

```json
"flags": {"bt.sel":0,"bt.mode":0,"ui.skm":0}                          // Persona5Royal (excerpt)
"flags": {"gpu_composite":true}                                     // MetroidDread
"enforce": [{"action":"pdrv.press.x","every_ms":1}],
"enforce_gate": {"point":"pdrv.pending","max":1}                    // Persona5Royal
"haptics": {"enabled":true,"respect_system":true,"tap":"click","drop":"confirm","refused":"off"} // LinksAwakening (excerpt)
"haptics": {"enabled":true,"respect_system":true,"tap":"light","hold":"heavy","refused":"off"}   // MarioKart8Deluxe
```

- **`enforce`.** Each entry runs `action` every `every_ms`. It runs only while its optional
  `flag` equals `value`, and only while the `enforce_gate` point is between 1 and `max`.
  Persona 5 Royal uses this to press native-menu buttons that its module requests (see
  [PORTING_A_GAME.md §5](PORTING_A_GAME.md#5-driving-the-native-menu)).
- **`haptics` kinds:** `tap`, `write`, `select`, `drag`, `drop`, `marker`, `refused`; since
  runtime 13, `hold` (default `heavy`); since runtime 14, `swipe` (default `light`). A hold or
  swipe kind plays when its action ran; a refused action plays `refused` instead. Widget and
  action `haptic` overrides do not apply to holds or swipes. Since runtime 17, `haptics.nav`
  sets the controller-focus move haptic, like `nav.haptic` (§3.17).
- **`haptics` strengths:** `off`, `light`, `click`, `confirm`, `heavy`, `reject`.

### 3.10 Derived values

`derived` is an array, parsed by `ParseDerived`. Entries may appear in both the manifest and
the data file; a data-file entry with the same `name` replaces the manifest entry. Each entry has
a `name` and exactly one form. Evaluation checks the forms in this order:
`any_eq` > `select` > `hold_last_nonzero` > `cmp` > `all_nonzero` / `any_nonzero` > `countdown`
> `expr` > `ease` / `pulse` > `terms`.

| Form | Since | Keys | Result |
|---|---|---|---|
| terms | | `terms` (`"src"`, `["src", factor]` or `{point, factor}`), `add`, `floor` / `round` | Σ value·factor + add |
| select | | `select`, `then`, `else` | The `then` value while `select` is non-zero, else the `else` value |
| hold | | `hold_last_nonzero`, `hold_gate` | The last non-zero value |
| any_eq | | `{array, count, value}` | Count of `array0..N-1` equal to `value` |
| cmp | | `cmp` (eq, ne, ge, gt, le, lt), `a`, `b` (name or constant) | 1 or 0 |
| all_nonzero / any_nonzero | | list of names | 1 or 0. Fails closed if any source is missing |
| countdown | 16 | `countdown` (constant or name), `now` (name, default `"@clock.epoch"`) | max(0, target − now); missing when either side is missing |
| expr | 17 | `expr` (string), `floor` / `round` | The expression's value (below) |
| ease | 27 | `ease` (source name), `ms` (default 200, 0..60000), `easing` (default `ease_out`), `floor` / `round` | Follows the source; a changed source moves from the value now shown to the new one over `ms`. Missing when the source is missing |
| pulse | 27 | `pulse` (source name), `ms` (default 200, 0..60000), `from` (default 1000), `peak` (default 1150), `peak_at` (0..1, default 0.4), `easing` (rise only, default `ease_out`), `floor` / `round` | `from` at rest; a changed source plays `from` to `peak` and back. Publishes `from` while the source is missing |

An older runtime ignores `countdown`, `expr`, `ease` and `pulse`; such an entry then has no form and publishes
`add` (default 0). Declare the matching `min_runtime` (27 for `ease` and `pulse`).

**`expr` (runtime 17, `mod_expr.cpp`).** The expression is compiled once at load.

- **Operators**, lowest precedence first: `?:` (right-associative), `||`, `&&`, `==` `!=`,
  `<` `<=` `>` `>=`, `+` `-`, `*` `/` `%`, unary `!` `-` `+`, and parentheses.
- **Numbers.** Literals such as `12`, `2.5`, `.5`, `1e3`, `0x1F`. Every value is a 64-bit float.
  `/` is real division (use `floor(...)` or `"floor": true` for integer division); `/` and `%` by
  zero give 0; `%` keeps the dividend's sign.
- **Logic.** Comparisons and logic give 1 or 0, with the same 1e-6 tolerance as `cmp`. `&&`,
  `||` and `?:` short-circuit.
- **Functions:** `min(a, b, …)`, `max(a, b, …)`, `abs`, `clamp(x, lo, hi)`, `floor`, `ceil`,
  `round`.
- **Names.** Any published value: points (including array elements such as `items3`), derived
  values, module outputs, `@flag:<name>`, `@sel:…`, `@clock.*`, `@game.seconds`. A bare name
  matches `[A-Za-z_][A-Za-z0-9_.]*`, or `@` followed by `[A-Za-z0-9_.:]*`; quote anything else in
  single quotes (`'view_custom:map'`). Put spaces around a ternary `:` after an `@` name
  (`@flag:x ? 1 : 0`).
- **Missing names.** A name that is not published makes the result missing, as for every other
  form, unless a short-circuit or the untaken ternary branch skips it.
- **Order.** An expression may read derived values declared before or after it; the order is
  resolved once per manifest.
- **Errors.** A parse error is logged once at load (`DSMod: derived '<name>': expr "...": <error>
  at column N (publishes 0)`) and the value publishes 0. Limits: 4096 characters, 1024 nodes,
  nesting depth 64.

```json
{"name":"pieces_hearts","terms":[["heartpiece_count",0.25]],"floor":true}          // LinksAwakening
{"name":"max_hearts","terms":[["container_count",1],["pieces_hearts",1]],"add":3}  // LinksAwakening
{"name":"bt.focus","select":"bt.tsel","then":"bt.f0","else":"bt.f2"}              // Persona5Royal
{"name":"bt.fge","cmp":"ge","a":"bt.focus","b":0}                                 // Persona5Royal
{"name":"event_left","countdown":"event_end_epoch"}                               // runtime 16
{"name":"boot_timer","countdown":300,"now":"@game.seconds"}                        // runtime 16
{"name":"hp_pct","expr":"hp * 100 / max(hp_max, 1)","floor":true}                 // runtime 17
{"name":"night","expr":"@clock.hour >= 19 || @clock.hour < 6"}                    // runtime 17
{"name":"hp.eased","ease":"hp","ms":280,"easing":"ease_out"}                       // runtime 27
{"name":"coins.shown","ease":"coins","ms":400,"easing":"ease_in_out","round":true} // runtime 27
{"name":"count.pop","pulse":"count","ms":200,"from":1000,"peak":1150,"peak_at":0.4} // runtime 27
```

The runtime 16, 17 and 27 lines are illustrations, not from a shipped package.

**`ease` and `pulse` (runtime 27, `mod_ease.h`).** Both follow a source value in real time (the
steady clock, read when the entry is evaluated), so a move lasts `ms` whatever the frame rate.

- **`ease`.** The first time the source is read, the entry publishes it as it is, with no motion.
  When the source later changes, the entry moves from the value it is showing now to the new
  value over `ms`, along `easing` (`linear`, `ease_in`, `ease_out`, `ease_in_out`, `back_out`).
  If the source changes again during a move, the new move starts from the value on screen, not
  from the old target. When the source is missing the entry is missing; when it comes back, that
  is a first sight again and the value jumps. `ms` 0 never moves. `floor` / `round` apply to the
  published value, not to the motion: use `"round": true` for a counting number.
- **`pulse`.** At rest the entry publishes `from`. First sight of the source does not pulse. When
  the source changes, the value goes from `from` to `peak` over the first `peak_at` of `ms`
  (along `easing`; with `back_out` the value passes `peak` and comes back), then back to `from` over the rest (`ease_in_out`), and rests. A change during
  a pulse plays it again from rest. While the source is missing the entry publishes `from`. The
  defaults suit a `scale_bind` pop (1000 = 1x, peak 1.15x, §3.15).
- **Numbers.** A non-numeric `ms`, `from`, `peak` or `peak_at` falls back to its default.
- **What is published.** Like other derived values, an eased value is published as a float
  (exact) and as an integer (truncated). A **bar** whose `bind` names an `ease` or `pulse` entry
  fills from the float form, so it moves by fractions of a unit (fill px = width × value / max,
  truncated to whole pixels, as before). Any other bar, and every other widget, reads the integer
  as before: a value widget shows the integer, so use `round`.
- **Redraw.** While any `ease` or `pulse` entry is moving, the page counts as animating, like a
  group slide: it republishes at `anim_hz`, and stops (cost 0) once every entry has settled. The
  settled value is published once. Only the widgets that read the eased value are redrawn, but
  the page republishes at `anim_hz` while any entry moves, even one that nothing on screen reads:
  remove `ease` and `pulse` entries no widget uses.
- **Volatile.** An entry is re-evaluated in the post-tap pass only when its source is.
- **Both keys.** An entry with both `ease` and `pulse` is an `ease` entry.

### 3.11 Image, font and data sources

| Prefix | Since | Resolved by | Notes |
|---|---|---|---|
| `file:<path>` | | Package file | Relative to `dualscreen/` |
| `romfs:/<path>[#member…]` | | Nx asset worker | The **player's own** game files (with the update and LayeredFS applied). Container paths: `x.arc#member#tex` (SARC→BNTX), `x.bntx#tex`, `x.bffnt`, `.lzs#member.xtx`, `.bctex`, `.dds`, `.png`. Since runtime 16 a romfs that was not ready yet is opened again on a later read (at most once a second) |
| `base:/<path>` | 15 | Asset sources | The program romfs as the base game ships it, without the update or LayeredFS. Files the update dropped are still there |
| `aoc:/<path>` | 15 | Asset sources | The add-on content (DLC) data romfs the game mounts. Missing when no DLC is installed or it is disabled |
| `user:<path>` | 17 | Asset sources | A file the player put in `<Eden data>/dualscreen/user/<TITLEID>/<path>` (below) |
| `sysfont:<name>` | 23 | Asset sources | The console's shared system font `<name>` as TrueType bytes, from the real firmware only (below) |
| `module:<key>` (image) | | Module `load_image` | Asynchronous: null until the module delivers the image. The module defines the key format (≤4096 characters since runtime 16, 256 before) |
| `module:<key>` (bytes) | 12 | Module `load_data` | Any byte read through `ReadAssetBytes`: map `geo` and layer blobs, `map.areas_src`, the `font` metrics. May block while the module generates the data; empty if no module serves the key |
| `composite:<name>` | | `composites` | Layered image built by the runtime |
| `map:<area>@<w>x<h>` | | Map rasteriser | |
| `icon:` | | Title icon | |

- **One registry.** `file:`, `romfs:`, `base:`, `aoc:`, `user:` and `module:` are resolved by one
  `AssetSources` registry (`mod_sources.cpp`), so every prefix works wherever a source string
  works: image `src`, composite layers, map data, fonts, and a module's `read_romfs`. `#member`
  paths work in the directory sources.
- **Failure is quiet.** An unknown prefix, an unavailable source (no DLC) and a missing file all
  read as missing, so the widget shows its fallback (`empty_src`, nothing).
- **`user:` rules (runtime 17, `mod_user_source.cpp`).** Read-only. `<TITLEID>` is 16 upper-case
  hex digits, and the runtime creates the folder on first use so players can find it. A leading
  `/` is ignored. Paths with `..`, `.` or empty components, `\`, `:`, NUL, or a link resolving
  outside the folder read as missing, as does a file over 32 MiB. The folder is
  `Android/data/<app id>/files/dualscreen/user/<TITLEID>/` on Android,
  `~/.local/share/eden/dualscreen/user/<TITLEID>/` on Linux and
  `%APPDATA%\eden\dualscreen\user\<TITLEID>\` on Windows. Use it for material the player supplies
  (a portrait, a translation): a package cannot put files there, it only reads what the player
  added.
- **`sysfont:` rules (runtime 23, `mod_sysfont_source.cpp`).** Read-only, for a module whose game
  draws text from the console's shared fonts (pl:u) rather than its own romfs (for example Korean
  and Chinese). `<name>` is a shared font file name with or without `.bfttf`:
  `nintendo_udsg-r_std_003`, `nintendo_udsg-r_org_zh-cn_003`, `nintendo_udsg-r_ext_zh-cn_003`,
  `nintendo_udjxh-db_zh-tw_003`, `nintendo_udsg-r_ko_003`, `nintendo_ext_003`, `nintendo_ext2_003`.
  The bytes come only from the player's real firmware; with no firmware or keys too old to decrypt
  it the read is empty, never the substitute font the emulator synthesizes for the game. Offer a
  language only when the read is non-empty. A module reads it with `read_romfs`; capability bit
  `EDEN_DSMOD_CAP_SOURCE_SYSFONT`. `get_i64("__source:sysfont")` = 1 only says the runtime knows the
  prefix, not that a font is present.

```json
{"type":"image","rect":[20,20,200,200],"src":"user:portraits/hero.png","empty_src":"file:portrait_blank.png"}
```

```json
"src":"romfs:/textures/gui/textures/czdr-rwk.bctex","src_rect":[0.006836,0.556641,0.053711,0.648438]  // MetroidDread
"font":"romfs:/region_common/ui/jpn_main.bffnt"                                   // LinksAwakening
"font":"file:p5r_art.rec","font_atlas":"module:p5r_font:romfs:EN/FONT/FONT0.FNT"  // Persona5Royal
```

- **Composites** (`NxAssets::ParseManifestExtras`) take `w`, `h` (≤8192), `background`, `flat`,
  `levels` and `layers[]`. Each layer has `src`, `rect`, `src_rect` / `src_px`, `mask_src`,
  `show_bind` / `hide_bind`, `fade_ms` and `opacity`. From Persona5Royal:

  ```json
  "rmap_10_4_0":{"w":164,"h":311,"layers":[{"src":"module:p5r:AF","rect":[0,0,164,311]}]}
  ```

- **Game text** comes from `msbt` (alias → `romfs:` path with `{REGION}` / `{LANG}`),
  `msbt_lang` and `msbt_lang_fallback`, parsed by `ParseMsbtConfig`.
- **Fonts.** The font metrics are decoded by the module's `decode_font` when it exports one.
  Otherwise the runtime uses a built-in parser (MFNT, the built-in legacy font layout, or BFFNT).

### 3.12 Map

Map configuration is a large subsystem, parsed in `ParseManifestJson` (the per-area part is
`ParseMapAreasJson`):

- `map.atlas`, `cell`, `style{…}`, `icons{…}`, `areas{…}` and `areas_src`. These are read **only
  when** `map.areas` or `map.areas_src` exists.
- **`areas_src` (runtime 12).** A `module:` key whose bytes are a JSON object in the same shape as
  `map.areas`. The module generates it through its data extension; the runtime fetches and
  parses it on a worker thread and then replaces the areas once
  ([ARCHITECTURE.md §2.10](ARCHITECTURE.md#210-module-generated-data-runtime-12)). The inline
  `areas` are the authored template shown until then, and stay in use if the fetch fails. The
  module needs the data extension, and the package should declare `"min_runtime": 12`.
- Each area can carry:
  - `geo` / `image`, and the bounds `min` / `max`;
  - `layers`, `room_categories`, `icons`, `dynamic_markers`, `labels`;
  - `occluders`, `vignettes`, `camera_rects`, `overview_regions`.
- `map.zone_area` and `map.rooms` are used by room-sprite maps.

Real examples:

```json
"areas_src":"module:dread:areas"                                                   // MetroidDread
"s010_cave":{"geo":"module:dread:map/s010_cave.geo","layers":[{"geo":"module:dread:map/s010_cave.water.geo","kind":"water",…}],…}  // MetroidDread template (excerpt)
{"group":"pins","count":30,"x":"pin_x{i}","y":"pin_y{i}","kind":"pin_kind{i}","hide_when_kind":0,"icon_default":"pin_8","size":70} // LinksAwakening dynamic marker (excerpt)
```

The style keys and their defaults are in the `MapStyle` struct in `mod_types_map.h`.

**Map widget extras (runtimes 14, 22, `ParseMapWidgetExtras`).**

| Key | Type | Default | Description |
|---|---|---|---|
| `image_bind` | text point | — | Names the area's base picture (any image source), drawn over the area's world box like the area's own `image` and overriding it. Empty or missing = the area's own |
| `overlays` | array | — | Pictures placed in world space, over the base picture and under the markers; they pan and zoom with the map. Each has `src` or `src_bind` (a text point naming the key; wins when set), the world box `x0`, `y0`, `x1`, `y1` (the top edge is at the larger y), `show_bind` (gate) and `opacity` (0–1, default 1). Since runtime 24, `mask_bind` (a text point naming an image): that image's alpha, stretched with bilinear filtering over the box, multiplies the overlay's alpha, for example a fog of war the module reads back off the GPU (MODULE_GUIDE §2.7). An empty or missing point draws the overlay unmasked; a named mask that has not loaded yet draws nothing; a turned view (`view_rotate_bind`) skips a masked overlay. An entry without a source or with an empty box is ignored with a warning While a replacement `src_bind` / `src_detail_bind` picture or `mask_bind` mask is still decoding, the overlay keeps drawing the one it last drew (the very first load stays off). `src_hold` (25; bool, default true): false turns that hold off, so a pending or failed replacement draws nothing, for overlays whose source changes identity. |
| `view_rect_x0_bind`, `view_rect_y0_bind`, `view_rect_x1_bind`, `view_rect_y1_bind` | names | — | A bound default view in world units: when all four resolve, the base view (zoom 1, no pan) fits that rect instead of the whole area. Only some of the four: ignored with a warning |
| `view_rect_pad` | number | 0 | Padding around the view rect, in world units |
| `label_offset` | `[right, up]` px | `[12, 24]` | Since runtime 15: the area name's offset from the widget's bottom-left corner |
| `marker_rotate_bind` | name | — | A published angle in degrees, clockwise, that turns the live follow-marker's picture (`marker_src`) about its anchor — a map heading, where 0 points up on a north-up map. Missing or non-finite = 0 |
| `view_rotate_bind` | name | — | Since runtime 22: a published angle in degrees that turns the *whole map view* clockwise about the widget centre (a compass minimap whose up is the camera — publish the negated camera yaw). The base picture, `image_bind` and `overlays` turn and clip to the widget rect; markers, labels, pins and dynamic markers keep their map position but stay upright; a `marker_rotate_bind` heading becomes relative to the turned map, so it still points the right way; taps, drags and pinches are mapped back into the map frame before anything else uses them. Missing or non-finite = 0 (north-up); older runtimes ignore the key and draw north-up |

A turned view is repainted on the CPU whenever the bound angle changes, so publish it rounded to
whole degrees and only when it actually moves — an 800 px window over native tiles costs several
times what an unturned repaint does. A wrong JSON type for `image_bind`, `marker_rotate_bind` or
`view_rotate_bind` is skipped with a warning rather than failing the manifest.

```json
{"type":"map","rect":[0,0,1240,1080],"area":"overworld","pan_zoom":true,
 "image_bind":"map.base_key",
 "overlays":[{"src_bind":"map.weather_key","x0":0,"y0":0,"x1":4096,"y1":4096,"show_bind":"weather.on","opacity":0.6}],
 "view_rect_x0_bind":"party.min_x","view_rect_y0_bind":"party.min_y",
 "view_rect_x1_bind":"party.max_x","view_rect_y1_bind":"party.max_y","view_rect_pad":64,
 "on_map_tap":"map_tapped"}
```

A map tap publishes `@map_tap_x` / `@map_tap_y` and bumps `@map_tap_seq` (runtime 14), which a
module can read to tell a new tap from the last one.

A compass minimap that turns with the camera (runtime 22, illustrative — not from a shipped
package):

```json
{"type":"map","rect":[0,0,800,800],"area":"overworld","follow_window":900,
 "marker_src":"file:arrow.png","marker_rotate_bind":"player.yaw_deg",
 "view_rotate_bind":"camera.turn_deg"}
```

**Per-slot dynamic markers (runtimes 14, 22).** A `dynamic_markers` entry can style each slot
from array points, with `{i}` replaced as in `x` / `y` / `kind`:

| Key | Default | Description |
|---|---|---|
| `icon_src_bind` | — | Text point naming an image key; when non-empty the slot draws that picture instead of its atlas icon (a portrait). A picture still loading draws nothing |
| `size_world` | 0 | Marker size in world units, so it scales with zoom; 0 = the pixel `size` |
| `bar_bind`, `bar_max_bind`, `bar_max` | —, —, 100 | A bar under the icon: value / max |
| `bar_color`, `bar_bg`, `bar_h` | green, `#C0000000`, 0 | Bar colours; `bar_h` px tall (0 = an eighth of the icon, at least 3) |
| `dim_bind` | — | Gate: the slot draws dimmed |
| `frame_color_bind`, `frame_px` | —, 0 | Int point holding an ARGB frame colour (0 or missing = no frame); thickness in px (0 = a sixteenth of the icon, at least 2) |
| `tint_bind` | — | Int point holding an ARGB colour that multiplies the icon (0 or missing = none) |
| `frames` | — | Since runtime 22: image keys (up to 256) cycled on the clock — every slot draws `frames[(t / frame_ms) % n]` instead of its icon / `icon_src_bind` picture; per-slot `tint_bind` still applies (one flame serves every pin colour). A frame not yet decoded falls back to the slot's own picture |
| `frame_ms` | 100 | Since runtime 22, with `frames`: milliseconds per frame, clamped 1–60000 |
| `pulse` | — | Since runtime 22: `{"period_ms": P, "alpha": [lo, hi], "scale": [lo, hi], "mode": "breathe" \| "grow"}` (each number 0–8, `period_ms` clamped 1–60000). `breathe` (default): alpha and scale cosine between lo and hi. `grow`: size lo→hi over the first 75% of the period, alpha hi→0 over the last third (a quest-marker ring). Multiplies the slot's own `opacity` and size |

```json
{"group":"units","count":24,"x":"unit{i}.x","y":"unit{i}.y","icon_src_bind":"unit{i}.portrait",
 "size_world":48,"bar_bind":"unit{i}.hp","bar_max_bind":"unit{i}.hp_max","dim_bind":"unit{i}.done",
 "frame_color_bind":"unit{i}.team_color"}
```

Animated markers (runtime 22, illustrative — not from a shipped package):

```json
{"group":"torches","count":8,"x":"torch{i}.x","y":"torch{i}.y","icon_default":"pin_flame",
 "frames":["pin_flame_a","pin_flame_b","pin_flame_c"],"frame_ms":120}
{"group":"quest","count":4,"x":"quest{i}.x","y":"quest{i}.y","icon_default":"pin_quest",
 "pulse":{"period_ms":900,"alpha":[1.0,0.0],"scale":[1.0,1.6],"mode":"grow"}}
```

**`map.style` atlas naming, blink and pin keys (runtime 15).** The defaults are the conventions of
the Metroid Dread minimap atlas, so a package that sets none of them draws as before. A marker's
own `open_icon`, `collected_icon`, `collectible` or `structural` still wins.

| Key | Default | Description |
|---|---|---|
| `door_prefix` | `"Door"` | Icons starting with this are doors |
| `structural_prefixes` | `["Door", "Blockage"]` | Icons starting with any of these are structural (drawn at `door_icon` size) |
| `door_closed_suffix`, `door_open_suffix` | `"Closed"`, `"Open"` | An opened door `<base><closed>` shows `<base><open>` |
| `door_opened_left`, `door_opened_right` | `"DoorOpenedL"`, `"DoorOpenedR"` | The opened cell for a door ending in `L` / `R` |
| `collected_suffix`, `collected_fallback` | `"Adquired"`, `"ItemAdquired"` | A collected item shows `<icon><suffix>`, else the fallback (the spelling is the atlas's) |
| `collectible_kind` | `"Items"` | Markers of this kind are collectibles |
| `item_blink_period`, `item_blink_low` | 72, 0.45 | Uncollected-item blink: period in ticks, lowest alpha |
| `player_blink_period`, `player_blink_low` | 48, 0.55 | The atlas player marker's pulse |
| `pin_outer`, `pin_inner`, `pin_core` | 22, 18, 8 | The fallback player pin (no atlas cell): two diamonds of these radii and a square core, px (0–256) |

**Map tint (runtime 27).** Since runtime 27, on a map widget, `tint`, `tint_bind` and `tint_colors`
multiply the base picture only (the area image, including its turned and cross-faded forms). Markers, pins, labels,
overlays and the live marker are not tinted. The tint's alpha scales the base picture's opacity.
A time-of-day colour on the map is one `tint_bind` on a clock-derived index. An older runtime
leaves the map untinted, a cosmetic fallback (§6). See §3.14 for the keys, §3.15 for `tint_blend`.

### 3.13 Gestures: swipes, hold and drag (runtimes 14–16)

**Swipes** (`mod_input_swipe.h`). A widget with `on_swipe_left` / `on_swipe_right` (runtime 14)
or `on_swipe_up` / `on_swipe_down` (runtime 15) runs that action once when a single finger that
landed on it travels at least `swipe_px` (default 60) along one axis and lifts.

- **Direction lock.** When the finger leaves the 12 px tap slop, a start with |dx| > 2|dy| is a
  horizontal candidate and |dy| > 2|dx| a vertical one, each only if the widget has an action on
  that axis. The swipe then owns the gesture; anything else disarms it, so vertical drags keep
  scrolling lists. A vertical swipe is never armed over a scroll region that can scroll.
- **Speed.** The distance must be reached within 600 ms of the lock. It fires at the lift, if the
  lift point still qualifies; that lift is not a tap.
- **Target.** The topmost swipe widget under the finger, chosen independently of `on_tap` (a
  card-sized swipe area under small buttons). An `input_block`, a map or a `pan_zoom` widget
  above it stops the swipe; a swipe never arms on a draggable widget.
- **Cancelled** by a second finger, a page transition or change, a fired hold, or a drag.
- **Haptic:** the `swipe` kind (default `light`).

```json
{"type":"rect","rect":[0,120,1240,840],"on_swipe_left":"next_tab","on_swipe_right":"prev_tab","swipe_px":80}
```

**Hold and drag on one widget (runtime 16).** A hold can now arm on a draggable widget, either its
own `on_hold` or an `on_hold` widget drawn above it. If the finger leaves the tap slop before
`hold_ms`, the hold is cancelled and the drag starts. If the hold fires first, that touch does
not drag and its lift is no tap. `on_hold` carries no payload; use `{i}` for per-item actions.

```json
{"type":"image","rect":[40,200,96,96],"repeat":20,"repeat_dx":100,"draggable":true,
 "payload":"{i}","select_group":"bag","on_hold":"inspect_{i}","hold_ms":500}
```

**Refused module actions (runtime 16).** A `module` action whose `on_action` returns false (or
throws) is refused: the `refused` haptic plays, nothing after it runs, and the log says
`DSMod: action '<name>' refused: module declined '<action>'`. Combined with `@sel:` / `@drag*`
being published before the taps (§3.3), an `enabled_bind` can judge a drop before it happens:

```json
"derived": [{"name":"drop_ok","cmp":"ne","a":"@drag_payload","b":"bag.held_slot"}],
"actions": {"drop_on_slot": {"kind":"module","action":"bag.move","argument":"$payload","enabled_bind":"drop_ok"}}
```

### 3.14 Text: outline, colour spans, boxes, grouped numbers, paged fonts, slant (runtimes 14–17, 22)

| Key | Type | Default | Since | On | Description |
|---|---|---|---|---|---|
| `outline` | colour | none | 15 | game-font text | An outline ring around each glyph |
| `outline_px` | int px | 2 | 15 | game-font text | Ring width, 0–12; read only with `outline` |
| `rise` | number px | 0 | 15 | game-font text | Digit *i* is drawn *i* × `rise` px higher, like a HUD number that steps upward (−8 to 8) |
| `color_markup` | bool | false | 14 | label, value | `{c:#AARRGGBB}…{/c}` colour spans. Tags must use exactly eight hex digits. Wrapping and `max_lines` never cut a tag, and an open span is closed before the ellipsis |
| `outline_copy` | bool | false | 15 | label, value | Marks an outline or shadow copy of another label: with `color_markup` it lays out the tags like the main copy but draws everything in its own colour |
| `auto_w` | bool | false | 17 | label, button | The width follows the text. The declared `w` is the minimum |
| `pad` | int px | 0 | 17 | label, button with `auto_w` | Padding around the text. On a **value** widget `pad` still means zero-padding |
| `group` | bool | false | 17 | value | Thousands separators (`12,345`, `-1,234`; with `pad: 6`, `1234` shows `001,234`). With `max_sep` + `max_bind` the maximum is grouped too |
| `group_sep` | string | `","` | 17 | value | The separator, e.g. `"."`, `" "` or `""` |
| `slant_deg` | number, degrees | 0 | 22 | game-font and built-in text | Lean the glyphs forward by this many degrees (−30..30), sheared about the baseline — a BFLYT text pane's italic. Advances and measuring are unchanged; a line's top overhangs to the right by `cap_height × tan(slant)` |
| `italic` | bool | false | 22 | game-font and built-in text | `true` sets the common 9° lean; `slant_deg` wins when both are set |

- **`auto_w` on a button.** With `"align": "center"` the box grows about the declared rect's
  centre and is text + 2·pad wide; otherwise it grows from the left edge and is `text_inset` +
  text + `pad` wide. `y` and `h` keep their declared values.
- **`auto_w` on a label.** The box sits around the text at its anchor and reaches `pad` px past
  it on every side; a wrapped label is as wide as its widest line. The label's `bg` is drawn
  behind the text (a capsule with `"pill": true`). Taps, dirty rects and drawing all use the
  measured box.
- **`max_lines`** (older key, behaviour unchanged): the last kept line ends in `…` when the font
  has U+2026, else `...`, trimmed so the ellipsis fits. With `auto_w`, the box measures the
  lines after they are cut.

```json
{"type":"value","rect":[132,48,0,0],"bind":"wonder.lives","text_scale":8,"color":"#FFFFFFFF","pad":2,"outline":"#FF232723","outline_px":4,"rise":0.6}  // SuperMarioWonder
{"type":"label","rect":[40,300,0,0],"bind_text":"quest.title","color_markup":true,"wrap_width":600,"max_lines":2}
{"type":"button","rect":[300,20,0,48],"text":"Items","align":"center","auto_w":true,"pad":18,"pill":true,"bg":"#FF2E7D32"}
{"type":"value","rect":[40,160,0,0],"bind":"wallet.money","group":true,"suffix":" G"}
{"type":"label","rect":[60,500,0,0],"text":"Tip of the day","italic":true,"color":"#FFFFE08A"}
{"type":"value","rect":[60,560,0,0],"bind":"combo","slant_deg":12,"text_scale":6}
```

The second label's `bind_text` might hold `"Bring {c:#FFFF4040}3 apples{/c} home"`. The last two
examples (runtime 22) are illustrative; no shipped package uses `slant_deg` / `italic` yet.

**Text scale (runtime 27).** A label, value or button caption can take `scale_bind` and `pivot`, the
same two keys an image uses since runtime 16 (§3.15). `scale_bind` names a point whose value is the
scale × 1000: 1000 is the normal size, 1500 is one and a half times, 0 draws nothing. The value is
clamped to 0–16000 (0× to 16×). A missing point is 1000, so the text draws as if the key were
absent. `pivot` is the point the text grows and shrinks about, in pixels from the rect's top-left
corner. Without it the pivot is the middle of the drawn text: horizontally the middle of the
measured line (for a left-aligned widget that is x plus half the width, for a centred one x, for a
right-aligned one x minus half the width), vertically the middle of the line box; a multi-line
label uses the middle of the whole block.

- Every glyph is drawn larger or smaller from the same font picture, so scaled text stays crisp
  and no offscreen buffer is used. The distance between glyphs, the outline ring, the rise,
  inline icons and the built-in font's cells scale with it.
- Layout does not change: wrapping, alignment, `fit_text` and the measured width are worked out
  at the normal size, then the result is scaled about the pivot. Neighbouring widgets do not move.
- The redrawn area covers the larger of the scaled and the normal size, so shrinking still
  clears the old pixels. Taps keep the normal rect: a button popped to 1.5× is still pressed
  inside its own rect. A single `{i}` in `scale_bind` expands as in other binds.
- **Cost when unused.** A widget without `scale_bind` pays one empty check per draw; the glyph
  loop is unchanged at scale 1.
- **`min_runtime`.** An older runtime ignores `scale_bind` and `pivot` on text, so it draws at its
  normal size. That is a cosmetic fallback, so a package may leave it to degrade (§6). A `pulse`
  value (§3.10) that also drives an image `scale_bind` needs `min_runtime` 27: an older runtime
  reads the pulse entry as 0 (no form, `add` default 0), and an image at scale 0 draws nothing.

```json
{"type":"value","rect":[40,20,120,24],"bind":"coins.shown","group":true,"scale_bind":"coins.pop"}
```

This line is an illustration, not from a shipped package. Pair `scale_bind` with a derived
`pulse` value (§3.10) for a label that pops.

**Paged font atlases (runtime 17, `mod_font_pages.cpp`).** With `{p}` in `font_atlas` and
`font_page_h` > 0, the atlas is split into pages of `font_page_h` rows. Glyph y counts down
through the pages stacked top to bottom (page = y / `font_page_h`), so a module's `decode_font`
still reports y in the virtual stacked atlas.

- Page `p` is loaded from `font_atlas` with `{p}` replaced by `p`: a `module:` image or a package
  or romfs picture. It loads on a worker the first time one of its glyphs is drawn; until then
  that glyph draws blank, and the page repaints when it lands.
- Pages share an LRU capped at 32 MiB. A page drawn within the last 250 ms is never evicted; a
  page that does not fit is retried after 1 s; a failed page is retried at most 5 times.
- Each page must be ≤4096×4096 and ≤16 MiB; 1024×1024 (4 MiB) is a good size.
- Without `{p}` or `font_page_h` the font is one atlas, as before. BFFNT fonts are not paged.

```json
"font":"module:game_font_metrics","font_atlas":"module:game_font_page_{p}","font_page_h":1024
```

**Text colour (runtime 27).** Since runtime 27, a label, value or button can take `tint`, `tint_bind` and
`tint_colors`, the same three keys image and pips use since runtime 16 (§3.15). The tint replaces
`color` as the colour of the text. `tint_bind` names a point, and its value picks an entry of
`tint_colors` (0 is the first). When the value is missing, negative or past the end of the list,
the text uses `tint` if the widget has one, otherwise `color`.

- Colour markup spans (`{c:#AARRGGBB}`, above) still override the tint for their own characters.
- A button's frame or pill border keeps `color`; only its caption is tinted. The outline colour
  of a text widget is unchanged. An `outline_copy` widget that declares a tint is drawn in the
  tint: the tint replaces `color` on whatever widget declares it.
- **Cost when unused.** A widget without these keys pays one empty check per draw
  (`tint_colors`).
- **`min_runtime`.** An older runtime ignores them on text, which is drawn in `color`. That is a
  cosmetic fallback, so a package may leave it to degrade (§6).

### 3.15 Images, bars and views (runtimes 15–16, 21)

All keys are optional; without them a widget draws exactly as before.

| Key | Type | Default | Since | On | Description |
|---|---|---|---|---|---|
| `rotate` | degrees | 0 | 16 | image | Fixed rotation, clockwise, about `pivot` |
| `rotate_bind` | name | — | 16 | image | Degrees added to `rotate` (missing = 0) |
| `scale_bind` | name | — | 16 | image; label, value, button text (27, §3.14) | Scale × 1000 (1000 = 1×), about `pivot`, clamped to 0–16×; missing = 1× |
| `pivot` | `[x, y]` px | rect centre (text: middle of the drawn text) | 16 | image; label, value, button text (27) | Rotate and scale centre, from the rect's top-left |
| `tint` | colour | unset | 16 | image, pips, bar `image`; label, value, button text and map base picture (27, §3.14, §3.12) | Multiplies the texels. Replaces `color` as an image's tint and as the lit pips' colour (unlit pips still use `bg`); tints a bar's `image` (default white) |
| `tint_bind` | name | — | 16 | same | Index into `tint_colors`; out of range or missing falls back to `tint`, then `color` |
| `tint_colors` | colour array | `[]` | 16 | same | The colours `tint_bind` picks from |
| `tint_blend` | bool | false | 27 | any widget with `tint_colors` | A fractional bound value blends between its two neighbouring colours (see below) |
| `fill` | `"stretch"` / `"tile"` / `"slice"` | `"stretch"` | 16 | image, bar `image` | `tile` repeats the source region at its own pixel size from the top-left, clipped; `slice` is a 9-slice |
| `slice` | `[l, t, r, b]` source px | `[0,0,0,0]` | 16 | same | 9-slice insets. Corners keep their size and shrink in proportion when the rect is smaller than two corners |
| `fill_dir` | `"right"` / `"left"` / `"up"` / `"down"` | `"right"` | 16 | bar | The side the bar fills from |
| `image` | image source | — | 16 | bar | A picture for the filled part instead of flat `color`; uses `src_rect`, `fill`, `slice`, `tint`. With stretch or tile the picture spans the bar and the fill reveals it; with slice the 9-slice is laid out on the filled part. Unloadable = `color`. The frame is still drawn in `color` (`frame: 0` turns it off) |
| `view_zoom_bind`, `view_cx_bind`, `view_cy_bind` | names | — | 15 | non-map `pan_zoom` | The view's bound home: zoom (clamped to `min_zoom`–`max_zoom`) centred on (cx, cy) in 0–1 of the picture. All three are required, else ignored with a warning |
| `view_reset_bind` | name | — | 15 | same | A change snaps the view to its home even if the user moved it |
| `pan_bounds` | `[u0, v0, u1, v1]` | whole picture | 21 | `pan_zoom` image | Limits the pan/zoom window to this part of the picture (fractions of `src_rect`, each clamped 0..1), instead of the whole picture. The bound default view and `view_custom:<id>` follow the same bounds. Ignored, with a warning, when it is not four numbers, is inverted (`u1<=u0` or `v1<=v0`), or is on a widget that is not a `pan_zoom` image |

- **Transforms.** `spin` adds to the angle; `flip_x` / `flip_y` mirror the picture before it is
  turned; `src_rect` and pan/zoom crop as before. `fill_bind` (the bottom-up gauge) ignores the
  transform keys. With a transform, the filled picture is built at the rect's size and turned as
  a whole. Taps still use the unrotated rect; the redraw box is the transformed bounding box.
- **Bound home view.** It is where a new view starts, where `view_reset` and `view_idle_ms`
  glide back to, and `view_custom:<id>` is 1 while the view is away from it. When the bound home
  changes, a view still at its old home follows; a view the user moved stays put until
  `view_reset_bind` changes. A map widget uses `view_rect_*_bind` instead (§3.12).
- **Rendering path.** Image, pips, bar and chart always draw on the CPU canvas, also with
  `gpu_composite`, so these keys need no fallback.
- **`tint_blend` (runtime 27).** With `tint_blend: true` (any widget with `tint_colors`: image,
  pips, bar, label, value, button, map), a fractional bound value blends between its two
  neighbouring colours: 1.5 is the middle of `tint_colors[1]` and `tint_colors[2]`. Each channel,
  alpha included, is mixed separately and rounded to the nearest whole value. The float form of
  the point is read first, so an eased value (§3.10) keeps its fraction. Values from -1 up to the
  last index plus 1 are clamped to the first or last colour; with four colours (last index 3),
  -1 to 0 is `tint_colors[0]` and 3 to 4 is `tint_colors[3]`, so an overshooting eased bind such
  as `back_out` keeps the end colour. A value below -1 or above the last index plus 1 uses the
  usual fallback (`tint`, then `color`). Without `tint_blend` the
  bound value is truncated to a whole index, so 1.7 picks `tint_colors[1]`. An older runtime
  ignores the key and picks whole entries, a cosmetic fallback (§6).
- **CPU and GPU.** A translucent tint can differ slightly between the CPU and the GPU path during a
  cross-fade; an opaque tint matches exactly.

```json
{"type":"image","rect":[100,40,8,60],"src":"file:hand.png","rotate_bind":"clock_deg","pivot":[4,56]}
{"type":"pips","rect":[10,10,24,24],"src":"file:heart.png","bind":"hp","max":10,"tint_bind":"hp_low","tint_colors":["#FFFFFFFF","#FFFF4040"]}
{"type":"image","rect":[20,20,300,120],"src":"file:panel.png","fill":"slice","slice":[12,12,12,12]}
{"type":"bar","rect":[20,200,24,120],"bind":"stamina","max":100,"fill_dir":"up","image":"file:stamina_fill.png","fill":"slice","slice":[0,6,0,6],"bg":"#40000000","frame":0}
{"type":"image","rect":[0,0,1240,900],"src":"file:world.png","id":"world","pan_zoom":true,"max_zoom":4,"view_zoom_bind":"world.zoom","view_cx_bind":"world.cx","view_cy_bind":"world.cy"}
{"type":"image","id":"field_map","rect":[0,0,1240,900],"src":"file:img/map_sheet.png",
 "pan_zoom":true,"min_zoom":1,"max_zoom":6,"pan_bounds":[0.08,0.05,0.92,0.95],
 "view_zoom_bind":"map.zoom","view_cx_bind":"map.cx","view_cy_bind":"map.cy"}
```

The last example (`pan_bounds`, runtime 21) is illustrative; no shipped package uses it yet.

Text and map tint, and `tint_blend` (runtime 27, illustrative; no shipped package uses them yet):

```json
{"type":"label","rect":[40,60,200,20],"text":"Low!","tint_bind":"hp.state","tint_colors":["#FFFFFFFF","#FFFF4040"]}
{"type":"map","rect":[0,0,640,480],"area":"overworld","tint_bind":"tod.f","tint_blend":true,"tint_colors":["#FF8090C0","#FFFFFFFF","#FFFFC890","#FF6070A0"]}
```

A `pan_zoom` widget's view, as drawn, is also published every tick as `@view_zoom:<id>` /
`@view_pan_x:<id>` / `@view_pan_y:<id>` (runtime 22, §3.3), next to `view_custom:<id>`, and a
native module can read the same three through `get_f64` from its own `sample()`
(MODULE_GUIDE.md §1.3). Runtime 25 adds the gesture's own live finger the same way:
`@view_touch_x:<id>` / `@view_touch_y:<id>` (canvas px, absent with no finger down) and
`@view_touch_down:<id>` (1/0, always answered) -- read-only, for an effect drawn under the
finger during a stroke, not for panning.

### 3.16 Chart widget (runtime 17, `mod_chart.h`)

`"type": "chart"` shows the recent history of a value. Each chart has its own ring buffer,
sampled on the tick thread for every page, so the history is already there when the page opens.

| Key | Type | Default | Description |
|---|---|---|---|
| `bind` | name | — | The value to sample (int or float point, derived value, module output, flag). An unresolved sample is skipped |
| `samples` | int | 60 | Ring length, 2–1024. The newest sample is at the right edge |
| `interval_ms` | int | 1000 | Time between samples, 16–3 600 000, on a monotonic clock. After a pause the chart takes one sample, not a burst |
| `style` | `"line"` / `"bar"` | `"line"` | A 2 px line, or one bar per sample slot (1 px gap when there is room) |
| `min`, `max` | number | auto | Vertical range; a missing bound uses the smallest or largest sample shown. A flat series is centred |
| `color`, `bg` | colour | `#FFE6ECF2`, transparent | Line or bar colour; background |

The buffer is keyed by the widget's `id`, else `"<page id>#<index on the page>"`, and
`@chart:<key>` publishes the number of samples taken. A chart inside a `repeat` template is not
sampled.

```json
{"type":"chart","id":"hp_hist","rect":[20,600,400,120],"bind":"hp","samples":120,"interval_ms":500,"min":0,"max":100,"color":"#FF7CFC00","bg":"#40000000"}
```

### 3.17 Controller navigation (runtime 17, `mod_nav.cpp`)

A chord on the game controller toggles a **focus mode** on the companion page. The D-pad (or the
left stick's directions) moves the focus among the page's tappable widgets, repeating after
400 ms and then every 120 ms; **A** taps the focused widget at its centre through the normal tap
path; **B** or the chord again leaves. While the mode is on, the game sees a neutral pad, except
buttons the companion itself presses through a `button` action. The mode also ends when the
second screen goes away; a page change keeps it on and refocuses the first widget. On a page
with nothing to focus the chord does not enter the mode, and the game keeps its pad, chord
included.

**Default.** Without a `nav` key, focus mode is on only for a package whose `min_runtime` is 17
or higher (from `manifest.json` or `package.json`). An older package keeps its controller
behaviour unless it opts in with `"nav": true` or a `nav` object; an object opts in even without
`enabled`.

Tappable means a visible widget with `on_tap`, `select_group`, or `drop_action` +
`accept_group`, whose centre a tap would reach (not under an `input_block` or popup). Scroll-list
rows count; moving past the visible rows scrolls the list by one row.

| Key | Type | Default | Description |
|---|---|---|---|
| `nav` | bool / object | see **Default** | `true` or an object opts in; `false` or `{"enabled": false}` opts out: no chord, no frame, no pad suppression |
| `nav.enabled` | bool | true (inside an object) | As above |
| `nav.toggle` | string | `"LS+RS"` | Two or more buttons joined by `+`: A B X Y L R ZL ZR Plus Minus DUp DDown DLeft DRight (or Up/Down/Left/Right), LS/RS (also L3/R3, StickL/StickR); case-insensitive. Invalid: warning, default kept |
| `nav.color` | colour | `#FFFFC107` | Focus frame colour |
| `nav.frame` | int px | 3 | Frame width; ≤ 0 fills the rect |
| `nav.src` | image source | — | Drawn over the focused rect instead of the frame |
| `nav.haptic` | strength | none | Played when the focus moves (`haptics.nav` works too; needs `haptics` enabled) |
| page `nav_order` | string array | — | Focus order by widget id; a repeat template's own id (`"slot_{i}"`) stands for all its elements. Unlisted widgets cannot be focused. With it, every direction steps through the list (Down/Right next, Up/Left previous, wrapping); without it, the D-pad moves to the nearest widget in that direction |

The default chord is `LS+RS` because games rarely ask for both stick clicks at once, while ZL+ZR
is aim and fire in many games. The `@nav.*` values (§3.3) let a package draw its own cursor:
`@nav.active` (1/0; not published when opted out), `@nav.index` (−1 for none), `@nav.count`, and
the focused rect `@nav.x`, `@nav.y`, `@nav.w`, `@nav.h`.

```json
"nav": {"toggle":"ZL+ZR","color":"#FF4FC3F7","frame":4,"haptic":"light"},
"pages": [{"id":"items","nav_order":["tab_bag","tab_key","slot_{i}","close"],"widgets":[…]}]
```

### 3.18 Settings page and persisted flags (runtimes 15, 17)

**`persist_flags` (runtime 15, `mod_persist.cpp`).** An array of runtime flag names. Each listed
flag is written whenever a flag action changes it, and restored when the package loads, over the
`flags` default. The file is `<Eden data>/dualscreen/persist/<TITLEID>/<package>.json`, where
`<package>` is the manifest `name` (the mod folder name when empty) reduced to `[A-Za-z0-9._-]`.
It lives outside the package folder (so updates keep it) and outside the game's save data.

```json
"flags": {"map.labels": 1}, "persist_flags": ["map.labels"]
```

**`settings` (runtime 17, `mod_settings.cpp`).** A top-level array; each entry becomes one row of
a built-in page with id `@settings`.

| Key | Type | Default | Description |
|---|---|---|---|
| `flag` | string | required | The runtime flag the row changes (read as `@flag:<name>`) |
| `label` | string | the flag name | Row caption |
| `type` | `"toggle"` / `"choice"` | `"toggle"` | A toggle is 0/1; a choice is an index into `choices`. Unknown type: entry skipped |
| `choices` | string array | toggle: `["OFF","ON"]` | A choice needs at least 2 (else skipped); a toggle may rename OFF/ON with exactly 2 |
| `default` | int / bool | 0 | Initial value, clamped to the choices. A value in `flags` wins |

- Settings flags are persisted automatically, as if listed in `persist_flags`.
- The page has a title, a `< BACK` pill and one large row per entry; tapping a row steps to the
  next value (wrapping). It uses the package font when there is one, and has `no_auto_leave`.
- Open it with `{"kind":"page","page":"@settings"}`. BACK runs a page action to `@back`, which
  returns to the page shown when `@settings` opened; packages may use `@back` too.
- No page is generated when the package has no pages or defines its own `@settings` page. Avoid
  the generated ids: page `@settings`, actions `@settings:back` and `@settings:<flag>`, widgets
  `@settings.*`.
- Rows are ordinary buttons, so controller navigation (§3.17) works on them.

```json
"settings": [
  {"flag":"map.dark","label":"Dark map","type":"toggle","default":true},
  {"flag":"hud.size","label":"HUD size","type":"choice","choices":["Small","Medium","Large"],"default":1}
],
"actions": {"open_settings": {"kind":"page","page":"@settings","transition":"fade"}}
```

An older runtime ignores `settings`, and its `@settings` page action does nothing (there is no
such page), so declare `"min_runtime": 17` or keep the button harmless.

## 4. Per-build data file

`<BUILD16>.json` holds everything that depends on the exact executable. The keys `points`,
`symbols`, `spies`, `patches` and `metadata_anchor` are read **only** from this file, never from
`manifest.json`.

### 4.1 `points` (`ParsePoints`)

| Key | Meaning |
|---|---|
| `type` | `u8`, `s8`, `u16`, `s16`, `u32`, `u64`, `s64`, `f32`, `bool`, `string`/`utf16`, `cstring`, `utf32`. **Unknown types become `s32` silently** |
| `addr` | A single address token: `"main+0x…"`, `"abs0x…"` or `"0x…"` |
| `ptr` | Hop list. The first hop is the base address; each later hop dereferences and adds. Object hops: `{offset, stride, index / index_bind, list_next, list_node_at, static_fields}` |
| `offset` | Added after the last hop |
| `count`, `count_bind`, `stride` | An array, published as `name0..nameN-1`. `"$i"` in a hop is the element index |
| `shift`, `mask`, `bit`, `popcount` | Integer post-processing |
| `pointer` | Publish the value as an address |
| `find`, `class_name`, `player`, `array`, `text_scan`, `root` | Alternative address sources: pattern scan, IL2CPP class, and heap searches |

A chain with N dereferences needs N+1 entries, because the first entry is the base address and
is not read. A point without an address source is **dropped silently**.

```json
"seashell_count": {"type":"u64","ptr":["main+0x1CC0768"],"offset":"0x0","popcount":true}   // LinksAwakening
"dun_keys": {"type":"u8","ptr":["main+0x1CC11B0",{"offset":0,"stride":8,"index":"$i"},"0x0"],"offset":"0x0","count":10} // LinksAwakening
```

### 4.2 Other sections

| Key | Shape | Real example |
|---|---|---|
| `symbols` | name → `"main+0x…"` or `{class_name, method}` (IL2CPP) | `{"GetMaxHealth":"main+0xDF8260"}` (LinksAwakening) |
| `spies` | `[{name, symbol, reg}]`: capture a register when code runs (Dynarmic only) | |
| `patches` | `[{at, write:[hex u32…], why, optional}]`. Optional patches apply only with `EDEN_DSMOD_PATCHES=1` | `{"optional":true,"at":"main+0x11CDC38","write":["B4000280"],"why":"null-guard …"}` (MetroidDread) |
| `metadata_anchor` | Address token (IL2CPP) | |

## 5. Validation behaviour

| Situation | Result |
|---|---|
| Unknown keys | Ignored everywhere; there is no schema warning. This is also how an older runtime treats a newer key (§6) |
| Unknown widget `type` / point `type` / action `kind` | Becomes a label / becomes `s32` / action dropped. **All silent** |
| Unknown transition, easing, haptic or anim `from` | Falls back, with a warning |
| Wrong JSON type for a typed key (e.g. `"pad":"3"`, `"hide_eq":"1"`, a sequence without `steps`) | The parser throws, and **the whole package is rejected** with "DSMod: ignoring invalid package …". Discovery moves on to the next folder |
| JSON syntax error | The folder is skipped; the error is logged |
| `package.json` or `manifest.json` over 4 MiB (4 194 304 bytes), or over 8 MiB when `min_runtime` (the larger of `manifest.json` and `package.json`) is 27 or more | The Android installer refuses the archive. A package installed another way is not read: it does not load, and only the log says why. `tools/build_dualscreen_package.py` and `tools/compact_zip.py` refuse it, measuring the manifest in the compact form a release archive ships. A file over 4 MiB also needs `"min_runtime": 27` in `package.json` itself, which an older installer reads; the builder writes the larger `min_runtime` there |
| Per-build data file (`<BUILD16>.json`, `data.json`) over 4 MiB (8 MiB with `min_runtime` 27) | Not read: the package loads without points. `tools/build_dualscreen_package.py` and `tools/compact_zip.py` refuse it |
| Malformed data file | Skipped. The package loads without points |
| `min_runtime` newer than the runtime | The "UPDATE EDEN DUO" page is shown, and scanning stops |

There is no standalone schema. Treat the C++ parser as authoritative: Eden Duo exposes it to
tools as `ParseDualScreenManifest` and `IsUsableDualScreenManifest` (`mod_runtime.h`), and the
surest check is to boot the game and read the log. `tools/build_dualscreen_package.py` checks the
package metadata and every `file:` reference, but not the manifest's semantics.

## 6. Runtime history and `min_runtime`

`DualScreenRuntimeVersion` is currently **24** (Eden Duo 1.3.5.1; 23 in 1.3.3–1.3.5; 22 in 1.3.0–1.3.2.2), with **module ABI 1 unchanged**.
Eden Duo 1.2.0 provides runtime 19, and 1.1.0 provides runtime 18. What each version adds to the
package format:

| Runtime | Added for packages |
|---|---|
| ≤ 10 | Unversioned: grow/shrink transitions, `page_binds` |
| 11 | Page `scrolls`, `module:` composite layers, `min_runtime` gating |
| 12 | `module:` byte sources (`load_data`), `map.areas_src` |
| 13 | `on_hold`, `hold_ms`, the `hold` haptic |
| 14 | `on_swipe_left` / `on_swipe_right`, `swipe_px`, the `swipe` haptic; map `image_bind`, `overlays`, `view_rect_*_bind`, `view_rect_pad`, per-slot dynamic-marker keys; `@map_tap_seq`; `color_markup` |
| 15 | `base:` and `aoc:` sources; `module_tick_hidden`; `persist_flags`; `on_swipe_up` / `on_swipe_down`; `view_zoom_bind` / `view_cx_bind` / `view_cy_bind` / `view_reset_bind`; `outline_copy`; button `border` / `text_inset`, pips `gap`, bar `frame`, map `label_offset`; the `map.style` door, collectible, blink and pin keys; more `{i}` fields. Also first released here: `outline` / `outline_px` / `rise` and `"L+R"` button chords |
| 16 | Hold and drag on one widget; refused module actions; `@sel:` / `@drag*` published before taps; image `rotate` / `rotate_bind` / `pivot` / `scale_bind`, `tint` / `tint_bind` / `tint_colors`, `fill` / `slice`; bar `fill_dir` / `image`; `@clock.*`, `@game.seconds`, derived `countdown` |
| 17 | `chart` widget; derived `expr`; `auto_w`, value `group` / `group_sep`; `{i}` in every repeat field; `font_page_h`; `nav`, page `nav_order`, `@nav.*`; `user:` source; `settings`, the `@settings` page and the `@back` target |
| 18 | Font refresh epochs; fitted/centered labels; image scrollbars; marker size caps; parser and rendering fixes |
| 19 | Format-2 guest helpers with separate RX code, main/code relocations and mailbox epochs; Ready/page/auxiliary helper lifecycle; exact bounded metadata reads and transactional reload validation. Metadata 4 MiB, plans 1 MiB, native libraries 64 MiB; ABI 1 unchanged |
| 20 | `button` / `button_neg` chords: an arbitrary analog stick vector (`LStick(x,y)` / `RStick(x,y)`) or a normalized two-axis diagonal alias (`LX+LY-`, …) as one token, and chords mixing sticks with buttons (a `+` right after an axis name is its sign, not a separator: a positive axis before another token needs `++`, e.g. `"LX++A"`); write-extension batches of up to 32 ops (16 before); a map widget's drawn view, `@map_view_cx` / `_cy` / `_ppw` / `_x` / `_y` / `_w` / `_h:<area>` (undocumented until now) |
| 21 | Device and emulator values: `@device.battery_present` / `battery_pct` / `charging` and `@perf.fps` / `speed_pct` / `frametime_ms` / `frametime_x10`, published for a package that names them and answered to a module's `get_i64` / `get_f64` regardless; image `pan_bounds`, limiting a `pan_zoom` picture's pan/zoom window to part of it |
| 22 | Map `view_rotate_bind` turns the whole view clockwise about the widget centre (markers, labels and pins stay upright; the pre-existing `marker_rotate_bind` becomes relative to the turned map); two-axis scroll regions (`axes`, `lock_axis`, `content_w[_bind]` / `content_h[_bind]`, widget `scroll_follow`, `@scroll_x` / `@scroll_max_x`); tap payload `"payload": "$tap"`; text `slant_deg` / `italic`; dynamic-marker `frames` / `frame_ms` / `pulse`; manifest `preload`; `@map_view_rot:<area>` and module read access to every `@map_view_*` key and to `@view_zoom` / `@view_pan_x` / `@view_pan_y:<id>` (also newly published), one tick behind |
| 23 | `sysfont:` source: the console's shared system fonts as TrueType bytes, real firmware only (empty otherwise), for Korean / Chinese text a game takes from the firmware; a module's `read_romfs` reads it |
| 24 | The module texture readback extension (with its render-target / sRGB / UNORM / redrawn selector flags) and the manifest's `module.texture_readback` (MODULE_GUIDE §2.7); map overlay `mask_bind` |
| 25 | Pane geometry: `@screen.pane_w` / `pane_h` / `orientation` / `mode`, published for a package that names them and answered to a module's `get_i64` / `get_text` regardless (same rule as `@device.*` / `@perf.*`). Optional alternate canvas `canvas_alt` (`{"w","h","when"}`) plus per-widget and per-scroll-region `rect_alt` and per-widget `wrap_width_alt` (a label's `wrap_width` swapped alongside `rect_alt`), the runtime switching canvases by aspect fit, debounced, with module state and the current page preserved. Virtual button tokens `L3` / `R3` (aliases `StickL` / `StickR`) for a `button` action. The `view_zoom_step` action: a generic map/image `pan_zoom` +/- zoom step about the view's own current centre, clamped to its zoom limits and follow/pan bounds, like a pinch of that size. A `pan_zoom` gesture's own live finger, read-only: `@view_touch_x:<id>` / `@view_touch_y:<id>` (canvas px, absent with no finger down) and `@view_touch_down:<id>` (1/0, always answered), next to `@view_zoom`/`@view_pan_x`/`@view_pan_y`. Module ABI 1 unchanged Image widget `src_hold: false` opts out of the last-known-good picture hold and cross-fade. Map overlays hold their last picture/mask while a replacement decodes; overlay `src_hold: false` opts out. |
| 26 | Wide alternate canvas `canvas_wide` (`{"w","h"}`) with the existing `rect_alt` / `wrap_width_alt`, chosen only on panes clearly wider than the default canvas (strictly wider and above the geometric mean of both aspects; portrait and square panes never); `canvas_alt` `"when": "wide"` accepted as an alias. Host value `@screen.canvas_alt` (the committed alternate choice). The built-in settings page lays out on the active canvas (its rects swap; its text scale stays the default canvas's). Module ABI 1 unchanged |
| 27 | Derived `ease` and `pulse` (§3.10), a bar bound to one fills from its float value, and the `back_out` easing (also in page transitions and clipped group slides, where it never overshoots the box). `tint` / `tint_bind` / `tint_colors` on label, value and button text (§3.14) and on a map's base picture (§3.12), and `tint_blend` for any widget with `tint_colors` (§3.15). Text `scale_bind` / `pivot` on label, value and button text (§3.14). The `restart_module` action (§3.7): a failed native module starts again from a button on the error page; refused when the package's guest hooks are installed, which needs a game restart. Page `anim_groups` (shared anims by box), anim `dist`, and anim `box_alt` (the group box on the alternate canvas). Package metadata (`package.json`, `manifest.json`, data json) up to 8 MiB; a file over 4 MiB needs `min_runtime` 27 or higher (§5). Module ABI 1 unchanged |

Runtimes 14 and 15 were first released together, so the outline, rise and chord keys, whose exact
version the source does not record, are listed under 15.

**Guidance.**

- A package that uses a key from runtime N should declare `"min_runtime": N` (in `manifest.json`
  and/or `package.json`; the larger wins). Declare the highest N among the keys you use.
- An older runtime ignores keys it does not know, so a newer key there degrades silently: a
  swipe does nothing, a `chart` is an empty label, an `expr` publishes 0. It shows the "UPDATE
  EDEN DUO" page only when `min_runtime` is higher than its own version; a package without
  `min_runtime` is loaded as far as that runtime understands it.
- Only declare a higher `min_runtime` when the package depends on the feature. A purely cosmetic
  key (an outline, a tint) may be left to degrade on older runtimes.
- Runtimes before 11 ignore `min_runtime` itself.


### Runtime 19 helper and metadata compatibility

Declare `min_runtime` at least **19** in the manifest and package metadata when using a
**format-2 load plan**. The effective minimum is the larger of the two declarations. Runtime
19 rejects an underdeclared format-2 plan before applying helper writes; runtime 18 gates a
correctly declared package and shows its update page. Format-1 plans retain their older runtime
compatibility. The 19 boundary does not add a controller binding router or a viewport API.

Runtime 18 reuses its 1 MiB plan bound when discovering helper metadata, even though
its UI can read larger manifests and its native loader accepts manifests up to 4 MiB. A helper
package with a manifest above 1 MiB must therefore declare **19**, including Luminescent
Platinum BD/SP (approximately 3.435 MB per manifest), so an older host cannot silently omit its
helper. Runtime 19 consistently bounds `package.json`, `manifest.json` and companion
JSON metadata at 4 MiB and checks exact reads. Actual load-plan JSON remains 1 MiB; native
libraries remain 64 MiB. These are per-file limits, not a total module heap quota.

Runtime 27 raises the metadata bound to 8 MiB for a package that declares `min_runtime` 27 or
higher (the larger of `manifest.json` and `package.json`); for any other package it stays 4 MiB.
The runtime applies this to `package.json`, `manifest.json` and the per-build data file, after the
`min_runtime` gate, so a package for a newer runtime still gets its update page. The Android
installer applies it to `package.json` and `manifest.json` only. Plans stay 1 MiB, native
libraries 64 MiB. An older runtime (26 or earlier) reads `manifest.json` and `package.json` with
its 4 MiB bound before it reads `min_runtime`: a larger file is skipped with a log line and no
update page. Its installer still reads `min_runtime` from `package.json` and refuses the package
as needing runtime 27, so declare it in `package.json` when a file is over 4 MiB.

Reload validates a temporary replacement and package minimum before shutting down the active
module. Invalid replacements preserve the current manifest. This does not replace game-build,
platform, optional capability or device validation.

### Runtime 18 layout details

Widget `rect`, `repeat_dx`, `repeat_dy` and `repeat_row_dy` accept decimal numbers rounded to the nearest canvas pixel (half values away from zero). This does not change integer memory addresses. Null label `text` reads as an empty string. `need_bind` accepts a leading `!`, including in repeat templates, consistently for drawing, taps and dirty tracking. Images may use `src_format`, `src_names` or `src_thresholds` without a placeholder `src`.

A scroll region accepts `bar_src` (thumb image) and `bar_track_src` (track image). Its existing colours remain fallback/background values. Dynamic map markers accept `size_max`: a positive canvas-pixel cap applied after zoom; 0 keeps their previous size behavior.

A module font decoder can refresh its glyphs by publishing integer `__font_epoch`. Missing means 0. A changed epoch starts a bounded decode retry, keeping the previous font until decoding succeeds. The host invalidates matching atlas pages and stale worker results after success. `EDEN_DSMOD_CAP_FONT_EPOCH` is a host capability; modules must not require it in their own capability mask. Set `min_runtime` to 18 if the package depends on these features. Eden Duo 1.1.0 includes runtime 18; Eden Duo 1.0.2 includes runtime 15.
