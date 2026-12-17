// The commentators (the Unreal game's: FOTGRoundCommentary). The game says what's just happened - a
// hole starting, a shot struck (it knows where the ball will finish the moment it's hit), a ball holed -
// and gets back the lines to say, each with who says it, in which voice (lib/voice.js) and when:
//   now     at once (a hole's introduction, a holed ball's score)
//   flight  a second into the ball's flight: where it's heading
//   rest    as the ball stops: what came of it
// In a game of several players (taking turns here, or online) each shot's player is named as the turn
// changes, and each player's round is remembered apart. On the driving range's games, a word on each ball
// as it stops, from what the game says of it ("Bullseye! 10 points", "doesn't count").
// One commentator, or two - a lead who calls the shot and an analyst who adds a word after. Three moods:
//   serious  a broadcast's own voice     funny  the same, enjoying itself     mean  at the player's expense
// How much is said: "all" (every shot) or "highlights" (the ones worth a word: a holed ball, water, out of
// bounds, a shot close, a big drive). The lines here are stock ones, picked so none comes round again soon;
// they need no model, and once said in a voice they're kept, so the next time costs nothing.
// On top of them, a line of the moment (commentaryColour): whoever answers the caddie's questions - Claude,
// or a model on this computer - is told the round so far and what's just happened, and writes one sentence
// in the mood. It's asked for as the ball is struck; if it's there before the stock line it would follow
// has gone by, the game says it instead of the analyst's stock word (or after the lead's, with one
// commentator). Too late, or no model: the stock lines stand, and nothing's missed.

import { voiceId } from './voice.js';
import { caddieWrite } from './caddie.js';

const MOODS = ['serious', 'funny', 'mean'];
const LEAD_VOICE = 'kokoro:bm_george', ANALYST_VOICE = 'kokoro:am_puck';

