# Live data feed

Big Splash Golf can tell other programs on the same PC what's happening as you play: the distance to
the flag, the lie, the wind, each shot and the score. It's for floor projectors, dashboards, stream
overlays and anything else you want to build.

- **Address:** `ws://127.0.0.1:9211` (a WebSocket; every message is one JSON object)
- **On this PC only.** It can't be reached from another computer or a tablet. A program on the PC can
  pass the data on.
- **Read only.** The game ignores anything you send.
- **On by default.** Players can turn it off on the **Add-ons** page (*Live data feed*).

Launch monitors don't use this feed. They send shots to port 921, as before.

## Try it

With the game running, in Node 22 or later:

```js
const feed = new WebSocket('ws://127.0.0.1:9211');
feed.onmessage = (m) => console.log(JSON.parse(m.data));
```

If the connection is refused or drops, the game isn't running or the feed is off. Try again every few
seconds.

## Messages

Each has a `type`. Ignore any type or field you don't know: more may be added.

| Type | When |
|---|---|
| `hello` | Once, as you connect |
| `state` | Right after `hello`, then each time something in it changes (up to 10 times a second) |
| `shot` | A ball has been hit |
| `result` | That ball has stopped |
| `hole` | A player has finished a hole |
| `roundStart` | A round has started, or an unfinished one has been picked up again |
| `holeStart` | A hole has started |
| `turn` | A player is to hit: sent before every shot, whether or not the player has changed |
| `mulligan` | The last shot has been taken back |
| `replay` | A replay of a shot has started or stopped |
| `roundEnd` | The round is over, or was left part way |

When several happen at once they come in the order they make sense: `result`, `hole`, `holeStart`, `turn`.
If you connect part way through a round, you get `state` but not the events you missed.

**Units are always the same**, whatever the player has picked in the game: yards, feet, mph, degrees
and rpm. Each field's name ends with its unit (`distanceYd`, `elevationFt`, `speedMph`). For angles and sideways distances, **+ is right and - is left**. A value that wasn't measured
or doesn't apply is `null`.

### hello

```json
{ "type": "hello", "app": "Big Splash Golf", "version": "0.46.1", "feed": 1,
  "units": { "distance": "yd", "height": "ft", "speed": "mph", "angle": "deg", "spin": "rpm" } }
```

`feed` only goes up if a change would break programs made for the earlier one.

### state

Everything as it stands now. Each one is complete, so you only need the latest. The same one can come
twice, for example when another program connects.

```json
{
  "type": "state",
  "screen": "round",
  "phase": "ready",
  "ready": true,
  "course": "Example Golf Club",
  "tee": "White",
  "club": { "code": "I7", "name": "7 Iron" },
  "hand": "right",
  "lie": { "code": "fairway", "name": "Fairway" },
  "hole": { "number": 4, "par": 4, "index": 7, "lengthYd": 388 },
  "stroke": 2,
  "pin": { "distanceYd": 152.4, "elevationFt": -6.2, "playsLikeYd": 149 },
  "slope": { "alongDeg": 2.1, "acrossDeg": -1.4 },
  "aim": { "distanceYd": 152.4, "offPinDeg": 1.5 },
  "wind": { "mph": 9, "fromDeg": -40 },
  "weather": { "name": "Breezy", "tempF": 70, "rainMm": 0 },
  "format": "Stroke play",
  "holes": [ { "number": 1, "par": 4 }, { "number": 2, "par": 3 } ],
  "players": [
    { "id": "p1", "name": "Sam", "tee": "White", "hitterId": "p1", "hitter": "Sam",
      "up": true, "strokesThisHole": 1, "total": 8, "toPar": 1, "scores": [ 5, 3 ] }
  ]
}
```

| Field | What it is |
|---|---|
| `screen` | `menu`, `loading`, `round`, `practice` (on a course, not scored), `range`, `rangeGame`, `puttPutt` or `replay` (saved shots watched from the menu). With `menu`, `loading` and `replay` there are no other fields. |
| `phase` | `ready` (waiting for a shot), `flying`, `stopped`, `between` (another player is next), `holeDone`, `roundDone` or `replay` |
| `ready` | `true` when a shot would be played now. `false` while the round's menu is open or an online player is up. |
| `club.code` | `DR`, `MD` (mini driver), `W3`, `H4`, `I7`, `PW`, `AW`, `GW`, `SW`, `LW`, `PT` and so on |
| `lie.code` | `tee`, `fairway`, `firstcut`, `rough`, `deeprough`, `native`, `fringe`, `green`, `sand` or `path`. `null` while the ball is moving. |
| `stroke` | The stroke about to be played. While the ball is moving, the one in the air. |
| `pin.distanceYd` | From the ball to the flag. While the ball is moving, from where it was hit. On the green, multiply by 3 for feet. |
| `pin.elevationFt` | How far the flag is above the ball (- is below) |
| `pin.playsLikeYd` | The distance the shot plays like, with wind, slope and lie. Only on approach shots, with club suggestions on. |
| `slope.alongDeg` | The ground under the ball, along the aim: + is uphill, - is downhill |
| `slope.acrossDeg` | The ground under the ball, across the aim: + rises to the right, - to the left. For a right-handed player, + means the ball is above their feet. |
| `aim.offPinDeg` | How far the aim is from the flag |
| `wind.fromDeg` | Where the wind comes from, seen along the aim: 0 is a headwind, 180 a tailwind, 90 from the right, -90 from the left. It turns with the aim, so add `aim.offPinDeg` to measure it from the line to the flag. |
| `holes`, `scores` | The holes in this round, and each player's score on them in the same order. `null` is not played yet. |
| `tee` | The round's tees. `players[].tee` is each player's own. |
| `players[].id` | The same for a saved player in every round. A player without a profile gets their place in the order (`1`, `2`), and a team that plays one ball gets `team-A` or `team-B`. |
| `players[].hitter` | Who hits next for that side. It differs from `name` when a team plays one ball. |
| `players[].up` | Whose turn it is |
| `total`, `toPar` | Holes finished so far, before handicap |

