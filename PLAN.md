# Oxet 1.6: plan

Status: **restarted small on 2026-12-29**. Version 1 is console commands only.
Project name: **Oxet 1.6**.

## Now

The first plan was too much at once. We build one small group of console commands at a time, and each is tried in the game before the next starts.

| Step | Commands | State |
|---|---|---|
| 1 | Viewmodel position: offset, size, bob, sway | Built. Loads in the game. Being tried in play |
| 2 | Crosshair: style, size, gap, thickness, dot, outline, colour | Built. Not yet tried in play |
| 3 | Map radar: size, place, zoom, turning, shape | Built. Not yet tried in play |
| Extra | Your own body in first person | Built. Not yet tried in play |
| Extra | Ray tracing | Built. Not yet tried in play |
| Extra | Your own HUD: health, armor, ammo, money and timer, in the game's look, Oxet's, or like CS:GO or CS2 | Built. Not yet tried in play |
| Extra | Scope crosshair for sniper rifles: the old one off, length, gaps, thickness, outline, colour, a dot with its own colour | Built. Not yet tried in play |
| Extra | Killfeed: place, size, time, colors, a box around your own kills | Built. Not yet tried in play |
| Extra | Chat: place, size, time, colors, the line you type in | Built. Not yet tried in play |
| Extra | Damage direction: size, distance, color, or arcs | Built. Not yet tried in play |
| Extra | Round messages: place, size, time, color | Built. Not yet tried in play |
| Extra | Weapon list: place, size, color, or one like CS:GO or CS2 | Built. Not yet tried in play |
| Extra | Scoreboard: the game's own or a modern one | Built. Not yet tried in play |
| Extra | Buy menu: the game's own, a list for the number keys, a wheel or columns | Built. Not yet tried in play |
| Extra | FPS and ping instead of net_graph, with loss and choke if you want them | Built. Not yet tried in play |
| Extra | Saving, loading and sharing setups, and crosshair codes | Built. Not yet tried in play |
| Extra | Complete looks with one click: Classic, CS:GO, CS2 and Minimal | Built. Not yet tried in play |
| Extra | Smoke and flash colors, never thinner or shorter | Built. Not yet tried in play |
| 4 | Chosen after step 3 | |

All commands, built and planned, are in [COMMANDS.md](COMMANDS.md).

Settings are also in an Oxet tab in the game's Options window. An editor for dragging HUD parts around and Oxet's own interface come later. **Everything below is the long-term plan**; the mockup it mentions is parked. The rules on VAC, compatibility and no competitive advantage apply from the start.

## 1. What we are making

A client-side mod for Counter-Strike 1.6 that modernises how the game looks and feels and lets each player customise as much as possible. Players with Oxet and players with the normal game play together on the same servers, and servers need nothing installed.

The starting point is the csldr idea (a `client.dll` that wraps the original), with more features, a real settings interface and better polish.

It is client-only, works on ordinary servers, and supports older 1.6 versions as well as the current one.

### Goals

1. Every setting can be changed in an in-game menu with a live preview. No console needed.
2. Joins any server that a normal client can join.
3. Works on both the pre-anniversary (`steam_legacy`) and current Steam builds.
4. Looks and setups can be saved and shared as a single profile file.
5. Safe to remove: uninstalling returns the exact original files.

### Non-goals

- No server plugin requirement and no changes to network messages.
- No new engine, and no replacement for Counter-Strike's own movement, shooting or hit detection.
- No Steam emulator and no support for pirated copies.
- No way to change the player's field of view. It stays at the game's standard 90. Only the weapon model has its own setting.
- No macOS. Linux is possible later.

### What would make this a failure

- **Any competitive advantage**: seeing through walls or smoke, aim or recoil help, automatic bunny-hopping, enemy positions the normal game would not show. These are out permanently.
- Players getting banned because we were careless about installation.
- A mod that breaks every time the game updates.

## 2. What already exists

| | csldr | NextClient |
|---|---|---|
| How it works | Replaces `client.dll`, renames the original to `client_orig.dll` and passes calls through | Own launcher plus several modules that patch the running engine |
| Game versions | Author says every official version | Only build 8684 (`steam_legacy`) |
| Settings | Console commands and text files | Menus with previews, added in 2.5.4 |
| Strong at | Weapon position, sway, bob, crosshair, widescreen FOV | Radar, killfeed, themes, Discord, new renderer |
| Weak at | No menu, no HUD work | Tied to one build, large and complex |
| Licence | None found | None found |

**NextClient already has menus, a radar, a killfeed and themes.** "More features" alone will not set Oxet apart. The open space is csldr's wide version support combined with a better interface, a full HUD editor and shareable profiles.