// ---- the lead's lines: [serious, funny, mean] for each thing that can happen
// {left} what's left to the pin, {carry} the carry, {total} the shot's length, {hole} {par} {len} the hole,
// {score} "birdie", {strokes}, {name} the player (a line with a name is left out when there's none)
const LEAD = {
  // -- a hole starting
  i_hole: [
    ['Hole {hole}, a par {par} of {len}.', 'On to hole {hole}: par {par}, {len}.', 'This is hole {hole}, {len}, par {par}.'],
    ['Hole {hole}. Par {par}, {len}, and plenty of ways to get it wrong.', 'Hole {hole}, par {par}. {len} of opportunity.', 'Welcome to hole {hole}: {len}, par {par}, no refunds.'],
    ['Hole {hole}, par {par}, {len}. Par is more of a suggestion today.', 'Hole {hole}. {len}. This could take a while.', 'Par {par}, {len}. I would not get attached to that number.'],
  ],
  i_first: [
    ['Welcome along. We start at hole {hole}, a par {par} of {len}.', 'Good to have you with us. Hole {hole}, par {par}, {len}.'],
    ['Welcome! Hole {hole}, par {par}, {len}. Everybody is level par, and it will never be this good again.', 'Here we go. Hole {hole}, par {par}, {len}. Optimism is at its peak.'],
    ['Welcome. Hole {hole}, par {par}, {len}. Enjoy the scorecard while it is clean.', 'Here we go: hole {hole}, par {par}, {len}. Expectations are low and I suggest they stay there.'],
  ],
  // -- whose shot, when the turn's changed (several players)
  n_shot: [
    ['{name} to play.', 'This is {name}.', 'Now {name}.', '{name} with this one.'],
    ['{name} steps up.', 'Here comes {name}.', 'Over to {name}.', '{name}, the floor is yours.'],
    ['{name} now. Lower your expectations.', 'And here is {name}. Stand well back.', '{name} to play, for better or worse.', 'Oh good, it is {name}.'],
  ],
  h_who: [
    ['{name} is in.', 'That is {name} finished on this hole.'],
    ['{name} is in the hole.', '{name} is done here.'],
    ['{name} is finally in.', 'That is {name} done, mercifully.'],
  ],
  // -- in the air
  f_good: [
    ['That looks good.', 'Nicely struck.', 'On a good line.', 'That is a solid strike.'],
    ['Oh, that is a proper golf shot.', 'Look at that. Somebody has been practising.', 'That one came out of the middle.'],
    ['Well, well. An actual golf shot.', 'I did not see that coming. That is good.', 'Even a stopped clock, as they say. That is a fine strike.'],
  ],
  f_long: [
    ['That is a big one.', 'Hit hard, and hit well.', 'That is a long way up there.'],
    ['That has gone into orbit.', 'Somebody had their breakfast this morning.', 'That ball is going to need a passport.'],
    ['All that power. Shame about the rest of the game.', 'Long. For once, in the right direction too.', 'That is a big hit. Do not get used to it.'],
  ],
  f_water: [
    ['That is heading for the water.', 'This could be wet.', 'That is in trouble. Water down there.'],
    ['Oh dear. That one has packed a swimsuit.', 'That is heading for the water, and it is not slowing down.', 'I hope that ball can swim.'],
    ['Water. Naturally.', 'That is going in the water, and nobody is surprised.', 'Straight at the water. Remarkable accuracy, in its way.'],
  ],
  f_oob: [
    ['That is well off line. It may be out of bounds.', 'That is in real trouble.', 'That is drifting a long way off line.'],
    ['That is leaving the property.', 'That one is off to see the neighbours.', 'Oh, that is going somewhere golf is not played.'],
    ['That is gone. Reload.', 'Out of bounds. Out of the county, possibly.', 'That is so far off line it is on another course.'],
  ],
  f_sand: [
    ['That could find the sand.', 'That is heading for the bunker.', 'Bunker in play here.'],
    ['That is going to the beach.', 'Bucket and spade time.', 'That has the bunker in its sights.'],
    ['Bunker. Of course.', 'Heading for the sand, right where it was aimed, apparently.', 'That is finding the bunker like it is paid to.'],
  ],
  f_holing: [
    ['This is right at it.', 'This looks very, very good.', 'Tracking the flag all the way.'],
    ['Hang on. This is all over the flag.', 'This is covering the flag. Be the right club!', 'Oh, this has a chance. This really has a chance.'],
    ['This is at the flag. By accident, surely.', 'That is all over the pin. I am as shocked as you are.', 'Right at it. Check for witnesses.'],
  ],
  // -- as it stops
  r_fairway: [
    ['Fairway. {left} left.', 'That is in the fairway, {left} from the pin.', 'Good position. {left} to go.'],
    ['Short grass! {left} left.', 'The fairway. Remember this feeling. {left} to go.', 'Fairway found, {left} out.'],
    ['Fairway. Mark the calendar. {left} left.', 'In the fairway, somehow. {left} to go.', 'That is the fairway. {left} left, and no excuses now.'],
  ],
  r_bigdrive: [
    ['{total}, and in the fairway. {left} left.', 'A drive of {total}. Just {left} to the pin.', 'That went {total}. Perfect position.'],
    ['{total}! In the fairway! {left} left.', '{total} and it is on the short grass. Show-off.', 'That travelled {total}. It will want feeding. {left} left.'],
    ['{total}, in the fairway. Now comes the hard part: the next one.', '{total}. Finally something to tell people about. {left} left.', 'A {total} drive. Savour it. {left} to go.'],
  ],
  r_rough: [
    ['That finishes in the rough, {left} away.', 'In the rough. {left} left.', 'Missed the fairway. {left} from there.'],
    ['In the rough, {left} out. The ball is at least well hidden.', 'The rough. {left} left, once it is found.', 'That is in the long stuff. {left} to go.'],
    ['Rough. The natural habitat. {left} left.', 'In the rough again, {left} out.', 'That is in the rough. The fairway was the wide green bit. {left} to go.'],
  ],
  r_sand: [
    ['That is in the bunker, {left} from the pin.', 'Bunkered. {left} left.', 'In the sand. {left} to go.'],
    ['On the beach, {left} from the pin.', 'In the bunker. {left} left, and bring a rake.', 'Sand. {left} to go.'],
    ['Bunker. {left} left. Might want to pack a lunch.', 'In the sand, {left} out. This could take a few.', 'Bunkered, {left} away. Lovely.'],
  ],
  r_water: [
    ['That is in the water. A penalty stroke.', 'Wet. That will cost a shot.', 'In the hazard. One stroke penalty.'],
    ['Splash. That is a penalty.', 'And it is in the drink. One more on the card.', 'In the water. The fish are getting quite a collection.'],
    ['In the water. One stroke penalty, plus the cost of the ball.', 'Splash. As predicted.', 'Wet. Add one. I would start buying those balls in bulk.'],
  ],
  r_oob: [
    ['Out of bounds. Stroke and distance.', 'That is out. A penalty, and playing again.', 'Out of bounds, unfortunately.'],
    ['Out of bounds. That one is somebody else\'s problem now.', 'That is out. Stroke and distance, and a new ball.', 'Gone. We will not see that one again.'],
    ['Out of bounds. Stroke and distance, and a little dignity.', 'That is out. Again from the same spot, ideally a different swing.', 'O B. Hitting three, as they say.'],
  ],
  r_trees: [
    ['That caught the trees. {left} left.', 'Into the trees, and it finishes {left} away.', 'A touch of timber there. {left} to go.'],
    ['Off the tree! {left} left.', 'The trees got a hand on that one. {left} to go.', 'Timber. It finishes {left} out.'],
    ['Hit a tree. They are ninety percent air, apparently. {left} left.', 'Trees. {left} to go. The trees were not moving, to be fair.', 'Off the woodwork. {left} left.'],
  ],
  r_green_close: [
    ['On the green, {left} away. A real chance.', 'That is a fine shot. {left} from the hole.', 'Close. {left} left.'],
    ['Oh, that is lovely. {left} away.', '{left}! That is a kick-in. Nearly.', 'Stiff. {left} from the hole.'],
    ['{left} from the hole. Who are you, and what have you done with our player?', 'That is close: {left}. Now do not miss the putt.', '{left} away. Even this putt should be safe. Should.'],
  ],
  r_green_ok: [
    ['On the green, {left} from the hole.', 'Safely aboard. {left} left.', 'That finds the green. A putt of {left}.'],
    ['On the dance floor, {left} out.', 'Green in hand. {left} to the hole.', 'Putting from {left}. That will do nicely.'],
    ['On the green, {left} away. Three putts from there, at a guess.', 'On, {left} out. Technically a birdie chance. Technically.', 'The green. {left} left. Low bar, cleared.'],
  ],
  r_green_far: [
    ['On the green, but a long way off: {left}.', 'It is on, with {left} still to go.', 'A long putt to come. {left}.'],
    ['On the green, in a different postcode from the hole. {left}.', 'On the putting surface. {left} left, so bring a map.', 'That is on. {left} away, mind.'],
    ['On the green, {left} from the hole. A three-putt waiting to happen.', '{left} away. On the same green as the flag, at least.', 'On, {left} out. Do not count on two putts.'],
  ],
  r_short: [
    ['That misses the green. {left} left.', 'Not on the green. {left} to the pin.', 'It comes up short of the target. {left} to go.'],
    ['Missed the green. {left} left, and a chance to be a hero.', 'Not quite. {left} to go.', 'The green was that way. {left} left.'],
    ['Missed the green. Big target, too. {left} left.', 'No green. {left} to go.', 'That is not on the green. {left} left, and the chipping awaits.'],
  ],
  r_chip_close: [
    ['Nicely played. {left} left.', 'A good touch. {left} from the hole.', 'That is close. {left}.'],
    ['Oh, tidy. {left} left.', 'That is a lovely little shot. {left}.', 'Soft hands. {left} from the hole.'],
    ['A good chip. {left} left. Where has that been all day?', 'Close: {left}. Still has to hole it.', 'That is {left} away. Somebody had lessons.'],
  ],
  r_chip_poor: [
    ['Not the best. {left} still to go.', 'That leaves work to do: {left}.', '{left} left after that one.'],
    ['Hmm. {left} left.', 'That had other ideas. {left} to go.', 'More to do. {left}.'],
    ['Oh dear. {left} left.', 'That was a chip in name only. {left} to go.', '{left} left. It was closer before, nearly.'],
  ],
  r_putt_close: [
    ['Just misses. A tap-in left.', 'So close. {left} for the next.', 'It slides by. {left} left.'],
    ['Ooh. It looked at the hole and kept walking. {left} left.', 'Burned the edge. {left} to tidy up.', 'Robbed. {left} left.'],
    ['Missed. {left} left. Do not miss that one too.', 'It never looked like going in. {left} left.', 'No. {left} to go, and I would not call that a gimme.'],
  ],
  r_putt_miss: [
    ['That misses, and leaves {left}.', 'Not this time. {left} coming back.', 'It stays out. {left} left.'],
    ['No good. {left} left, and a little test.', 'That stayed up. {left} to go.', 'Not today. {left} still to do.'],
    ['Missed. {left} left, which is no formality either.', 'No. And {left} still to go.', 'That leaves {left}. This could get expensive.'],
  ],
  r_putt_poor: [
    ['That is a poor one. {left} left.', 'A long way off. {left} still to go.', 'That leaves a lot: {left}.'],
    ['Oh. {left} left. That is barely closer.', 'That one had no idea where the hole was. {left} left.', 'Still {left} away. We may be here a while.'],
    ['Dreadful. {left} left.', 'That is {left} away still. Was the hole the target?', 'A putt in the loosest sense. {left} to go.'],
  ],
  // -- holed
  h_ace: [
    ['It is in! A hole in one!', 'A hole in one! Extraordinary.'],
    ['It is in the hole! A hole in one! Drinks are on somebody!', 'A hole in one! I do not believe it!'],
    ['A hole in one. I have seen everything now.', 'In the hole. A hole in one. Nobody is going to believe this, least of all me.'],
  ],
  h_albatross: [
    ['An albatross! Three under par on one hole.', 'That is an albatross. You may never see another.'],
    ['An albatross! That is rarer than a hole in one!', 'Albatross! Somebody frame that scorecard!'],
    ['An albatross. From this player. Check the scoring.', 'Albatross. I demand an inquiry.'],
  ],
  h_eagle: [
    ['An eagle! Superb.', 'That is an eagle. Two under par for the hole.', 'Eagle. Wonderful golf.'],
    ['Eagle! Get in!', 'An eagle has landed!', 'That is an eagle, and it is worth the celebration.'],
    ['An eagle. I am told these happen.', 'Eagle. Do not let it go to your head.', 'An eagle. Even I have nothing to say. Almost.'],
  ],
  h_birdie: [
    ['A birdie.', 'That is a birdie. Well played.', 'In for birdie.'],
    ['Birdie! Lovely stuff.', 'That is a birdie, and a spring in the step.', 'A birdie. Circle it on the card.'],
    ['A birdie. A rare and precious thing.', 'Birdie. Quick, take a picture.', 'That is a birdie. Par must be feeling left out.'],
  ],
  h_par: [
    ['In for par.', 'A par.', 'That is a solid par.'],
    ['Par. Nothing wrong with that.', 'A tidy par.', 'Par. Steady as she goes.'],
    ['Par. Thrilling.', 'A par. We will take it and say nothing.', 'Par. Against all the evidence.'],
  ],
  h_bogey: [
    ['A bogey.', 'That is a bogey. One dropped.', 'In for bogey.'],
    ['Bogey. Could have been worse.', 'A bogey. We move on, quickly.', 'One over. Nobody saw that.'],
    ['Bogey. Business as usual.', 'A bogey. I had it down for more.', 'One over. The streak continues.'],
  ],
  h_double: [
    ['A double bogey.', 'That is a double. A costly hole.', 'In for a double bogey.'],
    ['Double bogey. Let us never speak of it.', 'A double. The next hole cannot come soon enough.', 'Two over. It happens to the best, and also to us.'],
    ['Double bogey. And it felt like more.', 'A double. I ran out of fingers.', 'Two over. On to the next disaster.'],
  ],
  h_worse: [
    ['In, finally, for {strokes}.', 'That is a {strokes}. A hole to forget.', 'A {strokes} there.'],
    ['{strokes}. We needed a bigger scorecard.', 'In for {strokes}. Still counts as exercise.', 'A {strokes}. The hole has won this one.'],
    ['{strokes}. I stopped watching a while ago.', 'A {strokes}. There are cricket scores lower than that.', '{strokes} strokes. Have you considered tennis?'],
  ],
  h_chipin: [
    ['Holed from off the green!', 'It is in! Holed it!'],
    ['It is in from off the green! No putter required!', 'Holed it! Who needs putting?'],
    ['Holed from off the green. Pure luck, and I will hear nothing else.', 'In the hole. It was going ten feet past, mind.'],
  ],
  // -- the driving range's games: a ball that scored well, one that scored, one that didn't, and the game over
  g_great: [
    ['That is a superb shot.', 'Right on the money.', 'You will not hit it better than that.', 'That is the shot of the game so far.'],
    ['Oh, yes! That is the one!', 'Get in! That is a beauty.', 'Somebody call the papers.', 'That is filthy. In a good way.'],
    ['Well, that was unexpected.', 'A good one. I shall need a moment.', 'Even the range is surprised.', 'That was good. Suspiciously good.'],
  ],
  g_ok: [
    ['That scores.', 'On the board.', 'A useful one.', 'That will count.'],
    ['That will do nicely.', 'Points are points.', 'Not pretty, but it is on the board.', 'We will take that.'],
    ['It counts. Barely.', 'Something, at least.', 'The bare minimum, achieved.', 'On the board, somehow.'],
  ],
  g_bad: [
    ['Nothing for that one.', 'That does not count.', 'No score there.', 'That one gets away.'],
    ['Nope. Nothing doing.', 'That one is best forgotten.', 'A swing and a miss, more or less.', 'The target was over there.'],
    ['Nothing. As expected.', 'No score. What a surprise.', 'That was aimed at something, presumably.', 'A wasted ball.'],
  ],
  g_over: [
    ['And that is the game.', 'That is the end of that one.', 'Game over. A decent effort.'],
    ['And that is your lot. Good game.', 'That is the game. Nobody was hurt.', 'All done. Same again?'],
    ['That is the game, thankfully.', 'It is over. We can all go home.', 'Game over. The targets are relieved.'],
  ],
  g_best: [
    ['And that is a new best.', 'A new best score. Well played.'],
    ['A new best! Frame it!', 'New best! The crowd, such as it is, goes wild.'],
    ['A new best. The bar was low, mind.', 'A new best. Do not let it change you.'],
  ],
  h_longputt: [
    ['Holed it, from {from}!', 'A long one drops, from {from}!'],
    ['From {from}, and in! Never in doubt!', 'It is in from {from}! Take a bow!'],
    ['In from {from}. The hole got in the way.', 'Holed from {from}. That was going off the green.'],
  ],
};

