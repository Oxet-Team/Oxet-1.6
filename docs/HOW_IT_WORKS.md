# How Oxet works

For anyone who wants to read or change the code. To just play, see the [README](../README.md).

Oxet is a `client.dll` that loads the game's own one, renamed `client_orig.dll`, and passes everything through to it. It steps in only where a setting asks for something else. With every setting at its normal value, the game draws everything itself.

## Part by part

- **Options tab:** the game's menu has no way to ask for another tab, so Oxet calls the functions the menu uses to build its own. No menu file is changed. Oxet knows two exact versions of the menu, the current one and the one in `steam_legacy`. With any other version there is no tab, and the console commands still work.
- **Examples in the tab:** Oxet draws them itself, using your game's own AK-47 and its picture of de_dust2. The crosshair, HUD, killfeed, chat and buy menu examples use the same code as the real ones.
- **Inspect:** many weapon skins have an inspect animation the game never plays. Oxet finds it by its name in the skin's file and asks the engine to play it, on your screen only. The game's idle animation waits until it is over. Everything else the weapon does ends it at once.
- **Crosshair:** the game draws its crosshair as four small boxes. Oxet catches those four and draws yours in their place, so it appears only when the game would show one.
- **Scope crosshair:** the game has two crosshairs in its scope. It draws four thin lines with the functions its windows use, and asks the engine to show a picture of a black cross with a red dot on top. Oxet catches both and draws yours instead. The black around the scope is still drawn by the game.
- **Map radar:** when the game is about to draw its green radar, Oxet draws the map there. Teammates, bomb and hostages come from the same server messages the game's radar uses, with the same limits. The map is the overview picture made for spectators. Maps without one get a picture drawn from the map file: Oxet starts at the spawn points and colours every place a player can walk to.
- **Your own HUD:** the game draws health, armor, ammo, money and the timer as small number pictures. Oxet reads the numbers off those pictures as they are drawn, leaves them out, and draws its own. So it knows nothing the game would not show, and what the game hides stays hidden. If you change the game's own numbers instead, Oxet holds back the parts you changed and has the engine draw the same pictures again in their new place, size and color.
- **Damage direction:** the game has one picture for each of four directions. If you change them, Oxet catches those pictures and draws them again, or draws arcs in their place. It gets the direction and the brightness from what the game draws, so it can not know more than you would see. The game's picture has only red in it, so for another color Oxet reads the shape from the file and colors it itself.
- **Round messages:** the game writes them letter by letter at one fixed height and in one color. Oxet knows them by that, holds them back, and draws them again. If it turns out to be other text, that is drawn as the game asked.
- **Weapon list:** the game draws it from small pictures and boxes. If you change it, Oxet catches those and draws them again. The lists like CS:GO and CS2 are drawn by Oxet, from the messages the server sends about your own weapons and ammo. While you choose, Oxet sees in the game's own list which weapon is selected. The shapes of the weapons are the outlines of the models in your game folder, turned the way the killfeed's pictures show them. Grenades, the bomb and the MAC-10 are Oxet's own shapes.
- **Scoreboard:** the game keeps opening, closing and updating its own window. With the modern one on, Oxet leaves out how that window looks and draws its own in its place. For each row it calls the game's own function that decides what a player may see. So who has the bomb, for example, is only shown to those the game would tell. In a version of the game that Oxet does not know, the game's own scoreboard stays.
- **Killfeed:** if you change it, Oxet catches the names and weapons the game draws there and draws them again in their new place, size and color. It knows which kills are yours from the same message the server sends to every player.
- **Chat:** the game draws it letter by letter. If you change it, Oxet catches those letters and draws them again in their new place, size and color. Messages the game does not draw never reach Oxet.
- **Buy menu:** Oxet takes over the `buy` command, makes the same two checks as the game (in the buy zone, alive) and sends the server the same commands the game's buttons send. The pictures are the game's own, or those of your weapon pack. While the wheel or the columns are open, what the mouse would have turned moves the pointer instead.
- **FPS and ping:** Oxet counts the frames itself and asks the engine for ping and packet loss. The engine keeps choke to itself, so Oxet looks up where it is stored and only reads it. If that place does not look exactly as expected, choke shows a line and the rest still works.
- **Setups:** each one is a text file with names and numbers in `cstrike\oxet`. Oxet reads it as nothing else, because it can come from a stranger: unknown names are skipped and nothing is ever run. A crosshair code holds the same kind of numbers, with a check at the end that notices a wrong letter.
- **Smoke and flash colors:** Oxet notices when the game sets off a smoke grenade. It colors the thin stream there, and the puffs of the cloud while the game's particle library draws them. It also changes the color of a white flash when it starts. Thickness, strength and time are never touched.
- **Complete looks:** a look is a list of settings and numbers inside Oxet, used the same way as a setup you saved. Settings that are not in it go to normal, except those that are not part of a look, such as ray tracing.
- **Your own body:** it is the player model you are wearing. The head, arms and second gun are hidden, and the torso is lowered a little, because the game puts your eyes at chest height. Other players look the same as always.
- **Ray tracing:** it reads the map file and, for each pixel, sends rays through the map on the graphics card. Players, weapons, doors and see-through textures do not appear in reflections and cast no traced shadows. For players that is on purpose: a shadow or reflection could give away someone you cannot see.

## Tests

`ctest --preset default` runs the tests that need no game. The other programs in `tests` use the files of an installed game and never start it. The comment at the top of each file says how to run it. They work with the files of both versions of the game.

| Program | What it does |
|---|---|
| `rt_view`, `radar_view`, `radar_map_view`, `body_view` | Draw a real map or player model and save pictures |
| `options_view` | Does the same with the game's real Options window, and presses its controls |
| `hud_view` | Runs the game's own client file and checks every number the HUD shows and every line of the killfeed. It hits you from four sides and sends round messages, to see that they end up in the right place. It switches weapons in every way and checks the list. It opens the game's real scoreboard window and checks what the modern one shows for each team, also with 32 players. It also compares the buy menu with the game's own: when it opens, what it sends, and every item and price |
| `effects_view` | Does the same with the game's particle library and the smoke color |
