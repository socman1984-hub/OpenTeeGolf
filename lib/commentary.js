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
// has gone by, the game says it instead of the analyst's stock word - after a written exchange, at its end,
// never in the middle of one (or after the lead's, with one commentator). Too late, or no model: the stock
// lines stand, and nothing's missed.
// Or the model writes most of it (commentaryTalk): the hole's introduction, what came of a shot and the
// score, as a sentence or an exchange between the two, different every round. The stock lines are still
// chosen, and said when the model isn't there, is too slow or writes something that can't be said; the calls
// while the ball's in the air are always stock ones, since there's no time to write those. Claude writes the
// whole of it; a small model on this computer gets facts wrong when it calls a shot itself, and is slower, so
// there the lead's stock call stands and the model writes what's said back.
// Two commentators mostly talk in exchanges written as one piece (lib/commentary-talk.js), so the analyst
// answers what the lead said; the round is remembered (the third ball in the water gets a word of its
// own); and the big moments are said quicker, the game making them a touch higher and louder.
// A shot is judged by the player's level (levelOf): the game's "Judge me as", or their own handicap. The
// same ball 35 feet from the pin from 200 yards is a fine one for a 20 handicap and an ordinary one for a
// professional; a bogey where a stroke is given is a good score. The model is told the level too.
// Under them, the crowd (public/sounds/crowd, CC0 recordings: NOTICE.md): applause for a good one, a roar
// for the big ones, a groan for the water - each said with the script, played by the game on its moment.