// ---- the analyst's word after the lead's (two commentators): [serious, funny, mean]
const ANALYST = {
  i_hole: [
    ['A good drive sets this one up.', 'Position matters more than length here.', 'Keep it in play and this hole gives chances.'],
    ['My advice: hit it well. You are welcome.', 'The fairway is the green bit in the middle.', 'I have played this hole in my head and made birdie.'],
    ['I have seen the scorecard. Expectations are being managed.', 'There is trouble here, and it will be found.', 'The course record is safe.'],
  ],
  r_fairway: [
    ['That is the place to be coming in from.', 'Everything gets easier from the fairway.', 'A good angle from there.'],
    ['The hard part is done. Allegedly.', 'From there, anything is possible. Anything.', 'The fairway. We love to see it.'],
    ['Now watch the next one undo it.', 'No more excuses from there.', 'A waste of a good lie, I suspect.'],
  ],
  r_bigdrive: [
    ['That takes the trouble out of play.', 'That is a serious advantage.', 'Just a short one left after that.'],
    ['I felt that one from here.', 'That ball has a family.', 'Somebody check the ball for damage.'],
    ['Drive for show, as they say.', 'Long is the easy bit.', 'A short shot left to make a mess of.'],
  ],
  r_rough: [
    ['The lie will decide what comes next.', 'Hard to control the spin from there.', 'That makes the next one a guess.'],
    ['It will come out like a startled pheasant.', 'Bring a strong wrist.', 'The rough giveth nothing.'],
    ['It was a wide fairway.', 'The ball is happier there, I think. Used to it.', 'I would say unlucky, but no.'],
  ],
  r_sand: [
    ['Depends on the lie, but that is playable.', 'A decent player expects to get that close.', 'Take plenty of sand and commit.'],
    ['Just open the face and pray.', 'The bunker has been lonely.', 'At least the view is nice from down there.'],
    ['One to get out would be a result.', 'I would take a drop, and I am not allowed to.', 'A decent player gets that close. So.'],
  ],
  r_water: [
    ['That one hurts. It was the wrong miss.', 'A drop, and it is all about limiting the damage now.', 'That is the one place not to go.'],
    ['It did skip once. Credit where it is due.', 'The water was only there the whole time.', 'A moment of silence for the ball.'],
    ['That is the fourth or fifth. I have stopped counting.', 'It was never in doubt.', 'The divers will be pleased.'],
  ],
  r_oob: [
    ['Nothing to do but hit it again.', 'That is the most expensive miss in golf.', 'The swing got quick there.'],
    ['It is in a better place now.', 'A provisional might be wise. And another after that.', 'The white stakes are not a target.'],
    ['Three off the tee. Say it with me.', 'I would aim at the trouble. It seems to work in reverse.', 'Somewhere a window is nervous.'],
  ],
  r_trees: [
    ['A fortunate bounce, perhaps.', 'It could have gone anywhere off that.', 'The trees giveth and the trees taketh away.'],
    ['That tree has been standing there for a hundred years, to be fair.', 'A member\'s bounce.', 'Woodpecker of a shot.'],
    ['Big tree, small ball. Still found it.', 'The tree did not even flinch.', 'That is the best contact of the day.'],
  ],
  r_green_close: [
    ['Perfectly judged. That is the shot of the hole.', 'You cannot play it much better than that.', 'That is a real birdie chance now.'],
    ['I could hole that from here. I will not be asked to.', 'That is closer than my car is parked.', 'Give it. Go on, give it.'],
    ['Still time to miss it.', 'A blind squirrel, a nut, and so on.', 'I am told the putt still counts as a stroke.'],
  ],
  r_green_ok: [
    ['A good, safe shot. Two putts and move on.', 'Middle of the green is never wrong.', 'That is a makeable putt.'],
    ['Fairways and greens, the old boring way.', 'The flat stick comes out.', 'A putt with a chance. A small one.'],
    ['Two putts would be an achievement.', 'On the green and nowhere near. Classic.', 'I am already dreading the putt.'],
  ],
  r_green_far: [
    ['The first putt is all about pace.', 'Get this down in two and walk away happy.', 'Lagging it close is the whole job from there.'],
    ['That putt has a toll booth halfway.', 'Bring a sandwich for the walk.', 'It is a putt in the same sense that a marathon is a jog.'],
    ['Three putts is the par from there.', 'I would chip it.', 'On the green. Just.'],
  ],
  r_short: [
    ['That leaves a tricky up and down.', 'Not much green to work with from there.', 'A good chip still saves it.'],
    ['The short game gets a run-out.', 'Time for some wedge magic.', 'Up and down from there and all is forgiven.'],
    ['Up and down? I would not bet on up.', 'The green is enormous. Enormous.', 'And now the chipping. Look away.'],
  ],
  r_chip_close: [
    ['Great hands. That saves the hole.', 'That is the short game doing its job.', 'Beautifully judged.'],
    ['That is the shot you tell people about.', 'Tour quality. Which tour, I will not say.', 'Butter.'],
    ['Where was that on the last hole?', 'Do not look so surprised.', 'One good chip does not make a summer.'],
  ],
  r_putt_close: [
    ['Good pace, just the wrong line.', 'It had the speed. A fraction more break than it looked.', 'Nothing wrong with that effort.'],
    ['The hole moved. I saw it.', 'That was in, right up until it was not.', 'A lip-reader of a putt.'],
    ['The hole is four and a quarter inches wide. Generous, really.', 'It was never on line.', 'Now for the one coming back.'],
  ],
  r_putt_poor: [
    ['That got away. The pace was all wrong.', 'A lot of work left after that.', 'Hard to read that one, clearly.'],
    ['Were the eyes open?', 'It is a putter, not a driver.', 'I think that was hit with the wrong end.'],
    ['I have seen better putting at the windmill hole.', 'Three putts is now the ambitious outcome.', 'That is not a read. That is a guess.'],
  ],
  g_great: [
    ['That is as good as it gets.', 'Perfect distance, perfect line.', 'That is tournament quality.'],
    ['I am keeping that one.', 'Do that again. Go on.', 'That deserves a lap of honour.'],
    ['Do it twice and I will be impressed.', 'A fluke, until proven otherwise.', 'Luck is a skill too, I suppose.'],
  ],
  g_bad: [
    ['Reset and go again.', 'The next one matters more.', 'A little quick from the top there.'],
    ['We do not talk about that one.', 'That ball had its own plans.', 'A practice swing with a ball in the way.'],
    ['There are more balls. Sadly.', 'I have seen enough.', 'The range is very wide, and yet.'],
  ],
  g_best: [
    ['That is real progress.', 'The practice is paying off.', 'A score to be proud of.'],
    ['Personal best! Drinks all round!', 'Peaked. It is all downhill now.', 'Write the date down.'],
    ['A personal best, and still nothing to brag about.', 'Enjoy it. It will not last.', 'Improving from a low base is still improving.'],
  ],
  h_eagle: [
    ['Two perfect shots and a putt. That is how it is done.', 'That is a huge swing on the card.', 'Golf of the very highest order.'],
    ['I am keeping that scorecard.', 'It is all downhill from here, enjoy it.', 'I taught them everything they know.'],
    ['An administrative error, surely.', 'Enjoy it. The next hole is coming.', 'I will need to see that again. Several times.'],
  ],
  h_birdie: [
    ['Well earned. That was set up by the approach.', 'That is how to take a chance.', 'A good hole, start to finish.'],
    ['One under and insufferable about it.', 'Birdies are like buses.', 'Write it down before anyone objects.'],
    ['The first of... well, the first.', 'It will be given back shortly.', 'Do not get comfortable.'],
  ],
  h_par: [
    ['Nothing wrong with par.', 'That keeps the round moving.', 'A par never hurt anyone.'],
    ['Pars are the vegetables of golf.', 'Boring. Lovely.', 'A par, and nobody got hurt.'],
    ['A par. I had to check the card twice.', 'Dull, and for once I approve.', 'We will take it and run.'],
  ],
  h_bogey: [
    ['One slip cost a shot there.', 'It could easily have been a par.', 'Plenty of holes to get that back.'],
    ['A bogey is just a par with a story.', 'One over, but done with style.', 'We have all been there. Often.'],
    ['A bogey is the good outcome these days.', 'That felt inevitable from the tee.', 'Par was never in the conversation.'],
  ],
  h_double: [
    ['That got away quickly.', 'One mistake became two.', 'Put it behind you and go again.'],
    ['Double the bogey, double the fun.', 'The hole fought back.', 'I blame the ball.'],
    ['And that was one of the easier holes.', 'It could have been worse. I do not see how, but it could.', 'The handicap is earning its keep.'],
  ],
  h_worse: [
    ['A hole to write off. It happens.', 'Nothing went right there.', 'Just get to the next tee.'],
    ['We do not need to count them all, do we?', 'At that point you are just visiting the hole.', 'Still under double figures. Is it?'],
    ['I have run out of fingers.', 'The scorer has asked for a break.', 'There is a perfectly good driving range.'],
  ],
};

