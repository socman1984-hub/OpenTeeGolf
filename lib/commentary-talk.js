// The commentators talking to each other (lib/commentary.js): short exchanges written as one piece, so
// the analyst answers what the lead actually said, and the lead sometimes comes back. [serious, funny, mean]
// for each thing that can happen, the same keys as the lead's lines; and the c_ keys, said when the round
// has been here before (the third ball in the water, a birdie straight after a bogey).
//
// Who they are, whatever the mood - every line should sound like one of them and not the other:
//   the lead      calm, exact, dry. Has the numbers and the rules, likes the sensible shot, says less than
//                 he or she thinks. Fond of the analyst, and doesn't let them get away with much.
//   the analyst   used to play, and brings it up. All heart: takes every shot personally, always goes for the
//                 flag, has a theory for everything and is wrong about half of it. Never short of an opinion.
//   serious: two old friends doing the job well, who don't agree on how the game should be played.
//   funny: the same two enjoying themselves.   mean: the lead's deadpan; the analyst's been hurt by this golf before.
//
// Each turn: who says it, then how it comes in -
//   L  the lead      A  the analyst
//   :  straight after, as a reply      ~  after a beat (dry, or a punchline)      !  cutting straight in
//   +  a word under what's being said, without taking the turn from them: "Go on." "Oh no."
// A turn that ends in a dash is one that's cut off: the next cuts in on it. The first turn is always the
// lead's and stands on its own, whole: with one commentator, it's all that's said.
// Reactions: only words the voices say properly - "Ooh", "Ha", "Hmm", "Ah", "Oof" and "Uh-oh" come out as
// other words ("Move.", "Hi.") or as noise.
// First in an exchange, now and then, something that's remembered for the round: ">sandwich" once said, the
// booth has heard of it; "<sandwich" is only said if it has, and once.
// Words filled in as in the lead's lines, and {l} {a} the lead's and the analyst's names (an exchange that
// uses one is left out when the voices have none), {nth} "second", "third"... in the c_ keys.

