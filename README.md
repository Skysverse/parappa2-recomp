# PaRappa the Rapper 2 for Windows

A native Windows build of the US PlayStation 2 release (SCUS-97167). The game's own program code is translated to C++ and
compiled for x64. Nothing from the disc is included here: you need your own disc image, both to build and to play.

## Build
You need Windows 10 or 11 (64-bit), a CPU with AVX2, about 1 GB of free space, and:

- LLVM (clang), CMake, Ninja and Python 3
- Visual Studio 2022 Build Tools with the C++ workload (for the Windows SDK and runtime libraries)

Then run this in PowerShell, from this folder:

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1 -Iso "C:\path\to\PaRappa the Rapper 2 (USA).iso"
```

The result is `dist\parappa2.exe`. The image is only ever read. If exactly one `.iso` is in this folder you can leave out `-Iso`.

## Play
Start `parappa2.exe`. The first time it asks for your disc image and remembers it in `config.ini` next to the program.

| Action | Key |
|---|---|
| Triangle, Circle, Cross, Square | I, L, K, J (or numpad 8, 6, 2, 4) |
| L1, R1 / L2, R2 | Q, W / E, R |
| Directions | Arrow keys |
| Start / Select | Enter / Backspace |
| Change controls | F1 |
| Fullscreen | F11 or Alt+Enter (Esc leaves) |
| Pause the program | Pause |

In the game's menus Cross is OK and Triangle is Cancel or No.

Xbox-compatible gamepads work without setup (A is Cross, B Circle, X Square, Y Triangle). A second gamepad is player 2.

`config.ini` also holds the volume, window size, picture smoothing and `buffer_ms`. A lower `buffer_ms` gives less sound delay,
but may crackle on slower PCs. Saves are ordinary files in the `saves` folder.

If something goes wrong, `parappa2.log` in the folder you started the game from has the details.

## For developers
See [PROGRESS.md](PROGRESS.md) for the architecture, test tools and current state.
