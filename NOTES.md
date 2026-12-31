# Singles 2: Triple Trouble: notes

## The disc and the versions

- Italian DVD, 5,291,999,232 bytes, SHA-256 `8ed86472bb6be797c474696b9f5580477f71e176df9d24125a3914a871b7b17e`. An
  InstallShield 6 cabinet (`tools/is6cab.py` reads it) holds the 1.0 game (`allFiles`) and two languages with their own
  films and voices (`italian`, `IntEnglish`). `Misc\` on the disc is the complete 1.3 update.
- The port knows one program, 1.4: PE time stamp 0x455b3a70, MD5 `d65a963ae9000fb0c1ec987b646de862`, image base 0x400000.
  Every change checks the original bytes first.
- The game needs `d3dx9_28.dll` (Microsoft, December 2005).

## The program

- A Unicode program with Microsoft's layer for Windows 98 linked in: `CreateFileW`, `CreateWindowExW` and the others are
  not in the import table. The layer's pointers (0xb0b440 to 0xb0b4c8) are looked up at the first call; the port sets
  them beforehand.
- **Settings**: `Config\*.cfg`. `user.cfg` is written on a regular exit, with the dictionary's name too, and wins over
  `gameLang.cfg` at the next start: `user_language()` in `main.c` corrects it. Without `Config\gameLang.cfg` in the
  game's own folder the game ends at once ("keyNotFound(dictionary,Translator)").
- **Languages**: the game's own folders are the Italian ones. `Lang\<language>\` holds the files that take their place,
  `Lang\English\` those of the other languages too.
- **Logo**: at its first start the game turns `Texture\guiLogoSingles.png` into a `.dds`, whatever the language.
  `tools/build.py` makes both, the Italian one with the subtitle and the other without.
- **Projection**: FUN_0089a0f0(aspect, fov) gives the field of view to the longer side. `my_projection` keeps the height
  of 4:3 and widens the sides. `[Graphic] screenAspect` defaults to 4:3 and stretched everything on other monitors: the
  default is now the desktop's shape. Menus are 4:3, in the middle.
- **Characters**: `Effect\shaderConfig.fxi` compiles their shaders for the processor when the macro `VENDOR_ID` is
  nVidia's. The port renames the macro (`S2_CPU_CHARACTERS=1` leaves it).
- **Free video memory**: a signed number from DirectDraw, below zero with today's cards (0x478d80).
- **Films**: MPEG-1, 800x600, through DirectShow (FUN_007bffc0). Never DirectShow's own full screen, which changes the
  monitor's mode. `Splash.mpg` is not on the disc: the game goes on without it.
- **Photos** read the back buffer with GetRenderTargetData: with antialiasing the picture is resolved first.
- **Start of a game**: the view shows the front of the house at 17:23, then fades to the flat at 09:00. It is the game's
  own. In the story a click on Josh or Anna starts at once.

## Direct3D 9

- Direct3D gives the device a new vtable while the game runs: device functions are hooked in their code (`hook_dev`),
  objects made once in their vtable (`hook_slot`).
- `D3DCREATE_FPU_PRESERVE` is always added: without it, timers based on the days since the PC's start stutter.
- The first time a copy of the game runs from a folder, Windows puts its `apphelp.dll` between the game and Direct3D:
  `Direct3DCreate9` is then called by `apphelp.dll`, not by the exe, and later its hooks can sit over ours. Windows' film
  renderer calls `Direct3DCreate9` too and must not be hooked, so the game's call is the exe's one or the first one
  through `apphelp.dll`. From the second start on it does not happen: test a new build in a folder with a new name.

## Tests

`tools/run_test.ps1` starts the copy in `work\game` through `tools/deskrun.c`: hidden desktop, low integrity, no sound,
one instance at a time, the user's mouse and resolution untouched. The pictures go to `work\game\shots`. Read the `sound:`
line after every run.

- On a hidden desktop only `Direct3DCreate9Ex` finds the graphics card, and its devices have no managed pool: the test
  device uses dynamic buffers instead. `GetDesc` must still say "managed". At a Reset (before each film) the game makes
  the buffers that are not managed again, with the size they had before other meshes were merged into them, and then ends
  with "DirectXRenderMesh::remove - could not lock vertexBuffer".
- Films are left out unless `S2_FILMS=1`; `S2_SIZE=3440x1440` pretends a monitor of that size.
- Actions: `"8:lclickat Windoof 1507 202;20:key Windoof 27"`. Places at 1920x1080: New game (1507,202), Options (1507,454),
  Story (500,390), Josh (680,600), Anna (1240,600). At other sizes the menu is a 4:3 picture in the middle.
- The launcher: `button #32770 <id>` (ids in `launcher/resource.h`), run with `deskrun.exe` directly.
- Hidden runs show 23 to 30 pictures a second: it says nothing about the speed on the screen.
