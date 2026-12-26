// What Arthur and Walt say (lib/recorded.js): the commentators' lines (lib/commentary.js, lib/commentary-talk.js)
// worded for voices recorded ahead of time, in the same keys and moods and with the same marks. Every sentence
// here was recorded as it's written: change a word and that line can't be said until it's recorded again.
// Whatever changes from shot to shot is a phrase of its own, joined on:
//   <hole> "Hole 7, par 3."   <len> "416 yards."   <total> "287 yards!"   <in> "In for 6."   <nth> "That's the third today."
//   <left> "164 yards to the pin." or, near, "9 feet left."   <dist> the same, bare: "164 yards."   <from> "From 35 feet!"
// Players aren't named: their names were never recorded.

export const RECORDED = {
LEAD: {
  i_hole: [
    [
      "<hole> <len>",
      "On to the next. <hole> <len>",
    ],
    [
      "<hole> <len> Plenty of ways to get it wrong.",
      "<hole> <len> All of it opportunity.",
      "Welcome to the next one. No refunds. <hole> <len>",
    ],
    [
      "<hole> <len> Par is more of a suggestion today.",
      "<hole> <len> This could take a while.",
      "<hole> <len> I wouldn't get attached to that par.",
    ],
  ],
  i_first: [
    [
      "Welcome along. <hole> <len>",
      "Good to have you with us. <hole> <len>",
    ],
    [
      "Welcome! <hole> <len> Everybody is level par, and it'll never be this good again.",
      "Here we go. <hole> <len> Optimism is at its peak.",
    ],
    [
      "Welcome. <hole> <len> Enjoy the scorecard while it's clean.",
      "Here we go. <hole> <len> Expectations are low and I suggest they stay there.",
    ],
  ],
  n_shot: [
    [
      "Next to play.",
      "A change of player.",
      "Now, the next player.",
      "Next up.",
    ],
    [
      "Next, please!",
      "Here comes the next one.",
      "Over to the next player.",
      "The floor is yours.",
    ],
    [
      "Next player. Lower your expectations.",
      "And here's the next one. Stand well back.",
      "Next to play, for better or worse.",
      "Oh good. Another one.",
    ],
  ],
  h_who: [
    [
      "That's one player in.",
      "That's that player finished on this hole.",
    ],
    [
      "And that one's in the hole.",
      "That player's done here.",
    ],
    [
      "Finally in.",
      "That player's done, mercifully.",
    ],
  ],
  f_good: [
    [
      "That looks good.",
      "Nicely struck.",
      "On a good line.",
      "That's a solid strike.",
    ],
    [
      "Oh, that's a proper golf shot.",
      "Look at that. Somebody has been practising.",
      "That one came out of the middle.",
    ],
    [
      "Well, well. An actual golf shot.",
      "I didn't see that coming. That's good.",
      "Even a stopped clock, as they say. That's a fine strike.",
    ],
  ],
  f_long: [
    [
      "That's a big one.",
      "Hit hard, and hit well.",
      "That's a long way up there.",
    ],
    [
      "That has gone into orbit.",
      "Somebody had their breakfast this morning.",
      "That ball is going to need a passport.",
    ],
    [
      "All that power. Shame about the rest of the game.",
      "Long. For once, in the right direction too.",
      "That's a big hit. Don't get used to it.",
    ],
  ],
  f_water: [
    [
      "That's heading for the water.",
      "This could be wet.",
      "That's in trouble. Water down there.",
    ],
    [
      "Oh dear. That one has packed a swimsuit.",
      "That's heading for the water, and it isn't slowing down.",
      "I hope that ball can swim.",
    ],
    [
      "Water. Naturally.",
      "That's going in the water, and nobody is surprised.",
      "Straight at the water. Remarkable accuracy, in its way.",
    ],
  ],
  f_oob: [
    [
      "That's well off line. It may be out of bounds.",
      "That's in real trouble.",
      "That's drifting a long way off line.",
    ],
    [
      "That's leaving the property.",
      "That one is off to see the neighbours.",
      "Oh, that's going somewhere golf isn't played.",
    ],
    [
      "That's gone. Reload.",
      "Out of bounds. Out of the county, possibly.",
      "That's so far off line it's on another course.",
    ],
  ],
  f_sand: [
    [
      "That could find the sand.",
      "That's heading for the bunker.",
      "Bunker in play here.",
    ],
    [
      "That's going to the beach.",
      "Bucket and spade time.",
      "That has the bunker in its sights.",
    ],
    [
      "Bunker. Of course.",
      "Heading for the sand, right where it was aimed, apparently.",
      "That's finding the bunker like it's paid to.",
    ],
  ],
  f_holing: [
    [
      "This is right at it.",
      "This looks very, very good.",
      "Tracking the flag all the way.",
    ],
    [
      "Hang on. This is all over the flag.",
      "This is covering the flag. Be the right club!",
      "Oh, this has a chance. This really has a chance.",
    ],
    [
      "This is at the flag. By accident, surely.",
      "That's all over the pin. I'm as shocked as you are.",
      "Right at it. Check for witnesses.",
    ],
  ],
  r_fairway: [
    [
      "Fairway. <left>",
      "That's in the fairway. <left>",
      "Good position. <dist>",
    ],
    [
      "Short grass! <left>",
      "The fairway. Remember this feeling. <left>",
      "Fairway found. <dist>",
    ],
    [
      "Fairway. Mark the calendar. <left>",
      "In the fairway, somehow. <left>",
      "That's the fairway. No excuses now. <left>",
    ],
  ],
  r_bigdrive: [
    [
      "In the fairway, and a long way down it. <total> <left>",
      "That's a proper drive. <total> <left>",
      "<total> Perfect position.",
    ],
    [
      "<total> In the fairway! <left>",
      "<total> And it's on the short grass. Show-off.",
      "<total> It'll want feeding. <left>",
    ],
    [
      "<total> In the fairway. Now comes the hard part: the next one.",
      "<total> Finally, something to tell people about. <left>",
      "<total> Savour it. <left>",
    ],
  ],
  r_rough: [
    [
      "That finishes in the rough. <dist>",
      "In the rough. <left>",
      "Missed the fairway. <left>",
    ],
    [
      "In the rough. The ball is well hidden, at least. <left>",
      "The rough. We'll need to find it first. <left>",
      "That's in the long stuff. <dist>",
    ],
    [
      "Rough. The natural habitat. <left>",
      "In the rough again. <left>",
      "That's in the rough. The fairway was the wide green bit. <dist>",
    ],
  ],
  r_sand: [
    [
      "That's in the bunker. <left>",
      "Bunkered. <left>",
      "In the sand. <dist>",
    ],
    [
      "On the beach. <left>",
      "In the bunker. Bring a rake. <left>",
      "Sand. <left>",
    ],
    [
      "Bunker. Might want to pack a lunch. <left>",
      "In the sand. This could take a few. <left>",
      "Bunkered. Lovely. <left>",
    ],
  ],
  r_water: [
    [
      "That's in the water. A penalty stroke.",
      "Wet. That'll cost a shot.",
      "In the hazard. One stroke penalty.",
    ],
    [
      "Splash. That's a penalty.",
      "And it is in the drink. One more on the card.",
      "In the water. The fish are getting quite a collection.",
    ],
    [
      "In the water. One stroke penalty, plus the cost of the ball.",
      "Splash. As predicted.",
      "Wet. Add one. I'd start buying those balls in bulk.",
    ],
  ],
  r_oob: [
    [
      "Out of bounds. Stroke and distance.",
      "That's out. A penalty, and playing again.",
      "Out of bounds, unfortunately.",
    ],
    [
      "Out of bounds. That one is somebody else's problem now.",
      "That's out. Stroke and distance, and a new ball.",
      "Gone. We won't see that one again.",
    ],
    [
      "Out of bounds. Stroke and distance, and a little dignity.",
      "That's out. Again from the same spot, ideally a different swing.",
      "O B. Hitting three, as they say.",
    ],
  ],
  r_trees: [
    [
      "That caught the trees. <dist>",
      "Into the trees. <left>",
      "A touch of timber there. <left>",
    ],
    [
      "Off the tree! <dist>",
      "The trees got a hand on that one. <left>",
      "Timber. <left>",
    ],
    [
      "Hit a tree. They're ninety percent air, apparently. <dist>",
      "Trees. They weren't moving, to be fair. <left>",
      "Off the woodwork. <left>",
    ],
  ],
  r_green_close: [
    [
      "On the green, and a real chance. <left>",
      "That's a fine shot. <left>",
      "Close. <dist>",
    ],
    [
      "Oh, that's lovely. <left>",
      "That's a kick-in. Nearly. <left>",
      "Stiff. <left>",
    ],
    [
      "<left> Who are you, and what have you done with our player?",
      "That's close. <dist> Now don't miss the putt.",
      "<left> Even this putt should be safe. Should.",
    ],
  ],
  r_green_ok: [
    [
      "On the green. <dist>",
      "Safely aboard. <left>",
      "That finds the green, and it's a putt from there. <left>",
    ],
    [
      "On the dance floor. <left>",
      "Green in hand. <dist>",
      "A putter from there. That'll do nicely. <left>",
    ],
    [
      "On the green. Three putts from there, at a guess. <left>",
      "It's on. Technically a birdie chance. Technically. <left>",
      "The green. Low bar, cleared. <left>",
    ],
  ],
  r_green_far: [
    [
      "On the green, but a long way off. <dist>",
      "It's on. <left>",
      "A long putt to come. <left>",
    ],
    [
      "On the green, in a different postcode from the hole. <dist>",
      "On the putting surface. Bring a map. <left>",
      "That's on, in the loosest sense. <left>",
    ],
    [
      "On the green. A three-putt waiting to happen. <left>",
      "On the same green as the flag, at least. <left>",
      "It's on. Don't count on two putts. <left>",
    ],
  ],
  r_green_good: [
    [
      "On the green from all the way back there. That's a very good shot. <left>",
      "Well played. That was no easy distance. <left>",
      "That's a quality strike, from a long way out. <left>",
    ],
    [
      "On the green from back there! I'd frame that one. <left>",
      "Onto the dance floor from way out there. Very welcome. <left>",
      "Now that's a golf shot. Putter in hand. <left>",
    ],
    [
      "On the green from back there. I had a joke ready for a miss. <left>",
      "That's genuinely good. I feel unwell. <left>",
      "On the green, from all that way. Somebody check the ball. <left>",
    ],
  ],
  r_near: [
    [
      "Just off the green. From back there, that's a good effort. <left>",
      "Not far away at all, and a simple chip. <left>",
      "That's well struck, and it's up beside the green. <left>",
    ],
    [
      "So nearly on. From back there, we'll take that. <left>",
      "Knocking on the green's front door. <left>",
      "Parked right beside the green. <dist>",
    ],
    [
      "Next to the green. From back there, I'll allow it. <left>",
      "Close to the green. Closer than I had it. <left>",
      "Only just missed. I'm almost disappointed. <left>",
    ],
  ],
  r_short: [
    [
      "That misses the green. <dist>",
      "Not on the green. <left>",
      "It comes up short of the target. <left>",
    ],
    [
      "Missed the green. A chance to be a hero, though. <left>",
      "Not quite. <dist>",
      "The green was that way. <left>",
    ],
    [
      "Missed the green. Big target, too. <left>",
      "No green. <dist>",
      "That isn't on the green. The chipping awaits. <left>",
    ],
  ],
  r_chip_close: [
    [
      "Nicely played. <left>",
      "A good touch. <left>",
      "That's close. <dist>",
    ],
    [
      "Oh, tidy. <left>",
      "That's a lovely little shot. <left>",
      "Soft hands. <dist>",
    ],
    [
      "A good chip. Where has that been all day? <left>",
      "Close. <dist> It still has to go in.",
      "Somebody's had lessons. <left>",
    ],
  ],
  r_chip_poor: [
    [
      "Not the best. <left>",
      "That leaves work to do. <dist>",
      "Not a lot gained there. <left>",
    ],
    [
      "Well, that wasn't the plan. <left>",
      "That had other ideas. <left>",
      "More to do. <dist>",
    ],
    [
      "Oh no. That's barely a chip. <left>",
      "That was a chip in name only. <left>",
      "It was closer before, nearly. <left>",
    ],
  ],
  r_lag: [
    [
      "Lovely pace, from a long way back. <left>",
      "A fine lag putt. <left>",
      "That's beautifully judged, over all that ground. <left>",
    ],
    [
      "All that way, and it stops right there. <dist>",
      "Parked it, from the far side of the green. <left>",
      "That putt went through two time zones and still behaved. <left>",
    ],
    [
      "All that way, to there. Annoyingly good. <left>",
      "Good pace. I'd prepared for a three-putt. <left>",
      "A sensible putt. Who knew. <dist>",
    ],
  ],
  r_putt_close: [
    [
      "Just misses. A tap-in left.",
      "So close. <left>",
      "It slides by. <left>",
    ],
    [
      "It looked at the hole and kept walking. <left>",
      "Burned the edge. <dist>",
      "Robbed. <left>",
    ],
    [
      "Missed. Don't miss the next one too. <left>",
      "It never looked like going in. <left>",
      "No. And I wouldn't call what's left a gimme. <left>",
    ],
  ],
  r_putt_miss: [
    [
      "That misses, and there's one to come back. <left>",
      "Not this time. <dist>",
      "It stays out. <left>",
    ],
    [
      "No good. A little test to come. <left>",
      "That stayed up. <left>",
      "Not today. <dist>",
    ],
    [
      "Missed. The next one's no formality either. <left>",
      "No. And still some work to do. <left>",
      "This could get expensive. <left>",
    ],
  ],
  r_putt_poor: [
    [
      "That's a poor one. <left>",
      "A long way off. <left>",
      "That leaves a lot to do. <dist>",
    ],
    [
      "Oh. That's barely closer. <left>",
      "That one had no idea where the hole was. <dist>",
      "Still a way to go. We may be here a while. <left>",
    ],
    [
      "Dreadful. <left>",
      "Was the hole the target? <left>",
      "A putt in the loosest sense. <left>",
    ],
  ],
  h_ace: [
    [
      "It is in! A hole in one!",
      "A hole in one! Extraordinary.",
    ],
    [
      "It is in the hole! A hole in one! Drinks are on somebody!",
      "A hole in one! I don't believe it!",
    ],
    [
      "A hole in one. I've seen everything now.",
      "In the hole. A hole in one. Nobody is going to believe this, least of all me.",
    ],
  ],
  h_albatross: [
    [
      "An albatross! Three under par on one hole.",
      "That's an albatross. You may never see another.",
    ],
    [
      "An albatross! That's rarer than a hole in one!",
      "Albatross! Somebody frame that scorecard!",
    ],
    [
      "An albatross. From this player. Check the scoring.",
      "Albatross. I demand an inquiry.",
    ],
  ],
  h_eagle: [
    [
      "An eagle! Superb.",
      "That's an eagle. Two under par for the hole.",
      "Eagle. Wonderful golf.",
    ],
    [
      "Eagle! Get in!",
      "An eagle has landed!",
      "That's an eagle, and it's worth the celebration.",
    ],
    [
      "An eagle. I'm told these happen.",
      "Eagle. Don't let it go to your head.",
      "An eagle. Even I've nothing to say. Almost.",
    ],
  ],
  h_birdie: [
    [
      "A birdie.",
      "That's a birdie. Well played.",
      "In for birdie.",
    ],
    [
      "Birdie! Lovely stuff.",
      "That's a birdie, and a spring in the step.",
      "A birdie. Circle it on the card.",
    ],
    [
      "A birdie. A rare and precious thing.",
      "Birdie. Quick, take a picture.",
      "That's a birdie. Par must be feeling left out.",
    ],
  ],
  h_par: [
    [
      "In for par.",
      "A par.",
      "That's a solid par.",
    ],
    [
      "Par. Nothing wrong with that.",
      "A tidy par.",
      "Par. Steady as she goes.",
    ],
    [
      "Par. Thrilling.",
      "A par. We'll take it and say nothing.",
      "Par. Against all the evidence.",
    ],
  ],
  h_par_good: [
    [
      "A par! That's a really good score on this hole.",
      "In for par, and that's very well played.",
      "Par. One to be proud of.",
    ],
    [
      "Par! That's going on the fridge.",
      "A par! Try to look like it happens all the time.",
      "In for par! Strut to the next tee.",
    ],
    [
      "Par. I'll need to see some paperwork.",
      "A par, on this hole. I have no notes, and I hate that.",
      "In for par. My script had a six in it.",
    ],
  ],
  h_ok: [
    [
      "<in> A perfectly good score here.",
      "A {score}, and no harm done at all.",
      "<in> A solid hole.",
    ],
    [
      "A {score}, and a very respectable one.",
      "<in> We'll take that and skip away.",
      "<in> Not bad at all. Quietly pleased with that.",
    ],
    [
      "A {score}. By the standards of this round, a triumph.",
      "<in> Acceptable. I said it.",
      "<in> I've nothing to complain about, which is annoying.",
    ],
  ],
  h_bogey: [
    [
      "A bogey.",
      "That's a bogey. One dropped.",
      "In for bogey.",
    ],
    [
      "Bogey. Could have been worse.",
      "A bogey. We move on, quickly.",
      "One over. Nobody saw that.",
    ],
    [
      "Bogey. Business as usual.",
      "A bogey. I had it down for more.",
      "One over. The streak continues.",
    ],
  ],
  h_double: [
    [
      "A double bogey.",
      "That's a double. A costly hole.",
      "In for a double bogey.",
    ],
    [
      "Double bogey. Let's never speak of it.",
      "A double. The next hole can't come soon enough.",
      "Two over. It happens to the best, and also to us.",
    ],
    [
      "Double bogey. And it felt like more.",
      "A double. I ran out of fingers.",
      "Two over. On to the next disaster.",
    ],
  ],
  h_worse: [
    [
      "In, finally. <in>",
      "<in> A hole to forget.",
      "<in>",
    ],
    [
      "<in> We needed a bigger scorecard.",
      "<in> Still counts as exercise.",
      "<in> The hole has won this one.",
    ],
    [
      "<in> I stopped watching a while ago.",
      "<in> There are cricket scores lower than that.",
      "<in> Have you considered tennis?",
    ],
  ],
  h_chipin: [
    [
      "Holed from off the green!",
      "It is in! Holed it!",
    ],
    [
      "It is in from off the green! No putter required!",
      "Holed it! Who needs putting?",
    ],
    [
      "Holed from off the green. Pure luck, and I'll hear nothing else.",
      "In the hole. It was going ten feet past, mind.",
    ],
  ],
  g_great: [
    [
      "That is a superb shot.",
      "Right on the money.",
      "You will not hit it better than that.",
      "That is the shot of the game so far.",
    ],
    [
      "Oh, yes! That is the one!",
      "Get in! That is a beauty.",
      "Somebody call the papers.",
      "That is filthy. In a good way.",
    ],
    [
      "Well, that was unexpected.",
      "A good one. I shall need a moment.",
      "Even the range is surprised.",
      "That was good. Suspiciously good.",
    ],
  ],
  g_ok: [
    [
      "That scores.",
      "On the board.",
      "A useful one.",
      "That will count.",
    ],
    [
      "That will do nicely.",
      "Points are points.",
      "Not pretty, but it is on the board.",
      "We will take that.",
    ],
    [
      "It counts. Barely.",
      "Something, at least.",
      "The bare minimum, achieved.",
      "On the board, somehow.",
    ],
  ],
  g_bad: [
    [
      "Nothing for that one.",
      "That does not count.",
      "No score there.",
      "That one gets away.",
    ],
    [
      "Nope. Nothing doing.",
      "That one is best forgotten.",
      "A swing and a miss, more or less.",
      "The target was over there.",
    ],
    [
      "Nothing. As expected.",
      "No score. What a surprise.",
      "That was aimed at something, presumably.",
      "A wasted ball.",
    ],
  ],
  g_over: [
    [
      "And that is the game.",
      "That is the end of that one.",
      "Game over. A decent effort.",
    ],
    [
      "And that is your lot. Good game.",
      "That is the game. Nobody was hurt.",
      "All done. Same again?",
    ],
    [
      "That is the game, thankfully.",
      "It is over. We can all go home.",
      "Game over. The targets are relieved.",
    ],
  ],
  g_best: [
    [
      "And that is a new best.",
      "A new best score. Well played.",
    ],
    [
      "A new best! Frame it!",
      "New best! The crowd, such as it is, goes wild.",
    ],
    [
      "A new best. The bar was low, mind.",
      "A new best. Do not let it change you.",
    ],
  ],
  h_longputt: [
    [
      "Holed it! <from>",
      "A long one drops! <from>",
    ],
    [
      "<from> And in! Never in doubt!",
      "It's in! <from> Take a bow!",
    ],
    [
      "It's in. The hole got in the way. <from>",
      "It's in. That was going off the green. <from>",
    ],
  ],
},
ANALYST: {
  i_hole: [
    [
      "I'd have the driver out before you'd finished saying that.",
      "Trust it and let it go. That's all there is to a tee shot.",
      "There's a birdie here for somebody brave.",
    ],
    [
      "My advice: hit it well. You're welcome.",
      "The fairway is the green bit in the middle.",
      "I've played this hole in my head and made birdie.",
    ],
    [
      "I've seen the scorecard. Expectations are being managed.",
      "There's trouble here, and it'll be found.",
      "The course record is safe.",
    ],
  ],
  r_fairway: [
    [
      "Now go at it. That's what fairways are for.",
      "I always felt ten feet tall walking up to a ball like that.",
      "Lovely. No excuses, no fear, off you go.",
    ],
    [
      "The hard part is done. Allegedly.",
      "From there, anything is possible. Anything.",
      "The fairway. We love to see it.",
    ],
    [
      "Now watch the next one undo it.",
      "No more excuses from there.",
      "A waste of a good lie, I suspect.",
    ],
  ],
  r_bigdrive: [
    [
      "That takes the trouble out of play.",
      "That's a serious advantage.",
      "Just a short one left after that.",
    ],
    [
      "I felt that one from here.",
      "That ball has a family.",
      "Somebody check the ball for damage.",
    ],
    [
      "Drive for show, as they say.",
      "Long is the easy bit.",
      "A short shot left to make a mess of.",
    ],
  ],
  r_rough: [
    [
      "I'd still have a go from there. I always did.",
      "Hold on tight and commit. It'll twist on you.",
      "I never minded the rough. It minded me.",
    ],
    [
      "It'll come out like a startled pheasant.",
      "Bring a strong wrist.",
      "The rough giveth nothing.",
    ],
    [
      "It was a wide fairway.",
      "The ball is happier there, I think. Used to it.",
      "I'd say unlucky, but no.",
    ],
  ],
  r_sand: [
    [
      "Hit the sand, not the ball, and don't be shy about it.",
      "I don't mind that at all. I liked a bunker.",
      "Plenty of sand, big finish. It's only scary if you stop.",
    ],
    [
      "Just open the face and pray.",
      "The bunker has been lonely.",
      "At least the view is nice from down there.",
    ],
    [
      "One to get out would be a result.",
      "I'd take a drop, and I'm not allowed to.",
      "A decent player gets that close. So.",
    ],
  ],
  r_water: [
    [
      "That one hurts. It was the wrong miss.",
      "A drop, and it's all about limiting the damage now.",
      "That's the one place not to go.",
    ],
    [
      "It did skip once. Credit where it's due.",
      "The water was only there the whole time.",
      "A moment of silence for the ball.",
    ],
    [
      "That's the fourth or fifth. I've stopped counting.",
      "It was never in doubt.",
      "The divers will be pleased.",
    ],
  ],
  r_oob: [
    [
      "Nothing to do but hit it again.",
      "That's the most expensive miss in golf.",
      "The swing got quick there.",
    ],
    [
      "It is in a better place now.",
      "A provisional might be wise. And another after that.",
      "The white stakes are not a target.",
    ],
    [
      "Three off the tee. Say it with me.",
      "I'd aim at the trouble. It seems to work in reverse.",
      "Somewhere a window is nervous.",
    ],
  ],
  r_trees: [
    [
      "A fortunate bounce, perhaps.",
      "It could have gone anywhere off that.",
      "The trees giveth and the trees taketh away.",
    ],
    [
      "That tree has been standing there for a hundred years, to be fair.",
      "A member's bounce.",
      "Woodpecker of a shot.",
    ],
    [
      "Big tree, small ball. Still found it.",
      "The tree didn't even flinch.",
      "That's the best contact of the day.",
    ],
  ],
  r_green_close: [
    [
      "Perfectly judged. That's the shot of the hole.",
      "You can't play it much better than that.",
      "That's a real birdie chance now.",
    ],
    [
      "I could hole that from here. I won't be asked to.",
      "That's closer than my car is parked.",
      "Give it. Go on, give it.",
    ],
    [
      "Still time to miss it.",
      "A blind squirrel, a nut, and so on.",
      "I'm told the putt still counts as a stroke.",
    ],
  ],
  r_green_ok: [
    [
      "That's a putt you can hole. So hole it.",
      "I'd have gone closer to the flag, but I'd have paid for it.",
      "Never leave it short from there. Give it a chance.",
    ],
    [
      "Fairways and greens, the old boring way.",
      "The flat stick comes out.",
      "A putt with a chance. A small one.",
    ],
    [
      "Two putts would be an achievement.",
      "On the green and nowhere near. Classic.",
      "I'm already dreading the putt.",
    ],
  ],
  r_green_far: [
    [
      "Feel that one in your feet. It's all pace.",
      "I holed one that long once. I still talk about it.",
      "Give it a proper hit. They're always short from there.",
    ],
    [
      "That putt has a toll booth halfway.",
      "Bring a sandwich for the walk.",
      "It's a putt in the same sense that a marathon is a jog.",
    ],
    [
      "Three putts is the par from there.",
      "I'd chip it.",
      "On the green. Just.",
    ],
  ],
  r_green_good: [
    [
      "Plenty of players miss that green from there.",
      "That's an excellent result from that distance.",
      "Two putts from there and it's a very good hole.",
    ],
    [
      "Do that every time and they'll ask for your autograph.",
      "I'd have been happy with the same postcode.",
      "Quick, on to the putt, before it wears off.",
    ],
    [
      "Even I can't fault it. I tried.",
      "Now for the three putts.",
      "One good swing. We'll see about the next.",
    ],
  ],
  r_near: [
    [
      "That's a good place to be from that far out.",
      "A chip and a putt from there. Nicely done.",
      "Good contact. That's all you can ask from there.",
    ],
    [
      "Close enough to smell the green.",
      "The green should have been bigger. I'll write to them.",
      "A chip away from looking very clever.",
    ],
    [
      "Not on the green, but it did try.",
      "I was ready to be much ruder than that.",
      "Now watch the chip go back past us.",
    ],
  ],
  r_short: [
    [
      "This is the bit I loved. Hands and nerve.",
      "I'd be trying to chip it in. I know. I know.",
      "A good chip and nobody remembers that.",
    ],
    [
      "The short game gets a run-out.",
      "Time for some wedge magic.",
      "Up and down from there and all is forgiven.",
    ],
    [
      "Up and down? I wouldn't bet on up.",
      "The green is enormous. Enormous.",
      "And now the chipping. Look away.",
    ],
  ],
  r_chip_close: [
    [
      "Great hands. That saves the hole.",
      "That's the short game doing its job.",
      "Beautifully judged.",
    ],
    [
      "That's the shot you tell people about.",
      "Tour quality. Which tour, I won't say.",
      "Butter.",
    ],
    [
      "Where was that on the last hole?",
      "Don't look so surprised.",
      "One good chip does not make a summer.",
    ],
  ],
  r_lag: [
    [
      "That's all you want from that distance.",
      "Pace is everything on those, and that was spot on.",
      "That takes the three-putt away.",
    ],
    [
      "Touch like a safe-cracker.",
      "I need a taxi for putts that long.",
      "Soft as you like.",
    ],
    [
      "There goes my three-putt joke.",
      "Still has to knock it in.",
      "I suppose that counts as touch.",
    ],
  ],
  r_putt_close: [
    [
      "Good pace, just the wrong line.",
      "It had the speed. A fraction more break than it looked.",
      "Nothing wrong with that effort.",
    ],
    [
      "The hole moved. I saw it.",
      "That was in, right up until it was not.",
      "A lip-reader of a putt.",
    ],
    [
      "The hole is four and a quarter inches wide. Generous, really.",
      "It was never on line.",
      "Now for the one coming back.",
    ],
  ],
  r_putt_poor: [
    [
      "That got away. The pace was all wrong.",
      "A lot of work left after that.",
      "Hard to read that one, clearly.",
    ],
    [
      "Were the eyes open?",
      "It's a putter, not a driver.",
      "I think that was hit with the wrong end.",
    ],
    [
      "I've seen better putting at the windmill hole.",
      "Three putts is now the ambitious outcome.",
      "That isn't a read. That's a guess.",
    ],
  ],
  g_great: [
    [
      "That is as good as it gets.",
      "Perfect distance, perfect line.",
      "That is tournament quality.",
    ],
    [
      "I am keeping that one.",
      "Do that again. Go on.",
      "That deserves a lap of honour.",
    ],
    [
      "Do it twice and I will be impressed.",
      "A fluke, until proven otherwise.",
      "Luck is a skill too, I suppose.",
    ],
  ],
  g_bad: [
    [
      "Reset and go again.",
      "The next one matters more.",
      "A little quick from the top there.",
    ],
    [
      "We do not talk about that one.",
      "That ball had its own plans.",
      "A practice swing with a ball in the way.",
    ],
    [
      "There are more balls. Sadly.",
      "I have seen enough.",
      "The range is very wide, and yet.",
    ],
  ],
  g_best: [
    [
      "That is real progress.",
      "The practice is paying off.",
      "A score to be proud of.",
    ],
    [
      "Personal best! Drinks all round!",
      "Peaked. It is all downhill now.",
      "Write the date down.",
    ],
    [
      "A personal best, and still nothing to brag about.",
      "Enjoy it. It will not last.",
      "Improving from a low base is still improving.",
    ],
  ],
  h_eagle: [
    [
      "Two perfect shots and a putt. That's how it's done.",
      "That's a huge swing on the card.",
      "Golf of the very highest order.",
    ],
    [
      "I'm keeping that scorecard.",
      "It's all downhill from here, enjoy it.",
      "I taught them everything they know.",
    ],
    [
      "An administrative error, surely.",
      "Enjoy it. The next hole is coming.",
      "I'll need to see that again. Several times.",
    ],
  ],
  h_birdie: [
    [
      "Well earned. That was set up by the approach.",
      "That's how to take a chance.",
      "A good hole, start to finish.",
    ],
    [
      "One under and insufferable about it.",
      "Birdies are like buses.",
      "Write it down before anyone objects.",
    ],
    [
      "The first of... well, the first.",
      "It'll be given back shortly.",
      "Don't get comfortable.",
    ],
  ],
  h_par: [
    [
      "I always wanted one better. Every hole.",
      "I'll grant you, they add up.",
      "You're smiling. You love a par.",
    ],
    [
      "Pars are the vegetables of golf.",
      "Boring. Lovely.",
      "A par, and nobody got hurt.",
    ],
    [
      "A par. I had to check the card twice.",
      "Dull, and for once I approve.",
      "We'll take it and run.",
    ],
  ],
  h_par_good: [
    [
      "Holes like that make a good round.",
      "That's one gained on what most would make there.",
      "Kept it simple and got the reward.",
    ],
    [
      "Somebody has been practising in secret.",
      "I'd stop there and go home a champion.",
      "Tell everyone. Tell strangers.",
    ],
    [
      "It can't last.",
      "I'll be asking for a review.",
      "Well. That's ruined my notes.",
    ],
  ],
  h_ok: [
    [
      "Nothing thrown away there. On you go.",
      "That's a good score on this hole. I mean that.",
      "Chin up. There's a birdie out there somewhere.",
    ],
    [
      "Nobody panicked. I'm proud of us.",
      "That's how you build a perfectly pleasant round.",
      "No drama. I almost miss it.",
    ],
    [
      "I came here to be cruel, and look at this.",
      "Fine. It was fine.",
      "I'll save my material for the next one.",
    ],
  ],
  h_bogey: [
    [
      "One slip cost a shot there.",
      "It could easily have been a par.",
      "Plenty of holes to get that back.",
    ],
    [
      "A bogey is just a par with a story.",
      "One over, but done with style.",
      "We have all been there. Often.",
    ],
    [
      "A bogey is the good outcome these days.",
      "That felt inevitable from the tee.",
      "Par was never in the conversation.",
    ],
  ],
  h_double: [
    [
      "That got away quickly.",
      "One mistake became two.",
      "Put it behind you and go again.",
    ],
    [
      "Double the bogey, double the fun.",
      "The hole fought back.",
      "I blame the ball.",
    ],
    [
      "And that was one of the easier holes.",
      "It could have been worse. I don't see how, but it could.",
      "The handicap is earning its keep.",
    ],
  ],
  h_worse: [
    [
      "A hole to write off. It happens.",
      "Nothing went right there.",
      "Just get to the next tee.",
    ],
    [
      "We don't need to count them all, do we?",
      "At that point you're just visiting the hole.",
      "Still under double figures. Is it?",
    ],
    [
      "I've run out of fingers.",
      "The scorer has asked for a break.",
      "There's a perfectly good driving range.",
    ],
  ],
},
TALK: {
  i_first: [
    [
      ["L: Welcome along. Alongside me, as ever, is Walt. <hole> <len>", "A: Good to be here. I do love a first tee. Nobody's made a mistake yet."],
      [">attack", "L: Good to have you with us. <hole> <len> A steady start would do nicely.", "A! Steady? No, no. Attack it. Set the tone.", "L: And there we have the two schools of thought."],
      [">feeling", "L: Welcome to the first tee. <hole> <len>", "A: I've got a good feeling about today.", "L: You always say that.", "A: And I always mean it."],
    ],
    [
      [">sandwich", "L: Welcome! With me as always, Walt, and a very large sandwich. <hole> <len>", "A: It's a long round.", "L~ We're on the first tee.", "A: It's a long sandwich."],
      [">feeling", "L: Here we go. <hole> <len> Everybody's level par.", "A: I've got a good feeling about today.", "L: Based on what?", "A~ It's more of a tingle."],
      [">sandwich", "L: Good to have you with us. <hole> <len>", "A: I've brought a sandwich, a hat, and no notes at all.", "L: I have notes.", "A: See? That's why we work."],
    ],
    [
      [">envelope", "L: Welcome. <hole> <len> Any predictions?", "A: I've written the final score down and sealed it in an envelope.", "L: Optimistic?", "A~ It's quite a big number."],
      [">hope", "L: Here we go. <hole> <len> A clean scorecard.", "A: I've decided to believe in them today.", "L: That'll hurt.", "A: It always does."],
      [">envelope", "L: Welcome along. <hole> <len>", "A: My prediction's in this envelope. I'm not telling you what it says.", "L: I can see it through the paper.", "A: Then you know."],
    ],
  ],
  i_hole: [
    [
      ["L: <hole> <len> What are you looking for off the tee here, Walt?", "A: Be bold. Pick a line, trust it, and don't look at the trouble.", "L: I'd just find the fairway.", "A: Well, that too."],
      ["L: On to the next. <hole> <len> This one rewards patience.", "A! It rewards nerve.", "L: Patience, and then nerve."],
      ["L: <hole> <len>", "A: I used to love a hole like this.", "L: Did it love you back?", "A~ Not every week."],
      ["L: <hole> <len>", "A: There's a birdie here for somebody who wants it.", "L: And a big number for somebody who wants it too much."],
    ],
    [
      ["L: <hole> <len> Any advice, Walt?", "A: Hit it straight.", "L~ Thank you. Genuinely transformative.", "A: I charge for the long version."],
      ["L: Here we are. <hole> <len>", "A: Oh, I love this hole!", "L: You've never played it.", "A: You can love from a distance."],
      ["L: <hole> <len>", "A: Fresh start. The last hole never happened.", "L: I've got it written down here.", "A! Then lose the pencil!"],
      [">pheasant", "L: On to the next. <hole> <len>", "A: I once saw a pheasant on a hole like this.", "L: Is that the whole story?", "A~ It was a very good pheasant."],
    ],
    [
      ["L: <hole> <len> Thoughts, Walt?", "A~ Several. None of them encouraging."],
      ["L: <hole> <len>", "A: There's a sensible way to play this.", "L: Will we see it?", "A~ No."],
      ["L: On to the next. <hole> <len>", "A: Maybe this is the one.", "L: You said that at the last one.", "A: And I was hurt."],
      ["L: <hole> <len>", "A: I can't look.", "L: They haven't teed off yet.", "A: I'm getting ahead of it."],
    ],
  ],
  f_holing: [
    [
      ["L! This is right at it!", "A! Oh, be good! Be good!"],
      ["L! Look at this. Tracking the flag!", "A! Go on! Go on!"],
      ["L! That's never left the pin!", "A! Oh, this could go!"],
    ],
    [
      ["L! This is all over the flag!", "A! Sit! Sit! Oh, please sit!"],
      ["L! Hang on, hang on!", "A! Get in the hole!"],
      ["L! This is right on it!", "A! I'm standing up! I'm standing up!"],
    ],
    [
      ["L: This is right at the flag. By accident, surely.", "A! Oh no. It might actually go."],
      ["L: That's covering the flag.", "A! Don't. I've got nothing prepared."],
      ["L: That's on line. I'm as surprised as you are.", "A! No. No, no, no. Go on, then!"],
    ],
  ],
  f_water: [
    [
      ["L: That's heading for the water.", "A! Oh, get up! Get up!"],
      ["L: This could be wet.", "A! Carry. Please carry."],
      ["L: There's water down there.", "A! Oh no. Come on, go!"],
    ],
    [
      ["L: Oh dear. That one has packed a swimsuit.", "A! Swim, ball, swim!"],
      ["L: That's heading for the water.", "A! Skip! Skip like a stone!"],
      ["L: Water ahead.", "A! No, no, no, no!"],
    ],
    [
      ["L: Water. Naturally.", "A! Every time. Every single time."],
      ["L: Straight at the water.", "A: Beautifully aimed, if you think about it."],
      ["L: That's going swimming.", "A! And I'd just started to believe!"],
    ],
  ],
  f_oob: [
    [
      ["L: That's a long way off line.", "A! Oh, come back! Come back!"],
      ["L: That's in real trouble.", "A! Kick left. Kick right. Kick anywhere."],
    ],
    [
      ["L: That's leaving the property.", "A! Fore! Fore, everybody!"],
      ["L: That one is off to see the neighbours.", "A! Somebody ring ahead!"],
    ],
    [
      ["L: That's gone.", "A! I heard a window. Did you hear a window?"],
      ["L: That's a long way off line.", "A: Which line, though? Whose?"],
    ],
  ],
  r_fairway: [
    [
      ["L: Fairway. <left>", "A: Now that's a number I'd go after.", "L: Of course you would."],
      ["L: In the fairway. <dist>", "A: Lovely. Straight at the flag from there.", "L: Middle of the green would do.", "A: For you, maybe."],
      ["L: Good position. <dist>", "A: You can hear when it's a good one. That sounded right."],
      ["L: Finds the short grass. <left>", "A+ Lovely.", "A: Nothing to be scared of from there."],
    ],
    [
      ["L: Short grass! <left>", "A! There it is! I knew it!", "L: You had your eyes shut.", "A~ I heard it land."],
      ["L: The fairway. <left>", "A: That's exactly how I'd have played it.", "L: I've seen how you'd have played it.", "A: Low blow."],
      ["L: Fairway found. <dist>", "A: I taught them that.", "L: You've never met.", "A~ It's a very hands-off method."],
      ["<sandwich", "L: That's in the fairway. <left>", "A: Good. I can eat in peace.", "L: You're still on that sandwich?", "A: I'm pacing myself."],
    ],
    [
      ["L: Fairway. <left>", "A: Don't. Don't get my hopes up."],
      ["L: In the fairway, somehow. <left>", "A: No more excuses from there.", "L: Oh, there'll be excuses."],
      ["L: That's the fairway.", "A: Is it, though? Check again.", "L: It is. I checked twice.", "A~ Check the ball."],
      ["<hope", "L: Fairway, would you believe. <left>", "A: You see? You see? I said I believed.", "L: One fairway.", "A! Let me have it!"],
    ],
  ],
  r_bigdrive: [
    [
      ["L: <total> And in the fairway!", "A! Oh, that is how you hit a golf ball!", "L: That's a serious advantage. <left>"],
      ["L: What a drive. <total> Perfect position.", "A: That's a different golf course from there. A shorter one.", "L: Beautifully done."],
      ["L: That's gone a very long way, and it has found the fairway. <total>", "A+ Wow.", "A: Swing like you mean it. I've been saying it for years.", "L: You have. Often."],
    ],
    [
      ["L: <total> On the short grass!", "A: I felt that one from up here!", "L: We're in a booth.", "A~ Emotionally."],
      ["L: <total> It'll want feeding.", "A: I used to hit it that far.", "L: Did you?", "A~ Downhill. In August."],
      ["L: <total> And it's found the fairway!", "A! Did you see that? Did you see it?", "L: I'm sitting next to you, Walt.", "A! Well, see it again!"],
    ],
    [
      ["L: In the fairway, annoyingly. <total>", "A: That was good. I hate how good that was.", "L: Breathe."],
      ["L: <total> Savour it.", "A: Long is the easy bit. Now comes the bit that breaks my heart."],
      ["L: <total> Straight, too.", "A: Who's that for? Who are they showing off to?", "L~ You, I think."],
    ],
  ],
  r_rough: [
    [
      ["L: That finishes in the rough. <dist>", "A: I'd still have a go from there.", "L: You'd have a go from a hedge.", "A: I have done."],
      ["L: Missed the fairway. <left>", "A: Not by much. It's all about the lie now.", "L: If it's sitting down, take the medicine.", "A~ That's a very big if."],
      ["L: In the rough. <left>", "A: The club twists on you out of that. Hold on tight and commit."],
      ["L: That's run off into the rough. <dist>", "A+ Oh, come on.", "A: Come on, that deserved better.", "L: It'll be playable."],
    ],
    [
      ["L: That's in the long stuff. <dist>", "A: Send a search party.", "L: You're nearest.", "A! I've got the wrong shoes on!"],
      ["L: In the rough. The ball is at least well hidden.", "A: It's shy. Give it a moment."],
      [">pheasant", "L: Rough. <left>", "A: It'll come out like a startled pheasant.", "L: Have you ever seen a startled pheasant?", "A~ Have you ever been one?"],
      ["<pheasant", "L: In the rough. <left>", "A: You know what lives in there.", "L! Don't say pheasants.", "A~ It's full of pheasants."],
    ],
    [
      ["L: Rough. <dist>", "A: It's a wide fairway. I measured it. I actually went out and measured it."],
      ["L: In the rough.", "A: I'd say unlucky.", "L: Would you?", "A~ No."],
      ["L: Missed the fairway. <left>", "A: You know, there was a moment, in the backswing, when I thought—", "L! We all did.", "A: It was a lovely moment."],
    ],
  ],
  r_sand: [
    [
      ["L: That's in the bunker. <left>", "A: I don't mind that at all. Good lie, big swing, off you go.", "L: Most people would mind it."],
      ["L: Bunkered. <left>", "A: Everybody's frightened of sand. Hit the sand, not the ball. That's all it is.", "L: You do make it sound easy.", "A~ It was the only thing I was good at."],
      ["<attack", "L: Found the bunker. <left>", "A: That's the price of attacking.", "L: You did tell them to.", "A: And I'd tell them again."],
    ],
    [
      ["L: On the beach. <left>", "A: Lovely spot. Bit windy for a towel."],
      ["L: In the sand.", "A: I was very good out of bunkers.", "L: You had the practice.", "A! That's what I'm saying!"],
      ["<sandwich", "L: That's in the bunker. <dist>", "A: And that is how you get sand in a sandwich.", "L: How long have you been waiting to say that?", "A~ Since the first tee."],
    ],
    [
      ["L: Bunker. Of course.", "A: One to get out would be a result.", "L: Let's not be greedy."],
      ["L: Bunkered. <left>", "A: There's a whole golf course out there. Acres of it.", "L: And one bunker.", "A: And one bunker!"],
      ["L: In the sand. <left>", "A: I know how this ends.", "L: You don't know that.", "A~ I've seen it in my sleep."],
    ],
  ],
  r_water: [
    [
      ["L: That's in the water. A penalty stroke.", "A: Oh, I felt that one. That's the one place it couldn't go."],
      ["L: Wet. That'll cost a shot.", "A: Forget it. Drop it, and hit the next one like it never happened.", "L: That's the hard part.", "A: That's the whole game."],
      ["<attack", "L: In the water, and that's a penalty.", "A: Right idea. I'd have taken it on as well.", "L: You'd have been wet as well.", "A~ Many times."],
    ],
    [
      ["L: Splash. That's a penalty.", "A: It did skip once.", "L: It didn't skip, Walt.", "A~ In spirit, it skipped."],
      ["L: In the water. The fish are getting quite a collection.", "A: They're opening a shop.", "L: Good prices?", "A~ Everything's slightly damp."],
      ["<feeling", "L: That's in the water.", "A: I still have a good feeling.", "L: Where, exactly?", "A~ It's moving about a bit."],
      ["L: In the drink. One more on the card.", "A! Can we give them that one back?", "L: That isn't a rule.", "A: It should be."],
    ],
    [
      ["L: Splash. As predicted.", "A: I'm not angry. I'm not even disappointed. No, I am. I'm both."],
      ["L: In the water. One stroke penalty, plus the cost of the ball.", "A: Buy them in bulk.", "L: Wholesale, at this rate."],
      ["<hope", "L: That's in the water.", "A: I believed in them, you know. Back on the first tee.", "L: I warned you.", "A: You did warn me."],
    ],
  ],
  r_oob: [
    [
      ["L: Out of bounds. Stroke and distance.", "A: Oh, that's the cruellest rule in golf.", "L: It's a fair one.", "A: It can be both."],
      ["L: That's out, unfortunately.", "A: Deep breath. Same club, same swing. Show it who's boss.", "L: Or a shorter club.", "A! Same club!"],
    ],
    [
      ["L: That's out. That ball is somebody else's problem now.", "A: Somebody's having breakfast over there.", "L: Not any more."],
      ["L: Out of bounds.", "A: It's in a better place now.", "L~ A garden, probably.", "A: With a little pond. It'll be happy there."],
    ],
    [
      ["L: Out of bounds. Stroke and distance.", "A: I'm going for a walk.", "L: You're on air.", "A~ I'll be quick."],
      ["L: That's so far off line it's on another course.", "A: It might score better there."],
    ],
  ],
  r_trees: [
    [
      ["L: That caught the trees. <dist>", "A: It could have gone anywhere off that. I'd take it and say thank you."],
      ["L: Into the trees. <left>", "A: There'll be a gap. There's always a gap.", "L: There's also always sideways.", "A: Sideways never won anything."],
    ],
    [
      ["L: Off the tree! <dist>", "A: Did you see that? It moved!", "L: The tree?", "A! Leaned right into it!"],
      ["L: Timber! <dist>", "A: They're ninety percent air, you know.", "L: So I'm told.", "A~ Never found it myself. The air."],
      ["L: That's hit a tree.", "A: I had a tree once. On the seventh at home. It hated me.", "L: I don't think a tree can—", "A! It hated me, Arthur."],
    ],
    [
      ["L: Hit a tree. They're ninety percent air, apparently.", "A: Found the ten percent. Always finds the ten percent."],
      ["L: Off the woodwork. <left>", "A: Best contact of the day, that.", "L: The tree's?", "A: The tree's."],
    ],
  ],
  r_green_close: [
    [
      ["L: Oh, that's a fine shot! <left>", "A! Yes! Right at the flag! That's what I'm talking about!", "L: I'll allow it, this once."],
      ["L: Close! <left>", "A: Oh, you beauty. That never wanted to be anywhere else.", "L: That's a real birdie look."],
      ["L: That has finished right by the hole! <left>", "A+ Wow.", "A: You can practise all year and not hit one better than that."],
    ],
    [
      ["L: Stiff! <dist>", "A: That's closer than I've parked my car.", "L: I saw how you parked your car.", "A! It was a tight space!"],
      ["L: <left> That's nearly a kick-in!", "A! Give it! Go on, give it!", "L: We can't give it, Walt.", "A~ I'd have given it."],
      ["L: Oh, that's a beauty! <left>", "A! I'm hugging you! Come here!", "L: Please don't.", "A: Too late."],
    ],
    [
      ["L: <left> Who are you?", "A: I don't know how to feel.", "L: Happy, traditionally.", "A~ It's been so long."],
      ["L: That's close. <dist>", "A: Now they've got to hole it. Oh, this is worse. This is so much worse."],
      ["L: That's finished very close indeed. <left>", "A: That was meant.", "L: Was it?", "A: Let me have this, Arthur."],
    ],
  ],
  r_green_ok: [
    [
      ["L: On the green. <dist>", "A: I'd have gone closer to the flag.", "L: You'd have been in the bunker.", "A~ Closer to the flag, though."],
      ["L: Safely aboard. <left>", "A: That's one you can hole, you know.", "L: You can. Two putts and move on, though.", "A: No, hole it."],
      ["L: That finds the green, and it's a putt from there. <left>", "A: Good, sensible golf. I'm told people like that."],
    ],
    [
      ["L: On the dance floor. <left>", "A: Time to bust a move.", "L: Please don't.", "A! I'm already standing!"],
      ["L: Green in hand. <dist>", "A: That's going in.", "L: They haven't putted yet.", "A: I've seen it. It's in."],
      ["L: On the green, and the putter's out. <left>", "A: Nice and boring. You must be thrilled.", "L~ I've gone quite warm."],
    ],
    [
      ["L: On the green. <left>", "A: Two putts. I'm only asking for two.", "L: You're asking a lot."],
      ["L: The green. <dist>", "A: That's the green? They've hit the actual green?", "L: That's the one with the flag, yes."],
      ["L: It's on, somehow. <left>", "A: Now, if they just lag this up nice and—", "L! They won't.", "A: They might."],
    ],
  ],
  r_green_far: [
    [
      ["L: On the green, but a long way off. <left>", "A: I love these. Big swing, good feel, see how close you can get.", "L: I'd settle for two putts."],
      ["L: It's on. <left>", "A: Feel it in the feet, not the hands. That's a pace putt.", "L: That's good advice, actually.", "A: You sound surprised."],
    ],
    [
      ["L: On the green, in a different postcode from the hole.", "A: Is that the right green?", "L: It's the right green.", "A~ Just asking."],
      ["L: That's on, in the loosest sense. <left>", "A: I've driven shorter distances for lunch.", "L: You drove here from the car park."],
    ],
    [
      ["L: On the green. <dist>", "A: So that's three.", "L: Three putts?", "A~ I'm being kind."],
      ["L: On the same green as the flag, at least. <left>", "A: I'd chip it.", "L: You can't chip it.", "A: Watch me."],
    ],
  ],
  r_green_good: [
    [
      ["L: On the green, from all the way back there. <left>", "A: That's a proper golf shot. You don't get given those.", "L: No. That was earned."],
      ["L: Well played. That was a long way to come. <left>", "A+ Oh, lovely.", "A: And they went for it. They didn't steer it. I love that."],
    ],
    [
      ["L: On the green, from way back there!", "A! Get in!", "L: It's not in. It's on.", "A! Get on!"],
      ["L: Now that's a golf shot. <left>", "A: I'd have that framed.", "L: The shot?", "A: The divot."],
    ],
    [
      ["L: On the green, from all that way. Good, even. <left>", "A: I had a whole speech ready for the miss.", "L: Keep it. You'll need it."],
      ["L: That's a good shot.", "A! Say that again?", "L~ I'd rather not."],
      ["L: From all the way back there, that's on the green.", "A: Why do they do this to me? Why show me they can do it?"],
    ],
  ],
  r_near: [
    [
      ["L: Just off the green. <dist>", "A: From back there, I love that. And I'd be thinking about chipping it in.", "L: I'd be thinking about getting it close.", "A: Same thing, done better."],
      ["L: Up beside the green. <left>", "A: Well struck. That's a fine place to be from back there."],
    ],
    [
      ["L: So nearly on. <left>", "A: The green should have been bigger.", "L: I'll pass that on.", "A: Tell them I said so. They know me."],
      ["L: Right beside the green. <dist>", "A: Close enough. That's on.", "L: It isn't on.", "A~ If you squint."],
    ],
    [
      ["L: Next to the green. <left>", "A: From back there, I'll allow it.", "L: How generous."],
      ["L: Only just missed the green.", "A: That was close. That was really close. I'm nearly proud.", "L~ There's still the chip.", "A: Don't spoil it."],
    ],
  ],
  r_short: [
    [
      ["L: That misses the green. <dist>", "A: No matter. This is where you find out who's got hands.", "L: A chip and a putt. Nothing silly.", "A: A little bit silly."],
      ["L: Not on the green. <left>", "A: I like this. I'd have the wedge out before the ball had stopped."],
    ],
    [
      ["L: The green was that way. <left>", "A: They've left themselves the fun bit!", "L: Is it fun?", "A: It is if you're not doing it."],
      ["L: Missed the green.", "A: Up and down from there and all is forgiven.", "L: All of it?", "A~ Most of it. I keep a list."],
    ],
    [
      ["L: Missed the green. Big target, too.", "A: Enormous. You could land a plane on it.", "L: Not this pilot."],
      ["L: No green. <dist>", "A: And now the chipping. Hold my hand.", "L~ No."],
    ],
  ],
  r_chip_close: [
    [
      ["L: Nicely played! <left>", "A: Oh, that's hands. You can't teach that.", "L: You can, a little.", "A: Not that."],
      ["L: A lovely touch. <dist>", "A: Beautiful. I'd have tried to hole it, mind.", "L: I know you would."],
    ],
    [
      ["L: Oh, tidy! <left>", "A: Butter.", "L: Is that a technical term?", "A: It is now."],
      ["L: That's a lovely little shot. <left>", "A! Did you see how soft that landed?", "L: Like a cat.", "A~ On a cushion. In slippers."],
    ],
    [
      ["L: A good chip. <dist>", "A: Where has that been? Where has that been all day?", "L: Resting."],
      ["L: Close. <left>", "A: I've got something in my eye.", "L~ It was only a chip."],
    ],
  ],
  r_lag: [
    [
      ["L: Lovely pace, from a long way back.", "A: For a second there I thought it was going in.", "L: You think they're all going in.", "A: One day I'll be right."],
      ["L: A fine lag putt. <left>", "A: That's worth as much as a good drive, that. Nobody claps for it, but it is."],
    ],
    [
      ["L: All that way, and it stops right there!", "A: Touch like a safe-cracker.", "L: You know many?", "A~ I couldn't say."],
      ["L: Parked it. <dist>", "A: I'd have needed a taxi for a putt that long.", "L: And a tip."],
    ],
    [
      ["L: Good pace. <left>", "A: There goes my three-putt joke.", "L: It'll keep."],
      ["L: All that way, to there. Annoyingly good.", "A: Still has to knock it in.", "L: Have some faith.", "A! I had some! Look what happened!"],
    ],
  ],
  r_putt_close: [
    [
      ["L: Just misses!", "A! Oh, no! That was in! I had that in!", "L: So did I, for a moment."],
      ["L: Oh, it slides by.", "A: Good putt. Good putt. I'd hit it the same way again."],
      ["L: So close. Just stays out.", "A+ Oh no.", "A: That deserved to drop."],
    ],
    [
      ["L: It looked at the hole and kept walking.", "A! The hole moved! I saw it!", "L: Holes don't move.", "A~ That one's shifty."],
      ["L: Burned the edge!", "A: That was in, right up until it wasn't.", "L: You could say that of most putts."],
      ["L: Robbed! It's stayed out!", "A! I want to speak to somebody!"],
    ],
    [
      ["L: Missed. <left>", "A: I was already clapping. Look at me. I look a fool.", "L: It isn't the clapping."],
      ["L: It stays out.", "A: Of course it does. Why would it go in? Why would we have nice things?"],
    ],
  ],
  r_putt_miss: [
    [
      ["L: That misses, and there's one to come back. <left>", "A: They had a proper run at it. I'll never complain about that.", "L: They might, on the way back."],
      ["L: Not this time. <dist>", "A: Watch it roll out past the hole. That's your read for the next one."],
    ],
    [
      ["L: That stayed up. <left>", "A: It's admiring the hole from a distance.", "L: It's a nice hole."],
      ["L: No good. <dist>", "A: A little test of nerve now.", "L~ Mine or theirs?", "A: Mine. My hands are shaking."],
    ],
    [
      ["L: Missed. And the next one's no formality. <left>", "A: Tell me when it's over."],
      ["L: That's not a tap-in, either. <left>", "A: You know, I used to like putting. I used to find it peaceful.", "L: What changed?", "A~ This."],
    ],
  ],
  r_putt_poor: [
    [
      ["L: That's a long way off. <left>", "A: They lost the pace there. It happens to everybody.", "L: Take a moment over the next one."],
      ["L: That leaves a lot of work. <left>", "A: Forget the line on this one. Just get the speed."],
    ],
    [
      ["L: Still a way to go. We may be here a while. <left>", "A: I've brought a chair.", "L: You're already in a chair.", "A~ A second chair."],
      ["L: That one had no idea where the hole was. <dist>", "A: Somebody should introduce them."],
    ],
    [
      ["L: That's still nowhere near. <left>", "A: Was that a practice one? Tell me that was a practice one.", "L: It counted.", "A: They all count, don't they."],
      ["L: A putt in the loosest sense. <left>", "A: I've gone cold. Have you gone cold?"],
    ],
  ],
  h_ace: [
    [
      ["L! It's in! A hole in one!", "A! It's gone in! It's gone in! Oh, my word!", "L: You may never see that again."],
      ["L! In the hole! A hole in one!", "A! I've waited my whole life to see that!", "L! So have I!"],
    ],
    [
      ["L! It's in the hole! A hole in one!", "A! No! No! Yes! Yes!", "L! Drinks are on somebody!", "A~ Not me. I only watched."],
      ["L! A hole in one! I don't believe it!", "A! I'm on the desk! I'm standing on the desk!", "L: Get down, Walt.", "A! Never!"],
    ],
    [
      ["L: A hole in one. I've seen everything now.", "A! They did it! All that rubbish, and they did it!", "L: Are you crying?", "A~ It's the pollen."],
      ["L! In the hole! A hole in one!", "A! After everything! After everything they've put me through!"],
    ],
  ],
  h_albatross: [
    [
      ["L! An albatross! Three under on one hole!", "A! I never made one! Not in my whole career!", "L: That's rarer than a hole in one."],
      ["L! Albatross!", "A! Oh, that's unbelievable! Unbelievable golf!"],
    ],
    [
      ["L! An albatross!", "A! Is that the good one?", "L! That's the very good one!"],
      ["L! Albatross! Get in!", "A! I need a lie down!", "L: You're already on the floor."],
    ],
    [
      ["L: An albatross. From this player.", "A: Pinch me.", "L~ Gladly."],
      ["L: Albatross. Check the scoring.", "A: Check it twice. Then frame it. Then check it again."],
    ],
  ],
  h_eagle: [
    [
      ["L! An eagle! Superb!", "A! That's what you get for going for it!", "L: I have no argument. None at all."],
      ["L! That's an eagle!", "A! Yes! Oh, that's a huge swing on the card!"],
    ],
    [
      ["L! Eagle! Get in!", "A! I called it! I called that!", "L: You called a bogey.", "A~ I called something."],
      ["L! An eagle has landed!", "A! I taught them everything they know!", "L: You did not.", "A~ Spiritually."],
    ],
    [
      ["L: An eagle. I'm told these happen.", "A! Don't be cool about it! It's an eagle!", "L: I'm thrilled. This is thrilled."],
      ["L: Eagle. Don't let it go to your head.", "A: Too late. It's gone to mine."],
    ],
  ],
  h_birdie: [
    [
      ["L: Birdie! Well played.", "A! Yes! That's the way to do it.", "L: And very calmly done."],
      ["L: In for birdie!", "A: You get a chance, you take it. That's the difference."],
      ["L: In it goes, and that's a birdie.", "A+ Lovely.", "A: I'd bottle that feeling if I could.", "L: You'd never sell any. You'd drink it."],
      ["<feeling", "L: That's in for birdie!", "A: What did I tell you on the first tee?", "L: That you had a good feeling.", "A: That I had a good feeling."],
    ],
    [
      ["L: Birdie! Lovely stuff!", "A! High five!", "L~ I'm holding a pencil."],
      ["L: A birdie! Circle it on the card!", "A: In pen.", "L: Permanent marker.", "A! Paint it on the wall!"],
      ["<feeling", "L: Birdie!", "A! The feeling! I told you about the feeling!", "L: You did mention it.", "A~ It was the left knee all along."],
    ],
    [
      ["L: A birdie. A rare and precious thing.", "A: Nobody move. You'll scare it off."],
      ["L: Birdie. Quick, take a picture.", "A: I'm trying. My hands won't work."],
      ["<envelope", "L: That's a birdie.", "A: That's not in the envelope.", "L: You'll have to open it.", "A! I'm not opening it!"],
    ],
  ],
  h_par: [
    [
      ["L: In for par.", "A: I'd have had a run at birdie.", "L: And made bogey.", "A~ Sometimes."],
      ["L: A solid par.", "A: You'll take those all day. Even I'd take those all day."],
      ["L: Par. No fuss at all.", "A: You love a par, don't you.", "L: I do love a par."],
    ],
    [
      ["L: Par. Nothing wrong with that.", "A: Pars are the vegetables of golf.", "L: Good for you.", "A: And nobody ever asks for more."],
      ["L: A tidy par.", "A: I nodded off.", "L: It was a good par.", "A: It was very restful."],
      ["<sandwich", "L: In for par.", "A: I've dropped some egg on the scorecard.", "L~ Which hole?", "A: It was a par. It's an omelette now."],
    ],
    [
      ["L: Par. Thrilling.", "A: It is, though. It is thrilling. You don't know what I've been through."],
      ["L: Par. Against all the evidence.", "A: I'll have it. Write it down before they change their mind."],
      ["<hope", "L: That's a par.", "A: See, this is why I keep coming back.", "L: One par?", "A: That's all it takes, Arthur."],
    ],
  ],
  h_par_good: [
    [
      ["L: A par! Very well played.", "A: That's worth more than it looks. That's a proper score on this hole.", "L: It is. That's one gained."],
      ["L: In for par.", "A! Yes! That's a big one.", "L: Kept it simple.", "A~ I'll say it. Simple worked."],
    ],
    [
      ["L: Par! That's going on the fridge.", "A: Next to the good magnets.", "L: You have bad magnets?", "A~ We've all got bad magnets."],
      ["L: A par!", "A! Look like it happens all the time! Look casual!", "L~ Too late. They're waving."],
    ],
    [
      ["L: Par, on this hole.", "A: I'm going to need a moment.", "L: Take your time."],
      ["L: In for par.", "A: That's ruined my notes.", "L: You had a six written down.", "A~ In pen."],
    ],
  ],
  h_ok: [
    [
      ["L: <in>", "A: That's a perfectly good score here. Nothing thrown away.", "L: That's how you put a round together."],
      ["L: A {score}, and no harm done.", "A: Chin up, on you go. There's a birdie out there somewhere."],
    ],
    [
      ["L: A {score}, and a respectable one.", "A: Nobody panicked. I'm proud of us.", "L: We didn't do anything.", "A: Exactly. Very calm."],
      ["L: <in> We'll take that.", "A: We'll take it and skip to the next tee.", "L: You can skip."],
    ],
    [
      ["L: A {score}.", "A: I came here to be cruel, and look at this.", "L: Say something nice, then.", "A~ I've forgotten how."],
      ["L: <in> Acceptable.", "A: Fine. It was fine.", "L~ That's the nicest you've been all day."],
    ],
  ],
  h_bogey: [
    [
      ["L: A bogey. One dropped.", "A: That stings. It could easily have been a par.", "L: Plenty of holes to get it back."],
      ["L: In for bogey.", "A: I'd be cross about that. Use it. Go and take it out on the next tee.", "L: Or calm down.", "A: Or use it."],
    ],
    [
      ["L: Bogey. Could have been worse.", "A: A bogey is just a par with a story.", "L: A short story.", "A: Funny, though."],
      ["L: One over. Nobody saw that.", "A: I saw it.", "L~ Nobody important.", "A: That's fair."],
    ],
    [
      ["L: Bogey. Business as usual.", "A: I thought they had it. Right up to the end, I thought they had it.", "L: I know you did."],
      ["L: A bogey. I had it down for more.", "A: So did I. We're both strangely disappointed."],
    ],
  ],
  h_double: [
    [
      ["L: A double bogey.", "A: One mistake became two. I know that hole. I've lived in that hole.", "L: The next tee is the only cure."],
      ["L: That's a double. A costly hole.", "A: Shake it off. Everybody has one of those in them."],
      ["<feeling", "L: A double bogey, I'm afraid.", "A: I still say it's a good day.", "L: It's a good day with a double in it."],
    ],
    [
      ["L: Double bogey. Let's never speak of it.", "A: Speak of what?", "L: Exactly.", "A~ No, what happened? I was looking at my lunch."],
      ["L: A double.", "A: Double the bogey, double the fun.", "L~ That's not how fun works."],
      ["<feeling", "L: Double bogey.", "A: The feeling's gone.", "L: Just like that?", "A~ No, wait. It was the lunch."],
    ],
    [
      ["L: Double bogey. And it felt like more.", "A: I aged. Did you see me age?", "L: I did, actually."],
      ["L: A double.", "A: There was a plan. I'm sure there was a plan.", "L: That was the plan."],
      ["<envelope", "L: That's a double bogey.", "A: Still on course for the envelope.", "L~ How big is that number?", "A: Don't ask me that."],
    ],
  ],
  h_worse: [
    [
      ["L: <in> A hole to forget.", "A: I made a nine once with people watching. You do get over it.", "L: Do you?", "A~ You learn to live with it."],
      ["L: In, finally. <in>", "A: Good for them for finishing it. Head up."],
    ],
    [
      ["L: <in> We needed a bigger scorecard.", "A: Still counts as exercise."],
      ["L: <in>", "A: Are we counting them all?", "L: Somebody has to.", "A! You've got the pencil! You could stop!"],
    ],
    [
      ["L: <in> I stopped watching a while ago.", "A: I didn't. I saw all of it. I saw every one."],
      ["L: <in>", "A: Is there a number I can ring?", "L: For them?", "A~ For me."],
      ["<envelope", "L: <in>", "A: I'm going to need a bigger envelope."],
    ],
  ],
  h_chipin: [
    [
      ["L! It's in! Holed from off the green!", "A! I told you! Always try to hole it!", "L: I'll never hear the end of this."],
      ["L! Holed it!", "A! Oh, that's pure feel! That's magic!"],
    ],
    [
      ["L! It's in! No putter required!", "A! Who needs putting? Sell the putter!", "L: Don't sell the putter."],
      ["L! Holed it from off the green!", "A! I spilled my tea! I don't care! I spilled it!"],
    ],
    [
      ["L: Holed from off the green. Pure luck.", "A! Who cares? It's in! It's in!"],
      ["L! It's in!", "A! What? How? What?", "L: I'll need to see that again."],
    ],
  ],
  h_longputt: [
    [
      ["L! Holed it! <from>", "A! Never in doubt! Never in any doubt!", "L: There was a little doubt."],
      ["L! A long one drops! <from>", "A! Oh, what a putt! Right in the heart!"],
    ],
    [
      ["L! <from> And in!", "A! Take a bow! Take two!"],
      ["L! It's in! <from>", "A! I said that was in! Didn't I say?", "L~ You say it every time.", "A! And I was right!"],
    ],
    [
      ["L: It's in. The hole got in the way. <from>", "A! Don't you dare! That was beautiful!", "L~ It was quite good."],
      ["L: It's in. <from>", "A: I don't understand this game. I don't understand any of it."],
    ],
  ],
  g_great: [
    [
      ["L: That is a superb shot.", "A! Oh, that's the one! Do that all day!"],
      ["L: Right on the money.", "A: See? No thinking. Just swing.", "L: There was some thinking."],
    ],
    [
      ["L: Oh, yes! That is the one!", "A! Again! Do it again!", "L: Let them get another ball."],
      ["L: That is a beauty.", "A! I could watch that until dinner.", "L~ When's dinner?", "A: I'm flexible."],
    ],
    [
      ["L: Well, that was unexpected.", "A: Why can't they do that on the course?", "L: Nobody knows."],
      ["L: A good one. I shall need a moment.", "A: Have two. I'm having two."],
    ],
  ],
  g_bad: [
    [
      ["L: Nothing for that one.", "A: Doesn't matter. That's what the range is for."],
      ["L: That one gets away.", "A: Too careful. Let it go next time.", "L: Or aim."],
    ],
    [
      ["L: Nope. Nothing doing.", "A: The ball had other plans.", "L: So did the player."],
      ["L: The target was over there.", "A: To be fair, there's a lot of over there."],
    ],
    [
      ["L: No score. What a surprise.", "A: There's another ball.", "L~ There's always another ball."],
      ["L: Nothing. As expected.", "A: I didn't expect it. I never expect it. That's my trouble."],
    ],
  ],
  c_water: [
    [
      ["L: In the water again. <nth>", "A: It's in their head now. Pick a target, not a thing to miss.", "L: That's well put."],
      ["L: Wet again. <nth>", "A+ Oh no.", "A: That water is costing a lot of shots today."],
    ],
    [
      ["L: Splash. <nth>", "A: The fish are naming them now.", "L: What's this one called?", "A~ Trevor."],
      ["L: Back in the water. <nth>", "A: The loyalty card's nearly full.", "L: What do you get?", "A~ A towel."],
    ],
    [
      ["L: Water, again. <nth>", "A: I've started a tally on the back of my notes.", "L: Leave yourself some room."],
      ["L: Another ball in the water. <nth>", "A: I'm not even looking any more. I just listen for the splash."],
    ],
  ],
  c_sand: [
    [
      ["L: The bunker again. <nth>", "A: Well, they'll be good at it by the end."],
      ["L: In the sand again. <nth>", "A: I'd aim away from them now, and that's me saying it.", "L: Write that down, somebody."],
    ],
    [
      ["L: Back on the beach. <nth>", "A: They'll go home with a tan."],
      ["L: Sand again. <nth>", "A: They've got the hang of finding them.", "L: It's the leaving."],
    ],
    [
      ["L: Yet another bunker. <nth>", "A: How? How do you find all of them?", "L: Dedication."],
      ["L: Sand. Of course. <nth>", "A~ It's not a sandbox. It's a lifestyle."],
    ],
  ],
  c_oob: [
    [
      ["L: Out of bounds again. <nth>", "A: All right. Now I'd take the shorter club.", "L: You feeling well?", "A: It hurts me to say it."],
      ["L: Out again. <nth>", "A: Don't chase it. That's a lot of shots given away already."],
    ],
    [
      ["L: Out of bounds, once more. <nth>", "A: The neighbours are building a collection.", "L: They could open a range."],
      ["L: Gone again. <nth>", "A! How many balls have they got?", "L~ One fewer."],
    ],
    [
      ["L: Another ball out of bounds. <nth>", "A: Consistent. I'll give them that."],
      ["L: Out of bounds. Again. <nth>", "A: I'm fine. I'm absolutely fine.", "L~ You've snapped my pencil."],
    ],
  ],
  c_trees: [
    [
      ["L: The trees again. <nth>", "A: You can't keep threading it. I should know.", "L: You never stopped trying.", "A: No, I never did."],
      ["L: Off the trees again.", "A: Hard to score when they keep getting in the way."],
    ],
    [
      ["L: Off another tree. <nth>", "A: They're ganging up. I've always said it.", "L: You have always said it."],
      ["L: Timber, again.", "A: That's personal now. That's a grudge.", "L: I don't think a tree can—", "A! A grudge!"],
    ],
    [
      ["L: Trees. Yes, again. <nth>", "A: Some of those trees have been hit more than the fairway."],
      ["L: Off another tree.", "A: I feel for the tree. I never thought I'd say that."],
    ],
  ],
  c_rough: [
    [
      ["L: In the rough again. That's a few fairways missed now.", "A: Trust the driver. It'll come back.", "L: Or leave it in the bag.", "A! Never!"],
      ["L: Another missed fairway.", "A: They're steering it. You can't steer it. Let it go."],
    ],
    [
      ["L: The rough, again.", "A: They've moved in. Furniture and everything.", "L: Nice view?", "A~ Mostly grass."],
      ["L: Long grass, again.", "A: The fairway's started to take it personally."],
    ],
    [
      ["L: Rough again.", "A: The fairway's right there! It's the short bit! It's a different colour!"],
      ["L: Another fairway missed.", "A: The fairways are safe today.", "L: Pristine."],
    ],
  ],
  c_birdie: [
    [
      ["L: Another birdie! <nth>", "A! They've caught fire! Don't let them stop!", "L: This is lovely golf."],
      ["L: Birdie again!", "A: Don't think. Don't count. Just keep swinging."],
    ],
    [
      ["L: And another birdie! <nth>", "A: Birdies are like buses.", "L: Always late?", "A! Two at once, and I'm on both!"],
      ["L: Another circle on the card! <nth>", "A! I'm running out of voice!", "L~ Every cloud."],
    ],
    [
      ["L: Another birdie. <nth>", "A: Who is this? What have they done with ours?"],
      ["L: A birdie. Another one. Really. <nth>", "A: I don't trust it. I love it. I don't trust it."],
    ],
  ],
  c_bounce: [
    [
      ["L: Birdie! That's the perfect response.", "A! Straight back! Oh, I love that. That's character."],
      ["L: Birdie, and that wipes out the last hole.", "A: What did I say? Take it out on the next one.", "L: You did say that."],
    ],
    [
      ["L: Birdie! The last hole is forgotten!", "A: What last hole?", "L: Exactly right."],
      ["L: Birdie! Revenge!", "A! Served cold!", "L: On a green.", "A! With chips!"],
    ],
    [
      ["L: A birdie, after that last hole.", "A: They do this. They break your heart, then they send flowers."],
      ["L: Birdie. Bounced back.", "A: I'm not falling for it.", "L~ You're smiling.", "A: I'm not."],
    ],
  ],
  c_overs: [
    [
      ["L: Another one over par. That's a few in a row now.", "A: They're pressing. I know that feeling. Everything gets tight.", "L: One steady par would settle it down."],
      ["L: Dropped another.", "A: Somebody needs to tell them a joke.", "L: You could.", "A~ Not that kind of joke."],
    ],
    [
      ["L: Over par again.", "A: We're on a streak!", "L~ The wrong kind.", "A: A streak's a streak."],
      ["L: Another one over.", "A: Pars are overrated anyway.", "L: You've changed your tune."],
    ],
    [
      ["L: Over par. Again.", "A: I keep thinking, this is the bottom. This is it.", "L: And is it?", "A~ There's a basement."],
      ["L: Another one dropped.", "A: I'd stop counting, but it's my job.", "L: It's my job.", "A: Then you stop!"],
    ],
  ],
  c_pars: [
    [
      ["L: Another par. Very steady.", "A: I'll be honest, it's working. I don't have to like it.", "L: I like it enough for both of us."],
      ["L: Par again.", "A: Nothing flashy. Very effective. Very you."],
    ],
    [
      ["L: Another par.", "A: The par machine rolls on.", "L: Isn't it wonderful?", "A~ I've had livelier naps."],
      ["L: Par. Again.", "A: Somebody wake me if anything happens.", "L: You're the commentator, Walt.", "A! Then I'll dream about it!"],
    ],
    [
      ["L: Another par.", "A: What's the catch? There's a catch."],
      ["L: Par, again.", "A: I've got nothing. That's never happened.", "L~ Enjoy the quiet, everyone."],
    ],
  ],
},
};
