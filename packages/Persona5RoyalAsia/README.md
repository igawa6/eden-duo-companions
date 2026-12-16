# Persona 5 Royal (Asia)

The Asia companion supports title `01004B10157F2000` on game update 1.0.2.
Its companion version follows the main Persona 5 Royal package (currently 1.1.0).
It uses the shared Persona 5 Royal layout and reads art and text from the
player's own Asia game files. Text resolved from the `SC/` directory uses
the Simplified Chinese decoder. English files use the original decoder.
Live dialogue and Confidant text currently use the shared reader's English
glyph map. Their behavior in other game languages still needs device testing.

Both editions use the same 1240×1080 default layout. When the main package
includes a 1440×1080 wide layout, the Asia package inherits it unchanged.
Selecting that layout requires Eden Duo runtime 26 or later.

See the [Asia edition build instructions](../../tools/p5r/README.md#asia-edition).

## Credits

Atlus Script Tools contributors created the `P5R_CHS.tsv` encoding map used
to generate the decoder. The table is provided under GPL-3.0. [Pinned encoding map](https://github.com/tge-was-taken/Atlus-Script-Tools/blob/05483fe12f9c482ee17f38ded2e115f4c55015b3/Source/AtlusScriptLibrary/Charsets/P5R_CHS.tsv) · [Licence](https://github.com/tge-was-taken/Atlus-Script-Tools/blob/05483fe12f9c482ee17f38ded2e115f4c55015b3/LICENSE.txt)