// Which of the lead's lines are worth a word when only the highlights are wanted
const HIGHLIGHT = new Set(['f_water', 'f_oob', 'f_holing', 'r_water', 'r_oob', 'r_green_close', 'r_bigdrive', 'h_ace', 'h_albatross', 'h_eagle', 'h_birdie', 'h_double', 'h_worse', 'h_chipin', 'h_longputt', 'g_great', 'g_over', 'g_best']);

// ---- the words

const YD = 1.0936133, FT = 3.2808399;
const BIG_DRIVE = 229;   // (metres: 250 yards, a long one for most who play)
// A distance as it's said: on and round the green in feet (metres, in metric), further off in yards
export function distanceWords(m, metric, near = m < 30) {
  if (!Number.isFinite(m) || m < 0) return '';
  if (metric) {
    if (near && m < 1) return `${Math.max(10, Math.round(m * 10) * 10)} centimetres`;
    const n = Math.round(m);
    return `${n} ${n === 1 ? 'metre' : 'metres'}`;
  }
  if (near) {
    const ft = m * FT;
    if (ft < 1.5) return 'a foot';
    return `${Math.round(ft)} feet`;
  }
  const n = Math.round(m * YD);
  return `${n} ${n === 1 ? 'yard' : 'yards'}`;
}

