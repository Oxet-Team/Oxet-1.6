# Oxet commands

Every console command in Oxet: the ones that work now, then the ones we plan to add.

Open the console and type a name and a number, for example `crosshair_size 6`. The game saves your settings by itself. Every setting under "Working now" is also in the game's Options window, in the Oxet tab. They also work in config files and key binds.

## Working now

| Group | See its commands in the game | Put it back to normal | Off until |
|---|---|---|---|
| Viewmodel position | `viewmodel_help` | `viewmodel_reset` | always on |
| Custom crosshair | `crosshair_help` | `crosshair_reset` | `crosshair_style 1` |
| Scope crosshair | `scope_help` | `scope_reset` | `scope_style 1` |
| Map radar | `radar_help` | `radar_reset` | `radar_style 1` |
| Your own HUD | `hud_help` | `hud_reset` | you change something, or `hud_style 1`, `2` or `3` |
| Damage direction | `damage_help` | `damage_reset` | you change something |
| Round messages | `messages_help` | `messages_reset` | you change something |
| Weapon list | `weapons_help` | `weapons_reset` | you change something |
| Scoreboard | `scoreboard_help` | `scoreboard_reset` | `scoreboard_style 1` |
| Killfeed | `killfeed_help` | `killfeed_reset` | you change something |
| Chat | `chat_help` | `chat_reset` | you change something |
| Buy menu | `buymenu_help` | `buymenu_reset` | `buymenu_style 1`, `2` or `3` |
| Smoke and flash colours | `effects_help` | `effects_reset` | you choose a colour |
| Your own body | `firstperson_help` | `firstperson_body 0` | `firstperson_body 1` |
| Ray tracing | `rt_help` | `rt_reset` | `rt 1` |

### Complete looks

| Command | What it does |
|---|---|
| `oxet_look` | Changes the whole screen at once: `oxet_look cs2`. Without a name it lists the looks |
| `oxet_undo` | Brings your own settings back |
| `oxet_reset` | Puts everything in Oxet back to normal. `oxet_undo` works after this too |

| Look | What you get |
|---|---|
| `classic` | The normal CS 1.6 |
| `csgo` | HUD in the corners, buy wheel, round radar, a green crosshair and white text |
| `cs2` | HUD near the middle, buy columns, a larger radar and a shorter crosshair |
| `minimal` | A small white HUD without background, a small radar, a thin crosshair and the buy list for the number keys |

A look replaces your crosshair, scope crosshair, viewmodel position, radar, HUD, damage direction, round messages, weapon list, scoreboard, killfeed, chat and buy menu. It leaves the rest as you have it: ray tracing, smoke and flash colours, your own body and the FPS display. You can change everything afterwards, and trying several looks in a row still lets `oxet_undo` bring back your own.

They are Oxet's own drawings in the style of those games, with no files from them.

### Save and share your setup

| Command | What it does |
|---|---|
| `oxet_save` | Saves every Oxet setting under a name. For example `oxet_save awp`. If you already have that name, type it a second time to replace it |
| `oxet_load` | Loads one: `oxet_load awp`. Without a name it lists what you have saved |
| `oxet_undo` | Brings back your settings from before you loaded something. Type it again to go forward |
| `crosshair_share` | Shows your crosshair as a short code and copies it |
| `crosshair_load` | Uses the crosshair from a code: `crosshair_load OXET-...` |
| `oxet_help` | Lists these, and the help command of every group |

Each setup is one small text file in `cstrike\oxet`. To share one, send that file. To use a friend's, put it in that folder and load it by its name. The Setups part of the Oxet tab has a button that opens the folder.

A setup or a code can only change Oxet's own settings. It never runs a command, every number stays inside its normal limits, and a broken one changes nothing and says so. You can try several setups in a row: `oxet_undo` still brings back your own. A setup has everything in Oxet, so what it does not mention goes back to normal. A crosshair code has only the normal crosshair, not the one in sniper scopes.

### Viewmodel position