import { voiceId, voiceName } from './voice.js';
import { recordedHas, recordedVoice } from './recorded.js';
import { RECORDED } from './commentary-recorded.js';
import { TALK, RECALLS } from './commentary-talk.js';
import { caddieWrite } from './caddie.js';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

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
    ['Hole {hole}, par {par}, {len}. Par is more of a suggestion today.', 'Hole {hole}. {len}. This could take a while.', 'Par {par}, {len}. I wouldn\'t get attached to that number.'],
  ],
  i_first: [
    ['Welcome along. We start at hole {hole}, a par {par} of {len}.', 'Good to have you with us. Hole {hole}, par {par}, {len}.'],
    ['Welcome! Hole {hole}, par {par}, {len}. Everybody is level par, and it\'ll never be this good again.', 'Here we go. Hole {hole}, par {par}, {len}. Optimism is at its peak.'],
    ['Welcome. Hole {hole}, par {par}, {len}. Enjoy the scorecard while it\'s clean.', 'Here we go: hole {hole}, par {par}, {len}. Expectations are low and I suggest they stay there.'],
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
    ['That looks good.', 'Nicely struck.', 'On a good line.', 'That\'s a solid strike.'],
    ['Oh, that\'s a proper golf shot.', 'Look at that. Somebody has been practising.', 'That one came out of the middle.'],
    ['Well, well. An actual golf shot.', 'I didn\'t see that coming. That\'s good.', 'Even a stopped clock, as they say. That\'s a fine strike.'],
  ],
  f_long: [
    ['That\'s a big one.', 'Hit hard, and hit well.', 'That\'s a long way up there.'],
    ['That has gone into orbit.', 'Somebody had their breakfast this morning.', 'That ball is going to need a passport.'],
    ['All that power. Shame about the rest of the game.', 'Long. For once, in the right direction too.', 'That\'s a big hit. Don\'t get used to it.'],
  ],
  f_water: [
    ['That\'s heading for the water.', 'This could be wet.', 'That\'s in trouble. Water down there.'],
    ['Oh dear. That one has packed a swimsuit.', 'That\'s heading for the water, and it isn\'t slowing down.', 'I hope that ball can swim.'],
    ['Water. Naturally.', 'That\'s going in the water, and nobody is surprised.', 'Straight at the water. Remarkable accuracy, in its way.'],
  ],
  f_oob: [
    ['That\'s well off line. It may be out of bounds.', 'That\'s in real trouble.', 'That\'s drifting a long way off line.'],
    ['That\'s leaving the property.', 'That one is off to see the neighbours.', 'Oh, that\'s going somewhere golf isn\'t played.'],
    ['That\'s gone. Reload.', 'Out of bounds. Out of the county, possibly.', 'That\'s so far off line it\'s on another course.'],
  ],
  f_sand: [
    ['That could find the sand.', 'That\'s heading for the bunker.', 'Bunker in play here.'],
    ['That\'s going to the beach.', 'Bucket and spade time.', 'That has the bunker in its sights.'],
    ['Bunker. Of course.', 'Heading for the sand, right where it was aimed, apparently.', 'That\'s finding the bunker like it\'s paid to.'],
  ],
  f_holing: [
    ['This is right at it.', 'This looks very, very good.', 'Tracking the flag all the way.'],
    ['Hang on. This is all over the flag.', 'This is covering the flag. Be the right club!', 'Oh, this has a chance. This really has a chance.'],
    ['This is at the flag. By accident, surely.', 'That\'s all over the pin. I\'m as shocked as you are.', 'Right at it. Check for witnesses.'],
  ],
  // -- as it stops
  r_fairway: [
    ['Fairway. {left} left.', 'That\'s in the fairway, {left} from the pin.', 'Good position. {left} to go.'],
    ['Short grass! {left} left.', 'The fairway. Remember this feeling. {left} to go.', 'Fairway found, {left} out.'],
    ['Fairway. Mark the calendar. {left} left.', 'In the fairway, somehow. {left} to go.', 'That\'s the fairway. {left} left, and no excuses now.'],
  ],
  r_bigdrive: [
    ['{total}, and in the fairway. {left} left.', 'A drive of {total}. Just {left} to the pin.', 'That went {total}. Perfect position.'],
    ['{total}! In the fairway! {left} left.', '{total} and it\'s on the short grass. Show-off.', 'That travelled {total}. It\'ll want feeding. {left} left.'],
    ['{total}, in the fairway. Now comes the hard part: the next one.', '{total}. Finally something to tell people about. {left} left.', 'A drive of {total}. Savour it. {left} to go.'],
  ],
  r_rough: [
    ['That finishes in the rough, {left} away.', 'In the rough. {left} left.', 'Missed the fairway. {left} from there.'],
    ['In the rough, {left} out. The ball is at least well hidden.', 'The rough. {left} left, once it\'s found.', 'That\'s in the long stuff. {left} to go.'],
    ['Rough. The natural habitat. {left} left.', 'In the rough again, {left} out.', 'That\'s in the rough. The fairway was the wide green bit. {left} to go.'],
  ],
  r_sand: [
    ['That\'s in the bunker, {left} from the pin.', 'Bunkered. {left} left.', 'In the sand. {left} to go.'],
    ['On the beach, {left} from the pin.', 'In the bunker. {left} left, and bring a rake.', 'Sand. {left} to go.'],
    ['Bunker. {left} left. Might want to pack a lunch.', 'In the sand, {left} out. This could take a few.', 'Bunkered, {left} away. Lovely.'],
  ],
  r_water: [
    ['That\'s in the water. A penalty stroke.', 'Wet. That\'ll cost a shot.', 'In the hazard. One stroke penalty.'],
    ['Splash. That\'s a penalty.', 'And it is in the drink. One more on the card.', 'In the water. The fish are getting quite a collection.'],
    ['In the water. One stroke penalty, plus the cost of the ball.', 'Splash. As predicted.', 'Wet. Add one. I\'d start buying those balls in bulk.'],
  ],
  r_oob: [
    ['Out of bounds. Stroke and distance.', 'That\'s out. A penalty, and playing again.', 'Out of bounds, unfortunately.'],
    ['Out of bounds. That one is somebody else\'s problem now.', 'That\'s out. Stroke and distance, and a new ball.', 'Gone. We won\'t see that one again.'],
    ['Out of bounds. Stroke and distance, and a little dignity.', 'That\'s out. Again from the same spot, ideally a different swing.', 'O B. Hitting three, as they say.'],
  ],
  r_trees: [
    ['That caught the trees. {left} left.', 'Into the trees, and it finishes {left} away.', 'A touch of timber there. {left} to go.'],
    ['Off the tree! {left} left.', 'The trees got a hand on that one. {left} to go.', 'Timber. It finishes {left} out.'],
    ['Hit a tree. They\'re ninety percent air, apparently. {left} left.', 'Trees. {left} to go. The trees were not moving, to be fair.', 'Off the woodwork. {left} left.'],
  ],
  r_green_close: [
    ['On the green, {left} away. A real chance.', 'That\'s a fine shot. {left} from the hole.', 'Close. {left} left.'],
    ['Oh, that\'s lovely. {left} away.', '{left}! That\'s a kick-in. Nearly.', 'Stiff. {left} from the hole.'],
    ['{left} from the hole. Who are you, and what have you done with our player?', 'That\'s close: {left}. Now don\'t miss the putt.', '{left} away. Even this putt should be safe. Should.'],
  ],
  r_green_ok: [
    ['On the green, {left} from the hole.', 'Safely aboard. {left} left.', 'That finds the green. A putt of {left}.'],
    ['On the dance floor, {left} out.', 'Green in hand. {left} to the hole.', 'Putting from {left}. That\'ll do nicely.'],
    ['On the green, {left} away. Three putts from there, at a guess.', 'On, {left} out. Technically a birdie chance. Technically.', 'The green. {left} left. Low bar, cleared.'],
  ],
  r_green_far: [
    ['On the green, but a long way off: {left}.', 'It\'s on, with {left} still to go.', 'A long putt to come. {left}.'],
    ['On the green, in a different postcode from the hole. {left}.', 'On the putting surface. {left} left, so bring a map.', 'That\'s on. {left} away, mind.'],
    ['On the green, {left} from the hole. A three-putt waiting to happen.', '{left} away. On the same green as the flag, at least.', 'On, {left} out. Don\'t count on two putts.'],
  ],
  // (a good one for the player's level, if not a close one)
  r_green_good: [
    ['On the green from {before}. That\'s a very good shot. {left} left.', 'Well played. From {before}, that\'s {left} from the hole.', 'That\'s a quality strike from {before}. A putt of {left}.'],
    ['On the green from {before}! I\'d frame that one. {left} left.', 'From {before}, onto the dance floor. {left} out, and very welcome.', 'Now that\'s a golf shot. {left} left, putter in hand.'],
    ['On the green from {before}. I had a joke ready for a miss. {left} left.', 'That\'s genuinely good. I feel unwell. {left} to the hole.', 'From {before}, on the green. Somebody check the ball. {left} left.'],
  ],
  // (it missed the green, by not much, from a long way or a poor lie)
  r_near: [
    ['Just off the green. From {before}, that\'s a good effort. {left} left.', 'Not far away at all. {left} to the pin, and a simple chip.', 'That\'s well struck, and it\'s up beside the green. {left} left.'],
    ['So nearly on. From {before}, we\'ll take that. {left} left.', 'Knocking on the green\'s front door. {left} to go.', 'Parked right beside the green. {left} left.'],
    ['Next to the green. From {before}, I\'ll allow it. {left} left.', 'Close to the green. Closer than I had it. {left} to go.', 'Only just missed. I\'m almost disappointed. {left} left.'],
  ],
  r_short: [
    ['That misses the green. {left} left.', 'Not on the green. {left} to the pin.', 'It comes up short of the target. {left} to go.'],
    ['Missed the green. {left} left, and a chance to be a hero.', 'Not quite. {left} to go.', 'The green was that way. {left} left.'],
    ['Missed the green. Big target, too. {left} left.', 'No green. {left} to go.', 'That isn\'t on the green. {left} left, and the chipping awaits.'],
  ],
  r_chip_close: [
    ['Nicely played. {left} left.', 'A good touch. {left} from the hole.', 'That\'s close. {left}.'],
    ['Oh, tidy. {left} left.', 'That\'s a lovely little shot. {left}.', 'Soft hands. {left} from the hole.'],
    ['A good chip. {left} left. Where has that been all day?', 'Close: {left}. Still has to hole it.', 'That\'s {left} away. Somebody had lessons.'],
  ],
  r_chip_poor: [
    ['Not the best. {left} still to go.', 'That leaves work to do: {left}.', '{left} left after that one.'],
    ['Hmm. {left} left.', 'That had other ideas. {left} to go.', 'More to do. {left}.'],
    ['Oh dear. {left} left.', 'That was a chip in name only. {left} to go.', '{left} left. It was closer before, nearly.'],
  ],
  // (a long putt left close: never likely to drop, and well judged)
  r_lag: [
    ['Lovely pace from {before}. {left} left.', 'A fine lag putt. {left} to tidy up.', 'From {before}, that\'s beautifully judged. {left} left.'],
    ['All that way, and it stops right there. {left} left.', 'Parked it. {left} to go, from {before}.', 'That putt went through two time zones and still behaved. {left} left.'],
    ['From {before}, to there. Annoyingly good. {left} left.', 'Good pace. I\'d prepared for a three-putt. {left} to go.', 'A sensible putt. Who knew. {left} left.'],
  ],
  r_putt_close: [
    ['Just misses. A tap-in left.', 'So close. {left} for the next.', 'It slides by. {left} left.'],
    ['Ooh. It looked at the hole and kept walking. {left} left.', 'Burned the edge. {left} to tidy up.', 'Robbed. {left} left.'],
    ['Missed. {left} left. Don\'t miss that one too.', 'It never looked like going in. {left} left.', 'No. {left} to go, and I wouldn\'t call that a gimme.'],
  ],
  r_putt_miss: [
    ['That misses, and leaves {left}.', 'Not this time. {left} coming back.', 'It stays out. {left} left.'],
    ['No good. {left} left, and a little test.', 'That stayed up. {left} to go.', 'Not today. {left} still to do.'],
    ['Missed. {left} left, which is no formality either.', 'No. And {left} still to go.', 'That leaves {left}. This could get expensive.'],
  ],
  r_putt_poor: [
    ['That\'s a poor one. {left} left.', 'A long way off. {left} still to go.', 'That leaves a lot: {left}.'],
    ['Oh. {left} left. That\'s barely closer.', 'That one had no idea where the hole was. {left} left.', 'Still {left} away. We may be here a while.'],
    ['Dreadful. {left} left.', 'That\'s {left} away still. Was the hole the target?', 'A putt in the loosest sense. {left} to go.'],
  ],
  // -- holed
  h_ace: [
    ['It is in! A hole in one!', 'A hole in one! Extraordinary.'],
    ['It is in the hole! A hole in one! Drinks are on somebody!', 'A hole in one! I don\'t believe it!'],
    ['A hole in one. I\'ve seen everything now.', 'In the hole. A hole in one. Nobody is going to believe this, least of all me.'],
  ],
  h_albatross: [
    ['An albatross! Three under par on one hole.', 'That\'s an albatross. You may never see another.'],
    ['An albatross! That\'s rarer than a hole in one!', 'Albatross! Somebody frame that scorecard!'],
    ['An albatross. From this player. Check the scoring.', 'Albatross. I demand an inquiry.'],
  ],
  h_eagle: [
    ['An eagle! Superb.', 'That\'s an eagle. Two under par for the hole.', 'Eagle. Wonderful golf.'],
    ['Eagle! Get in!', 'An eagle has landed!', 'That\'s an eagle, and it\'s worth the celebration.'],
    ['An eagle. I\'m told these happen.', 'Eagle. Don\'t let it go to your head.', 'An eagle. Even I\'ve nothing to say. Almost.'],
  ],
  h_birdie: [
    ['A birdie.', 'That\'s a birdie. Well played.', 'In for birdie.'],
    ['Birdie! Lovely stuff.', 'That\'s a birdie, and a spring in the step.', 'A birdie. Circle it on the card.'],
    ['A birdie. A rare and precious thing.', 'Birdie. Quick, take a picture.', 'That\'s a birdie. Par must be feeling left out.'],
  ],
  h_par: [
    ['In for par.', 'A par.', 'That\'s a solid par.'],
    ['Par. Nothing wrong with that.', 'A tidy par.', 'Par. Steady as she goes.'],
    ['Par. Thrilling.', 'A par. We\'ll take it and say nothing.', 'Par. Against all the evidence.'],
  ],
  // (par, where the player's level gives them a stroke)
  h_par_good: [
    ['A par! That\'s a really good score on this hole.', 'In for par, and that\'s very well played.', 'Par. One to be proud of.'],
    ['Par! That\'s going on the fridge.', 'A par! Try to look like it happens all the time.', 'In for par! Strut to the next tee.'],
    ['Par. I\'ll need to see some paperwork.', 'A par, on this hole. I have no notes, and I hate that.', 'In for par. My script had a six in it.'],
  ],
  // (over par by no more than the strokes the player's level gives them there)
  h_ok: [
    ['In for {strokes}. A perfectly good score here.', 'A {score}, and no harm done at all.', 'That\'s {strokes}. A solid hole.'],
    ['A {score}, and a respectable one. {strokes} on the card.', 'In for {strokes}. We\'ll take that and skip away.', '{strokes}. Not bad at all. Quietly pleased with that.'],
    ['A {score}. By the standards of this round, a triumph.', 'In for {strokes}. Acceptable. I said it.', '{strokes}. I\'ve nothing to complain about, which is annoying.'],
  ],
  h_bogey: [
    ['A bogey.', 'That\'s a bogey. One dropped.', 'In for bogey.'],
    ['Bogey. Could have been worse.', 'A bogey. We move on, quickly.', 'One over. Nobody saw that.'],
    ['Bogey. Business as usual.', 'A bogey. I had it down for more.', 'One over. The streak continues.'],
  ],
  h_double: [
    ['A double bogey.', 'That\'s a double. A costly hole.', 'In for a double bogey.'],
    ['Double bogey. Let\'s never speak of it.', 'A double. The next hole can\'t come soon enough.', 'Two over. It happens to the best, and also to us.'],
    ['Double bogey. And it felt like more.', 'A double. I ran out of fingers.', 'Two over. On to the next disaster.'],
  ],
  h_worse: [
    ['In, finally, for {strokes}.', 'That\'s a {strokes}. A hole to forget.', 'A {strokes} there.'],
    ['{strokes}. We needed a bigger scorecard.', 'In for {strokes}. Still counts as exercise.', 'A {strokes}. The hole has won this one.'],
    ['{strokes}. I stopped watching a while ago.', 'A {strokes}. There are cricket scores lower than that.', '{strokes} strokes. Have you considered tennis?'],
  ],
  h_chipin: [
    ['Holed from off the green!', 'It is in! Holed it!'],
    ['It is in from off the green! No putter required!', 'Holed it! Who needs putting?'],
    ['Holed from off the green. Pure luck, and I\'ll hear nothing else.', 'In the hole. It was going ten feet past, mind.'],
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
    ['I\'d have the driver out before you\'d finished saying that.', 'Trust it and let it go. That\'s all there is to a tee shot.', 'There\'s a birdie here for somebody brave.'],
    ['My advice: hit it well. You\'re welcome.', 'The fairway is the green bit in the middle.', 'I\'ve played this hole in my head and made birdie.'],
    ['I\'ve seen the scorecard. Expectations are being managed.', 'There\'s trouble here, and it\'ll be found.', 'The course record is safe.'],
  ],
  r_fairway: [
    ['Now go at it. That\'s what fairways are for.', 'I always felt ten feet tall walking up to a ball like that.', 'Lovely. No excuses, no fear, off you go.'],
    ['The hard part is done. Allegedly.', 'From there, anything is possible. Anything.', 'The fairway. We love to see it.'],
    ['Now watch the next one undo it.', 'No more excuses from there.', 'A waste of a good lie, I suspect.'],
  ],
  r_bigdrive: [
    ['That takes the trouble out of play.', 'That\'s a serious advantage.', 'Just a short one left after that.'],
    ['I felt that one from here.', 'That ball has a family.', 'Somebody check the ball for damage.'],
    ['Drive for show, as they say.', 'Long is the easy bit.', 'A short shot left to make a mess of.'],
  ],
  r_rough: [
    ['I\'d still have a go from there. I always did.', 'Hold on tight and commit. It\'ll twist on you.', 'I never minded the rough. It minded me.'],
    ['It\'ll come out like a startled pheasant.', 'Bring a strong wrist.', 'The rough giveth nothing.'],
    ['It was a wide fairway.', 'The ball is happier there, I think. Used to it.', 'I\'d say unlucky, but no.'],
  ],
  r_sand: [
    ['Hit the sand, not the ball, and don\'t be shy about it.', 'I don\'t mind that at all. I liked a bunker.', 'Plenty of sand, big finish. It\'s only scary if you stop.'],
    ['Just open the face and pray.', 'The bunker has been lonely.', 'At least the view is nice from down there.'],
    ['One to get out would be a result.', 'I\'d take a drop, and I\'m not allowed to.', 'A decent player gets that close. So.'],
  ],
  r_water: [
    ['That one hurts. It was the wrong miss.', 'A drop, and it\'s all about limiting the damage now.', 'That\'s the one place not to go.'],
    ['It did skip once. Credit where it\'s due.', 'The water was only there the whole time.', 'A moment of silence for the ball.'],
    ['That\'s the fourth or fifth. I\'ve stopped counting.', 'It was never in doubt.', 'The divers will be pleased.'],
  ],
  r_oob: [
    ['Nothing to do but hit it again.', 'That\'s the most expensive miss in golf.', 'The swing got quick there.'],
    ['It is in a better place now.', 'A provisional might be wise. And another after that.', 'The white stakes are not a target.'],
    ['Three off the tee. Say it with me.', 'I\'d aim at the trouble. It seems to work in reverse.', 'Somewhere a window is nervous.'],
  ],
  r_trees: [
    ['A fortunate bounce, perhaps.', 'It could have gone anywhere off that.', 'The trees giveth and the trees taketh away.'],
    ['That tree has been standing there for a hundred years, to be fair.', 'A member\'s bounce.', 'Woodpecker of a shot.'],
    ['Big tree, small ball. Still found it.', 'The tree didn\'t even flinch.', 'That\'s the best contact of the day.'],
  ],
  r_green_close: [
    ['Perfectly judged. That\'s the shot of the hole.', 'You can\'t play it much better than that.', 'That\'s a real birdie chance now.'],
    ['I could hole that from here. I won\'t be asked to.', 'That\'s closer than my car is parked.', 'Give it. Go on, give it.'],
    ['Still time to miss it.', 'A blind squirrel, a nut, and so on.', 'I\'m told the putt still counts as a stroke.'],
  ],
  r_green_ok: [
    ['That\'s a putt you can hole. So hole it.', 'I\'d have gone closer to the flag, but I\'d have paid for it.', 'Never leave it short from there. Give it a chance.'],
    ['Fairways and greens, the old boring way.', 'The flat stick comes out.', 'A putt with a chance. A small one.'],
    ['Two putts would be an achievement.', 'On the green and nowhere near. Classic.', 'I\'m already dreading the putt.'],
  ],
  r_green_far: [
    ['Feel that one in your feet. It\'s all pace.', 'I holed one that long once. I still talk about it.', 'Give it a proper hit. They\'re always short from there.'],
    ['That putt has a toll booth halfway.', 'Bring a sandwich for the walk.', 'It\'s a putt in the same sense that a marathon is a jog.'],
    ['Three putts is the par from there.', 'I\'d chip it.', 'On the green. Just.'],
  ],
  r_green_good: [
    ['Plenty of players miss that green from there.', 'That\'s an excellent result from that distance.', 'Two putts from there and it\'s a very good hole.'],
    ['Do that every time and they\'ll ask for your autograph.', 'I\'d have been happy with the same postcode.', 'Quick, on to the putt, before it wears off.'],
    ['Even I can\'t fault it. I tried.', 'Now for the three putts.', 'One good swing. We\'ll see about the next.'],
  ],
  r_near: [
    ['That\'s a good place to be from that far out.', 'A chip and a putt from there. Nicely done.', 'Good contact. That\'s all you can ask from there.'],
    ['Close enough to smell the green.', 'The green should have been bigger. I\'ll write to them.', 'A chip away from looking very clever.'],
    ['Not on the green, but it did try.', 'I was ready to be much ruder than that.', 'Now watch the chip go back past us.'],
  ],
  r_short: [
    ['This is the bit I loved. Hands and nerve.', 'I\'d be trying to chip it in. I know. I know.', 'A good chip and nobody remembers that.'],
    ['The short game gets a run-out.', 'Time for some wedge magic.', 'Up and down from there and all is forgiven.'],
    ['Up and down? I wouldn\'t bet on up.', 'The green is enormous. Enormous.', 'And now the chipping. Look away.'],
  ],
  r_chip_close: [
    ['Great hands. That saves the hole.', 'That\'s the short game doing its job.', 'Beautifully judged.'],
    ['That\'s the shot you tell people about.', 'Tour quality. Which tour, I won\'t say.', 'Butter.'],
    ['Where was that on the last hole?', 'Don\'t look so surprised.', 'One good chip does not make a summer.'],
  ],
  r_lag: [
    ['That\'s all you want from that distance.', 'Pace is everything on those, and that was spot on.', 'That takes the three-putt away.'],
    ['Touch like a safe-cracker.', 'I need a taxi for putts that long.', 'Soft as you like.'],
    ['There goes my three-putt joke.', 'Still has to knock it in.', 'I suppose that counts as touch.'],
  ],
  r_putt_close: [
    ['Good pace, just the wrong line.', 'It had the speed. A fraction more break than it looked.', 'Nothing wrong with that effort.'],
    ['The hole moved. I saw it.', 'That was in, right up until it was not.', 'A lip-reader of a putt.'],
    ['The hole is four and a quarter inches wide. Generous, really.', 'It was never on line.', 'Now for the one coming back.'],
  ],
  r_putt_poor: [
    ['That got away. The pace was all wrong.', 'A lot of work left after that.', 'Hard to read that one, clearly.'],
    ['Were the eyes open?', 'It\'s a putter, not a driver.', 'I think that was hit with the wrong end.'],
    ['I\'ve seen better putting at the windmill hole.', 'Three putts is now the ambitious outcome.', 'That isn\'t a read. That\'s a guess.'],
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
    ['Two perfect shots and a putt. That\'s how it\'s done.', 'That\'s a huge swing on the card.', 'Golf of the very highest order.'],
    ['I\'m keeping that scorecard.', 'It\'s all downhill from here, enjoy it.', 'I taught them everything they know.'],
    ['An administrative error, surely.', 'Enjoy it. The next hole is coming.', 'I\'ll need to see that again. Several times.'],
  ],
  h_birdie: [
    ['Well earned. That was set up by the approach.', 'That\'s how to take a chance.', 'A good hole, start to finish.'],
    ['One under and insufferable about it.', 'Birdies are like buses.', 'Write it down before anyone objects.'],
    ['The first of... well, the first.', 'It\'ll be given back shortly.', 'Don\'t get comfortable.'],
  ],
  h_par: [
    ['I always wanted one better. Every hole.', 'I\'ll grant you, they add up.', 'You\'re smiling. You love a par.'],
    ['Pars are the vegetables of golf.', 'Boring. Lovely.', 'A par, and nobody got hurt.'],
    ['A par. I had to check the card twice.', 'Dull, and for once I approve.', 'We\'ll take it and run.'],
  ],
  h_par_good: [
    ['Holes like that make a good round.', 'That\'s one gained on what most would make there.', 'Kept it simple and got the reward.'],
    ['Somebody has been practising in secret.', 'I\'d stop there and go home a champion.', 'Tell everyone. Tell strangers.'],
    ['It can\'t last.', 'I\'ll be asking for a review.', 'Well. That\'s ruined my notes.'],
  ],
  h_ok: [
    ['Nothing thrown away there. On you go.', 'That\'s a good score on this hole. I mean that.', 'Chin up. There\'s a birdie out there somewhere.'],
    ['Nobody panicked. I\'m proud of us.', 'That\'s how you build a perfectly pleasant round.', 'No drama. I almost miss it.'],
    ['I came here to be cruel, and look at this.', 'Fine. It was fine.', 'I\'ll save my material for the next one.'],
  ],
  h_bogey: [
    ['One slip cost a shot there.', 'It could easily have been a par.', 'Plenty of holes to get that back.'],
    ['A bogey is just a par with a story.', 'One over, but done with style.', 'We have all been there. Often.'],
    ['A bogey is the good outcome these days.', 'That felt inevitable from the tee.', 'Par was never in the conversation.'],
  ],
  h_double: [
    ['That got away quickly.', 'One mistake became two.', 'Put it behind you and go again.'],
    ['Double the bogey, double the fun.', 'The hole fought back.', 'I blame the ball.'],
    ['And that was one of the easier holes.', 'It could have been worse. I don\'t see how, but it could.', 'The handicap is earning its keep.'],
  ],
  h_worse: [
    ['A hole to write off. It happens.', 'Nothing went right there.', 'Just get to the next tee.'],
    ['We don\'t need to count them all, do we?', 'At that point you\'re just visiting the hole.', 'Still under double figures. Is it?'],
    ['I\'ve run out of fingers.', 'The scorer has asked for a break.', 'There\'s a perfectly good driving range.'],
  ],
};

