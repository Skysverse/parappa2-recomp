# PaRappa the Rapper 2 for Windows

A native Windows build of the US PlayStation 2 release (SCUS-97167). The game's own program code is translated to C++ and
compiled for x64. Nothing from the disc is included here: you need your own disc image, both to build and to play.

> **Unofficial fan project.** It is not made, approved or supported by Sony Interactive Entertainment or the game's creators.
> PaRappa the Rapper and PlayStation are trademarks of their owners. No game files or ready-made program are provided:
> use a disc image of your own copy, and please don't share the image or the program you build from it.

## Build
You need Windows 10 or 11 (64-bit), a CPU with AVX2, about 1 GB of free space, and:

- LLVM (clang), CMake, Ninja and Python 3
- Visual Studio 2022 Build Tools with the C++ workload (for the Windows SDK and runtime libraries)

Then run this in PowerShell, from this folder:

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1 -Iso "C:\path\to\PaRappa the Rapper 2 (USA).iso"
```

The result is `dist\parappa2.exe`. The image is only ever read. If exactly one `.iso` is in this folder you can leave out `-Iso`.
For your own program icon, put an `icon.ico` in this folder before building.

## Play
Start `parappa2.exe`. The first time it asks for your disc image and remembers it in `config.ini` next to the program.

| Action | Key |
|---|---|
| Triangle, Circle, Cross, Square | I, L, K, J (or numpad 8, 6, 2, 4) |
| L1, R1 / L2, R2 | Q, W / E, R |
| Directions | Arrow keys |
| Start / Select | Enter / Backspace |
| Settings (picture, sound, controls) | F1, or right-click the title bar |
| Fullscreen | F11 or Alt+Enter (Esc leaves) |
| Pause the program | Pause |

In the game's menus Cross is OK and Triangle is Cancel or No.

Xbox-compatible gamepads work without setup (A is Cross, B Circle, X Square, Y Triangle). A second gamepad is player 2.

### Settings
Press F1. The game pauses, changes show at once behind the window, and everything is remembered.

| Setting | Choices |
|---|---|
| Graphics | **Original** (exactly the PlayStation 2 picture), **High** (1280x896), **Ultra** (1920x1120), **Max** (2560x1792). All but Original add sharper textures and smooth edges. |
| Frame rate | **60** (as the original) or **120**: real in-between pictures at your monitor's refresh rate, whatever that is. The game itself always runs at its original speed, so timing, scores and replays are the same. |
| Shape | **Stretch** to the window, **Original 4:3** with black bars, or **Widescreen**, which shows more of the scene at the sides. |

Movies keep their own frame rate. On a monitor below 70 Hz the 120 setting has no effect. If the picture stutters, choose a lower
Graphics level first: Original at 60 fps needs no graphics card at all.

`config.ini` also holds the window size and `buffer_ms`. A lower `buffer_ms` gives less sound delay, but may crackle on slower PCs.
Saves are ordinary files in the `saves` folder.

If something goes wrong, `parappa2.log` in the folder you started the game from has the details.

## For developers
See [PROGRESS.md](PROGRESS.md) for the architecture, test tools and current state.

## License
The code in this repository is under the [MIT License](LICENSE). The license does not cover PaRappa the Rapper 2 itself, or the code
and program that the build makes from your disc image: those contain the game's own code, which belongs to its owners.
