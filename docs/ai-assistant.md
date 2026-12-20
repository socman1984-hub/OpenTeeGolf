# Let your own AI assistant work on a course

If you have an AI assistant that takes MCP servers (Claude Code, Claude Desktop, Codex and others),
you can connect it to OpenTeeGolf and ask it to make a course look more like the real one. It runs
in its own app on your own subscription. OpenTeeGolf never sees your login or a key, and it costs
nothing beyond what you already pay for the assistant.

The assistant can look at a course (its holes, the aerial photo, what the simulator has built,
photos of the real course) and change it. It cannot touch the course files: each change goes
through a tool that checks it the way the course editor's Save does.

## Connect it

OpenTeeGolf must be running (`npm start`, or `Start OpenTeeGolf.bat`). It prints its address when
it starts: `http://localhost:8080` unless that port was taken. The tools are at `/mcp` on that
address, and answer this computer only.

**Claude Code**

```
claude mcp add --transport http openteegolf http://localhost:8080/mcp
```

**Claude Desktop, and other apps that start a program**: add this to the app's MCP settings
(`claude_desktop_config.json` for Claude Desktop), with the path to your OpenTeeGolf folder. This
way works on the course files itself, so OpenTeeGolf need not be running.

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
| `edit_course` | Trees and stands of trees (species, size, height), trees taken out, tall grass painted or cleared, what a building is, pond or stream, and the course's look (green speed, grass heights, mowing, colours, species turned off) |
| `list_changes`, `undo_changes` | Every `edit_course` call is a change set; any can be taken back, with those after it |
| `log_cannot_build`, `get_wish_list` | What photos show that the game can't build yet, written out to paste into the OpenTeeGolf Discord |
| `put_course_in_game`, `game_export_status` | Write the course out for the Unreal game (over the address only, not the stdio program) |

It cannot reshape the ground or move greens, bunkers, fairways and tees. That is the course
editor's work.

## Things to know

* **Close the course editor first, or reload it afterwards.** An editor page that was open while
  the assistant worked still holds the course as it was, and its Save would put that back.
* **Taking changes back.** Ask the assistant to undo, or to list the change sets. What a course held
  before each of the last 20 change sets is kept in `<course>.sat/mcp/`.
* **Photos from the web** are downloaded to this computer for the assistant to look at, and the
  assistant's app sends what it looks at to its maker. They are not put in the course.
* **A whole course is a lot of pictures.** On a smaller plan the assistant may reach its limit
  partway. The changes made so far are saved; ask it to carry on from the next hole.
* The Unreal game shows the changes once the course is put in the game again.

For developers: `lib/coursemcp.js` (tools and protocol), `mcp-stdio.js`, `test/coursemcp-test.js`.
Protocol revisions 2024-11-05 to 2025-11-25.
