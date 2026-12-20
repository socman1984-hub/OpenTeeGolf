# Photos of the real course: hand-off

**Turned off (19 December 2026):** it costs too many tokens for what it gives. The code is kept. Start the
helper with `OTG_PHOTO_REFS=1` (the `golfsim-photos` entry in `.claude/launch.json`) to have it back.

Work started on a PC with no Claude credentials. Everything that needs no live Claude call is built
and tested. What is left needs a PC where `ant auth login` (or `ANTHROPIC_API_KEY`) works.
Delete this file when the work is finished.

## What the feature is

A mode in the course editor where Claude looks at photos of the real course and suggests changes
that make the built course look more like it. Photos come from the web or from the player. What
Claude sees that the game cannot build goes on a list the player copies into Discord.

## What is built

| Piece | Where | State |
|---|---|---|
| Helper engine | `lib/photoref.js` | Written, unit tested |
| Routes | `server.js`, `/api/courses/<id>/refs…` (listed in a comment there) | Written, exercised from the browser |
| Web editor panel | `public/js/photo-refs.js`, `public/editor.html` (`#refs`), `public/editor.css` | Written, checked in the browser with stand-in suggestions |
| Applying a suggestion | `applySuggestion` in `public/js/editor.js` | Checked: tree, tree area, tall grass, undo of a batch |
| Tests | `test/photoref-test.js` (in `npm test`) | Passing |

How it works:

- **Photos** are kept in `<course>.sat/refs/` (`refs.json` plus the pictures), 40 at most.
  - *Find photos on the web*: Wikimedia Commons pictures whose coordinates fall inside the course
    (free licence, credited, already placed), then the pictures on the course's own website
    (found the way `lib/coursephoto.js` finds it), following up to five tour/hole/gallery links.
  - *Add your own*: JPEG or PNG. A JPEG's Exif GPS position and compass direction place it.
    Otherwise the player clicks the map, or Claude works it out.
- **Asking Claude** (`lookAtPhotos`, `askClaude`): one request per photo, two at a time. Each sends
  the photo, a north-up aerial of the same ground at a stated scale, and the tees and greens in
  view as pixel positions. The answer is structured output (`SCHEMA`): findings placed as pixels on
  the aerial, course-wide notes, and a `cannot_build` list. `readAnswer` turns it into suggestions
  in course space and drops anything off the course or of an unknown kind.
- **Suggestion kinds**: `tree`, `tree_area`, `remove_trees`, `tall_grass`, `clear_tall_grass`,
  `building_type`. These are the editor's own things, so Save and the export need no changes.
- **Wish list**: `wishlistText` writes it as Discord markdown in parts of 1900 characters at most.
  The panel's "Copy for Discord" button copies a part at a time.
- Model: `claude-opus-5-5`, effort `high`, server-side fallback on. `OTG_PHOTO_MODEL` overrides it.

## What is left, in order

1. **Run it against Claude for real.** Start the helper (`npm start`), open a course in the editor,
   open "Photos of the real course", add a few photos, press "Ask Claude". Nothing in
   `askClaude` has run against the API yet: check the request is accepted (structured output
   through `client.beta.messages.parse` with `jsonSchemaOutputFormat`, two images, the fallback
   beta) and fix what the API rejects.
2. **Judge the placements.** This is the real unknown. On a course you know, compare where Claude
   puts things with where they are. Look at: photos placed by GPS against photos it places itself;
   whether "sure" findings are in fact right; whether it reports trees the game already has.
   Tune `SYSTEM`, `aerialArea` (the ground the aerial covers: 440 m round a known position, the
   hole when only that is known, else the whole course) and `AERIAL_PX` from what you see.
3. **Check the web search on real courses.** It ran once here: the Commons query works, and the
   test course (Majestic Springs) has no Commons photos and no website on the map, so the website
   path has not fetched a real page. Try a well-known course. Commons returns anything
   photographed on the grounds (a car show, a wedding); golf-sounding captions are sorted first
   and only 16 are kept per search.
4. **The Unreal game's course editor has no panel yet.** `SOTGCourseEditor` (Slate, C++) is the
   editor players of the game use; only the web editor (`/editor.html`) has the panel. The helper
   routes are the ones it would call. Not started.
5. **Docs**: nothing is in `README.md`, `unreal/README.md` or `unreal/release/WHATS_NEW.md` yet.

## Things to know

- Undo takes back an applied suggestion on the map but leaves it marked "applied" in the panel.
  "Offer again" puts it back.
- "Copy for Discord" falls back to a selected text box when the browser refuses the clipboard.
- Website photos are downloaded to the player's computer for Claude to look at and are sent to
  the Anthropic API. They are not put in the course or its export. Decide whether that needs saying
  to the player more plainly, or a setting.
- A fix that rode along: in `plannedTrees` (`public/js/editor.js`) the player's own trees and tree
  areas were not drawn or counted while no tree had been removed (`removeTrees` returns the list it
  was given, which was then emptied). It copies the list now.
- `lib/coursephoto.js` gained `courseWebPages` and a shared `sitePages`; the menu card lookup
  (`candidates`) uses `sitePages` and should behave as before, but has no test.
