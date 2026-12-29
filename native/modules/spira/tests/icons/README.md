# Local portrait checks

A party row asks for a single actor by game and name. Only the DSMod image
worker loads that actor's face. Missing content, a mismatched directory entry
or a malformed texture leaves the fallback initial or emblem visible. The
module keeps decoded pixels in memory for the lifetime of the view. It never writes
a texture to disk. The test images are synthetic.

The menu textures use a bottom-left origin. The reader reverses the source
row once when it creates the cached portrait. On Home, both games draw the
same 174 × 174 square. The renderer trims excess transparent headroom,
keeps the shoulders at the bottom and blends the silhouette onto the panel.
X uses the same crop and fallback initial in the Party and Battle rows.
The portrait fills the height of the row on the front line and in reserve.
On taller rows, the Overdrive percentage sits below its label.

X has seven distinct party faces in the save menu. Its eighth image shows
Rikku wearing a mask, so Seymour uses a fallback. In X-2, save portraits use
different file numbers for each character’s Mascot and Festivalist outfits.
The regular menu supplies missing faces, including Rikku and Paine as
Trainers and each character’s special dressphere. Unknown outfits stay
unidentified. A KO may retain the most recently observed outfit.

## Reader

The [DSMod host API](https://github.com/igawa6/peanuts-native/blob/dev/engine/peanuts/rt/mods/dsmod_module_abi.h)
provides range reads from the program and its add-on. The archive reader uses
the layout documented by the [Peanuts VBF reader](https://github.com/igawa6/peanuts-native/blob/dev/packer/vbf.py).
Each selected entry must match both its directory position and full member
path. The parser bounds raw and zlib blocks before decoding.

The Switch menu faces are 256 by 256 BC3 textures. The image reader checks
the Phyre header, dimensions, payload span and DXT5 tag before it reads the
top level. See the [Khronos Data Format Specification, chapter 18](https://registry.khronos.org/DataFormat/specs/1.4/dataformat.1.4.pdf#page=223)
for endpoint and alpha interpolation. The [Switch 1 tile order](https://github.com/igawa6/peanuts-native/blob/dev/engine/gfx/tex/nvn_deswizzle.h)
describes the GPU byte layout.

## Verification

From the repository root follow the [host build instructions](../../../../../packages/Spira/README.md#build-and-test). The icon
tests cover directory and range checks, incomplete compressed streams,
synthetic color and transparency endpoints, tiled offsets, all four corner
colors across both games and the alternate menu faces, edge clipping,
missing actors, job changes and cache reuse. The row tests draw the same
synthetic face on both Home screens and on X’s Party and Battle pages,
including reserves. They check the four corner colors and all four edges
with one, two and three visible allies.

For a live check, compare the current party with the game menu. Confirm the
faces and their orientation, swap members and change an X-2 job. Check that
a missing portrait leaves the correct initial or emblem. Keep the player's art local.

On a dual-screen Android handheld, the early X field row and both opening
battle portraits were upright. The two visible X-2 opening party portraits
also had their eyes above their mouths after the origin correction. Remaining
roster and costume combinations still need live verification.
