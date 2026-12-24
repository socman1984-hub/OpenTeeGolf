// See OTGMods.h.

#include "App/OTGMods.h"

#include "Course/OTGTextures.h"
#include "World/OTGGrassFwd.h"

#include "Dom/JsonObject.h"
#include "Engine/Texture2D.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/Package.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGMods, Log, All);

namespace
{
	const TCHAR* Section = TEXT("OpenTeeGolf.Mods");
	const TCHAR* Bumps = TEXT("_normal");
	constexpr int32 MaxSide = 2048;     // (a texture's: a bigger picture is halved until it fits)
	constexpr int32 MaxFile = 8192;     // (a picture's: past it, unpacking alone would take gigabytes)

	bool bScanned = false;
	TArray<otg::mods::FMod> Mods;
	TSet<FString> Off;

	// (each picture made once while anything draws it: the ground asks again whenever its look changes)
	struct FMade { TWeakObjectPtr<UTexture2D> T; FLinearColor Mean = FLinearColor::White; FDateTime Stamp; bool bBad = false; };
	TMap<FString, FMade> Made;

	FString Tidy(const FString& S, int32 Max)
	{
		FString O = S.Replace(TEXT("\r"), TEXT(" ")).Replace(TEXT("\n"), TEXT(" ")).TrimStartAndEnd();
		return O.Len() > Max ? O.Left(Max) + TEXT("...") : O;
	}

	bool IsPart(const FString& Key)
	{
		for (const otg::mods::FPart& P : otg::mods::Parts())
			if (Key == P.Key || (P.bGround && Key == FString(P.Key) + Bumps)) return true;
		return false;
	}

	// (a picture by its first bytes, and not one that failed to open earlier: nothing else read, the menu asks often)
	bool LooksRight(const FString& File)
	{
		if (const FMade* X = Made.Find(File); X && X->bBad && X->Stamp == IFileManager::Get().GetTimeStamp(*File)) return false;
		uint8 B[4] = { 0, 0, 0, 0 };
		TUniquePtr<FArchive> In(IFileManager::Get().CreateFileReader(*File, FILEREAD_Silent));
		if (!In || In->TotalSize() < 4) return false;
		In->Serialize(B, 4);
		return (B[0] == 0x89 && B[1] == 'P' && B[2] == 'N' && B[3] == 'G') || (B[0] == 0xFF && B[1] == 0xD8);
	}

	void ReadFolder(otg::mods::FMod& M)
	{
		TArray<FString> Found;
		IFileManager::Get().FindFiles(Found, *FPaths::Combine(M.Dir, TEXT("*")), true, false);
		Found.Sort();
		for (const FString& F : Found)
		{
			const FString Ext = FPaths::GetExtension(F).ToLower();
			if (Ext != TEXT("png") && Ext != TEXT("jpg") && Ext != TEXT("jpeg")) continue;
			const FString Key = FPaths::GetBaseFilename(F).ToLower();
			if (!IsPart(Key)) M.Unused.Add(F);
			else if (!LooksRight(FPaths::Combine(M.Dir, F))) M.Bad.Add(F);
			else if (!M.Files.Contains(Key)) M.Files.Add(Key, FPaths::Combine(M.Dir, F));
		}
	}

	// (a picture that opens and isn't too big, by its first bytes' word: nothing unpacked yet)
	bool Readable(const FString& File)
	{
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *File)) return false;
		IImageWrapperModule& Module = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
		const EImageFormat Format = Module.DetectImageFormat(Bytes.GetData(), Bytes.Num());
		if (Format != EImageFormat::PNG && Format != EImageFormat::JPEG) { UE_LOG(LogOTGMods, Warning, TEXT("%s isn't a PNG or JPEG picture"), *File); return false; }
		TSharedPtr<IImageWrapper> Img = Module.CreateImageWrapper(Format);
		if (!Img.IsValid() || !Img->SetCompressed(Bytes.GetData(), Bytes.Num())) { UE_LOG(LogOTGMods, Warning, TEXT("%s can't be read"), *File); return false; }
		if (Img->GetWidth() < 1 || Img->GetHeight() < 1 || Img->GetWidth() > MaxFile || Img->GetHeight() > MaxFile)
		{
			UE_LOG(LogOTGMods, Warning, TEXT("%s is %lld x %lld: %d a side at most"), *File, int64(Img->GetWidth()), int64(Img->GetHeight()), MaxFile);
			return false;
		}
		return true;
	}

	bool SavePng(const FString& File, int32 W, int32 H, TFunctionRef<FColor(float, float)> At)
	{
		TArray<FColor> Px;
		Px.SetNumUninitialized(W * H);
		for (int32 y = 0; y < H; y++) for (int32 x = 0; x < W; x++) Px[y * W + x] = At((x + 0.5f) / W, (y + 0.5f) / H);
		TSharedPtr<IImageWrapper> Img = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper")).CreateImageWrapper(EImageFormat::PNG);
		if (!Img.IsValid() || !Img->SetRaw(Px.GetData(), int64(Px.Num()) * sizeof(FColor), W, H, ERGBFormat::BGRA, 8)) return false;
		const TArray64<uint8> Bytes = Img->GetCompressed();
		return Bytes.Num() > 0 && FFileHelper::SaveArrayToFile(TArrayView64<const uint8>(Bytes.GetData(), Bytes.Num()), *File);
	}
}

