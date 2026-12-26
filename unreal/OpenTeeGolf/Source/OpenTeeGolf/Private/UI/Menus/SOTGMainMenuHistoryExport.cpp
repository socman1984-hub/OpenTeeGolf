// The History page's export (see SOTGMainMenu.h): the rounds shown (as filtered by player and course)
// written to Documents\OpenTeeGolf\Exports in the format picked -
//  - shots (CSV): a row a shot, the launch monitor's numbers and how it went - for a spreadsheet
//  - scorecards (CSV): a row a player a hole
//  - everything (JSON): each round whole, its holes, scores, shots and their flights
// Distances in yards and metres both, speeds in mph; a number the launch monitor didn't send is left empty.

#include "UI/Menus/SOTGMainMenu.h"
#include "Round/OTGHistory.h"

#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Dom/JsonObject.h"

namespace
{
	constexpr double Yd = 1.0936133;
	const TCHAR* LieNames[] = { TEXT("None"), TEXT("Water"), TEXT("Green"), TEXT("Fringe"), TEXT("Fairway"), TEXT("Tee"), TEXT("First cut"), TEXT("Rough"), TEXT("Deep rough"), TEXT("Native"), TEXT("Path"), TEXT("Bunker"), TEXT("Out of bounds") };
	FString LieName(uint8 L) { return LieNames[FMath::Min<int32>(L, UE_ARRAY_COUNT(LieNames) - 1)]; }
	FString EndName(EOTGShotEnd E) { return E == EOTGShotEnd::Holed ? TEXT("holed") : E == EOTGShotEnd::Water ? TEXT("water") : E == EOTGShotEnd::Oob ? TEXT("out of bounds") : TEXT("rest"); }

	// (a CSV field: quoted when it has a comma, quote or line break)
	FString Csv(const FString& S)
	{
		if (!S.Contains(TEXT(",")) && !S.Contains(TEXT("\"")) && !S.Contains(TEXT("\n"))) return S;
		return TEXT("\"") + S.Replace(TEXT("\""), TEXT("\"\"")) + TEXT("\"");
	}
	FString Num(double V, int32 Places = 1) { return FString::Printf(TEXT("%.*f"), Places, V); }
	FString NumIf(bool bHas, double V, int32 Places = 1) { return bHas ? Num(V, Places) : FString(); }
	FString When(const FDateTime& T) { return T.ToString(TEXT("%Y-%m-%d %H:%M")); }

	FString ShotsCsv(const TArray<otg::history::FSaved>& Rounds, const FString& OnlyPlayer)
	{
		TArray<FString> L;
		L.Add(TEXT("date,course,format,player,hole,par,stroke,club,lie,landed,ended,result,penalty strokes,launch monitor,")
			TEXT("ball speed mph,launch deg,direction deg,total spin rpm,back spin rpm,side spin rpm,spin axis deg,")
			TEXT("club speed mph,attack angle deg,face deg,path deg,loft deg,smash,launch monitor carry yd,")
			TEXT("carry yd,total yd,offline yd (+ right),apex ft,from pin yd,to pin yd,carry m,total m,offline m,apex m,from pin m,to pin m"));
		for (const otg::history::FSaved& S : Rounds)
		{
			const FOTGHistoryRound& R = *S.Rec;
			for (const FOTGHistoryShot& Sh : R.Shots)
			{
				const FOTGHistoryPlayer* P = R.Players.IsValidIndex(Sh.Player) ? &R.Players[Sh.Player] : nullptr;
				if (!OnlyPlayer.IsEmpty() && (!P || P->Key() != OnlyPlayer)) continue;
				const FOTGHistoryHole* H = R.Holes.IsValidIndex(Sh.Hole) ? &R.Holes[Sh.Hole] : nullptr;
				using namespace OTGShotData;
				TArray<FString> F = {
					When(R.Start + FTimespan::FromSeconds(Sh.Secs)), Csv(R.CourseName), Csv(R.FormatName), Csv(P ? P->Name : FString()),
					H ? FString::FromInt(H->Number) : FString(), H ? FString::FromInt(H->Par) : FString(), FString::FromInt(Sh.Stroke),
					Csv(otg::history::ClubName(Sh.Club)), LieName(Sh.Lie), LieName(Sh.Landed), LieName(Sh.Ended), EndName(Sh.End), FString::FromInt(Sh.Penalty), Csv(Sh.Source),
					NumIf(Sh.Sent(BallSpeed), Sh.BallMph), NumIf(Sh.Sent(Launch), Sh.Vla), NumIf(Sh.Sent(Direction), Sh.Hla), NumIf(Sh.Sent(TotalSpin), Sh.TotalSpin, 0),
					NumIf(Sh.Sent(BackSpin), Sh.BackSpin, 0), NumIf(Sh.Sent(SideSpin), Sh.SideSpin, 0), NumIf(Sh.Sent(SpinAxis), Sh.SpinAxis),
					NumIf(Sh.Sent(ClubSpeed), Sh.ClubMph), NumIf(Sh.Sent(Attack), Sh.Aoa), NumIf(Sh.Sent(Face), Sh.Face), NumIf(Sh.Sent(Path), Sh.Path),
					NumIf(Sh.Sent(Loft), Sh.Loft), NumIf(Sh.Sent(Smash), Sh.Smash, 2), NumIf(Sh.Sent(LmCarry), Sh.LmCarryYd),
					Num(Sh.Carry * Yd), Num(Sh.Total * Yd), Num(Sh.Offline * Yd), Num(Sh.Apex * 3.2808399, 0), Num(Sh.FromPin * Yd), Num(Sh.ToPin * Yd),
					Num(Sh.Carry), Num(Sh.Total), Num(Sh.Offline), Num(Sh.Apex), Num(Sh.FromPin), Num(Sh.ToPin) };
				L.Add(FString::Join(F, TEXT(",")));
			}
		}
		return FString::Join(L, TEXT("\r\n")) + TEXT("\r\n");
	}

