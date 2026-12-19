#include "Round/OTGGameHistory.h"
#include "Round/OTGHistory.h"
#include "UI/OTGUnits.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGGameHistory, Log, All);

namespace
{
	FString GamesPath()
	{
		// (the games' tests keep theirs apart, as History's own do)
		const FString Dir = FParse::Param(FCommandLine::Get(), TEXT("targettest"))
			? FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("HistoryTest")) : otg::history::Folder();
		return Dir / TEXT("games.json");
	}

	TArray<TSharedPtr<FJsonValue>> ReadAll()
	{
		FString Text;
		TArray<TSharedPtr<FJsonValue>> Out;
		if (!FFileHelper::LoadFileToString(Text, *GamesPath())) return Out;
		TSharedPtr<FJsonObject> Root;
		if (FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) && Root.IsValid())
		{
			const TArray<TSharedPtr<FJsonValue>>* Games = nullptr;
			if (Root->TryGetArrayField(TEXT("games"), Games)) Out = *Games;
		}
		return Out;
	}
}

FString FOTGGameRecord::Result() const
{
	auto Far = [this](double M) { return M < 0 ? FString(TEXT("-")) : M < 20 && Kind != TEXT("long") ? otg::units::Short(M) : otg::units::Distance(M); };
	if (Kind == TEXT("targets") || Kind == TEXT("knock") || Kind == TEXT("balloons") || Kind == TEXT("hoops") || Kind == TEXT("boats"))
		return Players.Num() ? FString::Printf(TEXT("%d points"), Players[0].Score) : FString();
	if (Kind == TEXT("bocce") || Kind == TEXT("twentyone"))
	{
		FString S;
		TArray<int32> Order;
		for (int32 i = 0; i < Players.Num(); i++) Order.Add(i);
		Order.Sort([this](int32 A, int32 B) { return Players[A].Score > Players[B].Score; });
		for (int32 i : Order) S += FString::Printf(TEXT("%s%s %d"), S.IsEmpty() ? TEXT("") : TEXT("  ·  "), *Players[i].Name, Players[i].Score);
		return S;
	}
	if (Players.Num() > 1)
		return Players.IsValidIndex(Winner) ? FString::Printf(TEXT("%s wins  ·  %s"), *Players[Winner].Name, *Far(Players[Winner].BestM)) : FString(TEXT("Nobody counted"));
	return Players.Num() ? Far(Players[0].BestM) : FString();
}

void otg::gamehistory::Add(const FOTGGameRecord& R)
{
	TSharedRef<FJsonObject> G = MakeShared<FJsonObject>();
	G->SetStringField(TEXT("when"), R.When.ToIso8601());
	G->SetStringField(TEXT("kind"), R.Kind);
	G->SetStringField(TEXT("title"), R.Title);
	G->SetStringField(TEXT("describe"), R.Describe);
	G->SetStringField(TEXT("where"), R.Where);
	G->SetNumberField(TEXT("winner"), R.Winner);
	G->SetNumberField(TEXT("shots"), R.Shots);
	G->SetNumberField(TEXT("bullseyes"), R.Bullseyes);
	G->SetNumberField(TEXT("blocks"), R.Blocks);
	G->SetNumberField(TEXT("onTheFull"), R.OnTheFull);
	G->SetNumberField(TEXT("cleared"), R.Cleared);
	G->SetNumberField(TEXT("ends"), R.Ends);
	G->SetBoolField(TEXT("newBest"), R.bNewBest);
	TArray<TSharedPtr<FJsonValue>> Ps;
	for (const FOTGGameRecord::FPlayer& P : R.Players)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("name"), P.Name);
		O->SetStringField(TEXT("colour"), P.Colour.ToFColor(true).ToHex());
		O->SetNumberField(TEXT("score"), P.Score);
		O->SetNumberField(TEXT("bestM"), FMath::RoundToDouble(P.BestM * 100) / 100);
		O->SetNumberField(TEXT("balls"), P.Balls);
		O->SetNumberField(TEXT("counted"), P.Counted);
		Ps.Add(MakeShared<FJsonValueObject>(O));
	}
	G->SetArrayField(TEXT("players"), Ps);
	TArray<TSharedPtr<FJsonValue>> All = ReadAll();
	All.Add(MakeShared<FJsonValueObject>(G));
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("version"), 1);
	Root->SetArrayField(TEXT("games"), All);
	FString Text;
	FJsonSerializer::Serialize(Root, TJsonWriterFactory<>::Create(&Text));
	const FString Path = GamesPath();
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
	if (FFileHelper::SaveStringToFile(Text, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
		UE_LOG(LogOTGGameHistory, Display, TEXT("History: %s kept (%s), %d game(s) in %s"), *R.Title, *R.Result(), All.Num(), *Path);
}

TArray<FOTGGameRecord> otg::gamehistory::List()
{
	TArray<FOTGGameRecord> Out;
	for (const TSharedPtr<FJsonValue>& V : ReadAll())
	{
		const TSharedPtr<FJsonObject> G = V.IsValid() ? V->AsObject() : nullptr;
		if (!G.IsValid()) continue;
		FOTGGameRecord R;
		FDateTime::ParseIso8601(*G->GetStringField(TEXT("when")), R.When);
		R.Kind = G->GetStringField(TEXT("kind"));
		R.Title = G->GetStringField(TEXT("title"));
		R.Describe = G->GetStringField(TEXT("describe"));
		G->TryGetStringField(TEXT("where"), R.Where);
		R.Winner = G->GetIntegerField(TEXT("winner"));
		R.Shots = G->GetIntegerField(TEXT("shots"));
		G->TryGetNumberField(TEXT("bullseyes"), R.Bullseyes);
		G->TryGetNumberField(TEXT("blocks"), R.Blocks);
		G->TryGetNumberField(TEXT("onTheFull"), R.OnTheFull);
		G->TryGetNumberField(TEXT("cleared"), R.Cleared);
		G->TryGetNumberField(TEXT("ends"), R.Ends);
		G->TryGetBoolField(TEXT("newBest"), R.bNewBest);
		const TArray<TSharedPtr<FJsonValue>>* Ps = nullptr;
		if (G->TryGetArrayField(TEXT("players"), Ps))
			for (const TSharedPtr<FJsonValue>& PV : *Ps)
			{
				const TSharedPtr<FJsonObject> O = PV.IsValid() ? PV->AsObject() : nullptr;
				if (!O.IsValid()) continue;
				FOTGGameRecord::FPlayer P;
				P.Name = O->GetStringField(TEXT("name"));
				P.Colour = FLinearColor::FromSRGBColor(FColor::FromHex(O->GetStringField(TEXT("colour"))));
				P.Score = O->GetIntegerField(TEXT("score"));
				P.BestM = O->GetNumberField(TEXT("bestM"));
				O->TryGetNumberField(TEXT("balls"), P.Balls);
				O->TryGetNumberField(TEXT("counted"), P.Counted);
				R.Players.Add(P);
			}
		Out.Add(R);
	}
	Out.Sort([](const FOTGGameRecord& A, const FOTGGameRecord& B) { return A.When > B.When; });
	return Out;
}

bool otg::gamehistory::Clear()
{
	return IFileManager::Get().Delete(*GamesPath(), false, true, true);
}
