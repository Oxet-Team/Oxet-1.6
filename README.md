# Oxet 1.6

**Make Counter-Strike 1.6 look the way you want.** Change your crosshair, HUD, radar, killfeed, chat, buy menu and more, right in the game's Options window. Oxet runs only on your computer, so servers need nothing installed, and other players see the same game as always.

### [Download the latest version](https://github.com/Oxet-Team/Oxet-1.6/releases/latest)

[Install](#install) · [Features](#features) · [Settings](#change-your-settings) · [All commands](COMMANDS.md) · [Remove](#remove-oxet) · [Problems](#if-something-does-not-work)

> [!WARNING]
> **Start the game with `-insecure`.** Oxet replaces one of the game's files. It gives no advantage, but nobody can promise that VAC will never act on it, and VAC bans are permanent. `-insecure` keeps you off VAC servers. Remove Oxet before you play on them.

## Install

You need Counter-Strike 1.6 on Steam, on Windows. Both the current version and the older `steam_legacy` version work, with the same file.

1. **Download** `client.dll` from the [latest release](https://github.com/Oxet-Team/Oxet-1.6/releases/latest).
2. **Close the game** and open its `cl_dlls` folder. It is normally here:
   ```
   C:\Program Files (x86)\Steam\steamapps\common\Half-Life\cstrike\cl_dlls
   ```
3. **Rename** the game's `client.dll` to `client_orig.dll`. Do not delete it, because Oxet needs it.
4. **Put Oxet's `client.dll`** in that folder.
5. In Steam, open the game's **Properties** and add `-insecure` to the launch options. Then start the game.

To check that it worked, open **Options** in the game. There is a new **Oxet** tab.

**Updating:** replace only `client.dll` with the new one. Leave `client_orig.dll` alone.

## Features

Changes to the game's look stay off until you turn them on, so the game looks familiar at first.

| | What you can do |
|---|---|
| **Complete looks** | Change the whole screen with one click: Classic, CS:GO, CS2 or Minimal. One more click brings your own settings back |
| **Crosshair** | Set the size, gap, thickness, outline, dot and color. Share it as a short code |
| **Scope crosshair** | Replace the one in sniper scopes, with your own gaps and a dot in any color |
| **Viewmodel** | Move and resize the weapon on your screen, and change how much it moves |
| **Inspect** | Look at your weapon skin with a key, if the skin has an inspect animation |
| **Map radar** | See the map instead of the green radar, round or square |
| **HUD** | Move, resize and recolor health, armor, ammo, money and the timer, in the game's look, Oxet's, or one like CS:GO or CS2 |
| **Damage direction** | Move, resize and recolor the marks that show where you were hit from, or use arcs |
| **Round messages** | Move, resize and recolor texts such as "Terrorists Win!", and choose how long they stay |
| **Weapon list** | The list you see when you switch weapons: move, resize and recolor it, or use one like CS:GO or CS2 |
| **Scoreboard** | A modern one with both teams next to each other, in the size you like |
| **Killfeed** | Move, resize and recolor it, and put a box around your own kills |
| **Chat** | Move, resize and recolor it, and choose how long messages stay |
| **Buy menu** | Choose the game's own, a list for the number keys, a wheel like CS:GO or columns like CS2 |
| **FPS and ping** | Use a small, clean display instead of `net_graph` |
| **Smoke and flash** | Change their color. They never get thinner, weaker or shorter |
| **Your own body** | Look down and see your torso, legs and feet |
| **Ray tracing** | Add sun shadows, soft shading and reflections. Needs a graphics card with OpenGL 4.3 |
| **Setups** | Save all your settings under a name, and send the file to a friend |

**No unfair advantage.** Oxet never shows you anything the normal game would hide. The world's field of view stays at 90.

## Change your settings

**In the menu:** open **Options**, then the **Oxet** tab. Most parts show a small example that changes as you move the sliders. Press **Apply** to use your changes.

**In the console:** every setting is also a command. Some to start with:

| Type this | What you get |
|---|---|
| `crosshair_style 1` | Your own crosshair |
| `scope_style 1` | Your own crosshair in sniper scopes |
| `radar_style 1` | The map radar |
| `hud_style 1` | Oxet's HUD. `2` is like CS:GO and `3` like CS2 |
| `damage_style 1` | Arcs that show where you were hit from |
| `buymenu_style 2` | The buy menu as a wheel |
| `killfeed_me 1` | A box around your own kills |
| `stats_fps 1` and `stats_ping 1` | The FPS and ping display |
| `bind v viewmodel_inspect` | Inspect your weapon skin with V |
| `firstperson_body 1` | Your own body when you look down |
| `rt 1` | Ray tracing |
| `oxet_look cs2` | A complete look. Also `csgo`, `minimal` and `classic`. `oxet_undo` brings your own settings back |
| `oxet_save mysetup` | All your settings saved as "mysetup" |

`oxet_help` lists the help command of every group. [COMMANDS.md](COMMANDS.md) explains every command, with its range and normal value.

## Remove Oxet

1. Close the game and open the same `cl_dlls` folder.
2. Delete Oxet's `client.dll`.
3. Rename `client_orig.dll` back to `client.dll`.

The game now has its original file back. You can then take `-insecure` out of the launch options.

## If something does not work

- **There is no Oxet tab in Options.** Check that the `client.dll` in the `cl_dlls` folder is Oxet's and not the game's. If Valve has just updated the game, the tab stays away until Oxet knows the new version. The [console commands](COMMANDS.md) still work.
- **A message says `client_orig.dll` is missing.** That is the game's own `client.dll`, renamed in step 3. If you no longer have it, delete Oxet's `client.dll`, let Steam verify the game files, and install again.
- **Oxet is gone after Steam updated or repaired the game, or after you changed its version.** Steam put its own `client.dll` back. Delete the old `client_orig.dll`, then install Oxet again from step 3.
- **A message says `client_orig.dll` is from another version of the game.** Delete both `client.dll` and `client_orig.dll`, let Steam verify the game files, and install again.
- **The radar, HUD or viewmodel size does not change.** These need the game's OpenGL mode. Choose it in Options, under Video.
- **Inspect does nothing.** The game's own weapons have no inspect animation. You need a weapon skin that has one.

For anything else, [open an issue](https://github.com/Oxet-Team/Oxet-1.6/issues) and say what you did, what happened and which version you have.

## Where it stands

This is version 0.21.0, an early one. Each feature passes its own tests outside the game, but not everything has been tried in a real match yet. What comes next is in the [issues](https://github.com/Oxet-Team/Oxet-1.6/issues).

## For developers

You need Visual Studio 2026 with C++ tools. Run these in its Developer PowerShell:

```powershell
./tools/get-sdk.ps1
cmake --preset default
cmake --build --preset default
ctest --preset default
./tools/install.ps1 -Game "C:\Program Files (x86)\Steam\steamapps\common\Half-Life"
```

The install script does the renaming for you. Add `-Remove` to put the original file back.

- [How Oxet works](docs/HOW_IT_WORKS.md): what each part does inside, and the test programs
- [PLAN.md](PLAN.md): the long-term plan
