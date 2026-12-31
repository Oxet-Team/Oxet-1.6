# Oxet 1.6

A client-side mod for Counter-Strike 1.6 that lets players change how the game looks, in the game's own Options window or through console commands. It works on ordinary servers.

Current stage: version 0.17.0. It loads in the real game. Each feature passes its own tests outside the game and is being tried in play.

## Settings

Open Options and choose the **Oxet** tab. It has eleven parts: Video (ray tracing and your own body), Crosshair, Viewmodel, Radar, HUD, Killfeed, Chat, Buy (four buy menus), Effects (smoke and flash colors), FPS (with ping, packet loss and choke) and Setups (save, load and share). All except Video and Setups have a small example that changes while you move the sliders. Press Apply to use your changes in the game. The game's old crosshair settings are hidden from the Multiplayer tab, because Oxet has its own.

The same settings are console commands:

| Group | Start with |
|---|---|
| Viewmodel position | `viewmodel_help` |
| Inspect your weapon skin | `bind v viewmodel_inspect` |
| Custom crosshair | `crosshair_style 1`, then `crosshair_help` |
| Scope crosshair for sniper rifles | `scope_style 1`, then `scope_help` |
| Map radar | `radar_style 1`, then `radar_help` |
| Your own HUD | `hud_help`. `hud_style 1` for Oxet's numbers |
| Killfeed | `killfeed_help`. `killfeed_me 1` for a box around your own kills |
| Chat | `chat_help` |
| Buy menu | `buymenu_style 1`, `2` or `3`, then `buymenu_help` |
| FPS and ping, instead of `net_graph` | `stats_fps 1` and `stats_ping 1`, then `stats_help` |
| Smoke and flash colors | `effects_help` |
| Save, load and share a setup or a crosshair | `oxet_help` |
| Your own body in first person | `firstperson_body 1`, then look down |
| Ray tracing | `rt 1`, then `rt_help` |

**[COMMANDS.md](COMMANDS.md) lists every command**, both the ones that work now and the planned ones.

## How it works

- **Options tab:** the game's menu has no way to ask for another tab, so Oxet calls the functions the menu uses to build its own. No menu file is changed. This works with one exact version of the menu, the one in the game's `steam_legacy` version. With any other version there is no tab, and the console commands still work.
- **Examples in the tab:** Oxet draws them itself, using your game's own AK-47 and its picture of de_dust2. The crosshair, HUD, killfeed, chat and buy menu examples use the same code as the real ones.
- **Inspect:** many weapon skins have an inspect animation the game never plays. Oxet finds it by its name in the skin's file and asks the engine to play it, on your screen only. The game's idle animation waits until it is over. Everything else the weapon does ends it at once.
- **Crosshair:** the game draws its crosshair as four small boxes. Oxet catches those four and draws yours in their place, so it appears only when the game would show one.
- **Scope crosshair:** the game has two crosshairs in its scope. It draws four thin lines with the functions its windows use, and asks the engine to show a picture of a black cross with a red dot on top. Oxet catches both and draws yours instead. The black around the scope is still drawn by the game.
- **Map radar:** when the game is about to draw its green radar, Oxet draws the map there. Teammates, bomb and hostages come from the same server messages the game's radar uses, with the same limits. The map is the overview picture made for spectators. Maps without one get a picture drawn from the map file: Oxet starts at the spawn points and colours every place a player can walk to.
- **Your own HUD:** the game draws health, armor, ammo, money and the timer as small number pictures. Oxet reads the numbers off those pictures as they are drawn, leaves them out, and draws its own. So it knows nothing the game would not show, and what the game hides stays hidden. If you change the game's own numbers instead, Oxet holds back the parts you changed and has the engine draw the same pictures again in their new place, size and color.
- **Killfeed:** if you change it, Oxet catches the names and weapons the game draws there and draws them again in their new place, size and color. It knows which kills are yours from the same message the server sends to every player.
- **Chat:** the game draws it letter by letter. If you change it, Oxet catches those letters and draws them again in their new place, size and color. Messages the game does not draw never reach Oxet.
- **Buy menu:** Oxet takes over the `buy` command, makes the same two checks as the game (in the buy zone, alive) and sends the server the same commands the game's buttons send. The pictures are the game's own. While the wheel or the columns are open, what the mouse would have turned moves the pointer instead.
- **FPS and ping:** Oxet counts the frames itself and asks the engine for ping and packet loss. The engine keeps choke to itself, so Oxet looks up where it is stored and only reads it. If that place does not look exactly as expected, choke shows a line and the rest still works.
- **Setups:** each one is a text file with names and numbers in `cstrike\oxet`. Oxet reads it as nothing else, because it can come from a stranger: unknown names are skipped and nothing is ever run. A crosshair code holds the same kind of numbers, with a check at the end that notices a wrong letter.
- **Smoke and flash colors:** Oxet notices when the game sets off a smoke grenade. It colors the thin stream there, and the puffs of the cloud while the game's particle library draws them. It also changes the color of a white flash when it starts. Thickness, strength and time are never touched.
- **Your own body:** it is the player model you are wearing. The head, arms and second gun are hidden, and the torso is lowered a little, because the game puts your eyes at chest height. Other players look the same as always.
- **Ray tracing:** it reads the map file and, for each pixel, sends rays through the map on the graphics card. Players, weapons, doors and see-through textures do not appear in reflections and cast no traced shadows. For players that is on purpose: a shadow or reflection could give away someone you cannot see.

`rt_view`, `radar_view`, `radar_map_view` and `body_view` draw a real map or player model outside the game and save pictures. `options_view` does the same with the game's real Options window, and presses its controls. `hud_view` runs the game's own client file and checks every number the HUD shows and every line of the killfeed. It also compares the buy menu with the game's own: when it opens, what it sends, and every item and price. `effects_view` does the same with the game's particle library and the smoke color. The comment at the top of each file in `tests` says how to run it.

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
