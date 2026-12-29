# Oxet 1.6

A client-side mod for Counter-Strike 1.6 that lets players change how the game looks through console commands. It works on ordinary servers.

Current stage: version 0.1.1, viewmodel position. It loads in the real game. The commands pass their own tests and are now being tried in play.

## Commands

Type `viewmodel_help` in the console to see these with their current values. The game saves them by itself, and they work in config files and key binds.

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

## Ray tracing (only on the Zaki's-Shenanigans branch)

Off until you type `rt 1`. `rt_help` lists everything.

| Command | What it does | Range | Normal |
|---|---|---|---|
| `rt` | On or off | 0 or 1 | 0 |
| `rt_shadows` | Sharp sun shadows | 0 to 1 | 0.8 |
| `rt_ao` | Soft shading where walls meet | 0 to 2 | 1 |
| `rt_reflections` | Reflections on floors, walls and water | 0 to 2 | 1 |
| `rt_quality` | 1 is fast, 2 traces every pixel | 1 to 2 | 1 |
| `rt_reset` | Puts everything back to normal | | |

It reads the map file, and for each pixel sends rays through the map on the graphics card. It needs OpenGL 4.3.

Players, weapons, doors and see-through textures do not appear in reflections and cast no traced shadows. For players that is on purpose: a shadow or reflection could give away someone you cannot see.

`rt_view` draws a real map outside the game and saves before and after pictures. Run it without arguments to see how.

## Your own body (only on the Zaki's-Shenanigans branch)

Look down and see your torso, legs and feet. Off until you type `firstperson_body 1`.

| Command | What it does | Range | Normal |
|---|---|---|---|
| `firstperson_body` | On or off | 0 or 1 | 0 |
| `firstperson_body_back` | How far the body sits behind your eyes | 0 to 32 | 10 |
| `firstperson_help` | Lists these | | |

It uses the player model you are wearing. The head, arms and second gun are hidden, and the torso is lowered a little, because the game puts your eyes at chest height. Other players look the same as always. Needs OpenGL mode.

`body_view` draws this outside the game from a player model file.

## VAC

Oxet replaces one of the game's files. It gives no advantage, but nobody can promise that VAC will never act on it, and VAC bans are permanent. Start the game with `-insecure`, which keeps it off VAC servers, and remove Oxet before playing on them.

## Build and install

Needs Visual Studio 2026 with C++ tools. Run these in its Developer PowerShell:

```powershell
./tools/get-sdk.ps1
cmake --preset default
cmake --build --preset default
ctest --preset default
./tools/install.ps1 -Game "C:\Program Files (x86)\Steam\steamapps\common\Half-Life"
```

The installer changes one file, `client.dll`, and keeps the original beside it as `client_orig.dll`. Add `-Remove` to put it back.

## More

- [PLAN.md](PLAN.md): what we are building and in what order
- [mockup/index.html](mockup/index.html): the parked interface mockup