let recent = { round: '', keys: {} };
// One of a key's lines in the mood, its {words} filled in - not one of the last few said, and none
// whose words aren't known
function pick(bank, key, mood, words, round, random) {
  const lines = bank[key]?.[MOODS.indexOf(mood)];
  if (!lines) return '';
  if (recent.round !== round) recent = { round, keys: {} };
  const can = lines.map((l, i) => i).filter((i) => [...lines[i].matchAll(/\{(\w+)\}/g)].every((m) => words[m[1]] !== undefined && words[m[1]] !== ''));
  if (!can.length) return '';
  const id = `${bank === LEAD ? 'L' : 'A'}|${key}|${mood}`;
  const last = recent.keys[id] || [];
  const fresh = can.filter((i) => !last.includes(i));
  const from = fresh.length ? fresh : can;
  const i = from[Math.min(from.length - 1, Math.floor(random() * from.length))];
  recent.keys[id] = [...last, i].slice(-Math.max(1, can.length - 1));
  return lines[i].replace(/\{(\w+)\}/g, (_, k) => String(words[k]));
}

const surface = (s) => {
  const v = String(s || '').toLowerCase();
  return /green/.test(v) && !/fringe|collar/.test(v) ? 'green' : /sand|bunker/.test(v) ? 'sand' : /water/.test(v) ? 'water' : /rough|fescue|heather|scrub|waste|native/.test(v) ? 'rough'
    : /fairway|fringe|collar|tee/.test(v) ? 'fairway' : /tee/.test(v) ? 'tee' : 'other';
};