| Command | What it does | Range | Normal |
|---|---|---|---|
| `viewmodel_offset_x` | Right (+) or left (-) | -10 to 10 | 0 |
| `viewmodel_offset_y` | Forward (+) or back (-) | -10 to 10 | 0 |
| `viewmodel_offset_z` | Up (+) or down (-) | -10 to 10 | 0 |
| `viewmodel_fov` | Size. A lower number makes it bigger. The world does not change | 54 to 120 | 90 |
| `viewmodel_bob` | Movement when walking. 0 is still | 0 to 2 | 1 |
| `viewmodel_sway` | How far it trails when you turn. 0 is off | 0 to 2 | 0 |

`viewmodel_bob` scales the game's own `cl_bob`, so it also changes the small camera movement that goes with it. `viewmodel_fov` needs the game's OpenGL mode.

| Command | What it does |
|---|---|
| `viewmodel_inspect` | Plays the inspect animation of the weapon skin you are holding. Put it on a key: `bind v viewmodel_inspect` |

Inspecting needs a skin that has an animation with "inspect" or "look" in its name. The game's own weapons have none, and then the console says so. A skin with two of them shows them in turn, and one with a separate animation for the silencer uses the right one.

Only you see it. It does not start while you shoot, reload, take out a weapon or look through a scope, and each of those ends it at once. Pressing the key again starts it over.

### Custom crosshair

| Command | What it does | Range | Normal |
|---|---|---|---|
| `crosshair_style` | 0 is the game's own, 1 stands still, 2 spreads like the game's | 0 to 2 | 0 |
| `crosshair_size` | Length of the lines, in pixels. 0 leaves only the dot | 0 to 100 | 5 |
| `crosshair_gap` | Space in the middle, in pixels | 0 to 50 | 4 |
| `crosshair_thickness` | Thickness of the lines and the dot, in pixels | 1 to 20 | 1 |
| `crosshair_dot` | 1 adds a dot in the middle | 0 or 1 | 0 |
| `crosshair_t` | 1 removes the top line | 0 or 1 | 0 |
| `crosshair_outline` | Thickness of the black edge, in pixels. 0 is none | 0 to 5 | 0 |
| `crosshair_color` | Sets the colour with three numbers: red, green, blue. For example `crosshair_color 0 255 255` | 0 to 255 each | 50 250 50 |
| `crosshair_red` | Only the red part | 0 to 255 | 50 |
| `crosshair_green` | Only the green part | 0 to 255 | 250 |
| `crosshair_blue` | Only the blue part | 0 to 255 | 50 |
| `crosshair_alpha` | 0 is invisible, 255 is solid | 0 to 255 | 255 |

Your crosshair appears only where the game would draw its own. Sniper rifles still have none until you zoom in. For the crosshair inside the scope, see the next part.

With `crosshair_style 2`, a gap of 4 sits where the game's own crosshair does. Higher is wider, lower is tighter.

A crosshair to start with:

```
crosshair_style 1
crosshair_size 4
crosshair_gap 2
crosshair_thickness 2
crosshair_outline 1
crosshair_color 0 255 255
```

### Scope crosshair

The crosshair you see when you zoom in with a sniper rifle: Scout, AWP, G3SG1 and SG 550.

| Setting | What it does | Range | Normal |
|---|---|---|---|
| `scope_style` | 0 is the game's own. 1 is only yours: the game's lines, its black cross and its red dot all go | 0 or 1 | 0 |
| `scope_length` | Length of the lines, in percent. 100 reaches the edge of the scope, 0 is no lines | 0 to 100 | 100 |
| `scope_gap` | Sets both gaps at once. 0 is no gap: the lines meet in the middle. For example `scope_gap 0` | 0 to 100 | 10 |
| `scope_gap_x` | Only the space between left and right. It grows with your screen | 0 to 100 | 10 |
| `scope_gap_y` | Only the space between top and bottom. It grows with your screen | 0 to 100 | 10 |
| `scope_thickness` | Thickness of the lines, in pixels | 1 to 20 | 1 |
| `scope_outline` | Thickness of the black edge, in pixels. 0 is none | 0 to 5 | 0 |
| `scope_t` | 1 removes the top line | 0 or 1 | 0 |
| `scope_color` | Sets the colour of the lines: red, green, blue. For example `scope_color 0 255 0` | 0 to 255 each | 0 0 0 |
| `scope_red`, `scope_green`, `scope_blue` | Only one part of that colour | 0 to 255 | 0, 0, 0 |
| `scope_alpha` | How solid the lines are. 0 is invisible, 255 is solid | 0 to 255 | 255 |
| `scope_dot` | Size of a dot in the middle, in pixels. 0 is none | 0 to 20 | 0 |
| `scope_dot_color` | Sets the colour of the dot: red, green, blue. For example `scope_dot_color 255 0 0` | 0 to 255 each | 255 0 0 |
| `scope_dot_red`, `scope_dot_green`, `scope_dot_blue` | Only one part of that colour | 0 to 255 | 255, 0, 0 |
| `scope_dot_alpha` | How solid the dot is | 0 to 255 | 255 |