	FString CardsCsv(const TArray<otg::history::FSaved>& Rounds, const FString& OnlyPlayer)
	{
		TArray<FString> L;
		L.Add(TEXT("date,course,format,tees,player,handicap,hole,par,stroke index,length yd,strokes,to par,putts,penalties,fairway,green in regulation,picked up,mulligans"));
		for (const otg::history::FSaved& S : Rounds)
		{
			const FOTGHistoryRound& R = *S.Rec;
			for (int32 p = 0; p < R.Players.Num(); p++)
			{
				const FOTGHistoryPlayer& P = R.Players[p];
				if (!OnlyPlayer.IsEmpty() && P.Key() != OnlyPlayer) continue;
				for (const FOTGHistoryHole& H : R.Holes)
				{
					if (!H.Scores.IsValidIndex(p) || H.Scores[p].Strokes < 0) continue;
					const FOTGHistoryScore& Sc = H.Scores[p];
					const TCHAR* Fw = Sc.Fairway == 0 ? TEXT("hit") : Sc.Fairway == 1 ? TEXT("missed left") : Sc.Fairway == 2 ? TEXT("missed right") : TEXT("");
					const TCHAR* Gir = Sc.Gir == 1 ? TEXT("yes") : Sc.Gir == 0 ? TEXT("no") : TEXT("");
					TArray<FString> F = { When(R.Start), Csv(R.CourseName), Csv(R.FormatName), Csv(P.Tee.IsEmpty() ? R.Tee : P.Tee), Csv(P.Name), Num(P.Handicap),
						FString::FromInt(H.Number), FString::FromInt(H.Par), FString::FromInt(H.Index), Num(H.LengthM * Yd, 0), FString::FromInt(Sc.Strokes), FString::FromInt(Sc.Strokes - H.Par),
						Sc.Putts >= 0 ? FString::FromInt(Sc.Putts) : FString(), FString::FromInt(Sc.Penalties), Fw, Gir, Sc.bPicked ? TEXT("yes") : TEXT(""), FString::FromInt(Sc.Mulligans) };
					L.Add(FString::Join(F, TEXT(",")));
				}
			}
		}
		return FString::Join(L, TEXT("\r\n")) + TEXT("\r\n");
	}

