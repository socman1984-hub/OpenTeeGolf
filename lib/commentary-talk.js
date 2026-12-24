// The commentators talking to each other (lib/commentary.js): short exchanges written as one piece, so
// the analyst answers what the lead actually said, and the lead sometimes comes back. [serious, funny, mean]
// for each thing that can happen, the same keys as the lead's lines; and the c_ keys, said when the round
// has been here before (the third ball in the water, a birdie straight after a bogey).
// Each turn: who says it, then how soon after the turn before -
//   L  the lead      A  the analyst
//   :  straight after, as a reply      ~  after a beat (dry, or a punchline)      !  cutting straight in, excited
// The first turn is always the lead's and stands on its own: with one commentator, it's all that's said.
// Words filled in as in the lead's lines, and {l} {a} the lead's and the analyst's names (an exchange that
// uses one is left out when the voices have none), {nth} "second", "third"... in the c_ keys.

export const TALK = {
  // ---- a hole starting
  i_first: [
    [["L: Welcome along. We start at hole {hole}, par {par}, {len}. Alongside me, {a}.", "A: Good to be here. Let's see what today brings."],
      ["L: Good to have you with us. Hole {hole}, par {par}, {len}.", "A: A gentle opener, this. A chance to settle in."]],
    [["L: Welcome! Hole {hole}, par {par}, {len}. With me as always, {a}.", "A: Always. They won't let me leave.", "L~ Hole {hole}, everyone."],
      ["L: Here we go. Hole {hole}, par {par}, {len}. Everybody's level par.", "A: Best part of the round, this.", "L: Statistically, yes."]],
    [["L: Welcome. Hole {hole}, par {par}, {len}. {a}, your prediction?", "A~ I've booked the whole afternoon."],
      ["L: Here we go. Hole {hole}, par {par}, {len}.", "A: Clean scorecard. Take a picture of it.", "L: Before it's too late."]],
  ],
  i_hole: [
    [["L: Hole {hole}, par {par}, {len}. What are you looking for off the tee here, {a}?", "A: Position. Find the fairway and the green opens up.", "L: Sounds simple enough."],
      ["L: On to hole {hole}. Par {par}, {len}.", "A: This one rewards patience. No need to force anything."],
      ["L: Hole {hole}, a par {par} of {len}.", "A: Birdie chance, this, if the drive behaves."]],
    [["L: Hole {hole}. Par {par}, {len}. Any advice, {a}?", "A: Hit it straight.", "L~ Thank you. Genuinely transformative."],
      ["L: Here we are at hole {hole}, par {par}, {len}.", "A: I love this hole. I've never played it, but I love it."],
      ["L: Hole {hole}, {len}, par {par}.", "A: A fresh start. The last hole never happened.", "L: I'll make a note. Actually, I won't."]],
    [["L: Hole {hole}, par {par}, {len}. Thoughts, {a}?", "A~ Several. None of them encouraging."],
      ["L: Hole {hole}. {len}, par {par}.", "A: Plenty of trouble on this one.", "L: Then we won't be short of things to talk about."],
      ["L: On to hole {hole}, par {par}.", "A: What's the over and under?", "L~ Over. Definitely over."]],
  ],

  // ---- in the air
  f_holing: [
    [["L! This is right at it!", "A! Be right!"], ["L! Look at this. Tracking the flag!", "A! Oh, that could go!"]],
    [["L! This is all over the flag!", "A! Sit! Sit down!"], ["L! Hang on, hang on!", "A! Get in the hole!"]],
    [["L: This is right at the flag. By accident, surely.", "A! Oh no. It might actually go."], ["L: That's covering the flag.", "A: Don't. I've got nothing prepared."]],
  ],
  f_water: [
    [["L: That's heading for the water.", "A! Oh, get up!"], ["L: This could be wet.", "A: That's a big miss."]],
    [["L: Oh dear. That one has packed a swimsuit.", "A: And goggles."], ["L: That's heading for the water.", "A! Swim, ball, swim!"]],
    [["L: Water. Naturally.", "A~ I'd have been disappointed with anything else."], ["L: Straight at the water.", "A: The one thing it's been aimed well at all day."]],
  ],

  // ---- as it stops
  r_fairway: [
    [["L: Fairway. {left} left.", "A: Ideal. Full view of the green from there."],
      ["L: In the fairway, {left} from the pin.", "A: What club from there, would you say?", "L: Depends on the wind. But it's the right spot."],
      ["L: Good position. {left} to go.", "A: Can't ask for more than that off the tee."]],
    [["L: Short grass! {left} left.", "A: I'd forgotten it came in this colour."],
      ["L: The fairway. {left} to go.", "A: We love to see it.", "L: We rarely do, so yes."],
      ["L: Fairway found, {left} out.", "A: Who are you, and what have you done with the usual player?", "L: Steady. One fairway isn't a trend."]],
    [["L: Fairway. {left} left.", "A~ Mark the calendar."],
      ["L: In the fairway, somehow. {left} to go.", "A: No more excuses from there.", "L: Oh, there'll be excuses."],
      ["L: That's the fairway.", "A: Is it, though? Check again.", "L: It is. I checked twice."]],
  ],
  r_bigdrive: [
    [["L: {total}, and in the fairway!", "A: That's a serious advantage. Just {left} left now."],
      ["L: A drive of {total}. Perfect position.", "A: That takes all the trouble out of the hole.", "L: Beautifully done."]],
    [["L: {total}! On the short grass!", "A: I felt that one from up here.", "L: You're in the booth.", "A: Exactly."],
      ["L: That went {total}. It'll want feeding.", "A: Somebody check the ball for damage."]],
    [["L: {total}, in the fairway.", "A~ Drive for show.", "L: And the rest, we'll see about."],
      ["L: A {total} drive. Savour it.", "A: Long is the easy bit. Now comes the hard part."]],
  ],
  r_rough: [
    [["L: That finishes in the rough, {left} away.", "A: The lie will decide this. It could be sitting down."],
      ["L: Missed the fairway. {left} from there.", "A: Not by much. Should still have a go at the green.", "L: If the lie's kind."],
      ["L: In the rough. {left} left.", "A: Tough to control the spin out of that."]],
    [["L: That's in the long stuff. {left} to go.", "A: Send a search party.", "L: And a sandwich."],
      ["L: In the rough. The ball is at least well hidden.", "A: It's shy. Give it a moment."],
      ["L: Rough, {left} out.", "A: It'll come out like a startled pheasant.", "L: I've never seen a startled pheasant.", "A~ You will."]],
    [["L: Rough. {left} left.", "A: The natural habitat."],
      ["L: In the rough again.", "A: It was a wide fairway.", "L~ Very wide."],
      ["L: Missed the fairway. {left} to go.", "A: I'd say unlucky.", "L: Would you?", "A~ No."]],
  ],
  r_sand: [
    [["L: That's in the bunker, {left} from the pin.", "A: Depends on the lie, but that's playable."],
      ["L: Bunkered. {left} left.", "A: Take plenty of sand and commit. That's the whole secret."]],
    [["L: On the beach, {left} from the pin.", "A: Bucket and spade, please."],
      ["L: In the sand.", "A: The bunker's been lonely all day.", "L: Not any more."]],
    [["L: Bunker. Of course.", "A: One to get out would be a result.", "L: Let's not be greedy."],
      ["L: Bunkered, {left} away.", "A: Might want to pack a lunch."]],
  ],
  r_water: [
    [["L: That's in the water. A penalty stroke.", "A: That's the one place it couldn't go.", "L: A costly one."],
      ["L: Wet. That'll cost a shot.", "A: Now it's all about limiting the damage."]],
    [["L: Splash. That's a penalty.", "A: It did skip once. Credit where it's due.", "L: It didn't skip, {a}.", "A~ In spirit, it did."],
      ["L: In the water. The fish are getting quite a collection.", "A: They're opening a shop."]],
    [["L: Splash. As predicted.", "A: I did predict it. Out loud. Twice."],
      ["L: In the water. One stroke penalty, plus the cost of the ball.", "A: Buy them in bulk.", "L: Wholesale, at this rate."]],
  ],
  r_oob: [
    [["L: Out of bounds. Stroke and distance.", "A: The most expensive miss in golf."],
      ["L: That's out, unfortunately.", "A: The swing got quick there. Deep breath and go again."]],
    [["L: That's out. That ball is somebody else's problem now.", "A: Somewhere, a window is nervous."],
      ["L: Out of bounds.", "A: It's in a better place now.", "L: A garden, probably."]],
    [["L: Out of bounds. Hitting three.", "A: Say it with me. Hitting three."],
      ["L: That's so far off line it's on another course.", "A: It might score better there."]],
  ],
  r_trees: [
    [["L: That caught the trees. {left} left.", "A: It could have gone anywhere off that. Not the worst result."],
      ["L: Into the trees, and it finishes {left} away.", "A: A bit of luck there, I'd say."]],
    [["L: Off the tree! {left} left.", "A: That tree's been there a hundred years, to be fair.", "L: It had right of way."],
      ["L: Timber!", "A: The trees giveth.", "L: And today they mostly taketh."]],
    [["L: Hit a tree. They're ninety percent air, apparently.", "A: Found the ten percent."],
      ["L: Off the woodwork. {left} left.", "A: Best contact of the day, that."]],
  ],
  r_green_close: [
    [["L: Oh, that's a fine shot! {left} from the hole.", "A: You can't play it much better than that. A real birdie chance."],
      ["L: Close! {left} left.", "A: Perfectly judged. That's the shot of the hole."]],
    [["L: Stiff! {left} from the hole.", "A: That's closer than my car is parked."],
      ["L: {left}! That's nearly a kick-in!", "A: Give it. Go on, give it.", "L: We can't give it, {a}.", "A~ Shame."]],
    [["L: {left} from the hole. Who are you?", "A: Still time to miss the putt."],
      ["L: That's close. {left}.", "A: A blind squirrel, a nut, and so on.", "L: Be nice.", "A~ No."]],
  ],
  r_green_ok: [
    [["L: On the green, {left} from the hole.", "A: Middle of the green is never wrong. Two putts and move on."],
      ["L: Safely aboard. {left} left.", "A: That's a makeable putt, too."],
      ["L: That finds the green. A putt of {left}.", "A: Good, sensible golf."]],
    [["L: On the dance floor, {left} out.", "A: Time to bust a move.", "L: Please don't."],
      ["L: Green in hand. {left} to the hole.", "A: Fairways and greens. The old boring way.", "L: Boring is beautiful."]],
    [["L: On the green, {left} away.", "A: Three putts from there, at a guess.", "L: Generous."],
      ["L: The green. {left} left.", "A: Low bar, cleared."]],
  ],
  r_green_far: [
    [["L: On the green, but a long way off. {left}.", "A: The first putt is all about pace from there."],
      ["L: It's on, with {left} still to go.", "A: Get it down in two and walk away happy."]],
    [["L: On the green, in a different postcode from the hole.", "A: That putt has a toll booth halfway."],
      ["L: That's on. {left} away, mind.", "A: Bring a map.", "L: And a compass."]],
    [["L: On the green, {left} from the hole.", "A: Three putts is the par from there."],
      ["L: {left} away. On the same green as the flag, at least.", "A: I'd chip it."]],
  ],
  r_green_good: [
    [["L: On the green from {before}. {left} from the hole.", "A: That's a very good shot. Plenty of players miss from there."],
      ["L: Well played. That's {left} away.", "A: From that distance, you'd take it every time."]],
    [["L: On the green from {before}!", "A: Act casual.", "L: They're not acting casual."],
      ["L: Now that's a golf shot. {left} left.", "A: I'd hang that one in the hallway."]],
    [["L: On the green, from {before}. {left} left.", "A: I had a whole speech ready for the miss.", "L: Keep it. You'll need it."],
      ["L: That's a good shot.", "A~ Say that again?", "L: I'd rather not."]],
  ],
  r_near: [
    [["L: Just off the green, {left} from the pin.", "A: From {before}, that's a good effort. A simple chip from there."],
      ["L: Up beside the green. {left} left.", "A: Well struck. That's a fine place to be."]],
    [["L: So nearly on. {left} left.", "A: The green should have been bigger.", "L: I'll pass that on."],
      ["L: Right beside the green, {left} to go.", "A: Close enough to smell it."]],
    [["L: Next to the green. {left} left.", "A: From {before}, I'll allow it."],
      ["L: Only just missed the green.", "A: I was ready to be much ruder than that.", "L~ There's still the chip."]],
  ],
  r_short: [
    [["L: That misses the green. {left} left.", "A: That leaves a tricky up and down."],
      ["L: Not on the green. {left} to the pin.", "A: A good chip still saves this."]],
    [["L: The green was that way. {left} left.", "A: Time for some wedge magic."],
      ["L: Missed the green.", "A: Up and down from there and all is forgiven.", "L: All of it?", "A~ Most of it."]],
    [["L: Missed the green. Big target, too.", "A: Enormous. You could land a plane on it."],
      ["L: No green. {left} to go.", "A: And now the chipping. Look away."]],
  ],
  r_chip_close: [
    [["L: Nicely played! {left} left.", "A: Great hands. That saves the hole."],
      ["L: A lovely touch. {left} from the hole.", "A: That's the short game doing its job."]],
    [["L: Oh, tidy! {left} left.", "A: Butter.", "L: Is that a technical term?", "A: It is now."],
      ["L: That's a lovely little shot.", "A: That's the shot you tell people about."]],
    [["L: A good chip. {left} left.", "A: Where has that been all day?"],
      ["L: Close. {left}.", "A~ Don't look so surprised."]],
  ],
  r_lag: [
    [["L: Lovely pace, from {before}.", "A: That's all you want from there. {left} to tidy up."],
      ["L: A fine lag putt. {left} left.", "A: That takes the three-putt away."]],
    [["L: From {before}, and it stops right there!", "A: Touch like a safe-cracker."],
      ["L: Parked it. {left} left.", "A: I'd need a taxi for a putt that long."]],
    [["L: Good pace. {left} left.", "A: There goes my three-putt joke.", "L: It'll keep."],
      ["L: From {before}, to there. Annoyingly good.", "A: Still has to knock it in."]],
  ],
  r_putt_close: [
    [["L: Just misses!", "A: Good pace. A fraction more break than it looked."], ["L: Oh, it slides by.", "A: Nothing wrong with that effort."]],
    [["L: Ooh! It looked at the hole and kept walking.", "A: The hole moved. I saw it."], ["L: Burned the edge!", "A: That was in, right up until it wasn't."]],
    [["L: Missed. {left} left.", "A: Now for the one coming back."], ["L: It never looked like going in.", "A: The hole's four and a quarter inches wide. Generous, really."]],
  ],
  r_putt_miss: [
    [["L: That misses, and leaves {left}.", "A: Not a gimme, that one coming back."], ["L: Not this time. {left} coming back.", "A: Misread the line, I think."]],
    [["L: That stayed up. {left} to go.", "A: It's admiring the hole from a distance."], ["L: No good.", "A: A little test of nerve now.", "L~ Mine or theirs?"]],
    [["L: Missed. {left} left, which is no formality.", "A: I wouldn't watch."], ["L: That leaves {left}.", "A: This could get expensive."]],
  ],

  // ---- holed
  h_ace: [
    [["L! It's in! A hole in one!", "A! Extraordinary! Absolutely extraordinary!", "L: You may never see that again."], ["L! In the hole! A hole in one!", "A! What a shot! What a moment!"]],
    [["L! It's in the hole! A hole in one!", "A! Drinks are on somebody!", "L: Not on me."], ["L! A hole in one! I don't believe it!", "A! I'm out of my seat!", "L: Sit down, {a}."]],
    [["L: A hole in one. I've seen everything now.", "A: Nobody is going to believe this.", "L: Least of all me."], ["L! In the hole! A hole in one!", "A~ I demand a recount."]],
  ],
  h_albatross: [
    [["L! An albatross! Three under on one hole!", "A! That's rarer than a hole in one!"], ["L! Albatross!", "A! Unbelievable golf!"]],
    [["L! An albatross!", "A! Somebody frame that scorecard!"], ["L! Albatross! Get in!", "A! I need a lie down."]],
    [["L: An albatross. From this player.", "A: I demand an inquiry."], ["L: Albatross. Check the scoring.", "A: Check it twice."]],
  ],
  h_eagle: [
    [["L! An eagle! Superb!", "A: Two perfect shots and a putt. That's how it's done."], ["L! That's an eagle!", "A! A huge swing on the card!"]],
    [["L! Eagle! Get in!", "A! I'm keeping that scorecard!"], ["L! An eagle has landed!", "A! I taught them everything they know!", "L: You did not.", "A~ Spiritually."]],
    [["L: An eagle. I'm told these happen.", "A: An administrative error, surely."], ["L: Eagle. Don't let it go to your head.", "A: Too late. Look at that face."]],
  ],
  h_birdie: [
    [["L: Birdie! Well played.", "A: Well earned. That was set up by the approach."], ["L: In for birdie!", "A: That's how to take a chance."], ["L: That's a birdie.", "A: A good hole, start to finish."]],
    [["L: Birdie! Lovely stuff!", "A: One under and insufferable about it."], ["L: A birdie! Circle it on the card!", "A: In pen.", "L: Permanent marker."]],
    [["L: A birdie. A rare and precious thing.", "A: It'll be given back shortly."], ["L: Birdie. Quick, take a picture.", "A: Already did. Nobody's going to believe it."]],
  ],
  h_par: [
    [["L: In for par.", "A: Nothing wrong with that. Keeps the round moving."], ["L: A solid par.", "A: You'll take those all day."], ["L: Par.", "A: Steady golf."]],
    [["L: Par. Nothing wrong with that.", "A: Pars are the vegetables of golf.", "L: Good for you, but nobody gets excited."], ["L: A tidy par.", "A: Boring. Lovely."], ["L: Par. Steady as she goes.", "A: And nobody got hurt."]],
    [["L: Par. Thrilling.", "A: I had to check the card twice."], ["L: Par. Against all the evidence.", "A: Dull, and for once I approve."]],
  ],
  h_par_good: [
    [["L: A par! Very well played.", "A: That's a really good score on this hole."], ["L: In for par.", "A: One to be proud of, that. Kept it simple."]],
    [["L: Par! That's going on the fridge.", "A: Next to the good magnets."], ["L: A par!", "A: Look like it happens all the time.", "L~ Too late. They're waving."]],
    [["L: Par, on this hole.", "A: I'll need to see some paperwork."], ["L: In for par.", "A: That's ruined my notes.", "L: You had a six written down.", "A~ In pen."]],
  ],
  h_ok: [
    [["L: In for {strokes}.", "A: That's a perfectly good score here. Nothing thrown away."], ["L: A {score}.", "A: No harm done. Play every hole like that and it's a good day."]],
    [["L: A {score}, and a respectable one.", "A: Nobody panicked. I'm proud of us."], ["L: In for {strokes}. We'll take that.", "A: We'll take it and skip to the next tee.", "L: You can skip."]],
    [["L: A {score}.", "A: I came here to be cruel, and look at this."], ["L: In for {strokes}. Acceptable.", "A: Fine. It was fine.", "L~ That's the nicest you've been all day."]],
  ],
  h_bogey: [
    [["L: A bogey. One dropped.", "A: It could easily have been a par. Plenty of holes to get it back."], ["L: In for bogey.", "A: One slip cost a shot there."]],
    [["L: Bogey. Could have been worse.", "A: A bogey is just a par with a story.", "L: A short story."], ["L: One over. Nobody saw that.", "A: I saw it.", "L~ Nobody important."]],
    [["L: Bogey. Business as usual.", "A: That felt inevitable from the tee."], ["L: A bogey. I had it down for more.", "A: So did I. We're both strangely disappointed."]],
  ],
  h_double: [
    [["L: A double bogey.", "A: One mistake became two. Put it behind you."], ["L: That's a double. A costly hole.", "A: That one got away quickly."]],
    [["L: Double bogey. Let's never speak of it.", "A: Speak of what?", "L: Exactly."], ["L: A double.", "A: Double the bogey, double the fun.", "L~ That's not how fun works."]],
    [["L: Double bogey. And it felt like more.", "A: It could have been worse. I don't see how, but it could."], ["L: A double.", "A: And that was one of the easier holes."]],
  ],
  h_worse: [
    [["L: That's a {strokes}. A hole to forget.", "A: Nothing went right there. Just get to the next tee."], ["L: In, finally, for {strokes}.", "A: It happens. Move on."]],
    [["L: {strokes}. We needed a bigger scorecard.", "A: Still counts as exercise."], ["L: In for {strokes}.", "A: Are we counting them all?", "L: Somebody has to."]],
    [["L: {strokes}. I stopped watching a while ago.", "A: The scorer has asked for a break."], ["L: A {strokes}.", "A: There's a perfectly good driving range.", "L~ Two of them, near here."]],
  ],
  h_chipin: [
    [["L! It's in! Holed from off the green!", "A! What a shot! That's pure feel!"], ["L! Holed it!", "A! Brilliant!"]],
    [["L! It's in! No putter required!", "A! Who needs putting?"], ["L! Holed it from off the green!", "A! Put that on the highlights reel!"]],
    [["L: Holed from off the green. Pure luck.", "A: It was going ten feet past, mind."], ["L! It's in!", "A~ I'll allow it."]],
  ],
  h_longputt: [
    [["L! Holed it, from {from}!", "A! What a putt! Read it perfectly!"], ["L! A long one drops, from {from}!", "A! Never in doubt!"]],
    [["L! From {from}, and in!", "A! Take a bow!"], ["L! It's in from {from}!", "A! Somebody give that putter a raise!"]],
    [["L: In from {from}. The hole got in the way.", "A: That was going off the green."], ["L: Holed from {from}.", "A: Enjoy it. That won't happen again."]],
  ],

  // ---- the round remembered: said instead, when it's happened before
  c_water: [
    [["L: In the water again. That's the {nth} today.", "A: The same miss, too. Something to work on after the round."], ["L: Wet again. The {nth} of the round.", "A: That water is costing a lot of shots today."]],
    [["L: Splash. That's the {nth} one in the water.", "A: The fish are naming them now."], ["L: Back in the water. The {nth} visit.", "A: The loyalty card's nearly full."]],
    [["L: Water, again. The {nth} today.", "A: I've started a tally on the back of my notes."], ["L: The {nth} ball in the water.", "A: At this point it's a feeding programme."]],
  ],
  c_sand: [
    [["L: The bunker again. That's the {nth} today.", "A: Plenty of bunker practice, at least."], ["L: In the sand, the {nth} time this round.", "A: The bunkers are finding everything today."]],
    [["L: Back on the beach. The {nth} trip.", "A: They'll go home with a tan."], ["L: Sand again. The {nth} bunker.", "A: At least the rake is getting a workout."]],
    [["L: The {nth} bunker of the day.", "A: They're collecting them."], ["L: Sand. The {nth} time.", "A~ It's not a sandbox. It's a lifestyle."]],
  ],
  c_oob: [
    [["L: Out of bounds again. The {nth} today.", "A: That's a lot of shots given away."], ["L: Out again. The {nth} time.", "A: Something to take to the range."]],
    [["L: Out of bounds, the {nth} time.", "A: The neighbours are building a collection."], ["L: Gone again. The {nth}.", "A: They might need a bigger bag."]],
    [["L: The {nth} ball out of bounds.", "A: Consistent. I'll give them that."], ["L: Out of bounds. Again. The {nth}.", "A: The white stakes aren't a target. Still."]],
  ],
  c_trees: [
    [["L: The trees again. That's the {nth} time.", "A: The trees are having a busy day."], ["L: Off the trees again.", "A: Hard to score when they keep getting in the way."]],
    [["L: Off a tree. The {nth} one today.", "A: We should start naming them."], ["L: Timber, again.", "A: Somebody's a nature lover."]],
    [["L: Trees, the {nth} time.", "A: They're not moving, to be fair."], ["L: Off another tree.", "A: A forest of mistakes."]],
  ],
  c_rough: [
    [["L: In the rough again. That's a few fairways missed now.", "A: The driver is costing them today."], ["L: Another missed fairway.", "A: Might be time to club down off the tee."]],
    [["L: The rough, again.", "A: They've moved in. Furniture and everything."], ["L: Long grass, again.", "A: The fairway sends its regards."]],
    [["L: Rough again.", "A: I'm not sure they know the fairway is allowed."], ["L: Another fairway missed.", "A: The fairways are safe today."]],
  ],
  c_birdie: [
    [["L: Another birdie! That's the {nth} of the round.", "A: Playing some lovely golf today."], ["L: Birdie again!", "A: This is turning into a very good round."]],
    [["L: Another birdie! The {nth} one!", "A: Birdies are like buses."], ["L: That's the {nth} birdie!", "A: Somebody call the aviary."]],
    [["L: Another birdie. The {nth}.", "A: I'm running out of sarcasm."], ["L: The {nth} birdie. Really.", "A: Who is keeping this scorecard?"]],
  ],
  c_bounce: [
    [["L: Birdie! That's the perfect response.", "A: Straight back after the last hole. Great character."], ["L: Birdie, and that wipes out the last hole.", "A: Bounce-back birdies are the best kind."]],
    [["L: Birdie! The last hole is forgotten!", "A: What last hole?"], ["L: Birdie! Revenge!", "A: Served cold, on a green."]],
    [["L: A birdie, after that last hole.", "A: Guilty conscience, I expect."], ["L: Birdie. Bounced back.", "A: Enjoy it. The pattern says bogey next."]],
  ],
  c_overs: [
    [["L: Another one over par. That's a few in a row now.", "A: Needs something to stop the slide."], ["L: Dropped another.", "A: A par would settle everything down."]],
    [["L: Over par again.", "A: We're on a streak.", "L~ The wrong kind."], ["L: Another one over.", "A: Pars are overrated anyway."]],
    [["L: Over par. Again.", "A: At least they're consistent."], ["L: Another one dropped.", "A: I'd stop counting, but it's my job."]],
  ],
  c_pars: [
    [["L: Another par. Very steady.", "A: This is how good rounds are built."], ["L: Par again.", "A: Nothing flashy. Very effective."]],
    [["L: Another par.", "A: The par machine rolls on."], ["L: Par. Again.", "A: Somebody wake me if anything happens.", "L: You're the commentator, {a}."]],
    [["L: Another par.", "A: Steady. Dull, but steady."], ["L: Par, again.", "A: I've got nothing. That's never happened."]],
  ],
};

// What a c_ key stands in for: said only where that would be (highlights), and as excited
export const RECALLS = {
  c_water: 'r_water', c_sand: 'r_sand', c_oob: 'r_oob', c_trees: 'r_trees', c_rough: 'r_rough',
  c_birdie: 'h_birdie', c_bounce: 'h_birdie', c_overs: 'h_bogey', c_pars: 'h_par',
};