const TArray<otg::mods::FPart>& otg::mods::Parts()
{
	static const TArray<FPart> L = {
		{ TEXT("ball"), TEXT("golf ball"), false },
		{ TEXT("flag"), TEXT("flag"), false },
		{ TEXT("tee"), TEXT("tee boxes"), true },
		{ TEXT("fairway"), TEXT("fairways"), true },
		{ TEXT("green"), TEXT("greens"), true },
		{ TEXT("fringe"), TEXT("fringe"), true },
		{ TEXT("first_cut"), TEXT("first cut"), true },
		{ TEXT("rough"), TEXT("rough"), true },
		{ TEXT("sand"), TEXT("bunker sand"), true },
	};
	return L;
}

FString otg::mods::Folder()
{
	FString Dir;
	if (FParse::Value(FCommandLine::Get(), TEXT("modsdir="), Dir) && !Dir.IsEmpty()) return Dir;
	return FPaths::Combine(FPlatformProcess::UserDir(), TEXT("OpenTeeGolf"), TEXT("Mods"));
}

void otg::mods::Scan()
{
	bScanned = true;
	Mods.Reset();
	Off.Reset();
	if (FParse::Param(FCommandLine::Get(), TEXT("nomods"))) return;
	TArray<FString> L;
	if (GConfig) GConfig->GetArray(Section, TEXT("Off"), L, GGameUserSettingsIni);
	Off.Append(L);
	TArray<FString> Dirs;
	IFileManager::Get().FindFiles(Dirs, *FPaths::Combine(Folder(), TEXT("*")), false, true);
	Dirs.Sort();
	for (const FString& D : Dirs)
	{
		FMod M;
		M.Id = M.Name = D;
		M.Dir = FPaths::Combine(Folder(), D);
		ReadFolder(M);
		// (unzipped into a folder of its own name inside another: the inner one)
		if (!M.Files.Num() && !M.Unused.Num() && !M.Bad.Num())
		{
			TArray<FString> In;
			IFileManager::Get().FindFiles(In, *FPaths::Combine(M.Dir, TEXT("*")), false, true);
			if (In.Num() == 1) { M.Dir = FPaths::Combine(M.Dir, In[0]); ReadFolder(M); }
		}
		FString Text;
		if (FFileHelper::LoadFileToString(Text, *FPaths::Combine(M.Dir, TEXT("mod.json")), FFileHelper::EHashOptions::None, FILEREAD_Silent))
		{
			TSharedPtr<FJsonObject> O;
			if (FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), O) && O.IsValid())
			{
				FString S;
				if (O->TryGetStringField(TEXT("name"), S) && !Tidy(S, 60).IsEmpty()) M.Name = Tidy(S, 60);
				if (O->TryGetStringField(TEXT("author"), S)) M.Author = Tidy(S, 60);
				if (O->TryGetStringField(TEXT("about"), S)) M.About = Tidy(S, 240);
			}
			else UE_LOG(LogOTGMods, Warning, TEXT("%s: its mod.json can't be read"), *D);
		}
		UE_LOG(LogOTGMods, Display, TEXT("Mod %s: %d picture(s)%s"), *D, M.Files.Num(), Off.Contains(D) ? TEXT(", off") : TEXT(""));
		Mods.Add(MoveTemp(M));
	}
}

const TArray<otg::mods::FMod>& otg::mods::All()
{
	if (!bScanned) Scan();
	return Mods;
}

bool otg::mods::On(const FString& Id)
{
	All();
	return !Off.Contains(Id);
}

