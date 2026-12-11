# Sonic Racing CrossWorlds companion 0.6.5

A second-screen companion for Sonic Racing CrossWorlds: the race standings with every racer's portrait, the course map with the racers on it, and your position, lap and time.

| Compatibility | Details |
| --- | --- |
| Game | Sonic Racing CrossWorlds, title ID `01006E001823C000`, game update 2.00 (`v786432`, main NSO build ID `D2B8094093CE27AE8C624765C054360F`) |
| Runtime | Companion runtime **23** or newer, Android arm64-v8a |

On any other game version the module does not load and nothing is read.

Tested on Peanuts Native on an AYN Thor (0.6.4; 0.6.5 adds putting the course map back without a second screen). Not tested on Eden Duo.

## This companion changes your game

While the second screen is shown, the game's own course map on the first screen is hidden, since the second screen shows it. Without a second screen (a one-screen device, the pane closed, the display unplugged) it is put back. Nothing else is written: no save data, settings or race values.

The item box on the race page presses L, the game's item button, for you.

## Pages

| Page | What it shows |
| --- | --- |
| **Launch and menus** | The game's key art and logo, read from your own game files the first time and kept in the app's cache. |
| **Race** | Every racer in order with portrait, full name, lap and rings, your own row marked. The course map with each racer on it. Your position, lap and race time, and the item box (tap to use an item). |

The page follows the game: the race page opens when a race starts, the menu page when it ends.

## How it works

- The package holds the layout and the native module. It contains no game artwork, text, fonts or keys.
- The race is read through the engine's own reflection: the object array and name pool are at fixed places in `main` for update 2.00, and every field is looked up by name.
- The course map is traced from where the racers drive (no course data is read), one picture per world, since a CrossWorlds race moves between worlds.
- Portraits, the key art and the logo are decoded from your own paks (pak version 11). The pak index is AES-256 encrypted with a key read from the running game; no key is stored. Oodle blocks are decoded with the vendored ooz, BC7 textures with bcdec.
- Text uses the console's shared font (`sysfont:`), drawn with stb_truetype.

## Build

```sh
cmake -S native/modules -B build -DEDEN_SOURCE_ROOT=/path/to/eden-duo
cmake --build build --target dsmod-crossworlds
```

Third-party code: tiny-AES (`third_party/tiny_aes`, the Unlicense), bcdec (`third_party/bcdec`, MIT or the Unlicense), ooz and stb_truetype (already in `third_party`).