// Which of the lead's lines are worth a word when only the highlights are wanted
const HIGHLIGHT = new Set(['f_water', 'f_oob', 'f_holing', 'r_water', 'r_oob', 'r_green_close', 'r_bigdrive', 'h_ace', 'h_albatross', 'h_eagle', 'h_birdie', 'h_double', 'h_worse', 'h_chipin', 'h_longputt', 'g_great', 'g_over', 'g_best']);

// ---- the words

const YD = 1.0936133, FT = 3.2808399;

// ---- the player's level: every shot's judged by what's usual for it
// As a handicap. "Judge me as" picks one; from the player's own handicap otherwise - and one of 0 is a
// profile nobody has filled in, so an average golfer's
const LEVELS = { pro: -6, good: 5, average: 18, beginner: 32 };
export function levelOf(skill, handicap) {
  if (Object.hasOwn(LEVELS, skill)) return LEVELS[skill];
  const h = Number(handicap);
  return !Number.isFinite(h) || Math.abs(h) < 0.05 ? LEVELS.average : Math.max(-6, Math.min(54, h));
}
export const levelWords = (hc) => (hc <= -4 ? 'a tour professional' : hc <= 2 ? 'a scratch golfer, far better than most' : hc <= 9 ? `a good club golfer, about a ${Math.round(hc)} handicap`
  : hc <= 24 ? `an average club golfer, about ${/^(8|11|18)/.test(String(Math.round(hc))) ? 'an' : 'a'} ${Math.round(hc)} handicap` : 'a beginner or high handicapper');
