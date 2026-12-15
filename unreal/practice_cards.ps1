# The main menu's Practice cards' pictures: unreal/practice_cards/<mode>.png, one for each way to practise.
# Each is a screenshot of that mode in the game (the game's -shot runs, below: Saved/Screenshots/
# card_<shot>.png, 1600x900, no HUD), cropped to the card's picture box (368 x 180, drawn at twice that).
# make_game_assets.py makes them textures (/Game/OpenTeeGolf/Game/Runtime/PracticeCards/T_PracticeCard_<mode>)
# that SOTGMainMenu::PracticePicture shows.
#
# The shots (UnrealEditor.exe <uproject> -game -windowed -ResX=1600 -ResY=900 -shotname=card_<shot> ...):
#   range       -range -shot=30 -shotpos=51214,54406,970 -shotrot=-4,-81.7 -shotfov=55
#   target      -targetpractice -targets=150 -shot=30 -shotpos=49314,50823,1675 -shotrot=-15,-96.2 -shotfov=55
#   closest     -closest -targets=150 -shot=30 -shotpos=49260,50326,475 -shotrot=-3,-96.2 -shotfov=35
#   long        -longdrive -shot=30 -shotpos=50350,60346,2700 -shotrot=-10,-95 -shotfov=45
#   knock       -knockdown -structure=castle -targets=150 -shot=30 -shotpos=49692,54302,775 -shotrot=-3,-96.2 -shotfov=26
#   balloons    -balloons -shot=30 -shotpos=51214,54406,970 -shotrot=2,-81.7 -shotfov=55
#   hoops       -hoops -shot=30 -shotpos=51214,54406,970 -shotrot=-4,-81.7 -shotfov=55
#   boats       -boats -shot=30 -shotpos=50926,56386,1075 -shotrot=-8,-81.7 -shotfov=60
#   twentyone   -twentyone -shot=30 -shotpos=52078,48466,2170 -shotrot=-12,-81.7 -shotfov=50
#   bocce       -bocce -bocceat=Majestic_Springs_Golf_Club -boccenumber=3 -weather=calm -shot=60 -shotpos=115995,76558,3175 -shotrot=-9,-42.3 -shotfov=55
#   putt        -minigolf -shot=40 -shotpos=1550,6800,900 -shotrot=-25,-90 -shotfov=60
#   course      -course=Majestic_Springs_Golf_Club -weather=calm -shot=60 -shotpos=97302,143787,2893 -shotrot=-8,-41.4 -shotfov=55
#
#   powershell -ExecutionPolicy Bypass -File unreal\practice_cards.ps1
param([int]$Width = 736, [int]$Height = 360)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$shots = Join-Path $here 'OpenTeeGolf\Saved\Screenshots'
$out = Join-Path $here 'practice_cards'
New-Item -ItemType Directory -Force $out | Out-Null
# (each mode: its shot, and the crop's left, top and width in the 1600x900 shot - its height the card's shape)
$cards = @(
  @{ Mode = 'Driving range';      Shot = 'range';     X = 0;   Y = 50;  W = 1600 },
  @{ Mode = 'Target practice';    Shot = 'target';    X = 100; Y = 160; W = 1400 },
  @{ Mode = 'Closest to the pin'; Shot = 'closest';   X = 200; Y = 120; W = 1200 },
  @{ Mode = 'Long drive';         Shot = 'long';      X = 0;   Y = 60;  W = 1600 },
  @{ Mode = 'Knock-down';         Shot = 'knock';     X = 100; Y = 0;   W = 1400 },
  @{ Mode = 'Balloon pop';        Shot = 'balloons';  X = 330; Y = 130; W = 1270 },
  @{ Mode = 'Hoops';              Shot = 'hoops';     X = 100; Y = 40;  W = 1400 },
  @{ Mode = 'Sink the boats';     Shot = 'boats';     X = 0;   Y = 20;  W = 1600 },
  @{ Mode = 'Exactly 21';         Shot = 'twentyone'; X = 0;   Y = 290; W = 1100 },
  @{ Mode = 'Golf bocce';         Shot = 'bocce';     X = 300; Y = 300; W = 900 },
  @{ Mode = 'Putt-putt';          Shot = 'putt';      X = 0;   Y = 60;  W = 1600 },
  @{ Mode = 'On a course';        Shot = 'course';    X = 0;   Y = 100; W = 1600 }
)
$n = 0
foreach ($c in $cards) {
  $file = Join-Path $shots "card_$($c.Shot).png"
  if (-not (Test-Path $file)) { Write-Warning "no $file"; continue }
  $src = [System.Drawing.Image]::FromFile($file)
  try {
    $k = $src.Width / 1600.0
    $h = $c.W * $Height / $Width
    $rect = New-Object System.Drawing.Rectangle ([int]($c.X * $k)), ([int]($c.Y * $k)), ([int]($c.W * $k)), ([int]($h * $k))
    $bmp = New-Object System.Drawing.Bitmap $Width, $Height
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
    $g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
    $g.DrawImage($src, (New-Object System.Drawing.Rectangle 0, 0, $Width, $Height), $rect, [System.Drawing.GraphicsUnit]::Pixel)
    $g.Dispose()
    $bmp.Save((Join-Path $out "$($c.Mode).png"), [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
    $n++
  } finally { $src.Dispose() }
}
"$n pictures in $out"
