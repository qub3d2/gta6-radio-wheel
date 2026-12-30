# Radio Wheel for GTA VI

![Radio Wheel: every station on one ring, for GTA VI](docs/images/header.png)

A round, GTA V-style radio station selector for GTA VI on PC. Hold a key, point at a station, let go.

It is a [ViceHook](https://github.com/0x000NULL/vicehook) plugin, made for the Xbox Series build **1.0.2.1**, developed on [vodka](https://github.com/skuza-oss/vodka). It also adds its settings to [Kerosene](https://github.com/ACDevkit/Kerosene)'s menu.

![The radio wheel open over a red supercar under palm trees at Vice Beach, with the station, artist and song in the middle](docs/images/wheel.jpg)

> **No game files are included.** The station logos and the game's font belong to Rockstar Games, so they aren't in this repository or its downloads. The wheel makes both from your own copy of the game, by itself, the first time you play with it: there are no scripts to run.

**Enjoying the wheel?** Two clicks help other players find it:

- ⭐ **Star this project** with the Star button at the top of this page.
- 👍 **Like it on PortWatch**, on [the Radio Wheel page](https://portwatch-vi.xyz/mods/#radio-wheel).

**Want to support the work?** The wheel is free, and tips on Ko-fi help me keep making it.

[<img src="https://storage.ko-fi.com/cdn/kofi3.png?v=6" alt="Support me on Ko-fi" height="36">](https://ko-fi.com/qub3d2)

**Tried it on your build?** Say whether it works with the **Did it work?** button on [PortWatch](https://portwatch-vi.xyz/mods/#radio-wheel), also when it does. That shows everyone which builds it runs on. More under [Compatibility](#compatibility).

**Found a bug?** Please [report it](../../issues) as soon as you find it. Say which build and version you use, what you did and what you saw, and add `RadioWheel.log` from your `mods` folder on PC.

## Features

- **Every unlocked station on one ring**, plus radio off. Stations you unlock later, such as Thrillbilly Mud Club Radio, appear by themselves.
- **Station, song title and artist** in the middle, for any station you point at, not only the one playing.
- **On Demand page** for podcasts and the album The Sniper of La Perle: episodes, play and pause, skipping, and a seek bar. Only episodes the game has released to you are shown. It remembers where you stopped, also after you close the game, and marks the ones you've finished.
- **Vehicle page**, with the game's own icons: engine, headlights (automatic, on, high beams, off), interior light, hazard lights, windows, convertible roof, hood and trunk. It lists what your vehicle has; as a passenger, the windows and the interior light.
- **Song progress.** A seek bar under the song for game stations, Custom and Spotify, with the time into the song and its length. On stations that play one long mix (Worldwide FM, The Vault Radio) the bar is for the song in the mix.
- **Favorites and your own order.** Star stations to get a page of just those, drag stations around the ring, and hide the ones you never play.
- **Quick tap** of the wheel key to go back to the last station.
- **Radio on with the engine off.** A middle click on the wheel, or B on a controller, turns the radio on or off, also in a car that isn't running.
- **Controls on screen**, with the keys, mouse buttons and controller buttons drawn as icons: Xbox or PlayStation buttons, whichever controller you have in your hands.
- **In vehicles and on foot**, while you listen on headphones.
- **Keyboard and mouse, or controller.**
- **The camera stays still** while you choose, and the keys the wheel uses are kept from the game.
- **Screen filter** like the game's Focus mode, and optional slow motion.
- **Works with [GTA6 Custom Radio](https://github.com/kunaiss/GTA-6-Custom-Radio-Station)**: its Custom station is on the ring, with its song and artist in vehicles. For its logo, [add a picture](#logos-and-the-games-font) named `custom.png` to `my-logos`.
- **Works with [GTA VI Spotify Radio](https://github.com/c4k3ss/GTA-VI-Spotify-Radio)**: its Spotify station is on the ring with its own icon, the song, the artists and a seek bar. While it plays, hold D-pad Left and press B for the next song or X for the previous one, as in that mod; to turn the radio off then, pick Radio Off at the bottom of the wheel. With `album_art = true` in its `vi_radio.toml`, the wheel shows the cover of the song instead of the icon, and the ring takes its color. With Color Logos off the covers are two-tone as well, black on white or white on black. Use it or GTA6 Custom Radio, not both: they add the same station.
- **Works with [RadioVolume](https://github.com/LoronsoDev/gta6-vise-mods)** by LoronsoDev: change the radio volume while the wheel is open, with the keys and buttons set in that mod (Up and Down, or Y and B on a controller). Adding a favorite then moves to LB and Radio Off to RB, and the wheel lists the buttons as they are. See [RadioVolume](#radiovolume).
- **Your own look.** A background behind the wheel, a round or square wheel, spacing and logo size, a size for each line of text, seek bar shapes, and any part in the selected station's own color.
- **The game's own menu sounds** and the blur of its radio menu, if you like.
- **Presets** to switch between: round or square logos, in color or two-tone, and two after GTA V's wheel. Save your own too.
- **More than 30 settings**, changed in game through [Kerosene](https://github.com/ACDevkit/Kerosene) or [Menyoo DX12](https://github.com/joeplenty/menyoo-dx12), or in a text file. Changes show at once.
- **In English, Russian, Spanish and Chinese** (Simplified): the settings in Kerosene and the controls on the wheel. They follow the language you chose in Kerosene.

## Screenshots

| On Demand podcasts | On foot, on headphones |
|---|---|
| ![Podcast page with The Safe Trap selected, its episode title and a seek bar](docs/images/on-demand.jpg) | ![The wheel open while walking, with Back Country Radio selected](docs/images/on-foot.jpg) |

| Album covers from Spotify | Square black and white logos, on foot |
|---|---|
| ![The cover of a Danger Mouse and Black Thought album on the wheel, with a green ring and seek bar](docs/images/album-cover.jpg) | ![The cover of a Gang Starr album on square black and white logos, with an orange outline and seek bar](docs/images/album-cover-black-and-white.jpg) |

| A station unlocked later in the story |
|---|
| ![Thrillbilly Mud Club Radio on the wheel](docs/images/extra-station.jpg) |

### Make it yours

Change the look in game and see it on the wheel right away. Every option is listed under [Customization](#customization).

| Wheel background | Rounded square, in the station's color |
|---|---|
| ![A see-through dark disc behind the wheel, with Honey FM selected and a short white seek bar](docs/images/wheel-background.jpg) | ![A rounded square wheel with a purple background, the color of Kaleidoscope FM](docs/images/rounded-square.jpg) |

| Square wheel | No background |
|---|---|
| ![A square wheel with square logos, with Leonida Jazz Radio selected](docs/images/square-wheel.jpg) | ![The wheel with no background, with Cocoteo FM selected](docs/images/no-background.jpg) |

| Light background, dark text | A size for each line of text |
|---|---|
| ![A white wheel background with black text and a black seek bar](docs/images/light-background.jpg) | ![A large station name above a small artist and a medium song title](docs/images/text-sizes.jpg) |

| Everything in the station's color | PlayStation or Xbox button prompts |
|---|---|
| ![Red text, seek bar, border and prompts for Circoloco Records Radio](docs/images/station-colors.jpg) | ![PlayStation button prompts beside a wheel with no background](docs/images/prompts-playstation.jpg) |

The Thrillbilly screenshot was taken during development, so small details differ from the current version.

## Controls

| Action | Keyboard and mouse | Controller |
|---|---|---|
| Open the wheel | Hold **Z** | Hold **D-pad Left** for a moment (hold **LB** first for the game's own radio menu) |
| Choose | Move the mouse | Right stick |
| Switch to it | Let go of Z | Let go |
| Back to the last station | Tap Z | Tap D-pad Left |
| Favorites / Radio / On Demand / Vehicle | Mouse wheel | Click the right stick |
| On the Vehicle page: switch it | Let go of Z on it, or click the left mouse button to stay on the page | Let go, or A to stay on the page |
| Add or remove a favorite | Left mouse button | Y |
| Move a station | Hold the right mouse button and move | Hold X and move the stick |
| Radio on or off, also with the engine off | Middle mouse button | B |
| Next episode | Space | Y |
| Previous episode | Ctrl | RB |
| Play or pause | Shift | X |
| Skip back / ahead | Right / left mouse button | B / A |

The last five rows apply to the On Demand page. Every key and button here can be changed, see [Wheel and controls](#wheel-and-controls).

## Requirements

- GTA VI, Xbox Series build 1.0.2.1. The plugin compares the game's code with that build before touching it. On another build, switching stations is off.
- A compatibility layer that ViceHook runs on. Developed on [vodka](https://github.com/skuza-oss/vodka); the other builds it has been tested on are listed under [Compatibility](#compatibility).
- [ViceHook](https://github.com/0x000NULL/vicehook) 0.10.0 or later. The one that comes with [Kerosene](https://github.com/ACDevkit/Kerosene) (0.13.0 to 0.13.5) works as it is.
- Optional: [Kerosene](https://github.com/ACDevkit/Kerosene) or [Menyoo DX12](https://github.com/joeplenty/menyoo-dx12), for changing settings in game.
- Optional: ViceHook built with [this patch](patches/vicehook-block-game-pad.patch), for the [controller](#controller).

Use it in story mode only.

## Compatibility

Tested on an RTX 4070: vodka 0.9.2 and Vodka Continued on 2026-12-26 with Radio Wheel 0.12.1, the others on 2026-12-21 with Radio Wheel 0.11.2 and ViceHook 0.15.0 and 0.16.0. The test starts each build, sits the player in a car, opens the wheel, reads the station name and song, switches station and turns the radio off and on.

| Build | Version tested | Result | Mods folder |
|---|---|---|---|
| [Vodka Continued](https://git.gtahub.st/ClemEsBot1/vodka-continued) | 1.1.1 | works, with ViceHook 0.33.0 and Kerosene 0.15.0; also with [VISE](https://github.com/letilav0/VISE) 1.0.1 installed | `mods` next to `vodka-continued.exe` |
| vodka | 0.8.1, 0.9.2 | works | `mods` next to `vodka.exe` |
| vodka-rdna | 1.4.2 | works | `mods` next to `vodka.exe` |
| Larp More Better | 0.6.3 | works | `bin\mods` |
| Larpcity (Community CNF-Larp) | 1.3.1 | works | `mods` |
| FoxHound | 0.8.3.5 | works | `%LOCALAPPDATA%\victory\mods` |
| VIctory - SandBar | source 2744906 | works; the mouse may turn the camera while the wheel is open | `%LOCALAPPDATA%\victory\mods` |
| VIctory - Bogdy | 3.0.0 | the plugin loads with the ViceHook it ships; not tested in game, as that build only runs on AMD cards | `mods` next to `victory-amd.exe` |

Not tested: Larp-AMD, Gimzzy, Original CNF, ReVIctory, Darner, MiniXS. If you run the wheel on one of them, on a newer version, or on a build not named here, please say how it went with the **Did it work?** button on [PortWatch](https://portwatch-vi.xyz/mods/#radio-wheel). You need to be logged in there and to have sent a Lab report for that build. If something is wrong, please also open an issue here with your `RadioWheel.log`.

## Install

1. Install ViceHook, and check that it loads.
2. Download the zip from [Releases](../../releases).
3. Copy the contents of its `mods` folder into your `mods` folder, next to `ViceHook.dll`:

   ```
   mods/
     RadioWheel.asi            the whole mod
     menyooStuff/plugins/      RadioWheelMenu.dll (only for Menyoo)
   ```

4. Start the game, or press **Insert** to reload plugins. Get in a car and hold **Z**. That's all: the wheel makes the station logos and the game's font by itself the first time, usually before you're in the world.

`RadioWheel.ini` and the `RadioWheel` folder are written the first time it runs. To uninstall, delete these files, `RadioWheel.ini`, `RadioWheel.log` and the `RadioWheel` folder.

### PS5 (beta)

> **Untested on other consoles.** The PS5 patch has only been tested on one PS5. It may not work on yours, and it could crash the game, so save first. Please [report any bugs you find](../../issues), with your firmware, your patch manager, the other patches you had on and what you saw. Tell us if it works, too.

For a jailbroken PS5 with a patch manager that reads XML patch lists, and GTA VI PPSA38500 version **01.002.001** only. Download the PS5 zip from [Releases](../../releases). If you already have a `PPSA38500.xml`, don't replace it, or you lose your other patches: paste the wheel's part into it, as the zip's `README.txt` explains. Then switch on **Radio Wheel** in the patch manager and restart the game. Leave the patches "No clothing" and "Mandy replaces Lucia" off, as they use the same space in the game.

Hold D-pad Left in a car, point with the right stick and let go. Clicking the right stick meanwhile goes on to the game's On Demand page, the vehicle controls and back to the wheel. The wheel needs up to a minute after loading in; until then D-pad Left opens the game's own menu. None of the settings below are in the PS5 version.

### Other layers and Kerosene

**Kerosene.** With [Kerosene](https://github.com/ACDevkit/Kerosene) 0.10.0 or later installed, copy `RadioWheel.asi` next to `Kerosene.asi`, as for any ViceHook plugin. The wheel then shows up as one of Kerosene's addons: **Addons > Radio Wheel** has every setting, the saved looks, and favorites and hidden stations. **Show the Wheel** on that page keeps the wheel on screen while you change things. While Kerosene's menu is open, the wheel's key is left to the menu, so typing in its search doesn't open the wheel.

The controller works with Kerosene's own ViceHook too: see [Controller](#controller) for what the wheel keeps from the game there.

**Other layers.** The wheel goes in the same `mods` folder as ViceHook, wherever your layer keeps it ([Compatibility](#compatibility) has the folder for the builds tested, and Kerosene's [install guide](https://kerosene.gg/docs/) lists the folder for each). `RadioWheel.log` says which program it runs in, and how the mouse is kept from turning the camera: vodka has a window of its own for that, and on other layers the wheel uses the window the game's raw mouse input goes to. If the camera still turns while the wheel is open, or anything else is off, please open an issue with the log.

#### RadioVolume

With [RadioVolume](https://github.com/LoronsoDev/gta6-vise-mods) installed, the wheel uses that mod's keys and buttons to change the game's Media volume, in steps of 10 %. This also works on builds where the mod can't find the game by itself.

- The buttons come from `plugins\RadioVolume\RadioVolume.ini`; changes there count within a few seconds.
- With the mod's default Y and B, the wheel's Favorite moves to LB and Radio Off to RB while the mod is installed. Set `PadUp=RB` and `PadDown=LB` there to keep the wheel's own buttons as they were. That is also the way to have the volume on a controller while GTA VI Spotify Radio plays, as B is its next song.
- On the On Demand page those buttons belong to the episodes, so the volume there is on the keyboard only.

### Controller

Hold **D-pad Left** and the wheel opens in place of the game's own radio menu; the right stick points at a station. For the game's menu, hold **LB** first, then D-pad Left. Both buttons can be changed (`PadComboPress`, `PadComboHold`).

On game build 1.0.2.1 the wheel keeps D-pad Left and the right stick from the game by itself, with any ViceHook. Its other buttons (and another button than D-pad Left, if you choose one) reach the game too unless ViceHook can keep single buttons from it, which takes a patch to ViceHook's source:

```
git am path/to/vicehook-block-game-pad.patch
```

Any controller that works in the game works on the wheel, on a cable, Bluetooth or a dongle: the wheel reads the game's own controller state. PlayStation controllers are also read directly.

### Logos and the game's font

**Logos:** nothing to do. The first time the game runs with the wheel, it reads the station and podcast logos from the game's files on your PC and saves them in `mods\RadioWheel\logos`, round and square, in color and in two tones. It takes a few seconds, in the background, and `RadioWheel.log` says how it went. The game's files are only read, never changed, and logos that are already there are left alone.

- The Vault Radio's logo is packed in Xbox's own way, so the wheel has the game unpack that one. If that doesn't work with your launcher, the station gets a plain badge with its name, and the wheel tries again the next time you play.
- To have a logo made again, close the game, delete its files in the four folders there, and start the game.
- If the log says the game's files weren't found, set `GameFolder` in `RadioWheel.ini` to the game's folder (the one with `data` in it) and start the game again.

**Font:** nothing to do either. The game's menus keep their font in memory; the first time, the wheel finds it there and saves it as `mods\RadioWheel\font.ttf`. Until then, and if it can't be found, text is in a plain font. To have it made again, close the game, delete the file, and start the game.

**Your own logos:** put pictures in `mods\RadioWheel\my-logos`, each named after its station or podcast, like `Flash FM.png` or `v-rock.jpg`. Use `custom.png` for GTA6 Custom Radio's station and `spotify.png` to replace the Spotify station's icon. The wheel shows them a few seconds later, also while the game runs, in every shape and in two tones.

- PNG, JPG, BMP and GIF work, in any size. Pictures that aren't square are cut to their middle square.
- Take a picture out again to get the game's logo back.
- `README.txt` in that folder lists the names. `RadioWheel.log` names any picture it couldn't place or read.

## Customization

In game, open Menyoo and go to **Plugins > Native Plugins > Radio Wheel**. Or edit `RadioWheel.ini`: the wheel picks up changes while the game runs. Sizes and opacities are in percent.

To go back to the original settings, choose **Reset to Defaults** at the bottom of the Radio Wheel page in Menyoo. It resets everything, the wheel key included, and can't be undone, so copy `RadioWheel.ini` first, or save a preset, if you want to keep your settings. Then use Menyoo's Reload Plugins, so its page shows the new values. Without Menyoo, close the game and delete `RadioWheel.ini`: a new one is written the next time you play.

### Language

The settings pages in Kerosene and the controls on the wheel come in English, Russian (Русский), Spanish (Español) and Simplified Chinese (简体中文). They follow Kerosene's own language; to choose another, use **Radio Wheel > Language**, or set `Language` in `RadioWheel.ini` to `auto`, `en`, `ru`, `es` or `zh`. It applies the next time the game starts. The Menyoo page stays in English; station and song names come from the game. Letters the wheel's font doesn't have are drawn in one of Windows' own fonts.

The translations are in [lang.h](src/lang.h). If one reads badly, or you'd like to add your language, please open an issue or a pull request.

### Presets

**Radio Wheel > Presets**, in Kerosene and in Menyoo, switches between whole sets of settings:

| Preset | What it is |
|---|---|
| Default | The wheel as it comes |
| Round Color Logos, Square Color Logos | The defaults with those logos, and the other stations a little more solid |
| Round Two-Tone Logos, Square Two-Tone Logos | The same with the black and white logos |
| GTA V | Close to GTA V's wheel as far as these settings go: round two-tone logos, white ring, artist in capitals above the title, with seek bars |
| GTA V, No Seek Bars | The same without seek bars |

**Save Current Settings** saves how the wheel looks now as *My Preset 1*, *My Preset 2* and so on. Saved presets are files in `mods\RadioWheel\looks`. Rename them as you like, or edit them: they hold the logo, ring, text, color, size, position, background and filter settings, but not the keys, slow motion or podcast options. In Menyoo, use Reload Plugins to see new or renamed ones. A file there with the name of one of the presets above is not listed (the `GTA V.ini` that earlier versions wrote, for one).

### Custom colors

Ring Color, Text Color, Effect Color and Seek Bar Color each take a color of your own. In Kerosene, type its hex code (six digits, like `FF5FA8`) into the **Custom** row under the color; the list then shows *Custom*, and picking *Custom* later brings that color back. In Menyoo, or by hand, write the code into `RadioWheel.ini`: `RingColor=FF5FA8`.

### Stations

- **Favorites:** point at a station and left click to star it. Scroll up from the radio page to see only your favorites. `OpenFavorites=yes` opens the wheel there.
- **Order:** hold the right mouse button on a station, move it along the ring, and let go. It isn't tuned to when you close the wheel right after. Moving works on the favorites page too.
- **Hiding:** in Menyoo, **Radio Wheel > Stations** has every station, with Favorite, Hide and moving. **Show All Hidden** brings them back.

The station that's playing is always on the wheel, even when it's hidden or not a favorite, so letting go without choosing changes nothing. Stations you unlock later go where the game has them.

All of this is in `mods\RadioWheel\stations.txt`, one line for each station. You can also move its lines, or change the first word to `shown`, `favorite` or `hidden`. Delete the file, or choose **Reset Stations** in Menyoo, to start over.

### Logos

| Setting | Default | Values | What it does |
|---|---|---|---|
| `LogoShape` | `round` | `round`, `square` | Shape of the logos |
| `LogoColor` | `color` | `color`, `bw` | Logos in color, or in black and white |
| `CoverWhiteOnBlack` | `no` | `yes`, `no` | *White on Black Covers* in the menus: Spotify's album covers with `LogoColor=bw`. `no`: light parts white, dark parts black. `yes`: the other way around |
| `UnselectedOpacity` | 25 | 0 to 100 | How solid the other stations' logos are |
| `SelectedOpacity` | 100 | 0 to 100 | How solid the selected station's logo is |
| `UnselectedSize` | 100 | 50 to 150 | Size of the other stations' logos |
| `SelectedSize` | 105 | 50 to 200 | Size of the selected station's logo |
| `LogoSize` | 100 | 50 to 200 | Size of every logo. The wheel keeps its size, so smaller logos have more room between them |
| `ShowStars` | `no` | `yes`, `no` | A star on your favorite stations |

### Selection ring

| Setting | Default | Values | What it does |
|---|---|---|---|
| `RingColor` | `station` | `blue`, `white`, `black`, `red`, `orange`, `yellow`, `green`, `teal`, `purple`, `pink`, a code like `FF5FA8`, or `station` | Color of the ring around the selected station. `station` (*Same as Station* in the menus): that station's own color, the main color of its logo |
| `RingThickness` | 100 | 0 to 300 | How thick the ring is. 0: no ring |

A station can have a color of its own, which `station` then means for it everywhere. Add a `[RingColors]` section to `RadioWheel.ini` with the station's name as the wheel shows it:

```ini
[RingColors]
AfroBank FM=green
Vice City FM=FF5FA8
```

### Text

| Setting | Default | Values | What it does |
|---|---|---|---|
| `Font` | `game` | `game`, a file in `RadioWheel\fonts`, or a font installed in Windows | Font of all the text. See [Fonts](#fonts) |
| `TextColor` | `white` | Same as `RingColor` | Color of all the text. `station`: the selected station's own color |
| `ControlsAlign` | `right` | `left`, `center`, `right` | Where the lines of controls go: the bottom left or bottom right corner of the screen, or centered under the wheel |
| `ControlsSize` | 90 | 50 to 200 | Size of the controls listed on screen |
| `ColorPrompts` | `no` | `yes`, `no` | The controller's face buttons in their own colors, or black and white |
| `PadStyle` | `auto` | `auto`, `xbox`, `playstation`, `keyboard` | The buttons drawn in the controls. `xbox`, `playstation`: always that controller's buttons, also while the keyboard is used. `keyboard`: keys and mouse buttons, also while a controller is used. `auto` goes by what you use: keys while the wheel is opened with the keyboard, PlayStation buttons for a DualShock or DualSense, and Xbox buttons for every other controller. It changes by itself when you pick up another one |
| `ShowStation` | `yes` | `yes`, `no` | Show the station's name in the middle |
| `ShowTitle` | `yes` | `yes`, `no` | Show the song's title in the middle |
| `ShowArtist` | `yes` | `yes`, `no` | Show the artist (or the show, on talk radio) in the middle |
| `StationCase` | `normal` | `caps`, `normal` | `STATION NAME` or `Station Name` |
| `TitleCase` | `normal` | `caps`, `normal` | `SONG TITLE` or `Song Title` |
| `ArtistCase` | `caps` | `caps`, `normal` | `ARTIST` or `Artist` |
| `ArtistFirst` | `yes` | `yes`, `no` | Artist above the title, as in GTA V |
| `TextEffect` | `outline+shadow` | `none`, `outline`, `shadow`, `glow`, `outline+shadow`, `outline+glow` | What goes around the text: an outline, a drop shadow, a glow. The controls listed on screen keep the plain outline. Replaces `TextOutline`, which is read once to set this |
| `TextEffectColor` | `black` | Same as `RingColor`, or `auto` | Color of the outline, shadow or glow. `auto`: black, or white around dark text. `station`: the selected station's own color |
| `TextSize` | 90 | 50 to 200 | Size of the text |
| `StationTextSize` | 80 | 50 to 200 | Size of the station's name, in percent of `TextSize` |
| `TitleTextSize` | 100 | 50 to 200 | Size of the song's title, in percent of `TextSize` |
| `ArtistTextSize` | 100 | 50 to 200 | Size of the artist, in percent of `TextSize` |
| `TextSpacing` | 100 | 80 to 200 | Distance between the lines |
| `TextOpacity` | 85 | 0 to 100 | How solid the text is |

#### Fonts

Set `Font` to the name of a font installed in Windows, like `Font=Impact`. To use your own, put its `.ttf` file in `mods\RadioWheel\fonts` and set `Font` to the file's name. In Menyoo, choose one under **Text > Font**. Files you add while the game runs show up there after Reload Plugins.

Only TrueType fonts work, so most `.otf` files don't. Characters that a font doesn't have are drawn in the game's font.

### Seek bar

| Setting | Default | Values | What it does |
|---|---|---|---|
| `ShowSeekBar` | `yes` | `yes`, `no` | The seek bars: how far into its song the selected station is, and the song's length (Custom's from the Custom Radio mod, Spotify's from Windows' media controls), and the one on the podcast page |
| `SeekBarColor` | `station` | Same as `RingColor` | Color of the seek bars. `station`: the station's own color |
| `SeekBarSize` | 85 | 50 to 200 | Size of the seek bars and their times |
| `SeekBarLength` | 85 | 50 to 200 | How long the seek bars are. Their height stays as `SeekBarSize` sets it |
| `SeekBarShape` | `round` | `rectangle`, `rounded`, `round` | The seek bars' ends: square, rounded corners, or fully round |
| `SeekBarEffect` | `outline+shadow` | Same as `TextEffect` | What goes around the seek bars: an outline, a drop shadow, a glow |
| `SeekBarOpacity` | 70 | 0 to 100 | How solid the seek bars and their times are. Text Opacity doesn't count for them |
| `SeekBarTextSize` | 60 | 50 to 200 | Size of the times beside the seek bars |
| `SeekBarScale` | `no` | `yes`, `no` | `yes`: the seek bars grow and shrink with `TextSize` too. `no`: only `SeekBarSize` counts |

### Wheel and controls

| Setting | Default | Values | What it does |
|---|---|---|---|
| `Key` | `Z` | A letter, a digit, `F1` to `F24`, `Tab`, `CapsLock`, `Alt`, `Ctrl`, `Shift`, `Mouse3` to `Mouse5` | The key to hold |
| `MouseScale` | `1.0` | 0.05 to 20 | How far the mouse moves the selection |
| `PadCombo` | `yes` | `yes`, `no` | Open the wheel on a controller |
| `PadComboHold` | `LB` | A controller button (below) | Held first, this button leaves the next one to the game: its own radio menu comes up |
| `PadComboPress` | `Left` | A controller button | The button that opens the wheel while held. In Menyoo: **Wheel > Controller Button** |
| `PadPage` | `RS` | A controller button | Radio / On Demand / Vehicle / Favorites |
| `PadFavorite` | `Y` | A controller button, or `none` | Radio pages: add or remove a favorite |
| `PadMove` | `X` | A controller button, or `none` | Radio pages: hold to move a station |
| `PadPower` | `B` | A controller button, or `none` | Radio pages: the radio on or off |
| `PadNextEpisode` | `Y` | A controller button, or `none` | On Demand: next episode |
| `PadPrevEpisode` | `RB` | A controller button, or `none` | On Demand: previous episode |
| `PadPlayPause` | `X` | A controller button, or `none` | On Demand: play or pause |
| `PadSkipBack` | `B` | A controller button, or `none` | On Demand: skip back |
| `PadSkipAhead` | `A` | A controller button, or `none` | On Demand: skip ahead. Vehicle page: switch what is picked |
| `KeyNextEpisode` | `Space` | A keyboard key, as for `Key`, or `Space`, `Enter`, `Backspace`, arrows (`Up`...), `PageUp`, `PageDown`, `Home`, `End`, `Delete` | On Demand: next episode |
| `KeyPrevEpisode` | `Ctrl` | A keyboard key | On Demand: previous episode |
| `KeyPlayPause` | `Shift` | A keyboard key | On Demand: play or pause |
| `Filter` | `yes` | `yes`, `no` | The look of the game's Focus mode while the wheel is open |
| `Blur` | `yes` | `yes`, `no` | Blurs the game behind the wheel, as the game's own radio menu does |
| `MenuSounds` | `yes` | `yes`, `no` | The game's own radio menu sounds: a click on opening and closing, a tap as the highlight moves |
| `MuffleWorld` | `yes` | `yes`, `no` | Muffles the sounds around you while the wheel is open, as the game's own radio menu does. Only with `GameSpeed` below 100: the game muffles sound only in slow motion |
| `OnFoot` | `yes` | `yes`, `no` | Open the wheel on foot while you listen to the radio on headphones |
| `OnDemand` | `yes` | `yes`, `no` | The podcast page |
| `VehicleControls` | `yes` | `yes`, `no` | The page after On Demand: engine, lights, windows, roof, hood and trunk of the vehicle you are in |
| `RememberPodcasts` | `yes` | `yes`, `no` | Keep your place in each episode after the game is closed |
| `EditStations` | `yes` | `yes`, `no` | Starring and moving stations on the wheel. `no`: mouse clicks go to the game |
| `OpenFavorites` | `no` | `yes`, `no` | Open the wheel on your favorites |
| `QuickTap` | `no` | `yes`, `no` | Tap the wheel key to go back to the station before this one |
| `ShowControls` | `yes` | `yes`, `no` | The controls listed on screen, with the Custom Radio keys when Custom is picked and the episode keys on the podcast page. `ControlsAlign` under [Text](#text) says where |
| `WheelSize` | 100 | 60 to 115 | Size of the whole wheel without its text |
| `WheelX` | 50 | 25 to 75 | Where the middle is, from the left of the screen. 50: centered |
| `WheelY` | 47 | 30 to 70 | Where the middle is, from the top of the screen |
| `WheelShape` | `circle` | `circle`, `rounded`, `square` | The line the stations sit on: a circle, a square with rounded corners, or a square. On the square a station sits in each corner, with straight rows between them. The background takes the same shape |
| `StationSpacing` | 100 | 50 to 150 | How far the stations are from each other. The logos keep their size, so the wheel grows and shrinks with it; set low, they overlap |
| `WheelBackground` | `no` | `yes`, `no` | A see-through shape behind the wheel, so the logos and text read on any scene |
| `WheelBackgroundColor` | `station` | Same as `RingColor` | Color of the background. `station`: the selected station's own color |
| `WheelBackgroundOpacity` | 40 | 0 to 100 | How solid the background is |
| `WheelBackgroundSize` | 100 | 80 to 150 | How far the background reaches past the logos |
| `WheelBorderColor` | `white` | Same as `RingColor` | Color of the line around the background. `station`: the selected station's own color |
| `WheelBorderOpacity` | 100 | 0 to 100 | How solid that line is. 0: no border |
| `WheelBorderWidth` | 125 | 50 to 400 | How thick that line is |
| `BackgroundDim` | 0 | 0 to 90 | How much the game darkens behind the wheel |
| `FadeTime` | 0 | 0 to 500 | How long the wheel takes to fade in, in milliseconds. 0: it appears at once |
| `PadHoldTime` | 250 | 0 to 1000 | How long the controller button is held before the wheel opens, in milliseconds. 0: at once. A shorter press is a tap: back to the station before |
| `GameSpeed` | 50 | 10 to 100 | Slow motion while the wheel is open. 100: off |
| `FilterStrength` | 50 | 10 to 100 | How strong the screen filter is |
| `BlurStrength` | 30 | 10 to 100 | How strong the blur is |
| `SkipLength` | 15 | 5 to 60 | How far one skip goes back or forward, in seconds |

Controller buttons are `A`, `B`, `X`, `Y`, `LB`, `RB`, `LS`, `RS` (the sticks, clicked), `Back`, `Start` and the D-pad's `Up`, `Down`, `Left` and `Right`. Each button can only do one thing, except that `PadFavorite`, `PadMove` and `PadPower` can be the same as the podcast buttons; if one is used twice, or a name isn't known, all of them stay at their defaults and `RadioWheel.log` says why. The same goes for the three keys. Skipping on the keyboard stays on the mouse buttons.

To rename a station, add a `[Names]` section to the file, with the station's name as the game shows it: `Flash FM=My Station`. A station's key works too: `0x89290E4E=My Station`.

### Frame rate

ViceHook draws mods in a window of its own over the game by default, which cost a few frames a second whenever the wheel was open. ViceHook 0.14.0 and later can draw in the game's own picture instead, with `in_frame=1` under `[overlay]` in `ViceHook.ini`, beside `ViceHook.dll`. That takes the drop away.

The wheel turns this on by itself: the first time it runs, if `ViceHook.ini` has no `in_frame` line, it writes `in_frame=1`. ViceHook reads the file when the game starts, so it applies from the next start. It goes for every ViceHook mod, Kerosene's menu included. To turn it off, switch off **Wheel > Draw in the Game's Frame** in Kerosene or Menyoo, or write `in_frame=0`; the wheel leaves a line that is there alone. Turn it off if mods look too dark with HDR. Where ViceHook can't draw in the game's frame, it goes back to its window by itself.

## Troubleshooting

Look in `RadioWheel.log`, next to the plugin, first.

| Problem | What to check |
|---|---|
| Numbers in place of logos | The wheel makes the logos the first time you play: give it half a minute. If they stay away, look for the lines with `logos:` in the log. If the game's files weren't found, set `GameFolder`, see [Logos and the game's font](#logos-and-the-games-font). |
| The wheel doesn't open | You need to be in a vehicle with a radio, or on foot with the radio playing on headphones. |
| The controller does nothing | Check `PadCombo=yes`, and that `RadioWheel.log` doesn't say the game's input table isn't build 1.0.2.1's. Holding LB (`PadComboHold`) first leaves D-pad Left to the game on purpose. |
| Stations don't switch | The log says whether the radio code matches build 1.0.2.1. |
| Settings aren't in Kerosene | `ViceHook.log` has lines starting with `addon`: the wheel has to be in the same folder as `Kerosene.asi`, and switched on under Settings > Advanced > Addon Settings. |
| The camera turns while the wheel is open | `RadioWheel.log` says whether a raw mouse input window was found. See [Other layers and Kerosene](#other-layers-and-kerosene). |
| Settings aren't in Menyoo | Check that `RadioWheelMenu.dll` is in `menyooStuff/plugins`, then use Menyoo's Reload Plugins. |

## To do

**Stations**

- [x] Support all of the game's hidden radio stations
- [x] Support custom radio stations that play your own music ([GTA6 Custom Radio](https://github.com/kunaiss/GTA-6-Custom-Radio-Station))
- [x] Spotify on the wheel ([GTA VI Spotify Radio](https://github.com/c4k3ss/GTA-VI-Spotify-Radio)), with album covers
- [x] Favorites, and hiding or reordering stations

**Songs and podcasts**

- [x] Seek bar for songs on normal radio stations
- [x] A bar for each song on stations that play one long mix (Worldwide FM, The Vault Radio)
- [x] Albums on the On Demand page (The Sniper of La Perle)
- [ ] Skip to the next or previous song, on stations where the game allows it

**Controls**

- [ ] Finish testing the controller combo and the On Demand buttons in game
- [x] Previous episode on the controller
- [x] Choose your own controller combo and On Demand keys
- [x] Radio volume on the wheel, with [RadioVolume](https://github.com/LoronsoDev/gta6-vise-mods)
- [x] Icons for the controls on the wheel (left mouse button for favorites, scroll wheel for Radio and On Demand)
- [x] Radio on or off on the controller
- [x] PlayStation button icons

**Look**

- [x] An easier way to get logos, without naming them by hand
- [x] Logos and the game's font made by the wheel itself, without scripts
- [x] Your own logos from a folder, while the game runs
- [x] Presets to switch between, including GTA V's, and your own saved ones
- [x] Custom colors by hex code, and a color of their own for the seek bars
- [x] Fix logos that sit off centre (Back Country Radio, AfroBank FM) or look stretched (Stockyard FM)
- [x] Wheel background, square wheels, blur, and a station's own color for any part
- [ ] A website to customize the wheel, with a preview, that saves your choices as a `RadioWheel.ini`

**Compatibility and code**

- [x] Controller on any ViceHook, without a custom build
- [x] Fix slow motion (`GameSpeed` below 100) upsetting the game until a restart
- [x] Support other game builds
- [x] Test on other compatibility layers
- [ ] Standalone version that doesn't need ViceHook
- [ ] PS5 version: a [beta patch](#ps5-beta) is out, only tested on one console
- [ ] Xbox version
- [x] Remove the old `Trace` diagnostics from the plugin
- [ ] Put the test program, which runs the plugin against a simulated game, in the repository

Have an idea or found a bug? [Open an issue](../../issues).

## Build it yourself

You need Windows, CMake 3.21 or later, and Visual Studio 2022 with the C++ tools. The ViceHook SDK is included.

```
cmake -S . -B build -A x64
cmake --build build --config Release
```

This makes `RadioWheel.asi` and `RadioWheelMenu.dll` in `build/Release`.

| Path | Contents |
|---|---|
| `src/plugin.cpp` | The wheel, input, switching stations, podcasts |
| `src/settings.h` | Every look setting, shared with the Menyoo page |
| `src/lang.h` | The translations of the settings pages and the controls |
| `src/stations.h` | Favorites, order and hidden stations, shared with the Menyoo page |
| `src/ondemand.h` | The podcast episodes |
| `src/gamelogos.cpp`, `gametex.h` | Making the logos, from the game's files and from your own pictures |
| `src/gameunpack.cpp` | Having the game unpack The Vault Radio's logo |
| `src/gamefont.cpp` | Making the font, from the game's memory |
| `src/camera.h`, `gametext.h`, `ring.h` | Holding the camera, drawing text, drawing the ring |
| `menyoo/menu.cpp` | The Menyoo page |
| `tools/` | Scripts used in development; nobody needs them to play |
| `SDK/` | ViceHook's plugin SDK, and Kerosene's addon header |

How station switching works is explained at the top of [plugin.cpp](src/plugin.cpp).

## Credits

- [ViceHook](https://github.com/0x000NULL/vicehook) by Ethan Aldrich: the plugin host and SDK (MIT, [license](SDK/LICENSE-vicehook))
- The native function names in the SDK: Creative Commons Attribution 4.0 ([license](SDK/LICENSE-nativedb))
- [Menyoo DX12](https://github.com/joeplenty/menyoo-dx12): the in-game settings menu
- [Kerosene](https://github.com/ACDevkit/Kerosene) by ACDevkit and contributors: its addon header, `SDK/inc/kerosene_addon.h` (MIT, [license](SDK/LICENSE-kerosene)); the addon API is by NaVAWU
- [RadioVolume](https://github.com/LoronsoDev/gta6-vise-mods) by LoronsoDev and [Radio Volume Control](https://github.com/SpurgtFuglen/Radio-Volume-Control) by SpurgtFuglen: where the game keeps its Media volume
- [vodka](https://github.com/skuza-oss/vodka): the compatibility layer
- Written with the help of [Claude Code](https://claude.com/claude-code)

## License

[MIT](LICENSE) for this project's own code. The files in `SDK` keep their own licenses.

This is an unofficial fan project, not affiliated with or endorsed by Rockstar Games or Take-Two Interactive. Grand Theft Auto and the station names and logos in the screenshots belong to their owners.
