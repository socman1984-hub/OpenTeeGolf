# Let your own AI assistant work on a course

If you have an AI assistant that takes MCP servers (Claude Code, Claude Desktop, Codex and others),
you can connect it to Big Splash Golf and ask it to make a course look more like the real one. It runs
in its own app on your own subscription. Big Splash Golf never sees your login or a key, and it costs
nothing beyond what you already pay for the assistant.

The assistant can look at a course (its holes, the aerial photo, what the simulator has built,
photos of the real course) and change it. It cannot touch the course files: each change goes
through a tool that checks it the way the course editor's Save does.

## Connect it

**From the game (the Unreal version)**: open a course in the course editor and go to its AI
assistant tab: Connect your assistant has the buttons, in three steps. The same is in How to in the
main menu, the last lesson, Let your AI assistant do it. Its buttons copy the command for Claude Code, the settings for Claude
Desktop and a request to paste to the assistant, written with your computer's own folders. That is
all you need; the rest of this section is for the web version and for doing it by hand.

The game connects the assistant by a program it starts (`mcp-stdio.js` in the game's `Helper`
folder, run with the game's own Node.js), not by an address: the game's course helper takes a
different port each time it starts. The program needs `OTG_COURSES_DIR` set to
`Documents\OpenTeeGolf\CourseSources`, where the game keeps the courses it built.

**The web version**: Big Splash Golf must be running (`npm start`, or `Start OpenTeeGolf.bat`). It prints its address when
it starts: `http://localhost:8080` unless that port was taken. The tools are at `/mcp` on that
address, and answer this computer only.

**Claude Code**

```
claude mcp add --transport http openteegolf http://localhost:8080/mcp
```

**Claude Desktop, and other apps that start a program**: add this to the app's MCP settings
(`claude_desktop_config.json` for Claude Desktop), with the path to your Big Splash Golf folder. This
way works on the course files itself, so Big Splash Golf need not be running.

```json
{
  "mcpServers": {
    "openteegolf": { "command": "node", "args": ["C:/path/to/OpenTeeGolf/mcp-stdio.js"] }
  }
}
```

**Codex and others**: any client that takes a streamable HTTP MCP server at a URL, or a stdio
command, can use the address or the command above. Their set-up has not been tried here.

## Ask it

For example:

> Make Majestic Springs look more like the real course. Find photos of it, go through it a hole at
> a time, and fix the trees, tall grass, buildings and water where the photos show the course is
> different. Tell me what you changed.

The assistant is told how to work when it connects. You can steer it: one hole, only the trees, a
photo you found.

## What it can do

| Tool | What it does |
|---|---|
| `list_courses`, `get_course` | The courses, and one in full: holes, look, buildings, water, tree counts |
| `view_course_area` | A north-up picture of a hole or any part: the aerial photo, or what the simulator has built there |
| `list_reference_photos`, `view_reference_photo` | The photos of the real course kept for it |
| `find_reference_photos`, `add_reference_photo`, `place_reference_photo` | Bring photos in from Wikimedia Commons, the course's website or any web address, and say where one was taken |
| `edit_course` | Trees and stands of trees (species, size, height), trees taken out, tall grass painted or cleared, rocks (a boulder, a pile such as rip-rap on a pond bank, or a line of stones such as a stacked-stone wall), what a building is, pond or stream, and the course's look (green speed, grass heights, mowing, colours, species turned off). With `mode: "suggest"`, or when you have asked to approve changes first, the changes wait for you instead |
| `list_changes`, `undo_changes` | Every `edit_course` call is a change set, kept with each of its changes; any can be taken back, with those after it |
| `log_cannot_build`, `get_wish_list` | What photos show that the game can't build yet, written out to paste into the Big Splash Golf Discord. In the game it's on the course editor's AI assistant tab, Wish list for the developers, with Copy for Discord |
| `put_course_in_game`, `game_export_status` | Write the course out for the Unreal game (over the address only, not the stdio program) |

It cannot reshape the ground or move greens, bunkers, fairways and tees. That is the course
editor's work.

## See what it changed

The assistant's changes are saved into the course with your own, so the course editor keeps a
record of them and shows them apart. Open the course in the course editor: **Your AI assistant** in
the web editor's side panel, the **AI assistant** tab in the game's.

* **What it changed** lists the change sets, newest first: one for each time the assistant worked
  on the course, with its note, who made it and when. Open one for each change and the reason the
  assistant gave. Show takes the map there.
* **On the map**, while that panel is open, each change is ringed where it is: pink for what the
  assistant added or changed, red where it took something out, yellow for a change still waiting
  for you. Untick "Mark its changes on the map" to hide the rings.
* **Keep** or **Remove** under each change (in the game's course editor): Remove takes that one
  change out of the course and leaves the rest; Keep marks it as looked at. **Keep all** keeps the
  rest of a set at once.
* **Rocks** the assistant lays go in the game when you press Save in the course editor (the game
  lays them as separate stones, the same as rocks added in a round with R).
* **Take back** puts the course back as it was before a change set. Change sets made after it go
  back too, since they were made on top of it.
* **Archive** puts a change set away from the list (and off the map), to keep it tidy; the
  course is not changed. **Archive the N taken back** does it for every set taken back, and
  **Show archived** brings them up again, each with Unarchive.

## Approve each change first

Tick **Ask me before each change** in that panel, for the course. From then on the assistant's
changes are checked and kept under **Waiting for you**, and nothing on the course changes until
you press Apply (or Apply all). Skip drops one. The assistant is told its changes are waiting, so
it should say so and not that the work is done. The assistant can also choose this itself for one
call (`mode: "suggest"`), for instance when you ask it to "suggest, don't change".

Applying and taking back change the saved course, so the editor asks you to save your own unsaved
changes first, then loads the course again.

## Things to know

* **The course editor while the assistant works.** It is simplest to close it. An editor that was
  open notices what the assistant did since: it will not save over that, and shows Load it again.
* **Taking changes back.** Take back in the course editor, or ask the assistant to undo or to list
  the change sets. What a course held before each of the last 20 change sets is kept in
  `<course>.sat/mcp/`, with the list of change sets and what is waiting (`changes.json`).
* **Earlier versions.** The course editor's Versions tab lists the assistant's changes beside your own
  saves. Go back to any of them, and what the assistant list shows as kept or taken back follows.
* **Photos from the web** are downloaded to this computer for the assistant to look at, and the
  assistant's app sends what it looks at to its maker. They are not put in the course.
* **A whole course is a lot of pictures.** On a smaller plan the assistant may reach its limit
  partway. The changes made so far are saved; ask it to carry on from the next hole.
* The Unreal game shows the changes once the course is put in the game again: open it in the
  course editor and press Save. The editor says so when the assistant has changed a course since
  it was last put in the game; that Save rebuilds the whole course, which takes some minutes.

For developers: `lib/coursemcp.js` (tools and protocol), `mcp-stdio.js`, `test/coursemcp-test.js`.
Protocol revisions 2024-11-05 to 2025-11-25.
