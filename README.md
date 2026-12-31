# Singles 2: Triple Trouble Revived

*[Leggi in italiano](README.it.md)*

[![Support me on Ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/xsauroxplayer)

![Josh and Anna in the flat, on an ultrawide monitor](docs/screenshot.jpg)

**Singles 2: Triple Trouble** (Rotobee, Deep Silver, 2005; in Italy "Singles 2: Cuori in affitto"), the life simulation
about three people sharing a flat, now runs on Windows 10 and 11 from a folder, at the monitor's own resolution, ultrawide
and 4K included. Texts in English, Italian, French, German, Spanish and Hungarian; films and narrator in English or
Italian. It is a game for adults.

The original program stays unchanged: this project gives it a `d3d9.dll`, which Windows loads from the game's folder,
and a small launcher to choose the language.

## Play

1. Download `Singles2-TripleTrouble-Revived.zip` from the [Releases](../../releases) page and extract it.
2. Run `Singles2TripleTrouble.exe`, choose language and display and press *Play*.

No installation, no disc, no administrator rights. Saves, photos, settings and log stay in the game's folder.

| Action | Keys |
| --- | --- |
| Move the view | W, A, S, D |
| Turn the view | Q, E |
| Skip a film, open the menu | Esc |

## What it fixes

- **Any resolution.** The picture has the monitor's own size and shape, without changing Windows' resolution. On a wide
  screen everything was stretched sideways: now people and rooms keep their proportions and you see more at the sides.
- **Films.** They keep their shape, with black bars, instead of filling a wide screen or changing its mode.
- **Speed.** With an nVidia card the game moved its characters with the processor, a way round the cards of 2005. Now the
  graphics card does it.
- **Picture.** Antialiasing and anisotropic filtering, and the photos taken in the game work with them. The best
  characters and shadows are chosen from the first start.
- **False warning.** The options complained about too little video memory on cards that have a lot of it.
- **Languages.** Six languages to choose from at every start.

## Settings

`Singles2Revived.ini`, beside the game (open it with Notepad):

| Section | Key | Values (default first) | Effect |
| --- | --- | --- | --- |
| `[game]` | `language` | `auto`, `Italian`, `English`, `French`, `German`, `Spanish`, `Hungarian` | the launcher writes it; auto = Windows' language |
| `[launcher]` | `ask` | `1`, `0` | 0 starts the game at once (hold Shift to choose again) |
| `[display]` | `mode` | `borderless`, `window` | the whole monitor, or a window |
| `[display]` | `width`, `height` | `0`, a size | window only; 0 = most of the screen |
| `[display]` | `vsync` | `1`, `0` | wait for the screen |
| `[display]` | `max_fps` | `0`, a number | limit of pictures per second (0 = none) |
| `[display]` | `anisotropy` | `16` ... `1` | sharper floors and walls at a distance (1 = off) |
| `[display]` | `antialiasing` | `4`, `0`, `2`, `8` | smoother edges |
| `[port]` | `log` | `1`, `0`, `2` | `Singles2Revived.log`: normal, off, detailed |

## Building

You need Python 3 with `pefile` and `Pillow` (`capstone` only for the analysis tools), 7-Zip and Visual Studio 2022 with
C++. The game is not in this repository. `tools\build.py` reads:

- an image of the Italian DVD (the one used here is 5,291,999,232 bytes, SHA-256
  `8ed86472bb6be797c474696b9f5580477f71e176df9d24125a3914a871b7b17e`);
- the game's program, version 1.4 (MD5 `d65a963ae9000fb0c1ec987b646de862`), the only one the port knows;
- `d3dx9_28.dll`, 32-bit, from Microsoft's DirectX End-User Runtimes (June 2010).

```
powershell -ExecutionPolicy Bypass -File tools/make_dist.ps1 -Iso "path\to\disc.iso" -Exe "path\to\Singles2.exe"
```

It writes `dist\Singles 2 - Triple Trouble\` and `dist\Singles2-TripleTrouble-Revived.zip`. For development,
`python -I tools\build.py` makes `game\` and `build.bat` puts the DLL and the launcher there.

| Path | Content |
| --- | --- |
| `wrapper\src\` | the sources of `d3d9.dll` (C): `main.c` start-up, languages and changes to the game, `display.c` window and size, `d3d9.c` Direct3D 9, `film.c` films; `test.c`, `frames.c`, `profile.c`, `watchdog.c` automatic tests |
| `wrapper\Singles2Revived.ini` | the default settings |
| `launcher\` | the launcher (C) |
| `tools\` | `build.py`, `make_dist.ps1`, `run_test.ps1` (automatic tests), scripts to read the disc and analyse the program |
| `NOTES.md` | how the game and the port work |

## Testing

`tools/run_test.ps1` runs a copy of the game in `work\game` on a hidden desktop, silent, sends it input at given seconds
and saves its pictures in `work\game\shots`. From the start to the main menu, a picture every two seconds:

```
powershell -ExecutionPolicy Bypass -File tools/run_test.ps1 -Seconds 12 -FramesEvery 2
```

More in `NOTES.md`.

## License

The code in this repository is under the [MIT license](LICENSE). Singles 2: Triple Trouble and its data belong to their
rights holders.

## Support

This project is free. If you find it useful, you can [buy me a coffee on Ko-fi](https://ko-fi.com/xsauroxplayer).