Nothing changes until `scope_style 1`. For only a dot, use `scope_length 0` and `scope_dot 4`. The black around the scope and the zoom always stay the game's own, so you never see more than other players.

### Map radar

| Command | What it does | Range | Normal |
|---|---|---|---|
| `radar_style` | 0 is the game's own green radar, 1 shows the map | 0 or 1 | 0 |
| `radar_scale` | Size. 1 is a fifth of the screen's height | 0.5 to 3 | 1 |
| `radar_x` | Place across the screen: 0 is left, 100 is right | 0 to 100 | 0 |
| `radar_y` | Place down the screen: 0 is top, 100 is bottom | 0 to 100 | 0 |
| `radar_range` | How much of the map it shows, in game units. Lower is closer | 400 to 2048 | 1400 |
| `radar_rotate` | 1 turns the map with you, 0 keeps it still and turns your arrow | 0 or 1 | 1 |
| `radar_round` | 1 is round, 0 is square | 0 or 1 | 1 |
| `radar_alpha` | 0 leaves only the dots, 255 is solid | 0 to 255 | 230 |

| On the radar | What it is |
|---|---|
| White arrow | You |
| Blue or gold dot | A teammate, blue for CTs and gold for Ts. It blinks white when they use the radio |
| Red dot | The teammate with the bomb, or the VIP |
| Triangle | The same, but well above you (pointing up) or below you (pointing down) |
| Blinking red square | The dropped bomb, only for Ts. A diamond when it is planted |
| Light blue square | A hostage, only for CTs |

It shows only what the game's own radar shows, and no further away. Enemies never appear. `hideradar` and `drawradar` still work.

The map is the overview picture that comes with it. If a map has none, Oxet draws one from the map file, which can make the game pause for about a second the first time. It needs the game's OpenGL mode.

### Your own HUD

| Command | What it does | Range | Normal |
|---|---|---|---|
| `hud_style` | 0 is the game's own numbers, 1 is Oxet's, 2 is like CS:GO, 3 is like CS2 | 0 to 3 | 0 |
| `hud_scale` | Size of everything | 0.5 to 3 | 1 |
| `hud_background` | Dark plate behind each part, not for the game's own. 0 is none, 255 is solid | 0 to 255 | 110 |
| `hud_color` | One colour for every part: red, green, blue. For example `hud_color 0 255 255` | 0 to 255 each | 255 176 64 |
| `hud_red`, `hud_green`, `hud_blue` | Only one part of that colour | 0 to 255 | 255, 176, 64 |
| `hud_same_color` | 1 uses that colour for every part, 0 gives each part its own | 0 or 1 | 1 |

The five parts are health, armor, ammo, money and the round timer. Each has the same settings:

| What it does | Range | Normal | Health | Armor | Ammo | Money | Timer |
|---|---|---|---|---|---|---|---|
| Place across the screen: 0 is left, 100 is right | 0 to 100 | see below | `hud_health_x` | `hud_armor_x` | `hud_ammo_x` | `hud_money_x` | `hud_timer_x` |
| Place down the screen: 0 is top, 100 is bottom | 0 to 100 | see below | `hud_health_y` | `hud_armor_y` | `hud_ammo_y` | `hud_money_y` | `hud_timer_y` |
| Size | 0.5 to 3 | 1 | `hud_health_scale` | `hud_armor_scale` | `hud_ammo_scale` | `hud_money_scale` | `hud_timer_scale` |
| 0 is invisible, 255 is solid | 0 to 255 | 255 | `hud_health_alpha` | `hud_armor_alpha` | `hud_ammo_alpha` | `hud_money_alpha` | `hud_timer_alpha` |
| Its own colour, for example `hud_ammo_color 255 0 0` | 0 to 255 each | 255 176 64 | `hud_health_color` | `hud_armor_color` | `hud_ammo_color` | `hud_money_color` | `hud_timer_color` |
| Only the red part | 0 to 255 | 255 | `hud_health_red` | `hud_armor_red` | `hud_ammo_red` | `hud_money_red` | `hud_timer_red` |
| Only the green part | 0 to 255 | 176 | `hud_health_green` | `hud_armor_green` | `hud_ammo_green` | `hud_money_green` | `hud_timer_green` |
| Only the blue part | 0 to 255 | 64 | `hud_health_blue` | `hud_armor_blue` | `hud_ammo_blue` | `hud_money_blue` | `hud_timer_blue` |

Normal places, across and down: health 0 and 100, armor 20 and 100, ammo 100 and 100, money 100 and 94, timer 50 and 100.

Setting a colour for one part switches `hud_same_color` to 0. If two parts would cover each other, the second one moves out of the way.

With `hud_style 2` and `3`, a place or color at its normal value means the style's own:

| | `hud_style 2`, like CS:GO | `hud_style 3`, like CS2 |
|---|---|---|
| Health and armor | Bottom left corner, with bars next to the numbers | Left of the bottom middle, with thin bars below the numbers |
| Ammo | Bottom right corner | Right of the bottom middle |
| Money | Below the radar | Bottom left corner |
| Timer | Top middle | Top middle |

They show what the game's own HUD shows, so there are no player pictures or scores.

All of this works with every style. With `hud_style 0`, everything at its normal value looks exactly like the game's own, and only the parts you change are different.

Oxet's HUD shows exactly the numbers the game's own HUD shows, at the same moments. Low health and the last seconds of the round turn red, like in the game. The weapon menu, flashlight and icons such as the buy zone stay the game's own. It needs the game's OpenGL mode.

### Killfeed

| Command | What it does | Range | Normal |
|---|---|---|---|
| `killfeed_x` | Place across the screen: 0 is left, 100 is right | 0 to 100 | 100 |
| `killfeed_y` | Place down the screen: 0 is top, 100 is bottom | 0 to 100 | 0 |
| `killfeed_scale` | Size | 0.5 to 3 | 1 |
| `killfeed_time` | How many seconds each line stays | 1 to 20 | 6 |
| `killfeed_background` | Dark plate behind each line. 0 is none, 255 is solid | 0 to 255 | 0 |
| `killfeed_me` | 1 puts a box around your own kills | 0 or 1 | 0 |
| `killfeed_me_color` | Colour of that box: red, green, blue. For example `killfeed_me_color 255 200 0` | 0 to 255 each | 255 40 40 |
| `killfeed_ct_color` | Colour of CT names | 0 to 255 each | 153 204 255 |
| `killfeed_t_color` | Colour of T names | 0 to 255 each | 255 64 64 |
| `killfeed_icon_color` | Colour of the weapons | 0 to 255 each | 255 80 0 |
| `killfeed_me_red`, `killfeed_me_green`, `killfeed_me_blue` | Only one part of the box's colour | 0 to 255 | 255, 40, 40 |
| `killfeed_ct_red`, `killfeed_ct_green`, `killfeed_ct_blue` | Only one part of that colour | 0 to 255 | 153, 204, 255 |
| `killfeed_t_red`, `killfeed_t_green`, `killfeed_t_blue` | Only one part of that colour | 0 to 255 | 255, 64, 64 |
| `killfeed_icon_red`, `killfeed_icon_green`, `killfeed_icon_blue` | Only one part of that colour | 0 to 255 | 255, 80, 0 |

It shows the same deaths as the game's own, at most four at a time. With everything at its normal value the game draws it itself. Killing a teammate keeps its green weapon, so you can still tell. `killfeed_time` takes the place of the game's `hud_deathnotice_time`; at 6 the game's own setting counts. A different size needs the game's OpenGL mode.

### Damage direction

The marks that show where you were hit from.