// Rough rules of thumb, in metres: a usual drive (a professional's 293 yards, scratch 257, an 18
// handicap's 216, a beginner's 184), and how far from the pin a shot usually ends
const usualDrive = (hc) => (hc < 0 ? 235 - 5.5 * hc : Math.max(140, 235 - 2.1 * hc));
const reach = (hc) => usualDrive(hc) * 0.88;   // (the longest shot that's meant for the green)
const usualLeft = (before, from, hc) => before * (0.085 + 0.0058 * Math.min(40, hc)) * (from === 'sand' ? 1.5 : from === 'rough' ? 1.25 : from === 'other' ? 1.4 : 1);
const usualChip = (before, from, hc) => Math.max(1.2, before * Math.max(0.11, 0.17 + 0.009 * Math.min(40, hc))) * (from === 'sand' ? 1.4 : 1);
// The strokes the level gives on a hole (by its stroke index, where the course has one)
export function strokesGiven(hc, index) {
  const n = Math.max(0, Math.round(hc)), i = Number(index);
  return i >= 1 && i <= 18 ? Math.floor(n / 18) + (i <= n % 18 ? 1 : 0) : Math.round(n / 18);
}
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

let recent = { round: '', keys: {}, memory: {}, booth: new Set() };   // (booth: what the two have brought up, to come back to)
// (what's happened in the round so far, for the lines that remember it)
function roundState(round, player = '') {
  if (recent.round !== round) recent = { round, keys: {}, memory: {}, booth: new Set() };
  return (recent.memory[player] ??= { water: 0, sand: 0, oob: 0, trees: 0, missed: 0, drives: 0, birdies: 0, over: 0, pars: 0, last: null });
}
const known = (t, words) => [...t.matchAll(/\{(\w+)\}/g)].every((m) => words[m[1]] !== undefined && words[m[1]] !== '');
// (a word that starts a sentence with its capital: "A foot left.")
const fill = (t, words) => t.replace(/(^(?:[LA][:~!+]\s*)?|[.!?]\s+)?\{(\w+)\}/g, (_, start, k) => (start === undefined ? String(words[k]) : start + String(words[k]).replace(/^[a-z]/, (c) => c.toUpperCase())));
// One of a key's lines (or exchanges) in the mood, its {words} filled in - not one of the last few said,
// and none whose words aren't known. An exchange may be marked with something the booth remembers for the round
// (lib/commentary-talk.js): ">sandwich" brings it up, once; "<sandwich" comes back to it, only after that and
// once - and then more often than not, or it'd hardly be heard. Not with one commentator: only the analyst says them
const tagOf = (it) => (Array.isArray(it) && /^[<>]\w+$/.test(it[0]) ? it[0] : '');
// (say: how an item's put into words, or null if it can't be - recorded voices, below)
function pick(bank, key, mood, words, round, random, two = true, say = null) {
  const items = bank[key]?.[MOODS.indexOf(mood)];
  if (!items) return null;
  roundState(round);
  const text = (it) => (Array.isArray(it) ? it.join(' ') : it);
  const booth = recent.booth, once = (i) => `${key}|${mood}|${i}`;
  const can = items.map((l, i) => i).filter((i) => {
    const tag = tagOf(items[i]), about = tag.slice(1);
    return known(text(items[i]), words) && (!say || say(items[i])) && (!tag || (tag[0] === '<' ? two && booth.has(about) && !booth.has(once(i)) : !two || !booth.has(about)));
  });
  if (!can.length) return null;
  const id = `${bank === LEAD || bank === RECORDED.LEAD ? 'L' : bank === ANALYST || bank === RECORDED.ANALYST ? 'A' : 'T'}|${key}|${mood}`;
  const last = recent.keys[id] || [];
  const fresh = can.filter((i) => !last.includes(i));
  const due = can.filter((i) => tagOf(items[i])[0] === '<');
  const from = due.length && random() < 0.6 ? due : fresh.length ? fresh : can;
  const i = from[Math.min(from.length - 1, Math.floor(random() * from.length))];
  recent.keys[id] = [...last, i].slice(-Math.max(1, can.length - 1));
  const tag = tagOf(items[i]);
  if (tag && two) booth.add(tag[0] === '<' ? once(i) : tag.slice(1));
  if (say) return say(items[i]);
  return Array.isArray(items[i]) ? items[i].slice(tag ? 1 : 0).map((t) => fill(t, words)) : fill(items[i], words);
}

// ---- voices recorded ahead of time (lib/recorded.js): lines of their own, worded so that whatever changes is a phrase
// joined on (lib/commentary-recorded.js)

// The lead's and the analyst's voices, as they'll be used. Recorded ones only as the pair they are and only if
// they're on this computer; otherwise the usual two
function voicesFor(voices) {
  const asked = [0, 1].map((i) => String((Array.isArray(voices) && voices[i]) || ''));
  const theirs = asked.map((v) => v.startsWith('recorded:'));
  const recorded = theirs[0] && theirs[1] && asked.every((v) => recordedVoice(v.slice(9)));
  return { recorded, voice: asked.map((v, i) => voiceId((!recorded && theirs[i] ? '' : v) || (i ? ANALYST_VOICE : LEAD_VOICE))) };
}
const NTH = ['', '', 'second', 'third', 'fourth', 'fifth', 'sixth', 'seventh', 'eighth', 'ninth', 'tenth', 'eleventh', 'twelfth'];
// One changing phrase, as it was recorded: '' if there's none for it (a 19th hole, 16 strokes), and the line goes
// without. lively: said with some excitement, after a line that was. n: { hole, par, strokes, nth, len, total, left, from,
// metric }, the lengths in metres
export function recordedPhrase(token, n, lively, has) {
  const first = (...all) => all.find((t) => has(t)) || '';
  const dist = (m, near) => {
    // (far off, recorded by fives: nobody counts the yards at 400)
    const t = distanceWords(m, n.metric, near).replace(/^a /, 'A '), v = parseInt(t, 10);
    return !near && v > (n.metric ? 320 : 350) ? t.replace(/^\d+/, Math.round(v / 5) * 5) : t;
  };
  const end = lively ? '!' : '.';
  if (token === '<hole>') return first(`Hole ${n.hole}, par ${n.par}.`);
  if (token === '<in>') return first(`In for ${n.strokes}.`);
  if (token === '<nth>') return NTH[n.nth] ? first(`That's the ${NTH[n.nth]} today${end}`) : '';
  if (token === '<len>') return first(`${dist(n.len, false)}.`);
  if (token === '<total>') return first(`${dist(n.total, false)}!`);
  if (token === '<from>') return first(`From ${dist(n.from, n.from < 30).replace(/^A /, 'a ')}!`);
  if (!Number.isFinite(n.left)) return '';
  const near = n.left < 30, d = dist(n.left, near), long = `${d}${near ? ' left' : ' to the pin'}`;
  // (the bare distance was only recorded calm)
  return token === '<dist>' && !lively ? first(`${d}.`, `${long}.`) : first(`${long}${end}`, `${long}.`);
}
// A line or an exchange with its phrases in place, or null if some of it was never recorded.
// heat: how big a moment it is - a turn that cuts in, or the first, carries it
export function recordedLine(item, who, n, words, heat, two, has) {
  const line = (text, w, h) => {
    const out = [];
    let hot = h > 0;
    for (const p of text.split(/\s*(<\w+>)\s*/).filter(Boolean)) {
      if (p[0] === '<') { const t = recordedPhrase(p, n, hot, (x) => has(0, x)); if (t) out.push(t); continue; }
      const t = fill(p, words);
      if (!has(w, t)) return '';
      out.push(t);
      hot = h > 0 || t.endsWith('!');
    }
    return out.join(' ');
  };
  if (!Array.isArray(item)) return line(item, who, heat) || null;
  const turns = item.slice(tagOf(item) ? 1 : 0).slice(0, two ? undefined : 1);
  // (on their own, nobody's there to be spoken to)
  if (!two && /\bWalt\b/.test(turns[0])) return null;
  const said = turns.map((t, i) => {
    const [, w, mark, text] = t.match(/^([LA])([:~!+])\s*(.*)$/);
    const s = line(text, w === 'L' ? 0 : 1, mark === '!' || i === 0 ? heat : Math.max(0, heat - 1));
    return s && `${w}${mark} ${s}`;
  });
  return said.every(Boolean) ? said : null;
}

