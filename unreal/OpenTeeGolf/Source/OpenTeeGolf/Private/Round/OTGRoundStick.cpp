// The stick swing (the gamepad add-on): a swing made with the right stick, for a game without a launch
// monitor and more of a challenge than the swing meter (OTGRoundInput.cpp).
//
// Pull the stick back and the bar rises towards how far back it is: part way for part of a swing, all the
// way for a full one, and held there on into the overswing. Push it through and the ball's struck as it
// passes the middle, with
//   - the power the bar had as the push began,
//   - its tempo: how long the push took to get there. Slow loses speed and leaves it right; rushed, a
//     little speed and it goes left,
//   - its path: the way the push went. Straight up flies straight; off to a side it starts and curves there.
// How far off either may be before it shows is the player's: otg::prefs::StickForgive. Letting go of the
// stick instead drops the swing, with nothing hit.

#include "Round/OTGRound.h"
#include "App/OTGPrefs.h"
#include "UI/Hud/SOTGHud.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGStick, Log, All);

namespace
{
	constexpr double StickStart = 0.3;      // (pulled back this far: a swing begun)
	constexpr double StickFull = 0.92;      // (as far back as counts as all the way: worn sticks don't reach 1)
	constexpr double StickThrough = 0.35;   // (pushed this far past the middle: struck. A stick let go springs back less)
	constexpr double StickRise = 1.0 / 1.1, StickOver = 0.35, StickEase = 1.5;   // (the bar a second: up, past full, back down)
	constexpr double StickKeep = 0.7;       // (seconds of the stick kept to read the push from)
	constexpr double TempoBest = 0.11;      // (seconds from the top to the middle, for a full pull)

	struct FForgive { double Dead, Scale, Band; };   // (degrees off straight that don't show, degrees more for a full miss, seconds off the tempo)
	FForgive ForgiveNow()
	{
		const FString S = otg::prefs::StickForgive();
		if (S == TEXT("easy")) return { 12, 14, 0.08 };
		if (S == TEXT("hard")) return { 3.5, 8, 0.03 };
		return { 7, 11, 0.05 };
	}
}

void AOTGRound::DropStick()
{
	Stick.bArmed = false;
	if (!Stick.bOn) return;
	Stick.bOn = false;
	Stick.Past.Reset();
	if (Hud) Hud->SetSwingMeter(false, 0, -1, -1, 2, FString());
}

void AOTGRound::StickSwing(double X, double Y, float Dt)
{
	const double Pull = FMath::Min(1.0, FMath::Sqrt(X * X + Y * Y));
	if (!Stick.bOn)
	{
		// (back to the middle between swings: one held back, or still forward from the last, starts nothing)
		if (Pull < 0.2) Stick.bArmed = true;
		if (!Stick.bArmed || Y > -StickStart || Swing.Stage != 0 || !MaySwing(false)) return;
		Replay.Stop();
		if (bRange && Phase == EPhase::Resting) RangeMode.NewBall();
		if (Phase != EPhase::Ready) return;
		Stick = FStickSwing();
		Stick.bOn = true;
		Stick.Target = SwingTarget();
	}
	if (Swing.Stage != 0 || !MaySwing(false)) { DropStick(); return; }

	const double Step = FMath::Min(double(Dt), 0.05);   // (a hitch isn't a slow push)
	Stick.T += Step;
	// the bar, after the stick
	const double Goal = Y > 0 ? 0.0 : Pull >= StickFull ? 1.1 : FMath::Clamp((Pull - 0.15) / (StickFull - 0.15), 0.0, 1.0);
	if (Stick.Marker < Goal) Stick.Marker = FMath::Min(Goal, Stick.Marker + (Stick.Marker < 1 ? StickRise : StickOver) * Step);
	else Stick.Marker = FMath::Max(Goal, Stick.Marker - StickEase * Step);
	Stick.Past.Add({ Stick.T, X, Y, Stick.Marker });
	while (Stick.Past.Num() > 2 && Stick.Past[0].T < Stick.T - StickKeep) Stick.Past.RemoveAt(0);

	// let go: no swing
	Stick.Still = Pull < 0.2 ? Stick.Still + Step : 0.0;
	if (Stick.Still > 0.2) { DropStick(); return; }

	if (Y < StickThrough)
	{
		if (Hud) Hud->SetSwingMeter(true, float(Stick.Marker), -1, float(Stick.Target), 1, TEXT("Push the stick straight through at the power you want (the gold tick is what this shot needs). Let go to stop"));
		return;
	}

	// struck: the push read back from here. Its top is where the stick last was near its furthest back
	const TArray<FStickSwing::FAt>& P = Stick.Past;
	const int32 Last = P.Num() - 1;
	double Far = 0;
	for (const FStickSwing::FAt& A : P) Far = FMath::Min(Far, A.Y);
	const double Top = Far + 0.08;
	int32 From = 0, Mid = Last;
	for (int32 i = 0; i <= Last; i++) if (P[i].Y <= Top) From = i;
	for (int32 i = Last; i > From; i--) if (P[i].Y >= 0) Mid = i; else break;
	// (between two pictures: where in between it passed)
	auto When = [&P](int32 i, double At) {
		if (i < 1) return P[0].T;
		const double D = P[i].Y - P[i - 1].Y;
		return P[i - 1].T + (P[i].T - P[i - 1].T) * (D > 1e-6 ? FMath::Clamp((At - P[i - 1].Y) / D, 0.0, 1.0) : 1.0);
	};
	const double Power = P[From].Marker;
	const double Took = (When(Mid, 0.0) - When(FMath::Min(From + 1, Last), Top)) / FMath::Max(0.3, -Top);
	const double Angle = FMath::RadiansToDegrees(FMath::Atan2(P[Last].X - P[From].X, FMath::Max(0.1, P[Last].Y - P[From].Y)));
	DropStick();
	if (Power < 0.05) return;

	const FForgive F = ForgiveNow();
	// (a slow computer sees fewer of the stick's places: that much more room)
	const double Band = F.Band + 0.5 * Step;
	const double Off = Took - TempoBest;
	const double Tempo = FMath::Sign(Off) * FMath::Clamp((FMath::Abs(Off) - Band) / 0.08, 0.0, 2.0);   // (+ slow, - rushed)
	const double Path = FMath::Sign(Angle) * FMath::Clamp((FMath::Abs(Angle) - F.Dead) / F.Scale, 0.0, 1.5);
	const double Speed = Tempo > 0 ? 1 - 0.06 * Tempo : 1 + 0.03 * Tempo;
	UE_LOG(LogOTGStick, Display, TEXT("Stick swing: power %.2f, tempo %.0f ms (%.2f), path %.1f degrees (%.2f)"), Power, Took * 1000, Tempo, Angle, Path);
	StrikeSwing(Power, FMath::Clamp(Path + 0.35 * Tempo, -1.5, 1.5), Speed, TEXT("stick swing"));
	HudView.Toast(FString::Printf(TEXT("%.0f%% power     Tempo: %s     Path: %s"), Power * 100,
		Tempo > 0 ? TEXT("slow") : Tempo < 0 ? TEXT("rushed") : TEXT("good"),
		Path == 0 ? TEXT("straight") : *FString::Printf(TEXT("%.0f° %s"), FMath::Abs(Angle), Angle > 0 ? TEXT("right") : TEXT("left"))), 3.f);
}