**Neither project has a licence file.** Public code without a licence is still copyrighted. We can study how they work, but we write our own code unless the authors give permission.

## 3. The main risk: VAC

- Steam's VAC page says modifications designed to give an advantage trigger a ban, and that this includes changes to a game's core executables and DLLs. VAC bans are permanent.
- csldr says to play on VAC-secured servers at your own risk.
- NextClient warns that putting its files in Steam's own game folder will lead to a VAC ban, and tells users to make a separate copy of the game.

Oxet changes a DLL, so **nobody can promise it is ban-proof**, even with purely cosmetic features. What we do about it:

1. Change one file only, `client.dll`, and keep the original beside it. Installing into Steam's folder is allowed (decided 2026-12-29), so `-insecure` is what keeps testing off VAC servers.
2. Develop and test with `-insecure` on a local server.
3. Do not patch the engine in memory in version 1.
4. Publish the source, and show the risk clearly before installation.
5. Test on secured servers only with a spare account, and only if you decide to.

## 4. Approaches

**A. Our own wrapper `client.dll` (recommended).** The game loads our DLL, which loads the original and passes everything through, changing only what we want.
- For: the original game code still runs, so server compatibility comes almost for free. It uses the documented interface, so it can cover several game versions.
- Against: the main menu is outside its reach, and some deep changes are not possible.

**B. Build on NextClient.** Start from its code and add to it.
- For: the most features on day one.
- Against: no licence, locked to one game build, and it relies on patching the engine. It conflicts with supporting several versions.

**C. Rewrite `client.dll` completely.** Replace Counter-Strike's client code with our own.
- For: total control.
- Against: we would have to reproduce weapon prediction exactly. Small mistakes feel like lag or missed shots. By far the most work and the highest compatibility risk.

**Picked: A**, written from scratch in C++. The main menu and server browser are outside its reach, so they become a separate optional module (see milestone 7).

## 5. How it works

```
Counter-Strike (hl.exe + engine, untouched)
        |  loads
        v
client.dll  = Oxet
   |- Proxy       passes every call to the original
   |- Settings    one list of all options, with defaults and limits
   |- Menu        in-game window with live preview
   |- HUD         health, ammo, money, timer, radar, killfeed
   |- View        widescreen fix, weapon position, sway, bob, inspect
   |- Profiles    save, load, import, export
        |  forwards to
        v
client_orig.dll  = Valve's original, unmodified
```

Rules that keep it compatible:

- Movement, shooting and user commands are always passed through unchanged.
- Server messages are read for display and always handed on to the original.
- If a feature cannot start on some game version, it switches itself off and the game carries on.
- Every setting is also a console variable, so old configs and binds work.

### Technical choices

| Part | Choice | Why |
|---|---|---|
| Language | C++20, 32-bit | The game is 32-bit, so the DLL must be too |
| Compiler | Visual Studio 2026 with its bundled CMake | Both already on this PC |
| Game headers | Valve's Half-Life SDK | Official. Its licence requires free distribution and including the licence |
| Menu library | Dear ImGui, OpenGL 2 backend, custom Oxet theme | MIT licence, suits the game's old OpenGL |
| Settings files | JSON profiles | Easy to share and edit |

The menu needs OpenGL mode. In software mode, Oxet offers console settings only.

## 6. The interface

The clickable mockup in [mockup/index.html](mockup/index.html) is the reference. It covers the main and pause menus, server browser, new game, loading, team and character choice, the in-match HUD, buy menu, radio, scoreboard, round end, spectating, settings, HUD editor and console.

Rules it follows:

- **Two looks, one switch.** New players start with *Original*, so the game looks familiar, and turn on *Modern* themselves in settings. *Modern* is the Oxet design. *Original* is CS 1.6 the way it used to be: plain menu list, square Steam windows, bare amber HUD, round green radar, plain killfeed and the classic buy menu. Each look keeps its own settings, so switching loses nothing; mouse, volume and screen settings are shared. In the real mod, Original leaves the game's own drawing alone wherever it can.
- **Modern: the 2003 olive menu, grown up.** Bevelled panels, brass highlights, amber HUD numbers, menu list at the lower left. Things stay where players' hands remember them.
- **Settings are a window.** Players drag it anywhere, and it remembers its place. Small flat previews show the result; settings never draws a 3D view of its own.
- **Simple and Advanced.** Simple shows the settings most players want. Advanced shows all of them. Search always looks through both, and the choice is remembered.
- **Any colour can be changed:** crosshair, each HUD number, radar, killfeed, chat, buy menu, teams and the menus themselves. A colour can copy another, such as killfeed names copying the team colour, until the player picks their own.
- **Four buy menus** with the same weapons and prices, and all of them work with number keys. The player picks one in settings:
  1. CS 1.6: the original window, with mouse or keys
  2. CS 1.6 text: a list on the left with number keys only. The mouse keeps aiming and the player can still move and shoot
  3. CS:GO: a wheel
  4. CS2: everything at once, in columns