// ---- how big a moment it is: 1 up, 2 off the charts - said a little quicker (and in the game a touch
// higher and louder). The mean pair never get past 1: they're not that impressed
const EXCITE = { f_holing: 2, f_long: 1, f_water: 1, f_oob: 1, r_bigdrive: 1, r_green_close: 1, r_chip_close: 1, h_birdie: 1, c_birdie: 1, c_bounce: 1, h_eagle: 2, h_ace: 2, h_albatross: 2, h_chipin: 2, h_longputt: 2 };
const PACE = [1, 1.07, 1.14];
// How soon a turn follows the one before, in seconds after its last word (lib/voice.js takes the silence off
// each end): a reply, after a beat, or cutting in - less than nothing, the two of them talking at once for a
// moment. Each from and to: people don't answer to the same tick every time, a word or two comes quicker
// than a whole thought, and everyone's quicker when something's happened. By the words, so that the same
// line always comes the same. ON: the lead going on with a line of their own (keepOf knows it by that)
const GAP = { ':': [0.12, 0.32], '~': [0.6, 0.9], '!': [-0.3, -0.15] }, ON = 0.4;
export function gapFor(mark, text, excite = 0) {
  const words = String(text);
  let h = 0;
  for (let i = 0; i < words.length; i++) h = (h * 31 + words.charCodeAt(i)) % 9973;
  const [from, to] = GAP[mark];
  let gap = from + (to - from) * (h / 9972);
  if (mark === ':') gap -= (words.trim().split(/\s+/).length <= 3 ? 0.08 : 0) + 0.05 * excite;
  return Math.round(gap * 100) / 100;
}
// A word from the other one while a line's being said ("+" in lib/commentary-talk.js): how far through it, and
// what's said when an exchange has none of its own - now and then, under a line long enough to have one. Only
// words the voices say as they're written
const UNDER = 0.55;
const REACT = {
  good: [['Oh, lovely.', 'Yes!', 'Lovely.', 'Oh, nice.'], ['Yes!', 'Oh, lovely.', 'Come on!', 'Wow.'], ['Really?', 'No!', 'Wow.', 'Go on.']],
  bad: [['Oh no.', 'Ouch.', 'Oh, come on.'], ['Oh no.', 'No, no, no.', 'Ouch.'], ['Oh no.', 'Of course.', 'No, no, no.']],
};
const FEEL = {
  good: /^(r_(fairway|bigdrive|green_close|green_good|chip_close|lag)|h_(birdie|eagle|par_good|longputt)|c_(birdie|bounce)|g_great)$/,
  bad: /^(r_(water|oob|sand|trees|putt_close|putt_poor)|h_(double|worse)|c_(water|sand|oob|trees|overs))$/,
};
let reacted = '';   // (the last one said: not the same twice running)
export function reactionTo(lines, key, mood, voice, random, sayable = () => true) {
  const feel = FEEL.good.test(key) ? 'good' : FEEL.bad.test(key) ? 'bad' : '';
  const i = lines.findIndex((l) => !l.who && l.text.split(/\s+/).length >= 7);   // (the analyst's, under the lead's: not the lead's way)
  if (!feel || i < 0 || lines.some((l) => l.under) || random() <= 0.7) return lines;
  const l = lines[i], next = lines[i + 1], word = (t) => t.toLowerCase().match(/[a-z']+/)?.[0];
  // (not a word the same voice is about to start with, nor one they're cut off by)
  if (next && (next.who === l.who || next.gap < 0)) return lines;
  const can = REACT[feel][MOODS.indexOf(mood)].filter((t) => t !== reacted && sayable(t) && (!next || word(t) !== word(next.text)));
  if (!can.length) return lines;
  reacted = can[Math.min(can.length - 1, Math.floor(random() * can.length))];
  const excite = Math.max(0, l.excite - 1);
  return [...lines.slice(0, i + 1), { at: l.at, who: 1, voice: voice[1], text: reacted, excite, speed: PACE[excite], gap: 0, under: UNDER, exchange: true }, ...lines.slice(i + 1)];
}
const ORDINAL = ['', 'first', 'second', 'third', 'fourth', 'fifth', 'sixth', 'seventh', 'eighth', 'ninth', 'tenth'];
const nth = (n) => ORDINAL[n] || `${n}th`;

const surface = (s) => {
  const v = String(s || '').toLowerCase();
  return /green/.test(v) && !/fringe|collar/.test(v) ? 'green' : /sand|bunker/.test(v) ? 'sand' : /water/.test(v) ? 'water' : /rough|fescue|heather|scrub|waste|native/.test(v) ? 'rough'
    : /fairway|fringe|collar|tee/.test(v) ? 'fairway' : /tee/.test(v) ? 'tee' : 'other';
};

// What a shot was, and what's worth saying of it: { flight, rest } keys of the lead's lines ('' none),
// by what's usual for the player's level (hc: levelOf)
export function shotKeys(f, hc = LEVELS.average) {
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
    const level = Math.max(-6, Math.min(40, hc));
    if (!holed) rest = before >= 12 && after < Math.max(1, before * (0.05 + 0.0015 * level)) ? 'r_lag' : after < 1 ? 'r_putt_close'
      : after < Math.max(1.8 + 0.039 * level, before * (0.12 + 0.0085 * level)) ? 'r_putt_miss' : 'r_putt_poor';
    return { flight, rest, putt, drive, chip, holed };
  }
  const air = Number(f.flightSeconds) || 0;
  const big = total >= usualDrive(hc) * 1.12;
  const ratio = after / (chip ? usualChip(before, from, hc) : usualLeft(before, from, hc));
  if (holed) rest = '';
  else if (end === 'water') rest = 'r_water';
  else if (end === 'oob') rest = 'r_oob';
  else if (end === 'green' && chip) rest = after < 2 ? 'r_chip_close' : ratio < 1.35 || after < 2.5 ? 'r_green_ok' : 'r_chip_poor';
  else if (end === 'green') rest = after < 3 ? 'r_green_close' : ratio < 0.7 ? 'r_green_good' : after < 6 || (after < 14 && ratio < 2.2) ? 'r_green_ok' : 'r_green_far';
  else if (f.tree) rest = 'r_trees';
  else if (end === 'sand') rest = 'r_sand';
  else if (chip) rest = ratio < 1 ? 'r_short' : 'r_chip_poor';
  else if (!drive && after < 45 && ratio < 0.7) rest = 'r_near';
  else if (!drive && after < 45 && before < reach(hc)) rest = 'r_short';   // (went for the green, and missed it)
  else if (end === 'fairway') rest = drive && big ? 'r_bigdrive' : 'r_fairway';
  else rest = 'r_rough';
  if (holed) flight = air > 2 ? 'f_holing' : '';
  else if (end === 'water') flight = 'f_water';
  else if (end === 'oob') flight = 'f_oob';
  else if (air > 3 && end === 'sand') flight = 'f_sand';
  else if (air > 3 && rest === 'r_bigdrive') flight = 'f_long';
  // (never "nicely struck" in the air and a poor one as it stops)
  else if (air > 3 && (/^r_(green_close|green_good|green_ok|chip_close|near)$/.test(rest) || (drive && rest === 'r_fairway' && total >= usualDrive(hc) * 0.75))) flight = 'f_good';
  return { flight, rest, putt, drive, chip, holed };
}

// How good a shot was for the level, in words for the model ('' when there's nothing to go by)
export function shotGrade(f, hc = LEVELS.average) {
  const k = shotKeys(f, hc);
  if (k.holed) return 'an excellent shot';
  if (/^r_(water|oob|chip_poor|putt_poor)$/.test(k.rest)) return 'a poor shot';
  if (/^r_(green_close|bigdrive|chip_close|green_good|lag)$/.test(k.rest)) return 'a very good shot';
  if (k.rest === 'r_near') return 'a good shot';
  if (k.drive) {
    const part = (Number(f.total) || 0) / usualDrive(hc);
    return part < 0.6 ? 'a poor shot' : k.rest === 'r_fairway' && part >= 0.85 ? 'a good shot' : 'an ordinary shot';
  }
  return k.rest ? 'an ordinary shot' : '';
}

// A holed ball's score as it's said for the level: a par where they're given a stroke is a good one, and
// over par by no more than they're given is no bad score. Everything else as it is
export function scoreKey(f, hc = LEVELS.average) {
  const { score } = holedKeys(f), given = strokesGiven(hc, f.index), d = Number(f.strokes) - Number(f.par);
  if (score === 'h_par' && given >= 1) return 'h_par_good';
  return d >= 1 && d <= Math.min(2, given) ? 'h_ok' : score;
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

// The lines for what's happened: { lines: [{ at, who, voice, text, excite, speed, gap }] } - excite 0-2,
// speed for the voice, gap the seconds after the line before ends (under 0, over its last words); or under, how
// far through the line before a word is said beneath it, quietly, without taking the turn
//   event  "intro" { hole, par, length, first }, "shot" { from, finish, result, par, toPinBefore, toPinAfter,
//          carry, total, flightSeconds, tree }, "holed" { strokes, par, index, fromGreen, lastShot } - lengths in metres
//   mood   serious, funny, mean      count  1 or 2 commentators      level  all, highlights (off: none)
//   voices the lead's and the analyst's ('' for the usual ones)
//   skill  what they're judged as: pro, good, average, beginner - else by their handicap (levelOf)
export function commentaryScript({ event, round, id, mood, count, level, voices, facts, metric, name, skill, handicap, random = Math.random } = {}) {
  const f = facts || {};
  const hc = levelOf(skill, handicap);
  const m = MOODS.includes(mood) ? mood : 'serious';
  const two = Number(count) === 2;
  const some = level === 'highlights';
  if (level === 'off') return { lines: [] };
  const { voice, recorded } = voicesFor(voices);
  const rnd = String(round || '');
  // (asked again for the same thing - the line of the moment's request got here first: the same lines)
  const before = seen.round === rnd && id !== undefined && id !== null ? seen.events.find((e) => e.id === String(id)) : null;
  if (before?.lines) return { lines: before.lines, crowd: before.crowd || [], mood: m, recorded };
  const who = spoken(name);
  // (several players: each one's round remembered apart)
  const st = roundState(rnd, who);
  const words = { name: who, hole: f.hole, par: f.par, strokes: f.strokes };
  // (the two call each other by name - when their voices have names, and not the same one)
  const names = [voiceName(voice[0]), voiceName(voice[1])];
  if (two && names[0] && names[1] && names[0] !== names[1]) { words.l = names[0]; words.a = names[1]; }
  // (several players: the turn's changed since the last shot the commentators saw)
  if (seen.round !== rnd) seen = { round: rnd, events: [] };
  const turn = !!who && event === 'shot' && who !== seen.player;
  if (event === 'shot') seen.player = who;
  let lines = [];
  const brought = new Set(recent.booth);
  const push = (at, who, text, excite, gap, exchange = false) => lines.push({ at, who, voice: voice[who], text, excite, speed: PACE[excite], gap, ...(exchange ? { exchange } : {}) });
  const heat = (key) => Math.min(m === 'mean' ? 1 : 2, EXCITE[key] || 0);
  const worth = (key) => !!key && (!some || HIGHLIGHT.has(key));
  // (recorded voices have lines of their own: the numbers in them, and how each is put together)
  const bank = recorded ? RECORDED : { LEAD, ANALYST, TALK };
  const n = { hole: f.hole, par: f.par, strokes: f.strokes, len: Number(f.length), total: Number(f.total), left: Number(f.toPinAfter), from: Number(f.lastShot), metric: !!metric };
  const has = (w, t) => recordedHas(voice[w].slice(9), t);
  const theirs = (who, h) => (recorded ? (item) => recordedLine(item, who, n, words, h, two, has) : null);
  // (the lead alone)
  const say = (at, key) => {
    if (!worth(key)) return false;
    const text = pick(bank.LEAD, key, m, words, rnd, random, true, theirs(0, heat(key)));
    if (text) push(at, 0, text, heat(key), ON);
    return !!text;
  };
  // (an exchange - with one commentator, only its first turn, the lead's)
  const talk = (at, key, base = key) => {
    if (!worth(base)) return 0;
    const h = Math.max(heat(key), heat(base));
    const turns = pick(bank.TALK, key, m, words, rnd, random, two, theirs(0, h));
    if (!turns) return 0;
    const said = turns.slice(0, two ? turns.length : 1);
    said.forEach((t, i) => {
      const [, who, mark, text] = t.match(/^([LA])([:~!+])\s*(.*)$/);
      // (the first turn and anyone cutting in carry the moment; the rest come down a notch)
      const up = mark === '!' || i === 0 ? h : Math.max(0, h - 1);
      push(at, who === 'L' ? 0 : 1, text, up, i === 0 ? ON : mark === '+' ? 0 : gapFor(mark, text, up), said.length > 1);
      if (mark === '+') lines.at(-1).under = UNDER;
    });
    return said.length;
  };
  // What's said of a thing: what the round remembers first; then (two) mostly an exchange, else the lead's
  // line and maybe a word of the analyst's after. How many lines it came to
  const tell = (at, key, recall, chance) => {
    const from = lines.length, n = tellIt(at, key, recall, chance);
    if (two && n) lines = [...lines.slice(0, from), ...reactionTo(lines.slice(from), key, m, voice, random, recorded ? (t) => has(1, t) : undefined)];
    return n;
  };
  const tellIt = (at, key, recall, chance) => {
    if (!worth(key)) return 0;
    let n = recall && random() < 0.85 ? talk(at, recall, key) : 0;
    if (!n && two && TALK[key] && random() < chance) n = talk(at, key);
    if (n) return n;
    if (!say(at, key)) return 0;
    if (two && ANALYST[key] && random() < chance) {
      const text = pick(bank.ANALYST, key, m, words, rnd, random, true, theirs(1, Math.max(0, heat(key) - 1)));
      if (text) { push(at, 1, text, Math.max(0, heat(key) - 1), gapFor(':', text)); return 2; }
    }
    return 1;
  };
  const often = (key) => (HIGHLIGHT.has(key) ? 0.95 : 0.8);

  if (event === 'intro') {
    words.len = distanceWords(Number(f.length), !!metric, false);
    tell('now', f.first ? 'i_first' : 'i_hole', '', 0.7);
  } else if (event === 'shot') {
    const k = shotKeys(f, hc);
    words.left = distanceWords(Number(f.toPinAfter), !!metric);
    words.before = distanceWords(Number(f.toPinBefore), !!metric);
    words.carry = distanceWords(Number(f.carry), !!metric, false);
    words.total = distanceWords(Number(f.total), !!metric, false);
    if (turn && !some) say('flight', 'n_shot');
    // (the round remembered: the hazards found, and the fairways missed off the tee)
    let recall = '';
    const count = { r_water: 'water', r_sand: 'sand', r_oob: 'oob', r_trees: 'trees' }[k.rest];
    if (count) { st[count]++; if (st[count] >= 2) { recall = `c_${count}`; words.nth = nth(st[count]); n.nth = st[count]; } }
    if (k.drive) st.drives++;
    // (more of them than the level usually misses: about two in five for a professional, half and more for most)
    if (k.drive && /^r_(rough|trees|sand)$/.test(k.rest) && ++st.missed >= 3 && k.rest === 'r_rough' && st.missed / st.drives > 0.55 + 0.0065 * Math.min(40, hc)) recall = 'c_rough';
    // (in the air: now and then the other one chips in)
    if (!(two && TALK[k.flight] && random() < 0.5 && talk('flight', k.flight))) say('flight', k.flight);
    tell('rest', k.rest, recall, often(k.rest));
  } else if (event === 'holed') {
    const k = { ...holedKeys(f), score: scoreKey(f, hc) };
    words.score = Number(f.strokes) - Number(f.par) === 1 ? 'bogey' : 'double bogey';
    words.from = distanceWords(Number(f.lastShot), !!metric);
    if (who && !some) say('now', 'h_who');
    const d = Number(f.strokes) - Number(f.par);
    let recall = '';
    if (d < 0) {
      if (d === -1) st.birdies++;
      if (d === -1 && st.last >= 1) recall = 'c_bounce';
      else if (d === -1 && st.birdies >= 2) { recall = 'c_birdie'; words.nth = nth(st.birdies); n.nth = st.birdies; }
      st.over = 0; st.pars = 0;
    } else if (d === 0) { st.pars++; st.over = 0; if (st.pars >= 3) recall = 'c_pars'; }
    // (a run of dropped shots: more than the level gives, hole after hole)
    else if (k.score === 'h_ok') { st.over = 0; st.pars = 0; }
    else { st.over++; st.pars = 0; if (st.over >= 3 && d <= 2) recall = 'c_overs'; }
    if (Number.isFinite(d)) st.last = d;
    // (a long putt or a chip-in talked over, then the score said plainly; otherwise the score's the talk)
    if (tell('now', k.how, '', 0.9) > 1) say('now', k.score);
    else tell('now', k.score, recall, often(k.score));
  } else if (event === 'range') {
    // (a ball in one of the range's games: a word as it stops, then the game's end)
    const k = rangeKey(f.say);
    tell('now', k, '', k === 'g_great' ? 0.8 : 0.4);
    if (f.over) tell('now', f.newBest ? 'g_best' : 'g_over', '', 0.8);
  }
  // (what a model's words may stand in for even when the lead's call stays: commentaryTalk)
  const said = lines.filter((l) => l.at !== 'flight');
  said.slice(keepOf(said)).forEach((l) => { l.tail = true; });
  const crowd = crowdFor(event, f, random, hc);
  remember(rnd, event, id, f, lines, !!metric, crowd, who, hc);
  if (seen.events.length) seen.events.at(-1).brought = [...recent.booth].filter((x) => !brought.has(x));
  return { lines, crowd, mood: m, recorded };
}

// ---- the crowd: what it does at each moment - its clip (one of several, picked) and how loud, under the
// commentators. Each { file, at, delay, volume }: at as a line's (flight, rest, now), delay the seconds
// after that moment; a ball heading in gets its shout as it comes down
const CROWD_DIR = path.join(path.dirname(fileURLToPath(import.meta.url)), '..', 'public', 'sounds', 'crowd');
const CROWD = {
  r_green_close: [['applause-1', 'applause-2'], 0.45], r_chip_close: [['applause-1', 'applause-2'], 0.45], r_green_good: [['applause-1', 'applause-2'], 0.35], r_lag: [['applause-1', 'applause-2'], 0.3], r_bigdrive: [['applause-1', 'applause-2'], 0.35],
  h_birdie: [['applause-1', 'applause-2'], 0.5],
  h_eagle: [['roar'], 0.6], h_ace: [['roar'], 0.7], h_albatross: [['roar'], 0.7], h_chipin: [['roar'], 0.65], h_longputt: [['roar'], 0.6],
  f_holing: [['shout'], 0.45], r_putt_close: [['aww'], 0.45], r_water: [['groan'], 0.45], r_oob: [['gasp'], 0.35],
};
export function crowdFor(event, f, random = Math.random, hc = LEVELS.average) {
  const one = (key, at, delay) => {
    const c = CROWD[key];
    if (!c) return null;
    let names = c[0];
    // (a putt that all but drops: the crowd rises with it first)
    if (key === 'r_putt_close' && Number(f.toPinAfter) < 0.3) names = ['ooh-aww'];
    const name = names[Math.min(names.length - 1, Math.floor(random() * names.length))];
    return { file: path.join(CROWD_DIR, `${name}.wav`), at, delay, volume: c[1] };
  };
  const out = [];
  if (event === 'shot') {
    const k = shotKeys(f, hc);
    if (k.flight === 'f_holing') out.push(one('f_holing', 'flight', Math.max(1, (Number(f.flightSeconds) || 0) - 1.2)));
    if (k.rest) out.push(one(k.rest, 'rest', 0.15));
  } else if (event === 'holed') {
    const k = holedKeys(f);
    out.push(one(CROWD[k.how] ? k.how : k.score, 'now', 0));
  }
  return out.filter(Boolean);
}

// ---- the round so far, as the commentators have seen it (one round's: a new one starts it again)

let seen = { round: '', events: [] };
function remember(round, event, id, f, lines, metric, crowd = [], player = '', hc = LEVELS.average) {
  if (seen.round !== round) seen = { round, events: [] };
  const key = String(id ?? '');
  if (key && seen.events.some((e) => e.id === key)) return;
  const e = { id: key, event, player, hole: Number(f.hole) || 0, par: Number(f.par) || 0, lines, crowd, said: lines.map((l) => (lines.some((x) => x.who === 1) ? `${l.who ? 'Analyst' : 'Lead'}: ${l.text}` : l.text)) };
  if (event === 'shot') {
    const k = shotKeys(f, hc);
    Object.assign(e, { kind: k.putt ? 'putt' : k.drive ? 'drive' : k.chip ? 'chip' : 'approach', key: k.rest || k.flight || (k.holed ? 'holed' : ''), from: String(f.from || '').toLowerCase(), finish: f.result === 'water' ? 'water' : f.result === 'oob' ? 'out of bounds' : f.result === 'holed' ? 'the hole' : String(f.finish || '').toLowerCase(),
      total: distanceWords(Number(f.total), metric, k.putt), before: distanceWords(Number(f.toPinBefore), metric), left: f.result === 'holed' ? '' : distanceWords(Number(f.toPinAfter), metric), tree: !!f.tree });
  } else if (event === 'holed') Object.assign(e, { strokes: Number(f.strokes) || 0, key: holedKeys(f).score });
  seen.events.push(e);
  if (seen.events.length > 400) seen.events.splice(0, seen.events.length - 400);
}

const SCORE = { h_ace: 'a hole in one', h_albatross: 'an albatross', h_eagle: 'an eagle', h_birdie: 'a birdie', h_par: 'a par', h_bogey: 'a bogey', h_double: 'a double bogey', h_worse: 'worse than a double bogey' };
const toPar = (n) => (n === 0 ? 'level par' : `${Math.abs(n)} ${n > 0 ? 'over' : 'under'} par`);
// The round in a few lines, for the model: the score, what's gone wrong and right, this hole's shots
// (hole: the one being played - the last hole's shots aren't told as this one's)
export function roundSoFar(round, player = '', hole = 0) {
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
  if (here.length && (!hole || last.hole === hole)) out.push(`This hole (${last.hole}, par ${last.par}), shot by shot: ${here.map((e, i) => `${i + 1}. ${e.kind} of ${e.total} from the ${e.from}, finishing in ${e.finish}${e.left ? `, ${e.left} from the hole` : ''}${e.tree ? ' (off a tree)' : ''}`).join('; ')}.`);
  return out.join('\n');
}

const MOOD_HOW = {
  serious: 'You sound like a respected television golf analyst: measured, knowledgeable, understated.',
  funny: 'You are the funny one in the booth: dry, quick, affectionate. A joke that comes from what actually happened, never a stock gag.',
  mean: "You are merciless about the player's golf: sarcastic, withering, deadpan. Roast the golf and only the golf - never the person's looks, body, intelligence, family or anything else about them. No swearing, no slurs.",
};
const colourSystem = (mood, two) => `You are ${two ? 'the analyst, the second of two commentators' : 'the commentator'} on a golf simulator's broadcast of one player's round. ${MOOD_HOW[mood]}${two ? ' You used to play yourself, and you are all heart: you take every shot personally, always want to go for the flag, and have a theory for everything.' : ''}

You will be told the round so far and what has just happened${two ? ', and what the two of you are saying about it' : ', and what you have just said about it'}. Write the one thing you say next.

- One sentence, 18 words at most. It is spoken aloud by a text-to-speech voice: plain words, no lists, no symbols, no quotation marks, no stage directions.
- Add something: a pattern in the round, what this does to the score, what the shot left, what comes next. Never repeat what was just said, and do not restate the distance it gave.
- Judge the golf by the level you are told the player is, never by a tour professional's. ${mood === 'mean' ? 'You may still be rude about a good shot, but let it show that it was good for them.' : 'Give a good shot for their level its credit, and never call an ordinary one bad.'} Do not say their level or handicap aloud.
- Use only what you are told. Do not invent a name, a club, a course, a crowd, a wind or a number you were not given.
- Speak about the player in the third person: by the name you are given, if you are given one, else "this player" or "they". Never a pronoun that assumes their sex.
- Just the sentence, nothing before or after it.`;

// The model's sentence made safe to say: one or two short sentences of plain words, or '' if it isn't that
export function colourLine(text, least = 8) {
  let t = String(text || '').replace(/<think>[\s\S]*?<\/think>/g, ' ').replace(/[\r\n]+/g, ' ').replace(/[*_#`~<>\[\]{}|\\]/g, '').replace(/^\s*(analyst|commentator|lead)\s*:\s*/i, '').replace(/^[\s"'“”‘’]+|[\s"'“”‘’]+$/g, '').replace(/\s+/g, ' ').trim();
  if (!t) return '';
  // (the first sentence, and a second if both are short)
  const parts = t.match(/[^.!?]+[.!?]+/g) || [`${t}.`];
  t = parts[0].trim();
  if (parts[1] && (t.length + parts[1].length) <= 120) t = `${t} ${parts[1].trim()}`;
  if (t.length < least || t.length > 170 || !/[a-z]/i.test(t) || /https?:|www\./i.test(t)) return '';
  return t;
}

// A line of the moment, written by a model: { text, who, voice, source, ms }, or {} for none (no model,
// nothing worth a word, written too slowly). Asked for with the same words as the script it goes with
// (the same id), as the ball is struck or drops
//   brain  who writes: auto, claude, local (the caddie's own setting) - plain: nobody
export async function commentaryColour({ event, round, id, mood, count, level, voices, facts, metric, name, skill, handicap, brain, random = Math.random, write = caddieWrite, waitMs = 9000 } = {}) {
  const f = facts || {};
  if (level === 'off' || brain === 'plain' || (event !== 'shot' && event !== 'holed')) return {};
  if (voicesFor(voices).recorded) return { why: "recorded voices say only what they've recorded" };
  const m = MOODS.includes(mood) ? mood : 'serious';
  const two = Number(count) === 2;
  const hc = levelOf(skill, handicap);
  const key = event === 'shot' ? (() => { const k = shotKeys(f, hc); return k.rest || k.flight; })() : holedKeys(f).score;
  if (!key) return {};   // (a holed shot's own line comes with the score)
  const notable = HIGHLIGHT.has(key);
  // (the highlights only: only those; every shot: those, and two in three of the rest - a line of the
  // moment on every single shot is too much talk)
  if (!notable && (level === 'highlights' || random() >= 0.67)) return {};
  const rnd = String(round || '');
  // (the script for this goes first, if it hasn't yet: what the lead says of it, and the round's memory)
  if (!(seen.round === rnd && seen.events.some((e) => e.id === String(id ?? '\u0000')))) commentaryScript({ event, round, id, mood, count, level, voices, facts, metric, name, skill, handicap, random });
  const mine = seen.events.find((e) => e.id === String(id ?? '')) || seen.events[seen.events.length - 1];
  const grade = event === 'shot' ? shotGrade(f, hc) : { h_par_good: 'a very good score', h_ok: 'a good enough score' }[scoreKey(f, hc)] || '';
  const what = event === 'shot'
    ? `Just now: ${mine?.kind === 'approach' ? 'an approach' : `a ${mine?.kind || 'shot'}`} of ${mine?.total || 'some distance'} from the ${mine?.from || 'fairway'}, with ${mine?.before || 'some way'} to the hole before it. It finished in ${mine?.finish || 'play'}${mine?.left ? `, ${mine.left} from the hole` : ''}${mine?.tree ? ', after hitting a tree' : ''}.${f.result === 'water' || f.result === 'oob' ? ' That costs a penalty stroke.' : ''}${grade ? ` For a player of this level, that is ${grade}.` : ''}`
    : `Just now: the ball is holed. ${Number(f.strokes)} strokes on hole ${Number(f.hole)}, a par ${Number(f.par)}: ${SCORE[key] || 'a score'}.${grade ? ` For a player of this level, that is ${grade} on this hole.` : ''}`;
  const said = mine?.said?.length ? `${two ? 'Just said in the booth' : 'You have just said'}: "${mine.said.join(' ')}"` : '';
  const player = spoken(name);
  const user = [player ? `The player: ${player} (one of several playing; this is ${player}'s round only).` : '', `The player's level: ${levelWords(hc)}.`, `The round so far:\n${roundSoFar(rnd, player) || 'Just started.'}`, what, said, 'Your line:'].filter(Boolean).join('\n\n');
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
  return { text, who, voice: voicesFor(voices).voice[who], source: a.source, ms: Date.now() - t0 };
}

// ---- most of the talk written by the model

const TALK_MOOD = {
  serious: 'They sound like a respected television golf team: warm, knowledgeable, understated.',
  funny: 'They are dry, quick and affectionate, and enjoy each other. The jokes come from what actually happened, never stock gags.',
  mean: "They are merciless about the player's golf: sarcastic, withering, deadpan. They roast the golf and only the golf - never looks, body, intelligence, family or anything else about the person. No swearing, no slurs.",
};
// (the two of them, as in lib/commentary-talk.js)
const BOOTH = `Who they are, always:
- LEAD is calm, exact and dry. Has the numbers, likes the sensible shot, says less than they think. Fond of ANALYST, and doesn't let them get away with much.
- ANALYST used to play, and is all heart: takes every shot personally, always wants to go for the flag, has a theory for everything and is wrong about half of it.
They are old friends who talk to each other, not two people reading statements: they answer, tease, disagree and interrupt.`;
const talkSystem = (mood, two, after = false) => `You write what ${two ? 'two commentators say' : 'one commentator says'} on a golf simulator's broadcast of a player's round. ${two ? TALK_MOOD[mood] : TALK_MOOD[mood].replace(/They are/g, 'The commentator is').replace(/They sound like a respected television golf team/, 'The commentator sounds like a respected television golf voice').replace(/They roast/, 'Roast').replace(/, and enjoy each other/, '')}
${two ? `\n${BOOTH}\n` : ''}
${two ? 'LEAD calls what happened. ANALYST adds to it, answering what LEAD just said.' : 'There is one voice, LEAD.'} Write each turn on its own line, starting with ${two ? 'LEAD: or ANALYST:' : 'LEAD:'}. ${after ? `LEAD has already called it: you write what comes next, ${two ? 'ANALYST first' : 'one more thing from LEAD'}.` : 'LEAD goes first.'}

- Each turn is one short sentence, 16 words at most${two && !after ? ', and some are only two or three words. No two turns the same length' : ''}. It is spoken aloud: plain words, contractions, no symbols, no quotation marks, no stage directions.
${two && !after ? "- Now and then, not every time, a turn after the first may be cut off in the middle: end it with a dash, and the other cuts in with the next turn.\n" : ''}- Never write a noise as a word (ooh, ha, hmm, ah, ugh): the voice can't say them.
- ${after ? 'What happened has been said: do not say it again, nor its distance or score. Add an opinion, a joke or what comes next.' : "LEAD's first turn makes clear what happened, in a commentator's own words, with the distance or score it is given."}${two ? ' The turns take turns: never the same voice twice running.' : ''}
- Use only what you are told. Never invent a name, club, hazard, wind, crowd or number. Write numbers as digits.
- Judge the golf by the level you are told, never by a tour professional's. ${mood === 'mean' ? 'A good shot may be mocked, but let it show that it was good.' : 'Credit a good shot for their level, and never call an ordinary one bad.'} Do not say their level or handicap aloud.
- Speak about the player by the name you are given, else "this player" or "they". Never a pronoun that assumes their sex.
- Say it freshly: nothing worded like the lines listed as said lately.
- Only the turns, nothing before or after them.`;

// (what to make something of, so that the same shot isn't talked of the same way twice)
const ANGLES = {
  intro: ['how the round has gone up to here', 'what a good score here would do for the round', 'the length of the hole', 'a fresh start', 'what the last hole did to the mood'],
  shot: ['what the shot leaves', 'how it compares with their other shots today', 'what it does to the hole', 'the feeling of the shot', 'what they need next'],
  holed: ['what it does to the score', 'how the hole was played, shot by shot', 'the run they are on', 'the walk to the next tee'],
};
// How many of a moment's stock lines stand when a model writes what follows: to the lead's call of the last
// thing said (a name, a long putt talked over, the score) - whatever's said back to it is the model's
export function keepOf(lines) {
  let at = 0;
  lines.forEach((l, i) => { if (l.who === 0 && l.gap === ON) at = i; });
  return at + 1;
}
let lately = [];   // (the model's last lines, whatever the round)

// What the model wrote, as turns to say: [{ who, text }] - or [] if it isn't an exchange that can be said:
// the right one first, each turn sayable, and no number in it that it wasn't told
// (first: who has to speak first - the analyst, when the lead's stock call stands)
export function talkTurns(text, { two = true, most = 3, told = '', first = 0 } = {}) {
  const t = String(text || '').replace(/<think>[\s\S]*?<\/think>/g, ' ').replace(/[*_#`]/g, '');
  const parts = t.split(/(?:^|\s)(LEAD|ANALYST|Lead|Analyst)\s*:\s*/);
  const known = new Set(String(told).match(/\d+/g) || []);
  const out = [];
  // (one voice and no name put to it: the line itself)
  const list = parts.length > 1 ? parts.slice(1) : two && !first ? [] : [first ? 'ANALYST' : 'LEAD', t];
  for (let i = 0; i + 1 < list.length && out.length < most; i += 2) {
    const who = /^lead$/i.test(list[i]) ? 0 : 1;
    // (cut off by whoever's next: said as far as it goes - and only if there is a next)
    const cut = two && out.length && i + 3 < list.length && out.length + 1 < most && /[a-z](\s?[\u2013\u2014]|\s?--|\s-)[\s"]*$/i.test(list[i + 1]);
    const line = cut ? colourLine(list[i + 1].replace(/[\s"\u2013\u2014-]+$/, '.')).replace(/\.$/, '\u2014') : colourLine(list[i + 1], out.length ? 3 : 8);
    if (!line || (!two && who === 1) || (!out.length && who !== first)) return [];
    if ((line.match(/\d+/g) || []).some((n) => !known.has(n))) return [];
    if (out.length && out[out.length - 1].who === who) break;   // (the same voice again: left at that)
    out.push({ who, text: line });
  }
  return out;
}

// The talk about what's just happened, written by a model: { lines, keep, source, ms }, the lines as the script's
// (commentaryScript), said in place of its lines at the same moment, all but the first `keep` of them (a local
// model's: it answers the lead's stock call) - or { why } there's none. Asked for with the
// same words and id as the script it stands in for
export async function commentaryTalk({ event, round, id, mood, count, level, voices, facts, metric, name, skill, handicap, brain, random = Math.random, write = caddieWrite, waitMs = 9000 } = {}) {
  const f = facts || {};
  if (level === 'off' || brain === 'plain' || !['intro', 'shot', 'holed'].includes(event)) return {};
  if (voicesFor(voices).recorded) return { why: "recorded voices say only what they've recorded" };
  const m = MOODS.includes(mood) ? mood : 'serious';
  const two = Number(count) === 2;
  const hc = levelOf(skill, handicap);
  const rnd = String(round || '');
  // (the stock lines first: whether this is worth a word at all, how big a moment it is, and the round's memory)
  const script = commentaryScript({ event, round, id, mood, count, level, voices, facts, metric, name, skill, handicap, random });
  const at = event === 'shot' ? 'rest' : 'now';
  const stock = script.lines.filter((l) => l.at === at);
  if (!stock.length) return {};
  const mine = seen.events.find((e) => e.id === String(id ?? '')) || seen.events[seen.events.length - 1];
  const player = spoken(name);
  const d = Number(f.strokes) - Number(f.par);
  let must, more = '', grade = '', big = stock.some((l) => l.excite > 0);
  if (event === 'intro') {
    const len = distanceWords(Number(f.length), !!metric, false);
    must = `hole ${Number(f.hole)}, par ${Number(f.par)}, ${len}`;
    more = f.first ? 'The round is just starting: welcome everyone.' : 'The player is about to tee off on a new hole.';
    if (f.first && f.course) more += ` The course is ${String(f.course).replace(/[^\p{L}\p{N} .'-]/gu, ' ').trim().slice(0, 60)}.`;
    big = !!f.first;
  } else if (event === 'shot') {
    const k = shotKeys(f, hc);
    grade = shotGrade(f, hc);
    must = f.result === 'water' ? 'it is in the water, a penalty stroke' : f.result === 'oob' ? 'it is out of bounds, a penalty stroke'
      : k.putt ? `the putt misses, ${mine.left} left` : `it finished ${/green/.test(mine.finish) ? 'on' : 'in'} the ${mine.finish || 'fairway'}, ${mine.left} from the hole`;
    more = `The shot: ${mine.kind === 'approach' ? 'an approach' : `a ${mine.kind}`} of ${mine.total} from the ${mine.from}, with ${mine.before} to the hole before it${mine.tree ? '. It hit a tree on the way' : ''}.`;
    big ||= HIGHLIGHT.has(k.rest);
  } else {
    const { how, score } = holedKeys(f);
    grade = { h_par_good: 'a very good score', h_ok: 'a good enough score' }[scoreKey(f, hc)] || '';
    must = `${score === 'h_worse' ? `${d} over par` : SCORE[score]}, ${Number(f.strokes)} ${Number(f.strokes) === 1 ? 'stroke' : 'strokes'}`;
    more = `The ball is holed on hole ${Number(f.hole)}, a par ${Number(f.par)}${how === 'h_longputt' ? `, with a long putt of ${distanceWords(Number(f.lastShot), !!metric)}` : how === 'h_chipin' ? `, from off the green, ${distanceWords(Number(f.lastShot), !!metric)} away` : ''}.`;
    big ||= HIGHLIGHT.has(score);
  }
  // (a big moment three or four turns, an ordinary one two or three: enough to be talk, and over before the next shot)
  const most = two ? (big ? 3 : 2) + (random() < 0.5 ? 0 : 1) : 1;
  const angle = ANGLES[event][Math.min(ANGLES[event].length - 1, Math.floor(random() * ANGLES[event].length))];
  const air = script.lines.filter((l) => l.at === 'flight').map((l) => l.text).join(' ');
  // (two of the written ones of this mood, for the sound of it: from other moments, so their words aren't taken)
  const style = [];
  for (let i = 0; i < 2; i++) {
    const keys = ['r_fairway', 'r_rough', 'r_green_ok', 'h_par', 'h_bogey', 'i_hole', 'r_sand', 'r_green_good', 'h_birdie'].filter((k) => k !== mine.key && (event !== 'intro' || k !== 'i_hole'));
    const all = TALK[keys[Math.min(keys.length - 1, Math.floor(random() * keys.length))]][MOODS.indexOf(m)].filter((x) => !tagOf(x) && !/\{[la]\}/.test(x.join(' ')));
    const x = all[Math.min(all.length - 1, Math.floor(random() * all.length))];
    style.push(x.filter((t) => t[1] !== '+').slice(0, two ? 3 : 1).map((t) => t.replace(/^L[:~!]/, 'LEAD:').replace(/^A[:~!]/, 'ANALYST:').replace(/\{(left|total|len)\}/g, '120 yards').replace(/\{before\}/g, '150 yards').replace(/\{hole\}/g, 'six').replace(/\{par\}/g, 'four').replace(/\{\w+\}/g, 'five')).join('\n'));
  }
  // (the stock lines that stand when a local model writes the rest: up to the lead's call of it. It writes one
  // reply: a second turn is where it starts making things up)
  const keep = keepOf(stock);
  const ask = (after) => [
    player ? `The player: ${player}, one of several playing.` : '',
    `The style (other shots: not their words or numbers):\n${style.slice(0, after ? 1 : 2).join('\n')}`,
    `The player's level: ${levelWords(hc)}.`,
    `The round so far:\n${roundSoFar(rnd, player, Number(f.hole) || 0) || 'Just started.'}`,
    `${more}${grade ? ` For a player of this level, that is ${grade}.` : ''}`,
    after ? `LEAD has just said: ${stock.slice(0, keep).filter((l) => !l.who).at(-1).text}` : `What LEAD has to get across: ${must}.`,
    air ? `Already said while the ball was in the air: ${air}` : '',
    lately.length ? `Said lately:\n${lately.slice(after ? -3 : -6).join('\n')}` : '',
    `If it fits, make something of ${angle}.`,
    after ? `Write 1 turn, ${two ? 'ANALYST' : 'LEAD'} only.` : `Write ${most} ${most === 1 ? 'turn' : 'turns'}.`,
  ].filter(Boolean).join('\n\n');
  const user = ask(false), local = { system: talkSystem(m, two, true), user: ask(true) };
  const t0 = Date.now();
  let timer;
  const a = await Promise.race([
    Promise.resolve().then(() => write({ system: talkSystem(m, two), user, local, brain, waitMs, lively: true })).catch((err) => ({ why: err.message })),
    new Promise((r) => { timer = setTimeout(() => r({ why: 'too slow' }), waitMs); }),
  ]);
  clearTimeout(timer);
  // (numbers may come from what it was told of now and the round - not from the examples, nor the lines it was told not to repeat)
  const after = a?.source === 'local';
  const turns = talkTurns(a?.text, { two, most: after ? 1 : most, first: after && two ? 1 : 0, told: (after ? local.user : user).replace(/(Said lately|The style \([^)]*\)):[\s\S]*?\n\n/g, '') });
  if (!turns.length) return { why: a?.why || 'nothing sayable written' };
  const heat = Math.max(0, Math.max(...stock.map((l) => l.excite)) - (after ? 1 : 0));
  const { voice } = voicesFor(voices);
  let lines = turns.map((t, i) => {
    const excite = i === 0 ? heat : Math.max(0, heat - 1);
    return { at, who: t.who, voice: voice[t.who], text: t.text, excite, speed: PACE[excite],
      gap: i === 0 && !after ? ON : gapFor(/\u2014$/.test(turns[i - 1]?.text) ? '!' : i === 2 && m !== 'serious' ? '~' : ':', t.text, excite), ...(after || turns.length > 1 ? { exchange: true } : {}) };
  });
  if (two && !after) lines = reactionTo(lines, mine?.key || '', m, voice, random);
  // (what the stock lines brought up won't be heard now: nothing to come back to)
  for (const x of mine?.brought || []) recent.booth.delete(x);
  lately = [...lately, ...turns.map((l) => l.text)].slice(-12);
  if (mine) mine.said = [...(air ? [air] : []), ...[...(after ? stock.slice(0, keep) : []), ...lines].map((l) => (two ? `${l.who ? 'Analyst' : 'Lead'}: ${l.text}` : l.text))];
  return { lines, keep: after ? keep : 0, source: a.source, ms: Date.now() - t0 };
}

// (for the test: every line there is)
export const commentaryBank = { LEAD, ANALYST, MOODS, TALK, RECALLS };
