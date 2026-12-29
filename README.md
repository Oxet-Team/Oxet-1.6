# Oxet 1.6

A client-side mod for Counter-Strike 1.6 that lets players change how the game looks through console commands. It works on ordinary servers.

Current stage: version 0.1.0, viewmodel position. It passes its own tests but **has not been run in the real game yet**.

## Commands

Type `viewmodel` in the console to see these with their current values. The game saves them by itself, and they work in config files and key binds.

| Command | What it does | Range | Normal |
|---|---|---|---|
| `viewmodel_offset_x` | Right (+) or left (-) | -10 to 10 | 0 |
| `viewmodel_offset_y` | Forward (+) or back (-) | -10 to 10 | 0 |
| `viewmodel_offset_z` | Up (+) or down (-) | -10 to 10 | 0 |
| `viewmodel_fov` | Size. A lower number makes it bigger. The world does not change | 54 to 120 | 90 |
| `viewmodel_bob` | Movement when walking. 0 is still | 0 to 2 | 1 |
| `viewmodel_sway` | How far it trails when you turn. 0 is off | 0 to 2 | 0 |
| `viewmodel_reset` | Puts everything back to normal | | |

`viewmodel_bob` scales the game's own `cl_bob`, so it also changes the small camera movement that goes with it. `viewmodel_fov` needs the game's OpenGL mode.

## VAC

Oxet replaces one of the game's files. It gives no advantage, but nobody can promise that VAC will never act on it, and VAC bans are permanent. Use a separate copy of the game and start it with `-insecure` while testing. The installer refuses to touch Steam's own folder.

## Build and install

Needs Visual Studio 2026 with C++ tools. Run these in its Developer PowerShell:

```powershell
./tools/get-sdk.ps1
cmake --preset default
cmake --build --preset default
ctest --preset default
./tools/install.ps1 -Game "D:\Games\CS-Oxet"
```

Add `-Remove` to the last one to put the original file back.

## More

- [PLAN.md](PLAN.md): what we are building and in what order
- [mockup/index.html](mockup/index.html): the parked interface mockup