// What a shot was, and what's worth saying of it: { flight, rest } keys of the lead's lines ('' none)
export function shotKeys(f) {
  const from = /tee/i.test(String(f.from || '')) ? 'tee' : surface(f.from);
  const end = f.result === 'water' ? 'water' : f.result === 'oob' ? 'oob' : surface(f.finish);
  const before = Number(f.toPinBefore), after = Number(f.toPinAfter), total = Number(f.total) || 0;
  const putt = from === 'green';
  const drive = from === 'tee' && Number(f.par) >= 4;
  const chip = !putt && before < 40;
  const holed = f.result === 'holed';
  let flight = '', rest = '';
  if (putt) {
    // (a putt's said nothing of till it stops - or drops: the game's holed line)
    if (!holed) rest = after < 1 ? 'r_putt_close' : after < Math.max(2.5, before * 0.25) ? 'r_putt_miss' : 'r_putt_poor';
    return { flight, rest, putt, drive, chip, holed };
  }
  const air = Number(f.flightSeconds) || 0;
  if (holed) flight = air > 2 ? 'f_holing' : '';
  else if (end === 'water') flight = 'f_water';
  else if (end === 'oob') flight = 'f_oob';
  else if (air > 3 && end === 'sand') flight = 'f_sand';
  else if (air > 3 && drive && total >= BIG_DRIVE && end === 'fairway') flight = 'f_long';
  else if (air > 3 && (end === 'green' ? after < 10 : end === 'fairway' && drive)) flight = 'f_good';
  if (holed) rest = '';
  else if (end === 'water') rest = 'r_water';
  else if (end === 'oob') rest = 'r_oob';
  else if (end === 'green') rest = chip ? (after < 2 ? 'r_chip_close' : after < 6 ? 'r_green_ok' : 'r_chip_poor') : after < 3 ? 'r_green_close' : after < 10 ? 'r_green_ok' : 'r_green_far';
  else if (f.tree) rest = 'r_trees';
  else if (end === 'sand') rest = 'r_sand';
  else if (chip) rest = 'r_chip_poor';
  else if (!drive && before < 230 && after < 45) rest = 'r_short';   // (went for the green, and missed it)
  else if (end === 'fairway') rest = drive && total >= BIG_DRIVE ? 'r_bigdrive' : 'r_fairway';
  else rest = 'r_rough';
  return { flight, rest, putt, drive, chip, holed };
}

// A holed ball's lines: its score's, and before it a word on a long putt or one holed from off the green
export function holedKeys(f) {
  const strokes = Number(f.strokes), par = Number(f.par), d = strokes - par;
  const score = strokes === 1 ? 'h_ace' : d <= -3 ? 'h_albatross' : d === -2 ? 'h_eagle' : d === -1 ? 'h_birdie' : d === 0 ? 'h_par' : d === 1 ? 'h_bogey' : d === 2 ? 'h_double' : 'h_worse';
  const last = Number(f.lastShot);
  const how = strokes === 1 || !(last > 0) ? '' : f.fromGreen ? (last >= 7.5 ? 'h_longputt' : '') : 'h_chipin';
  return { how, score };
}