| Command | What it does | Values | Normal |
|---|---|---|---|
| `damage_style` | 0 is the game's own marks, 1 is arcs around the crosshair | 0 or 1 | 0 |
| `damage_scale` | Size | 0.5 to 3 | 1 |
| `damage_distance` | How far from the middle, 1 is where the game has them | 0.3 to 3 | 1 |
| `damage_alpha` | 0 is invisible, 255 is solid | 0 to 255 | 255 |
| `damage_color` | Color: red, green, blue. For example `damage_color 255 255 255` | 0 to 255 each | 255 0 0 |
| `damage_red`, `damage_green`, `damage_blue` | Only one part of that color | 0 to 255 | 255, 0, 0 |
| `damage_help` | Lists these with their current values | | |
| `damage_reset` | Puts everything back to normal | | |

They show what the game's own marks show and nothing more: front, right, back or left, for as long as the game does. With everything at its normal value the game draws them itself. Changing them needs the game's OpenGL mode.

### Round messages

The text in the middle of the screen, such as "Terrorists Win!" and "The bomb has been planted!".

| Command | What it does | Values | Normal |
|---|---|---|---|
| `messages_x` | Place across the screen: 0 is left, 100 is right | 0 to 100 | 50 |
| `messages_y` | Place down the screen: 0 is top, 100 is bottom | 0 to 100 | 35 |
| `messages_scale` | Size | 0.5 to 3 | 1 |
| `messages_time` | How many seconds they stay | 0.5 to 10 | 2 |
| `messages_background` | Dark plate behind them. 0 is none, 255 is solid | 0 to 255 | 0 |
| `messages_color` | Color: red, green, blue. For example `messages_color 255 255 255` | 0 to 255 each | 255 180 30 |
| `messages_red`, `messages_green`, `messages_blue` | Only one part of that color | 0 to 255 | 255, 180, 30 |
| `messages_help` | Lists these with their current values | | |
| `messages_reset` | Puts everything back to normal | | |

With everything at its normal value the game draws them itself. `messages_time` takes the place of `scr_centertime`; at 2 the game's own setting counts. A server can also write text straight to the screen, without the game's help. That text stays as it is. A different size needs the game's OpenGL mode.

### Weapon list

The list you see when you switch weapons. You can change the game's own, or use one like CS:GO or CS2.

| Command | What it does | Values | Normal |
|---|---|---|---|
| `weapons_style` | `0` the game's own, `1` like CS:GO, `2` like CS2 | 0, 1, 2 | 0 |
| `weapons_x` | Place across the screen: 0 is left, 100 is right | 0 to 100 | 8 |
| `weapons_y` | Place down the screen: 0 is top, 100 is bottom | 0 to 100 | 0 |
| `weapons_scale` | Size | 0.5 to 3 | 1 |
| `weapons_time` | How many seconds it shows after a switch. Only styles 1 and 2 | 0 to 10 | 2 |
| `weapons_always` | `1` always shows it. Only styles 1 and 2 | 0 or 1 | 0 |
| `weapons_background` | Dark strips behind it. 0 is none, 255 is solid. Only styles 1 and 2 | 0 to 255 | 110 |
| `weapons_color` | Color: red, green, blue. For example `weapons_color 0 255 255` | 0 to 255 each | 255 160 0 |
| `weapons_red`, `weapons_green`, `weapons_blue` | Only one part of that color | 0 to 255 | 255, 160, 0 |
| `weapons_help` | Lists these with their current values | | |
| `weapons_reset` | Puts everything back to normal | | |

Styles 1 and 2 have their own place and color, at the bottom right and in white. They use those until you change `weapons_x`, `weapons_y` or the color.

With `hud_fastswitch 1` the game mostly switches without showing a list. Styles 1 and 2 show for a moment after every switch, so you see them then too. Weapons without ammo stay red in every style.

### Scoreboard

What you see while you hold Tab. The modern one has both teams next to each other, in the same order as the game's: the best score on top.

| Command | What it does | Values | Normal |
|---|---|---|---|
| `scoreboard_style` | `0` the game's own, `1` a modern one | 0 or 1 | 0 |
| `scoreboard_scale` | Size of the modern one | 0.5 to 2 | 1 |
| `scoreboard_alpha` | Its background. 0 is none, 255 is solid | 0 to 255 | 220 |
| `scoreboard_help` | Lists these with their current values | | |
| `scoreboard_reset` | Puts everything back to normal | | |