	TSharedRef<FJsonObject> RoundJson(const FOTGHistoryRound& R)
	{
		auto V3 = [](const FVector3f& V) { return TArray<TSharedPtr<FJsonValue>>{ MakeShared<FJsonValueNumber>(FMath::RoundToDouble(V.X * 100) / 100), MakeShared<FJsonValueNumber>(FMath::RoundToDouble(V.Y * 100) / 100), MakeShared<FJsonValueNumber>(FMath::RoundToDouble(V.Z * 100) / 100) }; };
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("course"), R.CourseName); O->SetStringField(TEXT("courseId"), R.CourseId);
		O->SetStringField(TEXT("start"), R.Start.ToIso8601()); O->SetStringField(TEXT("end"), R.End.ToIso8601());
		O->SetStringField(TEXT("format"), R.FormatName); O->SetStringField(TEXT("tees"), R.Tee); O->SetStringField(TEXT("pins"), R.Pin);
		O->SetNumberField(TEXT("holesPlanned"), R.HolesPlanned); O->SetBoolField(TEXT("finished"), R.bFinished); O->SetBoolField(TEXT("online"), R.bOnline);
		O->SetBoolField(TEXT("handicaps"), R.bHandicaps); O->SetBoolField(TEXT("autoPutt"), R.bAutoPutt); O->SetBoolField(TEXT("gimmes"), R.bGimmes); O->SetBoolField(TEXT("clubBoost"), R.bBoost);
		O->SetStringField(TEXT("weather"), R.WeatherLabel); O->SetNumberField(TEXT("windMph"), R.WindMph); O->SetNumberField(TEXT("tempC"), R.TempC);
		TArray<TSharedPtr<FJsonValue>> Ps;
		for (const FOTGHistoryPlayer& P : R.Players)
		{
			const TSharedRef<FJsonObject> J = MakeShared<FJsonObject>();
			J->SetStringField(TEXT("name"), P.Name); J->SetStringField(TEXT("tees"), P.Tee); J->SetStringField(TEXT("team"), P.Team);
			J->SetNumberField(TEXT("handicap"), P.Handicap); J->SetBoolField(TEXT("leftHanded"), P.bLeftHanded);
			Ps.Add(MakeShared<FJsonValueObject>(J));
		}
		O->SetArrayField(TEXT("players"), Ps);
		TArray<TSharedPtr<FJsonValue>> Hs;
		for (const FOTGHistoryHole& H : R.Holes)
		{
			const TSharedRef<FJsonObject> J = MakeShared<FJsonObject>();
			J->SetNumberField(TEXT("number"), H.Number); J->SetNumberField(TEXT("par"), H.Par); J->SetNumberField(TEXT("strokeIndex"), H.Index);
			J->SetNumberField(TEXT("lengthM"), FMath::RoundToDouble(H.LengthM * 10) / 10);
			J->SetArrayField(TEXT("tee"), V3(H.Tee)); J->SetArrayField(TEXT("pin"), V3(H.Pin));
			TArray<TSharedPtr<FJsonValue>> Sc;
			for (const FOTGHistoryScore& S : H.Scores)
			{
				const TSharedRef<FJsonObject> K = MakeShared<FJsonObject>();
				K->SetNumberField(TEXT("strokes"), S.Strokes); K->SetNumberField(TEXT("putts"), S.Putts); K->SetNumberField(TEXT("penalties"), S.Penalties);
				K->SetNumberField(TEXT("fairway"), S.Fairway); K->SetNumberField(TEXT("gir"), S.Gir); K->SetBoolField(TEXT("picked"), S.bPicked); K->SetNumberField(TEXT("mulligans"), S.Mulligans);
				Sc.Add(MakeShared<FJsonValueObject>(K));
			}
			J->SetArrayField(TEXT("scores"), Sc);
			Hs.Add(MakeShared<FJsonValueObject>(J));
		}
		O->SetArrayField(TEXT("holes"), Hs);
		TArray<TSharedPtr<FJsonValue>> Ss;
		for (const FOTGHistoryShot& Sh : R.Shots)
		{
			using namespace OTGShotData;
			const TSharedRef<FJsonObject> J = MakeShared<FJsonObject>();
			J->SetNumberField(TEXT("player"), Sh.Player); J->SetNumberField(TEXT("hole"), R.Holes.IsValidIndex(Sh.Hole) ? R.Holes[Sh.Hole].Number : 0);
			J->SetNumberField(TEXT("stroke"), Sh.Stroke); J->SetNumberField(TEXT("penalty"), Sh.Penalty);
			J->SetStringField(TEXT("club"), otg::history::ClubName(Sh.Club)); J->SetStringField(TEXT("clubCode"), Sh.Club);
			J->SetStringField(TEXT("lie"), LieName(Sh.Lie)); J->SetStringField(TEXT("landed"), LieName(Sh.Landed)); J->SetStringField(TEXT("ended"), LieName(Sh.Ended));
			J->SetStringField(TEXT("result"), EndName(Sh.End)); J->SetStringField(TEXT("source"), Sh.Source); J->SetNumberField(TEXT("secs"), Sh.Secs);
			const TSharedRef<FJsonObject> Lm = MakeShared<FJsonObject>();
			auto Put = [&](uint16 Bit, const TCHAR* K, double V) { if (Sh.Sent(Bit)) Lm->SetNumberField(K, FMath::RoundToDouble(V * 100) / 100); };
			Put(BallSpeed, TEXT("ballMph"), Sh.BallMph); Put(Launch, TEXT("launchDeg"), Sh.Vla); Put(Direction, TEXT("directionDeg"), Sh.Hla);
			Put(TotalSpin, TEXT("totalSpin"), Sh.TotalSpin); Put(BackSpin, TEXT("backSpin"), Sh.BackSpin); Put(SideSpin, TEXT("sideSpin"), Sh.SideSpin); Put(SpinAxis, TEXT("spinAxisDeg"), Sh.SpinAxis);
			Put(ClubSpeed, TEXT("clubMph"), Sh.ClubMph); Put(Attack, TEXT("attackDeg"), Sh.Aoa); Put(Face, TEXT("faceDeg"), Sh.Face); Put(Path, TEXT("pathDeg"), Sh.Path);
			Put(Loft, TEXT("loftDeg"), Sh.Loft); Put(Smash, TEXT("smash"), Sh.Smash); Put(LmCarry, TEXT("carryYd"), Sh.LmCarryYd);
			J->SetObjectField(TEXT("launchMonitor"), Lm);
			J->SetNumberField(TEXT("carryM"), Sh.Carry); J->SetNumberField(TEXT("totalM"), Sh.Total); J->SetNumberField(TEXT("offlineM"), Sh.Offline);
			J->SetNumberField(TEXT("apexM"), Sh.Apex); J->SetNumberField(TEXT("fromPinM"), Sh.FromPin); J->SetNumberField(TEXT("toPinM"), Sh.ToPin);
			J->SetArrayField(TEXT("start"), V3(Sh.Start)); J->SetArrayField(TEXT("rest"), V3(Sh.Rest));
			// (its flight: course metres, x east, y up, z north, with each point's seconds from the strike)
			TArray<TSharedPtr<FJsonValue>> Fl;
			for (int32 i = 0; i < Sh.Points.Num(); i++)
			{
				TArray<TSharedPtr<FJsonValue>> Pt = V3(Sh.Points[i]);
				Pt.Add(MakeShared<FJsonValueNumber>(Sh.Times.IsValidIndex(i) ? FMath::RoundToDouble(Sh.Times[i] * 100) / 100 : 0.0));
				Fl.Add(MakeShared<FJsonValueArray>(Pt));
			}
			J->SetArrayField(TEXT("flight"), Fl);
			Ss.Add(MakeShared<FJsonValueObject>(J));
		}
		O->SetArrayField(TEXT("shots"), Ss);
		return O;
	}
}