// A range game's ball, from what the game says of it on screen: g_great, g_ok or g_bad
export function rangeKey(say) {
  const s = String(say || '');
  if (/in the hole|bullseye|knocked it down|so far!|closest!|on the full/i.test(s)) return 'g_great';
  if (/doesn't count|no points|missed|off the (range|course|green)|out of the grid|pond|^nobody/i.test(s)) return 'g_bad';
  return s.trim() ? 'g_ok' : '';
}

// ("Sam (Team A)" -> "Sam": a name as it's said)
const spoken = (name) => String(name || '').replace(/\s*\(.*$/, '').replace(/[^\p{L}\p{N} .'-]/gu, '').trim().slice(0, 30);

// The lines for what's happened: { lines: [{ at, who, voice, text }] }
//   event  "intro" { hole, par, length, first }, "shot" { from, finish, result, par, toPinBefore, toPinAfter,
//          carry, total, flightSeconds, tree }, "holed" { strokes, par, fromGreen, lastShot } - lengths in metres
//   mood   serious, funny, mean      count  1 or 2 commentators      level  all, highlights (off: none)
//   voices the lead's and the analyst's ('' for the usual ones)
export function commentaryScript({ event, round, id, mood, count, level, voices, facts, metric, name, random = Math.random } = {}) {
  const f = facts || {};
  const m = MOODS.includes(mood) ? mood : 'serious';
  const two = Number(count) === 2;
  const some = level === 'highlights';
  if (level === 'off') return { lines: [] };
  const voice = [voiceId((Array.isArray(voices) && voices[0]) || LEAD_VOICE), voiceId((Array.isArray(voices) && voices[1]) || ANALYST_VOICE)];
  const rnd = String(round || '');
  // (asked again for the same thing - the line of the moment's request got here first: the same lines)
  const before = seen.round === rnd && id !== undefined && id !== null ? seen.events.find((e) => e.id === String(id)) : null;
  if (before?.lines) return { lines: before.lines, mood: m };
  const who = spoken(name);
  const words = { name: who, hole: f.hole, par: f.par, strokes: f.strokes };
  // (several players: the turn's changed since the last shot the commentators saw)
  if (seen.round !== rnd) seen = { round: rnd, events: [] };
  const turn = !!who && event === 'shot' && who !== seen.player;
  if (event === 'shot') seen.player = who;
  const lines = [];
  const say = (at, key, bank = LEAD) => {
    if (!key || (some && bank === LEAD && !HIGHLIGHT.has(key))) return false;
    const text = pick(bank, key, m, words, rnd, random);
    if (text) lines.push({ at, who: bank === LEAD ? 0 : 1, voice: voice[bank === LEAD ? 0 : 1], text });
    return !!text;
  };
  // (the analyst: after a line of the lead's, and not after every one - two voices on every shot wears thin)
  const reply = (at, key, chance) => { if (two && ANALYST[key] && random() < chance) say(at, key, ANALYST); };

  if (event === 'intro') {
    words.len = distanceWords(Number(f.length), !!metric, false);
    if (say('now', f.first ? 'i_first' : 'i_hole')) reply('now', 'i_hole', 0.6);
  } else if (event === 'shot') {
    const k = shotKeys(f);
    words.left = distanceWords(Number(f.toPinAfter), !!metric);
    words.carry = distanceWords(Number(f.carry), !!metric, false);
    words.total = distanceWords(Number(f.total), !!metric, false);
    if (turn && !some) say('flight', 'n_shot');
    say('flight', k.flight);
    if (say('rest', k.rest)) reply('rest', k.rest, HIGHLIGHT.has(k.rest) ? 0.9 : 0.5);
  } else if (event === 'holed') {
    const k = holedKeys(f);
    words.from = distanceWords(Number(f.lastShot), !!metric);
    if (who && !some) say('now', 'h_who');
    say('now', k.how);
    if (say('now', k.score)) reply('now', k.score, HIGHLIGHT.has(k.score) ? 0.9 : 0.5);
  }
  else if (event === 'range') {
    // (a ball in one of the range's games: a word as it stops, then the game's end)
    const k = rangeKey(f.say);
    if (say('now', k)) reply('now', k, k === 'g_great' ? 0.8 : 0.4);
    if (f.over && say('now', f.newBest ? 'g_best' : 'g_over')) reply('now', f.newBest ? 'g_best' : '', 0.8);
  }
  remember(rnd, event, id, f, lines, !!metric, who);
  return { lines, mood: m };
}

// ---- the round so far, as the commentators have seen it (one round's: a new one starts it again)

let seen = { round: '', events: [] };
function remember(round, event, id, f, lines, metric, player = '') {
  if (seen.round !== round) seen = { round, events: [] };
  const key = String(id ?? '');
  if (key && seen.events.some((e) => e.id === key)) return;
  const e = { id: key, event, player, hole: Number(f.hole) || 0, par: Number(f.par) || 0, lines, said: lines.filter((l) => l.who === 0).map((l) => l.text) };
  if (event === 'shot') {
    const k = shotKeys(f);
    Object.assign(e, { kind: k.putt ? 'putt' : k.drive ? 'drive' : k.chip ? 'chip' : 'approach', key: k.rest || k.flight || (k.holed ? 'holed' : ''), from: String(f.from || '').toLowerCase(), finish: f.result === 'water' ? 'water' : f.result === 'oob' ? 'out of bounds' : f.result === 'holed' ? 'the hole' : String(f.finish || '').toLowerCase(),
      total: distanceWords(Number(f.total), metric, k.putt), before: distanceWords(Number(f.toPinBefore), metric), left: f.result === 'holed' ? '' : distanceWords(Number(f.toPinAfter), metric), tree: !!f.tree });
  } else if (event === 'holed') Object.assign(e, { strokes: Number(f.strokes) || 0, key: holedKeys(f).score });
  seen.events.push(e);
  if (seen.events.length > 400) seen.events.splice(0, seen.events.length - 400);
}

const SCORE = { h_ace: 'a hole in one', h_albatross: 'an albatross', h_eagle: 'an eagle', h_birdie: 'a birdie', h_par: 'a par', h_bogey: 'a bogey', h_double: 'a double bogey', h_worse: 'worse than a double bogey' };
const toPar = (n) => (n === 0 ? 'level par' : `${Math.abs(n)} ${n > 0 ? 'over' : 'under'} par`);
// The round in a few lines, for the model: the score, what's gone wrong and right, this hole's shots
export function roundSoFar(round, player = '') {
  if (seen.round !== String(round || '')) return '';
  const ev = seen.events.filter((e) => (e.player || '') === player && (e.event === 'shot' || e.event === 'holed'));
  const out = [];
  const holes = ev.filter((e) => e.event === 'holed');
  if (holes.length) {
    const over = holes.reduce((a, e) => a + e.strokes - e.par, 0);
    out.push(`Score: ${toPar(over)} after ${holes.length} ${holes.length === 1 ? 'hole' : 'holes'}. Hole by hole: ${holes.slice(-9).map((e) => `hole ${e.hole} (par ${e.par}) ${e.strokes}`).join(', ')}.`);
  } else out.push('No hole finished yet.');
  const shots = ev.filter((e) => e.event === 'shot');
  const n = (f) => shots.filter(f).length;
  const drives = n((e) => e.kind === 'drive'), fair = n((e) => e.kind === 'drive' && (e.key === 'r_fairway' || e.key === 'r_bigdrive'));
  const tally = [];
  if (drives) tally.push(`${fair} of ${drives} fairways hit`);
  const water = n((e) => e.key === 'r_water'), oob = n((e) => e.key === 'r_oob'), sand = n((e) => e.key === 'r_sand'), trees = n((e) => e.tree);
  if (water) tally.push(`${water} in the water`);
  if (oob) tally.push(`${oob} out of bounds`);
  if (sand) tally.push(`${sand} in bunkers`);
  if (trees) tally.push(`${trees} off trees`);
  // (three putts or more on a hole: the putts of each hole that's been finished)
  const three = holes.filter((h) => shots.filter((e) => e.hole === h.hole && e.kind === 'putt').length >= 3).length;
  if (three) tally.push(`${three} ${three === 1 ? 'hole' : 'holes'} with three putts or more`);
  if (tally.length) out.push(`So far today: ${tally.join(', ')}.`);
  const last = ev[ev.length - 1];
  const here = last ? shots.filter((e) => e.hole === last.hole) : [];
  if (here.length) out.push(`This hole (${last.hole}, par ${last.par}), shot by shot: ${here.map((e, i) => `${i + 1}. ${e.kind} of ${e.total} from the ${e.from}, finishing in ${e.finish}${e.left ? `, ${e.left} from the hole` : ''}${e.tree ? ' (off a tree)' : ''}`).join('; ')}.`);
  return out.join('\n');
}

const MOOD_HOW = {
  serious: 'You sound like a respected television golf analyst: measured, knowledgeable, understated.',
  funny: 'You are the funny one in the booth: dry, quick, affectionate. A joke that comes from what actually happened, never a stock gag.',
  mean: "You are merciless about the player's golf: sarcastic, withering, deadpan. Roast the golf and only the golf - never the person's looks, body, intelligence, family or anything else about them. No swearing, no slurs.",
};
const colourSystem = (mood, two) => `You are ${two ? 'the analyst, the second of two commentators' : 'the commentator'} on a golf simulator's broadcast of one player's round. ${MOOD_HOW[mood]}

You will be told the round so far and what has just happened${two ? ', and what the lead commentator is saying about it' : ', and what you have just said about it'}. Write the one thing you say next.

- One sentence, 18 words at most. It is spoken aloud by a text-to-speech voice: plain words, no lists, no symbols, no quotation marks, no stage directions.
- Add something: a pattern in the round, what this does to the score, what the shot left, what comes next. Never repeat what was just said, and do not restate the distance it gave.
- Use only what you are told. Do not invent a name, a club, a course, a crowd, a wind or a number you were not given.
- Speak about the player in the third person: by the name you are given, if you are given one, else "this player" or "they". Never a pronoun that assumes their sex.
- Just the sentence, nothing before or after it.`;

// The model's sentence made safe to say: one or two short sentences of plain words, or '' if it isn't that
export function colourLine(text) {
  let t = String(text || '').replace(/<think>[\s\S]*?<\/think>/g, ' ').replace(/[\r\n]+/g, ' ').replace(/[*_#`~<>\[\]{}|\\]/g, '').replace(/^\s*(analyst|commentator|lead)\s*:\s*/i, '').replace(/^[\s"'“”‘’]+|[\s"'“”‘’]+$/g, '').replace(/\s+/g, ' ').trim();
  if (!t) return '';
  // (the first sentence, and a second if both are short)
  const parts = t.match(/[^.!?]+[.!?]+/g) || [`${t}.`];
  t = parts[0].trim();
  if (parts[1] && (t.length + parts[1].length) <= 120) t = `${t} ${parts[1].trim()}`;
  if (t.length < 8 || t.length > 170 || !/[a-z]/i.test(t) || /https?:|www\./i.test(t)) return '';
  return t;
}

// A line of the moment, written by a model: { text, who, voice, source, ms }, or {} for none (no model,
// nothing worth a word, written too slowly). Asked for with the same words as the script it goes with
// (the same id), as the ball is struck or drops
//   brain  who writes: auto, claude, local (the caddie's own setting) - plain: nobody
export async function commentaryColour({ event, round, id, mood, count, level, voices, facts, metric, name, brain, random = Math.random, write = caddieWrite, waitMs = 9000 } = {}) {
  const f = facts || {};
  if (level === 'off' || brain === 'plain' || (event !== 'shot' && event !== 'holed')) return {};
  const m = MOODS.includes(mood) ? mood : 'serious';
  const two = Number(count) === 2;
  const key = event === 'shot' ? (() => { const k = shotKeys(f); return k.rest || k.flight; })() : holedKeys(f).score;
  if (!key) return {};   // (a holed shot's own line comes with the score)
  const notable = HIGHLIGHT.has(key);
  // (the highlights only: only those; every shot: those, and two in three of the rest - a line of the
  // moment on every single shot is too much talk)
  if (!notable && (level === 'highlights' || random() >= 0.67)) return {};
  const rnd = String(round || '');
  // (the script for this goes first, if it hasn't yet: what the lead says of it, and the round's memory)
  if (!(seen.round === rnd && seen.events.some((e) => e.id === String(id ?? '\u0000')))) commentaryScript({ event, round, id, mood, count, level, voices, facts, metric, name, random });
  const mine = seen.events.find((e) => e.id === String(id ?? '')) || seen.events[seen.events.length - 1];
  const what = event === 'shot'
    ? `Just now: ${mine?.kind === 'approach' ? 'an approach' : `a ${mine?.kind || 'shot'}`} of ${mine?.total || 'some distance'} from the ${mine?.from || 'fairway'}, with ${mine?.before || 'some way'} to the hole before it. It finished in ${mine?.finish || 'play'}${mine?.left ? `, ${mine.left} from the hole` : ''}${mine?.tree ? ', after hitting a tree' : ''}.${f.result === 'water' || f.result === 'oob' ? ' That costs a penalty stroke.' : ''}`
    : `Just now: the ball is holed. ${Number(f.strokes)} strokes on hole ${Number(f.hole)}, a par ${Number(f.par)}: ${SCORE[key] || 'a score'}.`;
  const said = mine?.said?.length ? `${two ? 'The lead commentator says' : 'You have just said'}: "${mine.said.join(' ')}"` : '';
  const player = spoken(name);
  const user = [player ? `The player: ${player} (one of several playing; this is ${player}'s round only).` : '', `The round so far:\n${roundSoFar(rnd, player) || 'Just started.'}`, what, said, 'Your line:'].filter(Boolean).join('\n\n');
  const t0 = Date.now();
  let timer;
  const a = await Promise.race([
    Promise.resolve().then(() => write({ system: colourSystem(m, two), user, brain })).catch((err) => ({ why: err.message })),
    new Promise((r) => { timer = setTimeout(() => r({ why: 'too slow' }), waitMs); }),
  ]);
  clearTimeout(timer);
  const text = colourLine(a?.text);
  if (!text) return { why: a?.why || 'nothing sayable written' };
  const who = two ? 1 : 0;
  return { text, who, voice: voiceId((Array.isArray(voices) && voices[who]) || (who ? ANALYST_VOICE : LEAD_VOICE)), source: a.source, ms: Date.now() - t0 };
}

// (for the test: every line there is)
export const commentaryBank = { LEAD, ANALYST, MOODS };