Oxet asks the game what belongs in each row, so the modern one never shows more than the game's own. Health and money only appear if the server tells them, and the game's own `scoreboard_showhealth` and `scoreboard_showmoney` still count. Steam pictures are not shown in it. With many players the rows get smaller, so everyone fits. It needs the game's OpenGL mode.

### Chat

| Command | What it does | Values | Normal |
|---|---|---|---|
| `chat_x` | Place across the screen: 0 is left, 100 is right | 0 to 100 | 0 |
| `chat_y` | Place down the screen: 0 is top, 100 is where the game has it | 0 to 100 | 100 |
| `chat_scale` | Size | 0.5 to 3 | 1 |
| `chat_time` | Seconds until the oldest message goes | 1 to 60 | 5 |
| `chat_background` | Dark plate behind the messages. 0 is none, 255 is solid | 0 to 255 | 0 |
| `chat_typing` | 1 puts the line you type in above the messages. The game has it at the top left of the screen | 0 or 1 | 0 |
| `chat_color` | Color of the text: red, green, blue. For example `chat_color 255 255 255` | 0 to 255 each | 255 180 30 |
| `chat_ct_color` | Color of CT names | 0 to 255 each | 153 204 255 |
| `chat_t_color` | Color of T names | 0 to 255 each | 255 64 64 |
| `chat_red`, `chat_green`, `chat_blue` | Only one part of the text's color | 0 to 255 | 255, 180, 30 |
| `chat_ct_red`, `chat_ct_green`, `chat_ct_blue` | Only one part of that color | 0 to 255 | 153, 204, 255 |
| `chat_t_red`, `chat_t_green`, `chat_t_blue` | Only one part of that color | 0 to 255 | 255, 64, 64 |
| `chat_help` | Lists these with their current values | | |
| `chat_reset` | Puts everything back to normal | | |

With everything at its normal value the game draws its chat itself. It never shows a message the game would hide, such as those of dead players while you are alive, and at most five lines like the game. Other colors a server uses stay as they are; only text in a team's color takes the one you chose for that team. When it is bigger, long messages continue on the next line. `chat_time` takes the place of the game's `hud_saytext_time`; at 5 the game's own setting counts. `hud_saytext 0` still hides the chat. A different size needs the game's OpenGL mode.

### Buy menu

| Command | What it does | Values | Normal |
|---|---|---|---|
| `buymenu_style` | 0 is the game's own window. 1 is the CS 1.6 list on the left, with number keys only, so the mouse keeps aiming. 2 is a wheel like CS:GO. 3 is columns like CS2, with everything at once | 0 to 3 | 0 |
| `buymenu_scale` | Size. It never gets bigger than your screen has room for | 0.6 to 1.5 | 1 |
| `buymenu_background` | How dark the wheel and the columns are. 0 is clear, 255 is solid | 0 to 255 | 200 |
| `buymenu_color` | Color: red, green, blue. For example `buymenu_color 0 200 255` | 0 to 255 each | 255 176 0 |
| `buymenu_red`, `buymenu_green`, `buymenu_blue` | Only one part of the color | 0 to 255 | 255, 176, 0 |
| `buymenu_help` | Lists these with their current values | | |
| `buymenu_reset` | Puts everything back to normal | | |

Open it with your normal buy key. Number keys work in every style, and 0 or Escape goes back or closes. In the wheel and the columns you can also use the mouse: your view stays still while the menu is open, the left button buys and the right button goes back. The list closes after you buy something. The wheel and the columns stay open so you can buy more. What you cannot afford is gray with a red price.

The menu opens only when the game's own would: in the buy zone and alive. It closes when you leave the zone, die, or the server closes it. Weapons, prices and teams are the game's, and it sends the server the same commands. It never buys anything by itself. Buy binds, `autobuy` and `rebuy` work as before. Prices are the normal ones, also on a server that changed them. Size, background and color do nothing to the game's own window.

### FPS and ping

A small display to use instead of `net_graph`. It is off until you turn something on.

