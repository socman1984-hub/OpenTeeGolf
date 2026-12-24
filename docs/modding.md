# Make a mod

A mod is a folder of pictures that replace the game's own: the golf ball, the flag, the grass and the
sand. You need no tools beyond something that paints pictures, and nothing in a mod runs as a program.
Mods are in the Unreal version only.

## Start one

1. In the game's main menu, open **Add-ons > Mods** and press **Start a mod of your own**. It makes a
   folder called `My mod` with a ball and a flag in it, and opens it.
2. Paint over `ball.png` or `flag.png` and save.
3. Start a round or the driving range. To see a later change, go back to the menu and start again.

## Use someone else's

Unzip it into `Documents\OpenTeeGolf\Mods`, so the mod has a folder of its own there (**Open the mods
folder** on the Mods page goes to it). It's on straight away; its tick box turns it off. If two mods
replace the same thing, the one higher in the list is used. The list is in order of folder name, so
rename a folder to move it up.

## What you can replace

Each picture's name says what it replaces. PNG or JPEG.

| File name | Replaces |
| --- | --- |
| `ball` | the golf ball |
| `flag` | the flag |
| `tee` | the tee boxes |
| `fairway` | the fairways |
| `green` | the greens |
| `fringe` | the fringe around the greens |
| `first_cut` | the first cut, beside the fairways |
| `rough` | the rough |
| `sand` | the bunkers' sand |

- **Ball**: the picture wraps around it like a map of the world, so make it twice as wide as it is
  high (1024 x 512 is plenty). The dimples stay. When several players share a hole, each one's color
  is laid over it so the balls can be told apart.
- **Flag**: 55 wide to 36 high (1100 x 720, say). Lettering reads the right way from both sides, so
  the pole is at the picture's left from one side and its right from the other.
- **Grass and sand**: the picture repeats every few metres, so use a seamless one (its edges meet), taken
  from straight above. Its own colors are used, on the ground and on the blades of grass standing on it.
- **Bumps**: a grass or sand picture can have a normal map beside it, named with `_normal`:
  `fairway_normal.png`. DirectX style (green points down). Without one, the game's own bumps stay.
- **Size**: 2048 x 2048 is the most the game uses; bigger pictures are made smaller. Over 8192 a side,
  a picture is left out.

The Simple (cartoon) graphics quality draws the ground in flat colors, so only the ball and the flag
change there.

## Name it

`mod.json` in the folder is what the Mods page shows. All of it is optional:

```json
{
  "name": "Autumn links",
  "author": "Your name",
  "about": "Brown fairways and a lettered flag."
}
```

## Share it

Zip the folder and send it. Only share pictures you made or are allowed to pass on.

## If it doesn't show

- The Mods page says what each mod changes. A picture listed as **Not used** has a name the game doesn't
  know: check it against the table.
- Press **Look again** after adding files while the page is open.
- A picture that can't be read is skipped, and the game's own is used. The Mods page names it.