- **Only what the old OpenGL can draw:** flat fills, straight edges and text. No blur.
- **No extra information.** The radar shows teammates and the bomb carrier only, like the original.
- Every setting has a reset, an exact value and a console name. Search finds it by either name.
- Joining a VAC-secured server shows the risk first.

Opened in-game with `Insert`.

## 7. Features

**Version 1**

- Modern and Original looks, with a switch in settings
- Settings window with Simple and Advanced modes
- Crosshair editor: styles, size, gap, thickness, outline, dot, colours, share codes
- HUD editor: position, scale, opacity and separate colours for health, armour, ammo, money and timer
- Weapon view: weapon field of view, position, left or right hand, sway, bob, inspect
- Correct widescreen view at the standard field of view, with no slider
- Killfeed and chat styling, with every colour adjustable
- Themes and shareable profiles

**Version 2**

- Modern radar, showing only what the normal radar already shows
- Four buy menu styles
- Scoreboard restyle
- Damage and round summary, using only information the server already sends
- Hit and kill sound choices
- Skin and hand model manager. Some servers check model files, so it needs an easy off switch

**Menu module** (separate and optional, because it reaches further into the game and so carries more risk)

- Main menu, new game screen and server browser
- Loading screen with download progress

**Later, if wanted**

- Newer rendering effects
- Linux
- Discord status

## 8. Milestones

Each one ends with something you can run and judge.

| # | Milestone | Done when |
|---|---|---|
| 0a | Interface mockup | Every screen can be clicked through in a browser and you are happy with it |
| 0 | Safe test setup | The game runs our test build with `-insecure`, and only `client.dll` differs from the original |
| 1 | Invisible wrapper | The game plays exactly as normal through our DLL, on both Steam builds |
| 2 | Settings and menu | The menu opens in-game, a setting changes live and survives a restart |
| 3 | Crosshair and view | Crosshair editor, weapon view and widescreen FOV work |
| 4 | HUD editor | Every version 1 HUD element can be moved, resized and recoloured |
| 5 | Killfeed, themes, profiles | A profile exported on one PC looks the same on another |
| 6 | Installer and first release | Install and uninstall both work, and uninstall restores the original files |
| 7 | Menu module | The new main menu and server browser work, and switching them off brings back the original ones |

Milestone 1 is the first mod code on purpose: it proves the compatibility promise before time goes into features.

### Testing

- Automatic tests for settings, profiles and file handling.
- A check that our DLL exposes every function the original does.
- A manual checklist per game build: join, buy, shoot, die, spectate, change map, record a demo, disconnect.
- Mixed play: one normal client and one Oxet client on the same unmodified local server.

## 9. This PC

- Visual Studio 2026 with C++ tools and CMake is installed. Git and the GitHub CLI are installed.
- Counter-Strike is in `D:\SteamLibrary\steamapps\common\Half-Life`, on the `steam_legacy` branch.
- **There is already a `client_orig.dll` in `cstrike\cl_dlls`**, a different file from the current `client.dll`. It looks like a leftover from another mod or game version. We will leave it alone and never use it as the "original".
- Testing the current Steam build needs a second game copy from the default branch.

## 10. GitHub

Public repository. It holds this plan, the mockup, our source, the build instructions and Valve's SDK licence. It never contains Valve's own DLLs or game files.

## 11. Decisions made

- Approach A, the wrapper.
- Restart: console commands first, in small steps. The interface comes later.
- Settings go in one separate Oxet tab in the game's own Options window for now. The old crosshair settings leave the Multiplayer tab.
- It is called viewmodel position, not weapon position.
- Name: Oxet 1.6. GitHub: public.
- A mockup of the whole interface comes first: main menu, server browser, settings, in-match HUD and everything between.

Still open: the final feature list, which the mockup should help settle.

## Sources

- csldr: https://github.com/mikkokko/csldr
- NextClient: https://github.com/CS-NextClient/NextClient
- Half-Life SDK: https://github.com/ValveSoftware/halflife
- Dear ImGui: https://github.com/ocornut/imgui
- Steam VAC page: https://help.steampowered.com/en/faqs/view/571A-97DA-70E9-FF74