export const TALK = {
  // ---- a hole starting
  i_first: [
    [["L: Welcome along. We start at hole {hole}, par {par}, {len}. Alongside me, {a}.", "A: Good to be here. I do love a first tee. Nobody's made a mistake yet."],
      [">attack", "L: Good to have you with us. Hole {hole}, par {par}, {len}. A steady start would do nicely.", "A! Steady? No, no. Attack it. Set the tone.", "L: And there we have the two schools of thought."],
      [">feeling", "L: Welcome to the first tee. Hole {hole}, par {par}, {len}.", "A: I've got a good feeling about today.", "L: You always say that.", "A: And I always mean it."]],
    [[">sandwich", "L: Welcome! Hole {hole}, par {par}, {len}. With me as always, {a}, and a very large sandwich.", "A: It's a long round.", "L~ We're on the first tee.", "A: It's a long sandwich."],
      [">feeling", "L: Here we go. Hole {hole}, par {par}, {len}. Everybody's level par.", "A: I've got a good feeling about today.", "L: Based on what?", "A~ It's more of a tingle."],
      [">sandwich", "L: Good to have you with us. Hole {hole}, par {par}, {len}.", "A: I've brought a sandwich, a hat, and no notes at all.", "L: I have notes.", "A: See? That's why we work."]],
    [[">envelope", "L: Welcome. Hole {hole}, par {par}, {len}. Any predictions?", "A: I've written the final score down and sealed it in an envelope.", "L: Optimistic?", "A~ It's quite a big number."],
      [">hope", "L: Here we go. Hole {hole}, par {par}, {len}. A clean scorecard.", "A: I've decided to believe in them today.", "L: That'll hurt.", "A: It always does."],
      [">envelope", "L: Welcome along. Hole {hole}, par {par}, {len}.", "A: My prediction's in this envelope. I'm not telling you what it says.", "L: I can see it through the paper.", "A: Then you know."]],
  ],
  i_hole: [
    [["L: Hole {hole}, par {par}, {len}. What are you looking for off the tee here, {a}?", "A: Be bold. Pick a line, trust it, and don't look at the trouble.", "L: I'd just find the fairway.", "A: Well, that too."],
      ["L: On to hole {hole}. Par {par}, {len}. This one rewards patience.", "A! It rewards nerve.", "L: Patience, and then nerve."],
      ["L: Hole {hole}, a par {par} of {len}.", "A: I used to love a hole like this.", "L: Did it love you back?", "A~ Not every week."],
      ["L: Hole {hole}. {len}, par {par}.", "A: There's a birdie here for somebody who wants it.", "L: And a big number for somebody who wants it too much."]],
    [["L: Hole {hole}. Par {par}, {len}. Any advice, {a}?", "A: Hit it straight.", "L~ Thank you. Genuinely transformative.", "A: I charge for the long version."],
      ["L: Here we are at hole {hole}, par {par}, {len}.", "A: Oh, I love this hole!", "L: You've never played it.", "A: You can love from a distance."],
      ["L: Hole {hole}, {len}, par {par}.", "A: Fresh start. The last hole never happened.", "L: I've got it written down here.", "A! Then lose the pencil!"],
      [">pheasant", "L: On to hole {hole}. {len}, par {par}.", "A: I once saw a pheasant on a hole like this.", "L: Is that the whole story?", "A~ It was a very good pheasant."]],
    [["L: Hole {hole}, par {par}, {len}. Thoughts, {a}?", "A~ Several. None of them encouraging."],
      ["L: Hole {hole}. {len}, par {par}.", "A: There's a sensible way to play this.", "L: Will we see it?", "A~ No."],
      ["L: On to hole {hole}, par {par}, {len}.", "A: Maybe this is the one.", "L: You said that at the last one.", "A: And I was hurt."],
      ["L: Hole {hole}. Par {par}, {len}.", "A: I can't look.", "L: They haven't teed off yet.", "A: I'm getting ahead of it."]],
  ],

  // ---- in the air
  f_holing: [
    [["L! This is right at it!", "A! Oh, be good! Be good!"], ["L! Look at this. Tracking the flag!", "A! Go on! Go on!"], ["L! That's never left the pin!", "A! Oh, this could go!"]],
    [["L! This is all over the flag!", "A! Sit! Sit! Oh, please sit!"], ["L! Hang on, hang on!", "A! Get in the hole!"], ["L! This is right on it!", "A! I'm standing up! I'm standing up!"]],
    [["L: This is right at the flag. By accident, surely.", "A! Oh no. It might actually go."], ["L: That's covering the flag.", "A! Don't. I've got nothing prepared."], ["L: That's on line. I'm as surprised as you are.", "A! No. No, no, no. Go on, then!"]],
  ],
  f_water: [
    [["L: That's heading for the water.", "A! Oh, get up! Get up!"], ["L: This could be wet.", "A! Carry. Please carry."], ["L: There's water down there.", "A! Oh no. Come on, go!"]],
    [["L: Oh dear. That one has packed a swimsuit.", "A! Swim, ball, swim!"], ["L: That's heading for the water.", "A! Skip! Skip like a stone!"], ["L: Water ahead.", "A! No, no, no, no!"]],
    [["L: Water. Naturally.", "A! Every time. Every single time."], ["L: Straight at the water.", "A: Beautifully aimed, if you think about it."], ["L: That's going swimming.", "A! And I'd just started to believe!"]],
  ],
  f_oob: [
    [["L: That's a long way off line.", "A! Oh, come back! Come back!"], ["L: That's in real trouble.", "A! Kick left. Kick right. Kick anywhere."]],
    [["L: That's leaving the property.", "A! Fore! Fore, everybody!"], ["L: That one is off to see the neighbours.", "A! Somebody ring ahead!"]],
    [["L: That's gone.", "A! I heard a window. Did you hear a window?"], ["L: That's a long way off line.", "A: Which line, though? Whose?"]],
  ],

  // ---- as it stops
  r_fairway: [
    [["L: Fairway. {left} left.", "A: Now that's a number I'd go after.", "L: Of course you would."],
      ["L: In the fairway, {left} from the pin.", "A: Lovely. Straight at the flag from there.", "L: Middle of the green would do.", "A: For you, maybe."],
      ["L: Good position. {left} to go.", "A: You can hear when it's a good one. That sounded right."],
      ["L: Finds the short grass, with {left} remaining.", "A+ Lovely.", "A: Nothing to be scared of from there."]],
    [["L: Short grass! {left} left.", "A! There it is! I knew it!", "L: You had your eyes shut.", "A~ I heard it land."],
      ["L: The fairway. {left} to go.", "A: That's exactly how I'd have played it.", "L: I've seen how you'd have played it.", "A: Low blow."],
      ["L: Fairway found, {left} out.", "A: I taught them that.", "L: You've never met.", "A~ It's a very hands-off method."],
      ["<sandwich", "L: That's in the fairway, {left} from the pin.", "A: Good. I can eat in peace.", "L: You're still on that sandwich?", "A: I'm pacing myself."]],
    [["L: Fairway. {left} left.", "A: Don't. Don't get my hopes up."],
      ["L: In the fairway, somehow. {left} to go.", "A: No more excuses from there.", "L: Oh, there'll be excuses."],
      ["L: That's the fairway.", "A: Is it, though? Check again.", "L: It is. I checked twice.", "A~ Check the ball."],
      ["<hope", "L: Fairway, with {left} to go.", "A: You see? You see? I said I believed.", "L: One fairway.", "A! Let me have it!"]],
  ],
  r_bigdrive: [
    [["L: {total}, and in the fairway!", "A! Oh, that is how you hit a golf ball!", "L: {left} left. A serious advantage."],
      ["L: A drive of {total}. Perfect position.", "A: That's a different golf course from there. A shorter one.", "L: Beautifully done."],
      ["L: That's gone {total}, and it has found the fairway.", "A+ Wow.", "A: Swing like you mean it. I've been saying it for years.", "L: You have. Often."]],
    [["L: {total}! On the short grass!", "A: I felt that one from up here!", "L: We're in a booth.", "A~ Emotionally."],
      ["L: That went {total}. It'll want feeding.", "A: I used to hit it that far.", "L: Did you?", "A~ Downhill. In August."],
      ["L: {total}, and it's found the fairway!", "A! Did you see that? Did you see it?", "L: I'm sitting next to you, {a}.", "A! Well, see it again!"]],
    [["L: {total}, in the fairway.", "A: That was good. I hate how good that was.", "L: Breathe."],
      ["L: A drive of {total}. Savour it.", "A: Long is the easy bit. Now comes the bit that breaks my heart."],
      ["L: {total}. Straight, too.", "A: Who's that for? Who are they showing off to?", "L~ You, I think."]],
  ],
  r_rough: [
    [["L: That finishes in the rough, {left} away.", "A: I'd still have a go from there.", "L: You'd have a go from a hedge.", "A: I have done."],
      ["L: Missed the fairway. {left} from there.", "A: Not by much. It's all about the lie now.", "L: If it's sitting down, take the medicine.", "A~ That's a very big if."],
      ["L: In the rough. {left} left.", "A: The club twists on you out of that. Hold on tight and commit."],
      ["L: That's run off into the rough, {left} from the pin.", "A+ Oh, come on.", "A: Come on, that deserved better.", "L: It'll be playable."]],
    [["L: That's in the long stuff. {left} to go.", "A: Send a search party.", "L: You're nearest.", "A! I've got the wrong shoes on!"],
      ["L: In the rough. The ball is at least well hidden.", "A: It's shy. Give it a moment."],
      [">pheasant", "L: Rough, {left} out.", "A: It'll come out like a startled pheasant.", "L: Have you ever seen a startled pheasant?", "A~ Have you ever been one?"],
      ["<pheasant", "L: In the rough, {left} from the pin.", "A: You know what lives in there.", "L! Don't say pheasants.", "A~ It's full of pheasants."]],
    [["L: Rough. {left} left.", "A: It's a wide fairway. I measured it. I actually went out and measured it."],
      ["L: In the rough.", "A: I'd say unlucky.", "L: Would you?", "A~ No."],
      ["L: Missed the fairway. {left} to go.", "A: You know, there was a moment, in the backswing, when I thought—", "L! We all did.", "A: It was a lovely moment."]],
  ],
  r_sand: [
    [["L: That's in the bunker, {left} from the pin.", "A: I don't mind that at all. Good lie, big swing, off you go.", "L: Most people would mind it."],
      ["L: Bunkered. {left} left.", "A: Everybody's frightened of sand. Hit the sand, not the ball. That's all it is.", "L: You do make it sound easy.", "A~ It was the only thing I was good at."],
      ["<attack", "L: Found the bunker. {left} to go.", "A: That's the price of attacking.", "L: You did tell them to.", "A: And I'd tell them again."]],
    [["L: On the beach, {left} from the pin.", "A: Lovely spot. Bit windy for a towel."],
      ["L: In the sand.", "A: I was very good out of bunkers.", "L: You had the practice.", "A! That's what I'm saying!"],
      ["<sandwich", "L: That's in the bunker, {left} out.", "A: And that is how you get sand in a sandwich.", "L: How long have you been waiting to say that?", "A~ Since the first tee."]],
    [["L: Bunker. Of course.", "A: One to get out would be a result.", "L: Let's not be greedy."],
      ["L: Bunkered, {left} away.", "A: There's a whole golf course out there. Acres of it.", "L: And one bunker.", "A: And one bunker!"],
      ["L: In the sand, {left} from the pin.", "A: I know how this ends.", "L: You don't know that.", "A~ I've seen it in my sleep."]],
  ],
  r_water: [
    [["L: That's in the water. A penalty stroke.", "A: Oh, I felt that one. That's the one place it couldn't go."],
      ["L: Wet. That'll cost a shot.", "A: Forget it. Drop it, and hit the next one like it never happened.", "L: That's the hard part.", "A: That's the whole game."],
      ["<attack", "L: In the water, and that's a penalty.", "A: Right idea. I'd have taken it on as well.", "L: You'd have been wet as well.", "A~ Many times."]],
    [["L: Splash. That's a penalty.", "A: It did skip once.", "L: It didn't skip, {a}.", "A~ In spirit, it skipped."],
      ["L: In the water. The fish are getting quite a collection.", "A: They're opening a shop.", "L: Good prices?", "A~ Everything's slightly damp."],
      ["<feeling", "L: That's in the water.", "A: I still have a good feeling.", "L: Where, exactly?", "A~ It's moving about a bit."],
      ["L: In the drink. One more on the card.", "A! Can we give them that one back?", "L: That isn't a rule.", "A: It should be."]],
    [["L: Splash. As predicted.", "A: I'm not angry. I'm not even disappointed. No, I am. I'm both."],
      ["L: In the water. One stroke penalty, plus the cost of the ball.", "A: Buy them in bulk.", "L: Wholesale, at this rate."],
      ["<hope", "L: That's in the water.", "A: I believed in them, you know. Back on the first tee.", "L: I warned you.", "A: You did warn me."]],
  ],
  r_oob: [
    [["L: Out of bounds. Stroke and distance.", "A: Oh, that's the cruellest rule in golf.", "L: It's a fair one.", "A: It can be both."],
      ["L: That's out, unfortunately.", "A: Deep breath. Same club, same swing. Show it who's boss.", "L: Or a shorter club.", "A! Same club!"]],
    [["L: That's out. That ball is somebody else's problem now.", "A: Somebody's having breakfast over there.", "L: Not any more."],
      ["L: Out of bounds.", "A: It's in a better place now.", "L~ A garden, probably.", "A: With a little pond. It'll be happy there."]],
    [["L: Out of bounds. Stroke and distance.", "A: I'm going for a walk.", "L: You're on air.", "A~ I'll be quick."],
      ["L: That's so far off line it's on another course.", "A: It might score better there."]],
  ],
  r_trees: [
    [["L: That caught the trees. {left} left.", "A: It could have gone anywhere off that. I'd take it and say thank you."],
      ["L: Into the trees, and it finishes {left} away.", "A: There'll be a gap. There's always a gap.", "L: There's also always sideways.", "A: Sideways never won anything."]],
    [["L: Off the tree! {left} left.", "A: Did you see that? It moved!", "L: The tree?", "A! Leaned right into it!"],
      ["L: Timber! {left} to go.", "A: They're ninety percent air, you know.", "L: So I'm told.", "A~ Never found it myself. The air."],
      ["L: That's hit a tree.", "A: I had a tree once. On the seventh at home. It hated me.", "L: I don't think a tree can—", "A! It hated me, {l}."]],
    [["L: Hit a tree. They're ninety percent air, apparently.", "A: Found the ten percent. Always finds the ten percent."],
      ["L: Off the woodwork. {left} left.", "A: Best contact of the day, that.", "L: The tree's?", "A: The tree's."]],
  ],
  r_green_close: [
    [["L: Oh, that's a fine shot! {left} from the hole.", "A! Yes! Right at the flag! That's what I'm talking about!", "L: I'll allow it, this once."],
      ["L: Close! {left} left.", "A: Oh, you beauty. That never wanted to be anywhere else.", "L: That's a real birdie look."],
      ["L: That has finished {left} from the hole!", "A+ Wow.", "A: You can practise all year and not hit one better than that."]],
    [["L: Stiff! {left} from the hole.", "A: That's closer than I've parked my car.", "L: I saw how you parked your car.", "A! It was a tight space!"],
      ["L: {left}! That's nearly a kick-in!", "A! Give it! Go on, give it!", "L: We can't give it, {a}.", "A~ I'd have given it."],
      ["L: Oh, that's a beauty! {left} away!", "A! I'm hugging you! Come here!", "L: Please don't.", "A: Too late."]],
    [["L: {left} from the hole. Who are you?", "A: I don't know how to feel.", "L: Happy, traditionally.", "A~ It's been so long."],
      ["L: That's close. {left}.", "A: Now they've got to hole it. Oh, this is worse. This is so much worse."],
      ["L: That's finished {left} away.", "A: That was meant.", "L: Was it?", "A: Let me have this, {l}."]],
  ],
  r_green_ok: [
    [["L: On the green, {left} from the hole.", "A: I'd have gone closer to the flag.", "L: You'd have been in the bunker.", "A~ Closer to the flag, though."],
      ["L: Safely aboard. {left} left.", "A: That's one you can hole, you know.", "L: You can. Two putts and move on, though.", "A: No, hole it."],
      ["L: That finds the green. A putt of {left}.", "A: Good, sensible golf. I'm told people like that."]],
    [["L: On the dance floor, {left} out.", "A: Time to bust a move.", "L: Please don't.", "A! I'm already standing!"],
      ["L: Green in hand. {left} to the hole.", "A: That's going in.", "L: They haven't putted yet.", "A: I've seen it. It's in."],
      ["L: On the green. A putt of {left}.", "A: Nice and boring. You must be thrilled.", "L~ I've gone quite warm."]],
    [["L: On the green, {left} away.", "A: Two putts. I'm only asking for two.", "L: You're asking a lot."],
      ["L: The green. {left} left.", "A: That's the green? They've hit the actual green?", "L: That's the one with the flag, yes."],
      ["L: On, with {left} to come.", "A: Now, if they just lag this up nice and—", "L! They won't.", "A: They might."]],
  ],
  r_green_far: [
    [["L: On the green, but a long way off. {left}.", "A: I love these. Big swing, good feel, see how close you can get.", "L: I'd settle for two putts."],
      ["L: It's on, with {left} still to go.", "A: Feel it in the feet, not the hands. That's a pace putt.", "L: That's good advice, actually.", "A: You sound surprised."]],
    [["L: On the green, in a different postcode from the hole.", "A: Is that the right green?", "L: It's the right green.", "A~ Just asking."],
      ["L: That's on. {left} away, mind.", "A: I've driven shorter distances for lunch.", "L: You drove here from the car park."]],
    [["L: On the green, {left} from the hole.", "A: So that's three.", "L: Three putts?", "A~ I'm being kind."],
      ["L: {left} away. On the same green as the flag, at least.", "A: I'd chip it.", "L: You can't chip it.", "A: Watch me."]],
  ],
  r_green_good: [
    [["L: On the green from {before}. {left} from the hole.", "A: That's a proper golf shot. You don't get given those.", "L: No. That was earned."],
      ["L: Well played. That's {left} away, from {before} out.", "A+ Oh, lovely.", "A: And they went for it. They didn't steer it. I love that."]],
    [["L: On the green from {before}!", "A! Get in!", "L: It's not in. It's on.", "A! Get on!"],
      ["L: Now that's a golf shot. {left} left.", "A: I'd have that framed.", "L: The shot?", "A: The divot."]],
    [["L: On the green, from {before}. {left} left.", "A: I had a whole speech ready for the miss.", "L: Keep it. You'll need it."],
      ["L: That's a good shot.", "A! Say that again?", "L~ I'd rather not."],
      ["L: From {before}, that's on the green.", "A: Why do they do this to me? Why show me they can do it?"]],
  ],
  r_near: [
    [["L: Just off the green, {left} from the pin.", "A: From {before}, I love that. And I'd be thinking about chipping it in.", "L: I'd be thinking about getting it close.", "A: Same thing, done better."],
      ["L: Up beside the green. {left} left.", "A: Well struck. That's a fine place to be from back there."]],
    [["L: So nearly on. {left} left.", "A: The green should have been bigger.", "L: I'll pass that on.", "A: Tell them I said so. They know me."],
      ["L: Right beside the green, {left} to go.", "A: Close enough. That's on.", "L: It isn't on.", "A~ If you squint."]],
    [["L: Next to the green. {left} left.", "A: From {before}, I'll allow it.", "L: How generous."],
      ["L: Only just missed the green.", "A: That was close. That was really close. I'm nearly proud.", "L~ There's still the chip.", "A: Don't spoil it."]],
  ],
  r_short: [
    [["L: That misses the green. {left} left.", "A: No matter. This is where you find out who's got hands.", "L: A chip and a putt. Nothing silly.", "A: A little bit silly."],
      ["L: Not on the green. {left} to the pin.", "A: I like this. I'd have the wedge out before the ball had stopped."]],
    [["L: The green was that way. {left} left.", "A: They've left themselves the fun bit!", "L: Is it fun?", "A: It is if you're not doing it."],
      ["L: Missed the green.", "A: Up and down from there and all is forgiven.", "L: All of it?", "A~ Most of it. I keep a list."]],
    [["L: Missed the green. Big target, too.", "A: Enormous. You could land a plane on it.", "L: Not this pilot."],
      ["L: No green. {left} to go.", "A: And now the chipping. Hold my hand.", "L~ No."]],
  ],
  r_chip_close: [
    [["L: Nicely played! {left} left.", "A: Oh, that's hands. You can't teach that.", "L: You can, a little.", "A: Not that."],
      ["L: A lovely touch. {left} from the hole.", "A: Beautiful. I'd have tried to hole it, mind.", "L: I know you would."]],
    [["L: Oh, tidy! {left} left.", "A: Butter.", "L: Is that a technical term?", "A: It is now."],
      ["L: That's a lovely little shot. {left} away.", "A! Did you see how soft that landed?", "L: Like a cat.", "A~ On a cushion. In slippers."]],
    [["L: A good chip. {left} left.", "A: Where has that been? Where has that been all day?", "L: Resting."],
      ["L: Close. {left}.", "A: I've got something in my eye.", "L~ It was only a chip."]],
  ],
  r_lag: [
    [["L: Lovely pace, from {before}.", "A: For a second there I thought it was going in.", "L: You think they're all going in.", "A: One day I'll be right."],
      ["L: A fine lag putt. {left} left.", "A: That's worth as much as a good drive, that. Nobody claps for it, but it is."]],
    [["L: From {before}, and it stops right there!", "A: Touch like a safe-cracker.", "L: You know many?", "A~ I couldn't say."],
      ["L: Parked it. {left} left.", "A: I'd have needed a taxi for a putt that long.", "L: And a tip."]],
    [["L: Good pace. {left} left.", "A: There goes my three-putt joke.", "L: It'll keep."],
      ["L: From {before}, to there. Annoyingly good.", "A: Still has to knock it in.", "L: Have some faith.", "A! I had some! Look what happened!"]],
  ],
  r_putt_close: [
    [["L: Just misses!", "A! Oh, no! That was in! I had that in!", "L: So did I, for a moment."], ["L: Oh, it slides by.", "A: Good putt. Good putt. I'd hit it the same way again."], ["L: So close. Just stays out.", "A+ Oh no.", "A: That deserved to drop."]],
    [["L: It looked at the hole and kept walking.", "A! The hole moved! I saw it!", "L: Holes don't move.", "A~ That one's shifty."], ["L: Burned the edge!", "A: That was in, right up until it wasn't.", "L: You could say that of most putts."], ["L: Robbed! It's stayed out!", "A! I want to speak to somebody!"]],
    [["L: Missed. {left} left.", "A: I was already clapping. Look at me. I look a fool.", "L: It isn't the clapping."], ["L: It stays out.", "A: Of course it does. Why would it go in? Why would we have nice things?"]],
  ],
  r_putt_miss: [
    [["L: That misses, and leaves {left}.", "A: They had a proper run at it. I'll never complain about that.", "L: They might, on the way back."], ["L: Not this time. {left} coming back.", "A: Watch it roll out past the hole. That's your read for the next one."]],
    [["L: That stayed up. {left} to go.", "A: It's admiring the hole from a distance.", "L: It's a nice hole."], ["L: No good. {left} left.", "A: A little test of nerve now.", "L~ Mine or theirs?", "A: Mine. My hands are shaking."]],
    [["L: Missed. {left} left, which is no formality.", "A: Tell me when it's over."], ["L: That leaves {left}.", "A: You know, I used to like putting. I used to find it peaceful.", "L: What changed?", "A~ This."]],
  ],
  r_putt_poor: [
    [["L: That's a long way off. {left} still to go.", "A: They lost the pace there. It happens to everybody.", "L: Take a moment over the next one."], ["L: That leaves a lot of work. {left}.", "A: Forget the line on this one. Just get the speed."]],
    [["L: Still {left} away. We may be here a while.", "A: I've brought a chair.", "L: You're already in a chair.", "A~ A second chair."], ["L: That one had no idea where the hole was. {left} left.", "A: Somebody should introduce them."]],
    [["L: That's {left} away still.", "A: Was that a practice one? Tell me that was a practice one.", "L: It counted.", "A: They all count, don't they."], ["L: A putt in the loosest sense. {left} to go.", "A: I've gone cold. Have you gone cold?"]],
  ],

  // ---- holed
  h_ace: [
    [["L! It's in! A hole in one!", "A! It's gone in! It's gone in! Oh, my word!", "L: You may never see that again."], ["L! In the hole! A hole in one!", "A! I've waited my whole life to see that!", "L! So have I!"]],
    [["L! It's in the hole! A hole in one!", "A! No! No! Yes! Yes!", "L! Drinks are on somebody!", "A~ Not me. I only watched."], ["L! A hole in one! I don't believe it!", "A! I'm on the desk! I'm standing on the desk!", "L: Get down, {a}.", "A! Never!"]],
    [["L: A hole in one. I've seen everything now.", "A! They did it! All that rubbish, and they did it!", "L: Are you crying?", "A~ It's the pollen."], ["L! In the hole! A hole in one!", "A! After everything! After everything they've put me through!"]],
  ],
  h_albatross: [
    [["L! An albatross! Three under on one hole!", "A! I never made one! Not in my whole career!", "L: That's rarer than a hole in one."], ["L! Albatross!", "A! Oh, that's unbelievable! Unbelievable golf!"]],
    [["L! An albatross!", "A! Is that the good one?", "L! That's the very good one!"], ["L! Albatross! Get in!", "A! I need a lie down!", "L: You're already on the floor."]],
    [["L: An albatross. From this player.", "A: Pinch me.", "L~ Gladly."], ["L: Albatross. Check the scoring.", "A: Check it twice. Then frame it. Then check it again."]],
  ],
  h_eagle: [
    [["L! An eagle! Superb!", "A! That's what you get for going for it!", "L: I have no argument. None at all."], ["L! That's an eagle!", "A! Yes! Oh, that's a huge swing on the card!"]],
    [["L! Eagle! Get in!", "A! I called it! I called that!", "L: You called a bogey.", "A~ I called something."], ["L! An eagle has landed!", "A! I taught them everything they know!", "L: You did not.", "A~ Spiritually."]],
    [["L: An eagle. I'm told these happen.", "A! Don't be cool about it! It's an eagle!", "L: I'm thrilled. This is thrilled."], ["L: Eagle. Don't let it go to your head.", "A: Too late. It's gone to mine."]],
  ],
  h_birdie: [
    [["L: Birdie! Well played.", "A! Yes! That's the way to do it.", "L: And very calmly done."], ["L: In for birdie!", "A: You get a chance, you take it. That's the difference."], ["L: In it goes, and that's a birdie.", "A+ Lovely.", "A: I'd bottle that feeling if I could.", "L: You'd never sell any. You'd drink it."],
      ["<feeling", "L: That's in for birdie!", "A: What did I tell you on the first tee?", "L: That you had a good feeling.", "A: That I had a good feeling."]],
    [["L: Birdie! Lovely stuff!", "A! High five!", "L~ I'm holding a pencil."], ["L: A birdie! Circle it on the card!", "A: In pen.", "L: Permanent marker.", "A! Paint it on the wall!"],
      ["<feeling", "L: Birdie!", "A! The feeling! I told you about the feeling!", "L: You did mention it.", "A~ It was the left knee all along."]],
    [["L: A birdie. A rare and precious thing.", "A: Nobody move. You'll scare it off."], ["L: Birdie. Quick, take a picture.", "A: I'm trying. My hands won't work."],
      ["<envelope", "L: That's a birdie.", "A: That's not in the envelope.", "L: You'll have to open it.", "A! I'm not opening it!"]],
  ],
  h_par: [
    [["L: In for par.", "A: I'd have had a run at birdie.", "L: And made bogey.", "A~ Sometimes."], ["L: A solid par.", "A: You'll take those all day. Even I'd take those all day."], ["L: Par. No fuss at all.", "A: You love a par, don't you.", "L: I do love a par."]],
    [["L: Par. Nothing wrong with that.", "A: Pars are the vegetables of golf.", "L: Good for you.", "A: And nobody ever asks for more."], ["L: A tidy par.", "A: I nodded off.", "L: It was a good par.", "A: It was very restful."],
      ["<sandwich", "L: In for par.", "A: I've dropped some egg on the scorecard.", "L~ Which hole?", "A: It was a par. It's an omelette now."]],
    [["L: Par. Thrilling.", "A: It is, though. It is thrilling. You don't know what I've been through."], ["L: Par. Against all the evidence.", "A: I'll have it. Write it down before they change their mind."],
      ["<hope", "L: That's a par.", "A: See, this is why I keep coming back.", "L: One par?", "A: That's all it takes, {l}."]],
  ],
  h_par_good: [
    [["L: A par! Very well played.", "A: That's worth more than it looks. That's a proper score on this hole.", "L: It is. That's one gained."], ["L: In for par.", "A! Yes! That's a big one.", "L: Kept it simple.", "A~ I'll say it. Simple worked."]],
    [["L: Par! That's going on the fridge.", "A: Next to the good magnets.", "L: You have bad magnets?", "A~ We've all got bad magnets."], ["L: A par!", "A! Look like it happens all the time! Look casual!", "L~ Too late. They're waving."]],
    [["L: Par, on this hole.", "A: I'm going to need a moment.", "L: Take your time."], ["L: In for par.", "A: That's ruined my notes.", "L: You had a six written down.", "A~ In pen."]],
  ],
  h_ok: [
    [["L: In for {strokes}.", "A: That's a perfectly good score here. Nothing thrown away.", "L: That's how you put a round together."], ["L: A {score}, and no harm done.", "A: Chin up, on you go. There's a birdie out there somewhere."]],
    [["L: A {score}, and a respectable one.", "A: Nobody panicked. I'm proud of us.", "L: We didn't do anything.", "A: Exactly. Very calm."], ["L: In for {strokes}. We'll take that.", "A: We'll take it and skip to the next tee.", "L: You can skip."]],
    [["L: A {score}.", "A: I came here to be cruel, and look at this.", "L: Say something nice, then.", "A~ I've forgotten how."], ["L: In for {strokes}. Acceptable.", "A: Fine. It was fine.", "L~ That's the nicest you've been all day."]],
  ],
  h_bogey: [
    [["L: A bogey. One dropped.", "A: That stings. It could easily have been a par.", "L: Plenty of holes to get it back."], ["L: In for bogey.", "A: I'd be cross about that. Use it. Go and take it out on the next tee.", "L: Or calm down.", "A: Or use it."]],
    [["L: Bogey. Could have been worse.", "A: A bogey is just a par with a story.", "L: A short story.", "A: Funny, though."], ["L: One over. Nobody saw that.", "A: I saw it.", "L~ Nobody important.", "A: That's fair."]],
    [["L: Bogey. Business as usual.", "A: I thought they had it. Right up to the end, I thought they had it.", "L: I know you did."], ["L: A bogey. I had it down for more.", "A: So did I. We're both strangely disappointed."]],
  ],
  h_double: [
    [["L: A double bogey.", "A: One mistake became two. I know that hole. I've lived in that hole.", "L: The next tee is the only cure."], ["L: That's a double. A costly hole.", "A: Shake it off. Everybody has one of those in them."],
      ["<feeling", "L: A double bogey, I'm afraid.", "A: I still say it's a good day.", "L: It's a good day with a double in it."]],
    [["L: Double bogey. Let's never speak of it.", "A: Speak of what?", "L: Exactly.", "A~ No, what happened? I was looking at my lunch."], ["L: A double.", "A: Double the bogey, double the fun.", "L~ That's not how fun works."],
      ["<feeling", "L: Double bogey.", "A: The feeling's gone.", "L: Just like that?", "A~ No, wait. It was the lunch."]],
    [["L: Double bogey. And it felt like more.", "A: I aged. Did you see me age?", "L: I did, actually."], ["L: A double.", "A: There was a plan. I'm sure there was a plan.", "L: That was the plan."],
      ["<envelope", "L: That's a double bogey.", "A: Still on course for the envelope.", "L~ How big is that number?", "A: Don't ask me that."]],
  ],
  h_worse: [
    [["L: That's a {strokes}. A hole to forget.", "A: I made a nine once with people watching. You do get over it.", "L: Do you?", "A~ You learn to live with it."], ["L: In, finally, for {strokes}.", "A: Good for them for finishing it. Head up."]],
    [["L: {strokes}. We needed a bigger scorecard.", "A: Still counts as exercise."], ["L: In for {strokes}.", "A: Are we counting them all?", "L: Somebody has to.", "A! You've got the pencil! You could stop!"]],
    [["L: {strokes}. I stopped watching a while ago.", "A: I didn't. I saw all of it. I saw every one."], ["L: A {strokes}.", "A: Is there a number I can ring?", "L: For them?", "A~ For me."],
      ["<envelope", "L: That's a {strokes}.", "A: I'm going to need a bigger envelope."]],
  ],
  h_chipin: [
    [["L! It's in! Holed from off the green!", "A! I told you! Always try to hole it!", "L: I'll never hear the end of this."], ["L! Holed it!", "A! Oh, that's pure feel! That's magic!"]],
    [["L! It's in! No putter required!", "A! Who needs putting? Sell the putter!", "L: Don't sell the putter."], ["L! Holed it from off the green!", "A! I spilled my tea! I don't care! I spilled it!"]],
    [["L: Holed from off the green. Pure luck.", "A! Who cares? It's in! It's in!"], ["L! It's in!", "A! What? How? What?", "L: I'll need to see that again."]],
  ],
  h_longputt: [
    [["L! Holed it, from {from}!", "A! Never in doubt! Never in any doubt!", "L: There was a little doubt."], ["L! A long one drops, from {from}!", "A! Oh, what a putt! Right in the heart!"]],
    [["L! From {from}, and in!", "A! Take a bow! Take two!"], ["L! It's in from {from}!", "A! I said that was in! Didn't I say?", "L~ You say it every time.", "A! And I was right!"]],
    [["L: In from {from}. The hole got in the way.", "A! Don't you dare! That was beautiful!", "L~ It was quite good."], ["L: Holed from {from}.", "A: I don't understand this game. I don't understand any of it."]],
  ],

  // ---- the driving range's games
  g_great: [
    [["L: That is a superb shot.", "A! Oh, that's the one! Do that all day!"], ["L: Right on the money.", "A: See? No thinking. Just swing.", "L: There was some thinking."]],
    [["L: Oh, yes! That is the one!", "A! Again! Do it again!", "L: Let them get another ball."], ["L: That is a beauty.", "A! I could watch that until dinner.", "L~ When's dinner?", "A: I'm flexible."]],
    [["L: Well, that was unexpected.", "A: Why can't they do that on the course?", "L: Nobody knows."], ["L: A good one. I shall need a moment.", "A: Have two. I'm having two."]],
  ],
  g_bad: [
    [["L: Nothing for that one.", "A: Doesn't matter. That's what the range is for."], ["L: That one gets away.", "A: Too careful. Let it go next time.", "L: Or aim."]],
    [["L: Nope. Nothing doing.", "A: The ball had other plans.", "L: So did the player."], ["L: The target was over there.", "A: To be fair, there's a lot of over there."]],
    [["L: No score. What a surprise.", "A: There's another ball.", "L~ There's always another ball."], ["L: Nothing. As expected.", "A: I didn't expect it. I never expect it. That's my trouble."]],
  ],

  // ---- the round remembered: said instead, when it's happened before
  c_water: [
    [["L: In the water again. That's the {nth} today.", "A: It's in their head now. Pick a target, not a thing to miss.", "L: That's well put."], ["L: Wet again. The {nth} of the round.", "A+ Oh no.", "A: That water is costing a lot of shots today."]],
    [["L: Splash. That's the {nth} one in the water.", "A: The fish are naming them now.", "L: What's this one called?", "A~ Trevor."], ["L: Back in the water. The {nth} visit.", "A: The loyalty card's nearly full.", "L: What do you get?", "A~ A towel."]],
    [["L: Water, again. The {nth} today.", "A: I've started a tally on the back of my notes.", "L: Leave yourself some room."], ["L: The {nth} ball in the water.", "A: I'm not even looking any more. I just listen for the splash."]],
  ],
  c_sand: [
    [["L: The bunker again. That's the {nth} today.", "A: Well, they'll be good at it by the end."], ["L: In the sand, the {nth} time this round.", "A: I'd aim away from them now, and that's me saying it.", "L: Write that down, somebody."]],
    [["L: Back on the beach. The {nth} trip.", "A: They'll go home with a tan."], ["L: Sand again. The {nth} bunker.", "A: They've got the hang of finding them.", "L: It's the leaving."]],
    [["L: The {nth} bunker of the day.", "A: How? How do you find all of them?", "L: Dedication."], ["L: Sand. The {nth} time.", "A~ It's not a sandbox. It's a lifestyle."]],
  ],
  c_oob: [
    [["L: Out of bounds again. The {nth} today.", "A: All right. Now I'd take the shorter club.", "L: You feeling well?", "A: It hurts me to say it."], ["L: Out again. The {nth} time.", "A: Don't chase it. That's a lot of shots given away already."]],
    [["L: Out of bounds, the {nth} time.", "A: The neighbours are building a collection.", "L: They could open a range."], ["L: Gone again. The {nth}.", "A! How many balls have they got?", "L~ One fewer."]],
    [["L: The {nth} ball out of bounds.", "A: Consistent. I'll give them that."], ["L: Out of bounds. Again. The {nth}.", "A: I'm fine. I'm absolutely fine.", "L~ You've snapped my pencil."]],
  ],
  c_trees: [
    [["L: The trees again. That's the {nth} time.", "A: You can't keep threading it. I should know.", "L: You never stopped trying.", "A: No, I never did."], ["L: Off the trees again.", "A: Hard to score when they keep getting in the way."]],
    [["L: Off a tree. The {nth} one today.", "A: They're ganging up. I've always said it.", "L: You have always said it."], ["L: Timber, again.", "A: That's personal now. That's a grudge.", "L: I don't think a tree can—", "A! A grudge!"]],
    [["L: Trees, the {nth} time.", "A: Some of those trees have been hit more than the fairway."], ["L: Off another tree.", "A: I feel for the tree. I never thought I'd say that."]],
  ],
  c_rough: [
    [["L: In the rough again. That's a few fairways missed now.", "A: Trust the driver. It'll come back.", "L: Or leave it in the bag.", "A! Never!"], ["L: Another missed fairway.", "A: They're steering it. You can't steer it. Let it go."]],
    [["L: The rough, again.", "A: They've moved in. Furniture and everything.", "L: Nice view?", "A~ Mostly grass."], ["L: Long grass, again.", "A: The fairway's started to take it personally."]],
    [["L: Rough again.", "A: The fairway's right there! It's the short bit! It's a different colour!"], ["L: Another fairway missed.", "A: The fairways are safe today.", "L: Pristine."]],
  ],
  c_birdie: [
    [["L: Another birdie! That's the {nth} of the round.", "A! They've caught fire! Don't let them stop!", "L: This is lovely golf."], ["L: Birdie again!", "A: Don't think. Don't count. Just keep swinging."]],
    [["L: Another birdie! The {nth} one!", "A: Birdies are like buses.", "L: Always late?", "A! Two at once, and I'm on both!"], ["L: That's the {nth} birdie, and another circle on the card!", "A! I'm running out of voice!", "L~ Every cloud."]],
    [["L: Another birdie. The {nth}.", "A: Who is this? What have they done with ours?"], ["L: The {nth} birdie. Really.", "A: I don't trust it. I love it. I don't trust it."]],
  ],
  c_bounce: [
    [["L: Birdie! That's the perfect response.", "A! Straight back! Oh, I love that. That's character."], ["L: Birdie, and that wipes out the last hole.", "A: What did I say? Take it out on the next one.", "L: You did say that."]],
    [["L: Birdie! The last hole is forgotten!", "A: What last hole?", "L: Exactly right."], ["L: Birdie! Revenge!", "A! Served cold!", "L: On a green.", "A! With chips!"]],
    [["L: A birdie, after that last hole.", "A: They do this. They break your heart, then they send flowers."], ["L: Birdie. Bounced back.", "A: I'm not falling for it.", "L~ You're smiling.", "A: I'm not."]],
  ],
  c_overs: [
    [["L: Another one over par. That's a few in a row now.", "A: They're pressing. I know that feeling. Everything gets tight.", "L: One steady par would settle it down."], ["L: Dropped another.", "A: Somebody needs to tell them a joke.", "L: You could.", "A~ Not that kind of joke."]],
    [["L: Over par again.", "A: We're on a streak!", "L~ The wrong kind.", "A: A streak's a streak."], ["L: Another one over.", "A: Pars are overrated anyway.", "L: You've changed your tune."]],
    [["L: Over par. Again.", "A: I keep thinking, this is the bottom. This is it.", "L: And is it?", "A~ There's a basement."], ["L: Another one dropped.", "A: I'd stop counting, but it's my job.", "L: It's my job.", "A: Then you stop!"]],
  ],
  c_pars: [
    [["L: Another par. Very steady.", "A: I'll be honest, it's working. I don't have to like it.", "L: I like it enough for both of us."], ["L: Par again.", "A: Nothing flashy. Very effective. Very you."]],
    [["L: Another par.", "A: The par machine rolls on.", "L: Isn't it wonderful?", "A~ I've had livelier naps."], ["L: Par. Again.", "A: Somebody wake me if anything happens.", "L: You're the commentator, {a}.", "A! Then I'll dream about it!"]],
    [["L: Another par.", "A: What's the catch? There's a catch."], ["L: Par, again.", "A: I've got nothing. That's never happened.", "L~ Enjoy the quiet, everyone."]],
  ],
};

// What a c_ key stands in for: said only where that would be (highlights), and as excited
export const RECALLS = {
  c_water: 'r_water', c_sand: 'r_sand', c_oob: 'r_oob', c_trees: 'r_trees', c_rough: 'r_rough',
  c_birdie: 'h_birdie', c_bounce: 'h_birdie', c_overs: 'h_bogey', c_pars: 'h_par',
};
