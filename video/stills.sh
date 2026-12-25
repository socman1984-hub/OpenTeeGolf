#!/usr/bin/env bash
# Menu and editor screenshots for the video (run after the footage; one game at a time).
G="$(cd "$(dirname "${BASH_SOURCE[0]}")/../unreal/OpenTeeGolf" && pwd)"
S="$G/Saved/Screenshots"
cd "$G"
E="/c/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor.exe"
X="$(cygpath -ms "$G/Binaries")"   # (its short path: exec takes no spaces)
game() { timeout 600 "$E" "$(cygpath -w "$G/OpenTeeGolf.uproject")" -game "-ini:GameUserSettings:[OpenTeeGolf]:Cartoon=False" -windowed -ResX=1920 -ResY=1080 -nosound -noupdate -dpcvars=zen.indicator.show=0 "$@" >/dev/null 2>&1; taskkill //F //IM LiveCodingConsole.exe >/dev/null 2>&1; tasklist | grep -qi UnrealEditor && taskkill //F //IM UnrealEditor.exe >/dev/null; }

# the Play page, TPC Sawgrass picked
printf 'zen.indicator.show 0\nOTG.Later 30 OTG.Shot vid/menu_play\nOTG.Later 33 quit\n' > Binaries/otg_vid_menu.txt
game -ExecCmds="exec $X/otg_vid_menu.txt"

# the world map
game -buildertest=world
cp "$S/builder_world.png" "$S/vid/builder_world.png"

# the editor: the Hole tab, then the Shapes tab over the island green
game -ExecCmds="OTG.Menu.Edit TPC_Sawgrass" -editortest=TPC_Sawgrass -editortesttab=0
cp "$S/editor_open.png" "$S/vid/editor_hole.png"
game -ExecCmds="OTG.Menu.Edit TPC_Sawgrass" -editortest=TPC_Sawgrass -editortesttab=1 -editortestat=490,-900 -editortestzoom=3
cp "$S/editor_open.png" "$S/vid/editor_shapes.png"

cp "$S/builder_picked.png" "$S/builder_done.png" "$S/vid/"
ls -la "$S/vid"/*.png | tail -8