const TArray<FString>& SOTGMainMenu::HistoryExportKinds()
{
	static const TArray<FString> K = { TEXT("shots"), TEXT("cards"), TEXT("json") };
	return K;
}

FString SOTGMainMenu::HistoryExportLabel(const FString& K)
{
	if (K == TEXT("cards")) return TEXT("Scorecards (CSV, spreadsheets)");
	if (K == TEXT("json")) return TEXT("Everything (JSON)");
	return TEXT("Every shot (CSV, spreadsheets)");
}

// The rounds given (newest first), in the format picked, to Documents\OpenTeeGolf\Exports - the folder
// opened on the file
bool SOTGMainMenu::ExportHistory(const TArray<otg::history::FSaved>& Rounds, const FString& Kind, FString& Note)
{
	if (!Rounds.Num()) { Note = TEXT("No rounds to export"); return false; }
	const FString Dir = FPaths::Combine(FPlatformProcess::UserDir(), TEXT("OpenTeeGolf"), TEXT("Exports"));
	IFileManager::Get().MakeDirectory(*Dir, true);
	const FString Stamp = FDateTime::Now().ToString(TEXT("%Y-%m-%d_%H%M"));
	FString File, Text;
	if (Kind == TEXT("json"))
	{
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("exported"), FDateTime::Now().ToIso8601());
		O->SetStringField(TEXT("units"), TEXT("metres, mph, rpm, degrees; positions in course metres (x east, y up, z north)"));
		TArray<TSharedPtr<FJsonValue>> L;
		for (const otg::history::FSaved& S : Rounds) L.Add(MakeShared<FJsonValueObject>(RoundJson(*S.Rec)));
		O->SetArrayField(TEXT("rounds"), L);
		FJsonSerializer::Serialize(O, TJsonWriterFactory<>::Create(&Text));
		File = FPaths::Combine(Dir, TEXT("history_") + Stamp + TEXT(".json"));
	}
	else
	{
		Text = Kind == TEXT("cards") ? CardsCsv(Rounds, HistoryPlayerKey) : ShotsCsv(Rounds, HistoryPlayerKey);
		File = FPaths::Combine(Dir, (Kind == TEXT("cards") ? TEXT("scorecards_") : TEXT("shots_")) + Stamp + TEXT(".csv"));
	}
	// (CSV with a byte-order mark, so a spreadsheet reads its names' accents right)
	if (!FFileHelper::SaveStringToFile(Text, *File, Kind == TEXT("json") ? FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM : FFileHelper::EEncodingOptions::ForceUTF8))
	{
		Note = TEXT("Couldn't write the file in Documents\\OpenTeeGolf\\Exports");
		return false;
	}
	if (!FParse::Param(FCommandLine::Get(), TEXT("historytest"))) FPlatformProcess::ExploreFolder(*File);
	Note = FString::Printf(TEXT("Exported %d round%s to %s"), Rounds.Num(), Rounds.Num() == 1 ? TEXT("") : TEXT("s"), *FPaths::GetCleanFilename(File));
	return true;
}