| Command | What it does | Values | Normal |
|---|---|---|---|
| `stats_fps` | Shows your frames per second | 0 or 1 | 0 |
| `stats_ping` | Shows your ping, worked out the same way as in `net_graph` | 0 or 1 | 0 |
| `stats_loss` | Shows how many updates from the server got lost, in percent | 0 or 1 | 0 |
| `stats_choke` | Shows how many updates the server held back, in percent | 0 or 1 | 0 |
| `stats_stacked` | 0 is one row, 1 is below each other | 0 or 1 | 0 |
| `stats_x`, `stats_y` | Place. 0 is left or top, 100 is right or bottom | 0 to 100 | 50 and 0 |
| `stats_scale` | Size | 0.5 to 3 | 1 |
| `stats_background` | Dark plate behind it, 0 is none | 0 to 255 | 0 |
| `stats_warn` | Turns a bad number yellow or red | 0 or 1 | 1 |
| `stats_red`, `stats_green`, `stats_blue` | Color | 0 to 255 | 255 |
| `stats_color` | All three at once, for example `stats_color 0 255 255` | | |
| `stats_help` | Lists these with their current values | | |
| `stats_reset` | Turns it off and puts everything back to normal | | |

A number turns yellow, then red: FPS below 60 and 30, ping from 80 and 150, loss from 1% and 5%, choke from 5% and 20%. The numbers change twice a second. A line (-) means the number is not known yet.

`hud_draw 0` hides it too. `net_graph` still works, so set `net_graph 0` if you do not want both.

### Smoke and flash colours

| Command | What it does | Range | Normal |
|---|---|---|---|
| `smoke_color` | Colour of smoke grenades: red, green, blue. For example `smoke_color 90 60 160` | 0 to 255 each | 165 165 165 |
| `smoke_red`, `smoke_green`, `smoke_blue` | Only one part of that colour | 0 to 255 | 165 |
| `flash_color` | Colour of flashbangs. For example `flash_color 0 0 0` for a dark one | 0 to 255 each | 255 255 255 |
| `flash_red`, `flash_green`, `flash_blue` | Only one part of that colour | 0 to 255 | 255 |

Only the colour changes. How thick the smoke is, how strong the flash is and how long both last always stay the game's own, so nobody sees more or less than other players. A cloud gets its new colour right away, the thin stream out of the grenade within a few seconds, a flash from the next one on. Smoke from bullets and dust in the wind keep their colour.

### Your own body

| Command | What it does | Range | Normal |
|---|---|---|---|
| `firstperson_body` | Look down and see your torso, legs and feet | 0 or 1 | 0 |
| `firstperson_body_back` | How far the body sits behind your eyes | 0 to 32 | 10 |

It uses the player model you are wearing and needs the game's OpenGL mode.

### Ray tracing

| Command | What it does | Range | Normal |
|---|---|---|---|
| `rt` | On or off | 0 or 1 | 0 |
| `rt_shadows` | Sharp sun shadows | 0 to 1 | 0.8 |
| `rt_ao` | Soft shading where walls meet | 0 to 2 | 1 |
| `rt_reflections` | Reflections on floors, walls and water | 0 to 2 | 1 |
| `rt_quality` | 1 is fast, 2 traces every pixel | 1 to 2 | 1 |

It needs OpenGL 4.3. Players never appear in reflections or cast traced shadows, because that could give away someone you cannot see.

## Planned

**None of these work yet.** They come from the features in [PLAN.md](PLAN.md). The names can still change, and the order is not decided.

### Viewmodel, later

| Command | What it will do |
|---|---|
| `viewmodel_hand` | Left or right hand |
| `viewmodel_skins` | Your own weapon and hand models, with an easy off switch because some servers check model files |

### Sounds and round summary

| Command | What it will do |
|---|---|
| `hitsound`, `hitsound_volume` | A sound when you hit someone, if the server tells your game about it |
| `killsound`, `killsound_volume` | A sound when you get a kill |
| `summary` | Your damage and kills after each round, using only what the server already sends |

The correct picture on widescreen monitors is planned too, but it will not need a command.

## Not planned

- A field of view command for the world. It stays at 90. Only the viewmodel has its own.
- Anything that gives an advantage over other players.