void otg::mods::Set(const FString& Id, bool b)
{
	All();
	if (b) Off.Remove(Id); else Off.Add(Id);
	if (!GConfig) return;
	GConfig->SetArray(Section, TEXT("Off"), Off.Array(), GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

const otg::mods::FMod* otg::mods::Has(const FString& Key)
{
	for (const FMod& M : All())
		if (M.Files.Contains(Key) && On(M.Id)) return &M;
	return nullptr;
}

UTexture2D* otg::mods::Picture(const FString& Key, FLinearColor* Mean)
{
	const FMod* M = Has(Key);
	if (!M) return nullptr;
	const FString& File = M->Files[Key];
	const FDateTime Stamp = IFileManager::Get().GetTimeStamp(*File);
	FMade& X = Made.FindOrAdd(File);
	if (X.Stamp != Stamp) { X = FMade(); X.Stamp = Stamp; }   // (painted again since)
	if (X.bBad) return nullptr;
	if (!X.T.IsValid())
	{
		const bool bBump = Key.EndsWith(Bumps);
		FPicture Px;
		UTexture2D* T = Readable(File) ? otg::LoadTexture(File, bBump ? otg::ETexKind::Data : otg::ETexKind::Photo, MaxSide, GetTransientPackage(), &Px) : nullptr;
		if (!T) { X.bBad = true; UE_LOG(LogOTGMods, Warning, TEXT("Mod %s: %s left as the game's own"), *M->Id, *Key); return nullptr; }
		T->AddressX = T->AddressY = TA_Wrap;
		T->UpdateResource();
		// (averaged as its mips are, so it's the colour the ground's material divides it by)
		double Sum[3] = { 0, 0, 0 };
		const int64 N = int64(Px.W) * Px.H;
		for (int64 q = 0; q < N; q++) for (int32 c = 0; c < 3; c++) Sum[c] += Px.Pixels[q * 4 + c];
		X.Mean = FLinearColor::FromSRGBColor(FColor(uint8(Sum[2] / N + 0.5), uint8(Sum[1] / N + 0.5), uint8(Sum[0] / N + 0.5)));
		X.T = T;
		UE_LOG(LogOTGMods, Display, TEXT("Mod %s: %s, %d x %d, mean %s"), *M->Id, *Key, Px.W, Px.H, *X.Mean.ToString());
	}
	if (Mean) *Mean = X.Mean;
	return X.T.Get();
}

FLinearColor otg::mods::TurfTint(const FString& Surface, const FLinearColor& From)
{
	FLinearColor Mean;
	if (!Picture(Surface == TEXT("cut1") ? TEXT("first_cut") : Surface, &Mean)) return FLinearColor::White;
	// (the course's sun and exposure draw a ground colour three times as light or more: brought down by that,
	// so on screen it's about as light as in the picture)
	constexpr float Lit = 0.3f;
	auto K = [](float To, float F) { return FMath::Clamp(To * Lit / FMath::Max(F, 0.002f), 0.02f, 40.f); };
	return FLinearColor(K(Mean.R, From.R), K(Mean.G, From.G), K(Mean.B, From.B), 1.f);
}

FString otg::mods::MakeStarter()
{
	FString Id = TEXT("My mod");
	for (int32 n = 2; IFileManager::Get().DirectoryExists(*FPaths::Combine(Folder(), Id)); n++) Id = FString::Printf(TEXT("My mod %d"), n);
	const FString Dir = FPaths::Combine(Folder(), Id);
	if (!IFileManager::Get().MakeDirectory(*Dir, true)) return FString();
	const FColor White(245, 245, 240), Navy(24, 44, 92), Gold(238, 178, 44);
	// a band round the ball with gold edges
	bool bOk = SavePng(FPaths::Combine(Dir, TEXT("ball.png")), 1024, 512, [&](float U, float V) {
		const float D = FMath::Abs(V - 0.5f);
		return D < 0.09f ? Navy : D < 0.115f ? Gold : White;
	});
	// halves of navy and white, a gold disc in the middle (the flag is 55 x 36 cm)
	bOk &= SavePng(FPaths::Combine(Dir, TEXT("flag.png")), 1100, 720, [&](float U, float V) {
		const float R = FVector2f((U - 0.5f) * 55.f, (V - 0.5f) * 36.f).Size();
		return R < 9.f ? Gold : R < 10.2f ? White : V < 0.5f ? Navy : White;
	});
	const TCHAR* NL = TEXT("\r\n");
	bOk &= FFileHelper::SaveStringToFile(FString::Printf(TEXT("{%s  \"name\": \"%s\",%s  \"author\": \"\",%s  \"about\": \"A ball and a flag to paint over.\"%s}%s"), NL, *Id, NL, NL, NL, NL),
		*FPaths::Combine(Dir, TEXT("mod.json")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	FString Names;
	for (const FPart& P : Parts()) Names += FString::Printf(TEXT("  %-12s the %s%s"), P.Key, P.Name, NL);
	bOk &= FFileHelper::SaveStringToFile(FString::Printf(TEXT(
		"A Big Splash Golf mod: pictures that replace the game's own.%s%s"
		"Paint over ball.png and flag.png, or add more pictures. Each one's name says what it replaces (.png or .jpg):%s%s%s%s"
		"The ball's picture wraps round it like a map of the world, twice as wide as it is high.%s"
		"The flag's is 55 wide to 36 high. The pole is on its left from one side and its right from the other.%s"
		"The ground's repeat every few metres, so use ones whose edges meet. Their colors are used as they are.%s"
		"A ground picture can have a normal map (DirectX style) for its bumps: fairway_normal.png, for example.%s"
		"Pictures bigger than 2048 are made smaller.%s%s"
		"Changes show the next time you start a round or the range. To share a mod, zip its folder.%s"), NL, NL, NL, NL, *Names, NL, NL, NL, NL, NL, NL, NL, NL),
		*FPaths::Combine(Dir, TEXT("README.txt")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	Scan();
	return bOk ? Dir : FString();
}