On the driving range and in range games, `lie`, `hole`, `stroke`, `pin`, `slope` and `format` are `null`: use
`aim.distanceYd`.

### shot

```json
{
  "type": "shot", "shot": 12, "playerId": "p1", "player": "Sam", "hole": 4, "stroke": 2,
  "club": "I7", "from": "fairway", "putt": false, "remote": false,
  "ball": { "speedMph": 118.6, "launchDeg": 17.8, "directionDeg": -1.2, "spinRpm": 6100, "backSpinRpm": 6094, "sideSpinRpm": -266, "spinAxisDeg": -2.5 },
  "clubData": { "speedMph": 86.5, "attackDeg": null, "pathDeg": 1.5, "faceToTargetDeg": -0.5, "loftDeg": null, "smash": 1.37 }
}
```

`shot` counts up through the round, so a `result` can be matched to its `shot`. `remote` is `true` for a
shot from another computer in an online game: its `ball` and `clubData` are `null`. `clubData` is also
`null` when the launch monitor sent none.

### result

Everything in `shot`, plus:

```json
{
  "type": "result", "shot": 12,
  "outcome": "rest", "carryYd": 148.9, "totalYd": 153.1, "offlineYd": -3.4,
  "apexFt": 88.2, "flightSec": 6.1, "lie": "green", "toPinYd": 4.21
}
```

`outcome` is `rest`, `holed`, `water` or `out` (out of bounds). `lie` is what the ball finished on, and
`toPinYd` how far it finished from the flag (`null` in the water, out of bounds and on the range). Use
the `ball` numbers here if they differ from the `shot`'s: some launch monitors send the full spin while
the ball is in the air.

### hole

```json
{ "type": "hole", "playerId": "p1", "player": "Sam", "hole": 4, "par": 4, "strokes": 4, "toPar": 0,
  "how": "gimme", "puttsAdded": 1, "pickedUp": false }
```

| `how` | What happened |
|---|---|
| `holed` | The ball went in |
| `gimme` | The last putt was given. `puttsAdded` is 1. |
| `autoPutt` | Auto-putt finished the hole. `puttsAdded` is 1 or 2. |
| `finished` | The player chose **Finish this hole** in the menu. The game estimates the strokes left and adds a penalty stroke. |
| `pickedUp` | They reached the most strokes allowed (`pickedUp` is also `true`) |
| `other` | A player on another computer finished, and the game wasn't told how |

`strokes` already includes the added putts. No `shot` or `result` is sent for them.

### roundStart and roundEnd

```json
{ "type": "roundStart", "course": "Example Golf Club", "format": "Stroke play", "tee": "White",
  "holes": 18, "resumed": false,
  "players": [ { "id": "p1", "name": "Sam", "tee": "White", "holesPlayed": 0, "total": 0, "toPar": 0 } ] }
```

```json
{ "type": "roundEnd", "course": "Example Golf Club", "finished": true,
  "players": [ { "id": "p1", "name": "Sam", "tee": "White", "holesPlayed": 18, "total": 84, "toPar": 12 } ] }
```

`finished` is `false` and `players` is empty when the round was left part way. If the game is closed,
the connection just drops. Practice and the range don't send these.

### holeStart and turn

```json
{ "type": "holeStart", "hole": 4, "par": 4, "index": 7, "lengthYd": 388 }
```

```json
{ "type": "turn", "playerId": "p1", "player": "Sam", "hole": 4, "stroke": 2 }
```

For the distance, lie and slope of that shot, read the `state` that follows.

### mulligan

```json
{ "type": "mulligan", "shot": 12, "playerId": "p1", "player": "Sam", "hole": 4, "stroke": 2 }
```

Undo the `shot` with that number. A `turn` for the same player and stroke follows. The next shot gets a new
number, so numbers are never used twice in a round. On the driving range nothing is sent, as nothing is scored.

### replay

```json
{ "type": "replay", "on": true }
```

Someone is watching a shot again. There's nothing to undo: no `shot` or `result` is sent for it, and
`state.phase` is `replay` until it stops.

## Good to know

- **Web pages:** a page served from this PC (`http://localhost` or `http://127.0.0.1`, any port) can
  connect. Pages from other websites and pages opened straight from a file are refused, so a website
  can't read the players' names and scores.
- **Port already used:** the game tries again every few seconds. To change the port, close the game and
  add this to `GameUserSettings.ini` in `%LOCALAPPDATA%\OpenTeeGolf\Saved\Config\Windows`:

  ```ini
  [OpenTeeGolf.LiveFeed]
  Port=9212
  ```
- **Up to 8 programs** can listen at once.
