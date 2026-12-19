// See OTGLaunchMonitorTypes.h.

#include "LaunchMonitor/OTGLaunchMonitorTypes.h"

namespace
{
	bool Finite(const TOptional<double>& V) { return V.IsSet() && FMath::IsFinite(*V); }

	// Unreadable or impossible numbers are clamped, never passed on (0 when missing)
	double Lim(double V, double Lo, double Hi) { return FMath::IsFinite(V) ? FMath::Clamp(V, Lo, Hi) : 0.0; }
	double Lim(const TOptional<double>& V, double Lo, double Hi) { return V.IsSet() ? Lim(*V, Lo, Hi) : 0.0; }
}

FOTGShot OTGToShot(const FOTGBallData& B, const FString& Source, const FString& Device, int32 ShotNumber)
{
	// normalizeSpin (physics.js): back and side spin from total and axis when they're missing, or when
	// they don't make up that total and axis (rela sends back = total - side, and twice the side spin):
	// total and axis are what's measured and shown, so the ball flies by them. An axis of exactly 0
	// beside a side spin is one left unfilled, and an axis tilted the other way another sign
	// convention: back and side stand then
	double Back = Finite(B.BackSpin) ? *B.BackSpin : 0, Side = Finite(B.SideSpin) ? *B.SideSpin : 0;
	const bool bNoBack = !B.BackSpin.IsSet() || (*B.BackSpin == 0 && B.SideSpin.IsSet() && *B.SideSpin == 0);
	if (B.TotalSpin.IsSet())
	{
		const double Total = *B.TotalSpin, Axis = Finite(B.SpinAxis) ? *B.SpinAxis : 0.0;
		const double Ax = FMath::DegreesToRadians(Axis);
		const double TB = Total * FMath::Cos(Ax), TS = Total * FMath::Sin(Ax);
		const bool bDisagree = Total > 0 && Total <= 16000 && Axis != 0 && FMath::Abs(Axis) < 90 && Axis * Side >= 0
			&& FMath::Sqrt(FMath::Square(Back - TB) + FMath::Square(Side - TS)) > FMath::Max(50.0, Total * 0.03); // (past rounding)
		if (bNoBack || bDisagree) { Back = TB; Side = TS; }
	}
	FOTGShot S;
	S.Source = Source;
	S.Device = Device.IsEmpty() ? TEXT("unknown") : Device;
	S.ShotNumber = ShotNumber;
	S.SpeedMph = Lim(B.Speed, 0, 240);
	S.VLA = Lim(B.VLA, -20, 85);
	S.HLA = Lim(B.HLA, -60, 60);
	S.BackSpin = Lim(Back, -4000, 15000);
	S.SideSpin = Lim(Side, -8000, 8000);
	S.TotalSpin = Finite(B.TotalSpin) && FMath::Abs(*B.TotalSpin) <= 16000 ? *B.TotalSpin : FMath::Sqrt(S.BackSpin * S.BackSpin + S.SideSpin * S.SideSpin);
	S.SpinAxis = Finite(B.SpinAxis) ? FMath::Clamp(*B.SpinAxis, -90.0, 90.0) : FMath::RadiansToDegrees(FMath::Atan2(S.SideSpin, S.BackSpin));
	S.LmCarryYd = Finite(B.CarryYd) ? *B.CarryYd : -1;
	S.Club = B.Club;
	S.At = FDateTime::UtcNow();
	return S;
}

FString OTGShotLine(const FOTGShot& S)
{
	return FString::Printf(TEXT("%.1f mph, VLA %.1f, HLA %.1f, spin %d rpm, axis %.1f"), S.SpeedMph, S.VLA, S.HLA, FMath::RoundToInt(S.TotalSpin), S.SpinAxis);
}
