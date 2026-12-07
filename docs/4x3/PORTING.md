# Adapting Eden Duo companions for 4:3

## Available runtime interfaces

The manifest fields `canvas_w` and `canvas_h` set the logical coordinate system. This batch uses 1280 × 960. Eden Duo's **Fit** mode projects the canvas into the companion pane, including its touch coordinates. **Stretch** scales the picture to the pane using the same manifest geometry. [Eden Duo dual-screen settings](https://github.com/igawa6/eden-duo#dual-screen)

Runtime 25 publishes `@screen.pane_w` and `@screen.pane_h`, plus orientation and requested screen mode. It also supports `canvas_alt`, per-widget and per-scroll `rect_alt`, and per-label `wrap_width_alt`. The alternate canvas is selectable for portrait or narrower panes. The switch preserves the current page and module state. Native-rendered pages need their own responsive geometry, and repeats keep their declared spacing unless the layout updates it. A companion covering both 8:7 and 4:3 needs checks on both physical displays and in simulated mode. [Package Format](../PACKAGE_FORMAT.md) · [Eden Duo 1.4.0 runtime notes](https://github.com/igawa6/eden-duo/releases/tag/v1.4.0)

The Purah Pad release already demonstrates a companion designed for 4:3 handhelds. The seven variants here use the existing package format and require no emulator changes. [Purah Pad release](https://github.com/igawa6/eden-duo-companions/releases/tag/tears-of-the-kingdom-purah-pad-1.0.0-sickops)

## Layout practice

- Allocate the extra width by panel. A 1240 × 1080 source reduced uniformly to height 960 occupies about 1102 × 960. The remaining 178 pixels can extend flat backgrounds, widen the map viewport, or add list columns. Reflow each panel so both sides of a battle view keep a small intentional gap.
- Keep rounded caps, bevels, icons and portraits proportional. Stretch or tile the middle of a sliced plate and extend gradients across the panel. Inspect the source image, crop and final compositing layers for duplicate color strips or clipped edges.
- Move art, text anchors, selected states and hit areas together. Check both open and folded panels, the rightmost list item, and a scroll at its start and end. Use the same coordinates for repeat steps, scrolling clips, pointer hit tests and animation clipping.
- Retain the map's default magnification and marker projection when expanding its viewport. Check pan, pinch and recenter against the same map position. Test with overlays open and with the map at its smallest zoom.
- Preview Chinese labels at physical size on a small display. A label needs measured line height, a readable glyph size and a wrap width that matches its plate. Check a long name, an empty row, a value with units and a centered dialog button.
- Preserve the title ID, supported build IDs and ABI. Module-rendered geometry can need a source change even if the manifest looks correct. Read in-game text, maps and artwork from the player's ROMFS or firmware at runtime. [Contributor guidelines](../CONTRIBUTE.md#share-your-companion)

## Verification

Validate the ZIP structure, manifest dimensions, module declarations and library checksums before testing. Capture the physical gameplay and companion displays from the same game session. Verify a known save, navigation edges, gestures, the densest page, and the switches that expose alternate panels. Keep the tested game patch, device, runtime and capture scene with each result.
