// See OTGMods.h.

#include "App/OTGMods.h"

#include "Course/OTGTextures.h"
#include "Glb/OTGGlbModel.h"
#include "World/OTGGrassFwd.h"

#include "Algo/Find.h"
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

	const TCHAR* ThingMark = TEXT("mod:");
	constexpr float LeastM = 0.05f, MostM = 200.f;

	// (each model read once for its size and outline: read again when its file changes)
	struct FShape { FDateTime Stamp; int64 Size = 0; TArray<FVector2f> Hull; FBox3f Box = FBox3f(ForceInit); int32 Triangles = 0; FString Problem; FBox2f Feet = FBox2f(ForceInit); bool bSeeThrough = false; };
	TMap<FString, FShape> Shapes;

	// (the mown cuts a mod can have blades for, and how tall they can be, m: past it they'd be another cut)
	struct FCut { const TCHAR* Key; float Lo, Hi; };
	constexpr FCut Cuts[] = { { TEXT("green"), .002f, .015f }, { TEXT("fringe"), .003f, .03f }, { TEXT("fairway"), .003f, .03f }, { TEXT("first_cut"), .005f, .06f }, { TEXT("rough"), .02f, .25f } };

	const FShape& ShapeOf(const FString& File)
	{
		const FFileStatData D = IFileManager::Get().GetStatData(*File);
		FShape& S = Shapes.FindOrAdd(File);
		if (S.Stamp == D.ModificationTime && S.Size == D.FileSize) return S;
		S = FShape();
		S.Stamp = D.ModificationTime; S.Size = D.FileSize;
		otg::FGlbModel G;
		if (!otg::ReadGlbModel(File, G, S.Problem, true)) return S;
		S.Box = G.Box;
		S.Triangles = G.Triangles;
		// (its feet: the lowest seventh of it)
		for (const otg::FGlbPart& P : G.Parts)
		{
			for (int32 i : P.Indices) if (P.Positions[i].Y <= G.Box.Min.Y + G.Box.GetSize().Y * .15f) S.Feet += FVector2f(P.Positions[i].X, P.Positions[i].Z);
			S.bSeeThrough |= G.Materials.IsValidIndex(P.Material) && G.Materials[P.Material].Mode != otg::FGlbMaterial::EMode::Solid;
		}
		TArray<FVector2f> Pts;
		for (const otg::FGlbPart& P : G.Parts) for (int32 i : P.Indices) Pts.Add(FVector2f(P.Positions[i].X, P.Positions[i].Z));
		// (thinned first: the outermost of a fine grid is all the hull needs)
		TSet<FIntPoint> Seen;
		const float Cell = FMath::Max(S.Box.GetSize().GetMax() / 2000.f, 1e-6f);
		TArray<FVector2f> Few;
		for (const FVector2f& P : Pts)
		{
			bool bHad = false;
			Seen.Add(FIntPoint(FMath::RoundToInt32((P.X - S.Box.Min.X) / Cell), FMath::RoundToInt32((P.Y - S.Box.Min.Z) / Cell)), &bHad);
			if (!bHad) Few.Add(P);
		}
		// (Andrew's monotone chain)
		Few.Sort([](const FVector2f& A, const FVector2f& B) { return A.X < B.X || (A.X == B.X && A.Y < B.Y); });
		auto Left = [](const FVector2f& O, const FVector2f& A, const FVector2f& B) { return (double(A.X) - O.X) * (double(B.Y) - O.Y) - (double(A.Y) - O.Y) * (double(B.X) - O.X) > 0; };
		TArray<FVector2f>& H = S.Hull;
		for (int32 Way = 0; Way < 2; Way++)
		{
			const int32 From = H.Num();
			for (int32 k = 0; k < Few.Num(); k++)
			{
				const FVector2f& P = Few[Way ? Few.Num() - 1 - k : k];
				while (H.Num() >= From + 2 && !Left(H[H.Num() - 2], H.Last(), P)) H.Pop();
				H.Add(P);
			}
			if (H.Num()) H.Pop();
		}
		return S;
	}

	// (its corners cut down to a dozen, each time the one that matters least)
	void Simplify(TArray<FVector2D>& P)
	{
		while (P.Num() > 3)
		{
			int32 Least = 0;
			double Best = TNumericLimits<double>::Max();
			for (int32 i = 0; i < P.Num(); i++)
			{
				const FVector2D& A = P[(i + P.Num() - 1) % P.Num()], & C = P[(i + 1) % P.Num()];
				const double Area = FMath::Abs(FVector2D::CrossProduct(P[i] - A, C - A)) / 2;
				if (Area < Best) { Best = Area; Least = i; }
			}
			if (P.Num() <= 12 && Best > 0.002) break;
			P.RemoveAt(Least);
		}
	}

	FString Pretty(const FString& Key)
	{
		FString S = Key.Replace(TEXT("_"), TEXT(" ")).Replace(TEXT("-"), TEXT(" ")).TrimStartAndEnd();
		if (S.Len()) S[0] = FChar::ToUpper(S[0]);
		return Tidy(S, 40);
	}

	// The buildings, objects, trees, tall grass and mown blades in a mod's folder, and what its mod.json says of them ("models": { "<the
	// file's name>": { "name", "width" or "height" (m), "turn" (degrees), "sink" (m), "solid", "seasons" } })
	void ReadThings(otg::mods::FMod& M, const TSharedPtr<FJsonObject>& About)
	{
		TMap<FString, TSharedPtr<FJsonObject>> Said;
		const TSharedPtr<FJsonObject>* All = nullptr;
		if (About.IsValid() && About->TryGetObjectField(TEXT("models"), All))
			for (const auto& P : (*All)->Values)
			{
				const TSharedPtr<FJsonObject>* O = nullptr;
				FString Key = FString(P.Key).ToLower();
				Key.RemoveFromEnd(TEXT(".glb"));
				if (P.Value.IsValid() && P.Value->TryGetObject(O)) Said.Add(Key, *O);
			}
		// (a folder inside trees or grass: one of them, of several models)
		TArray<FString> Dirs = { TEXT("buildings"), TEXT("objects"), TEXT("trees"), TEXT("grass"), TEXT("turf") };
		for (const FString Plants : { TEXT("trees"), TEXT("grass") })
		{
			TArray<FString> Kinds;
			IFileManager::Get().FindFiles(Kinds, *FPaths::Combine(M.Dir, Plants, TEXT("*")), false, true);
			Kinds.Sort();
			for (const FString& K : Kinds) Dirs.Add(Plants + TEXT("/") + K);
		}
		for (const FString& Dir : Dirs)
		{
			TArray<FString> Found;
			IFileManager::Get().FindFiles(Found, *FPaths::Combine(M.Dir, Dir, TEXT("*")), true, false);
			Found.Sort();
			for (const FString& F : Found)
			{
				const FString Ext = FPaths::GetExtension(F).ToLower();
				const bool bGlb = Ext == TEXT("glb");
				if (!bGlb && Ext != TEXT("gltf") && Ext != TEXT("fbx") && Ext != TEXT("obj")) continue;
				const FString Key = FPaths::GetBaseFilename(F).ToLower();
				otg::mods::FThing T;
				T.bTree = Dir.StartsWith(TEXT("trees"));
				T.bGrass = Dir.StartsWith(TEXT("grass"));
				T.bTurf = Dir == TEXT("turf");
				const FCut* Cut = T.bTurf ? Algo::FindByPredicate(Cuts, [&](const FCut& X) { return Key == X.Key; }) : nullptr;
				const FString Set = T.IsPlant() && Dir.Contains(TEXT("/")) ? Dir.Mid(6) : FString();   // (past "trees/", "grass/")
				T.Type = FString::Printf(TEXT("%s%s/%s%s"), ThingMark, *M.Id, T.IsPlant() ? *(Dir.ToLower() + TEXT("/")) : TEXT(""), *Key);
				if (T.IsPlant()) T.Tree = Set.IsEmpty() ? T.Type : FString::Printf(TEXT("%s%s/%s"), ThingMark, *M.Id, *Dir.ToLower());
				if (M.Things.ContainsByPredicate([&](const otg::mods::FThing& X) { return X.Type == T.Type; })) continue;
				T.Name = Pretty(Set.IsEmpty() ? FPaths::GetBaseFilename(F) : Set);
				T.File = FPaths::Combine(M.Dir, Dir, F);
				T.bObject = Dir == TEXT("objects");
				double Wide = 0, High = 0, V = 0;
				if (const TSharedPtr<FJsonObject>* O = Said.Find(Set.IsEmpty() ? Key : Set.ToLower()))
				{
					FString S;
					auto Num = [&](const TCHAR* K, double Lo, double Hi) { return (*O)->TryGetNumberField(K, V) && FMath::IsFinite(V) ? FMath::Clamp(V, Lo, Hi) : 0.0; };
					if ((*O)->TryGetStringField(TEXT("name"), S) && !Tidy(S, 40).IsEmpty()) T.Name = Tidy(S, 40);
					(*O)->TryGetBoolField(TEXT("solid"), T.bSolid);
					(*O)->TryGetBoolField(TEXT("seasons"), T.bSeasons);
					Wide = Num(TEXT("width"), 0, MostM);
					High = Num(TEXT("height"), 0, MostM);
					T.Turn = float(Num(TEXT("turn"), -360, 360));
					T.Sink = float(Num(TEXT("sink"), -20, 20));
				}
				if (T.bTurf && !Cut) T.Problem = Key == TEXT("tee") ? TEXT("the tees have the fairway's blades") : TEXT("the game doesn't know that name: call it green, fringe, fairway, first_cut or rough");
				else if (!bGlb) T.Problem = TEXT("it has to be a .glb: export it as glTF Binary (in Blender, File > Export > glTF 2.0)");
				else
				{
					const FShape& Sh = ShapeOf(T.File);
					T.Problem = Sh.Problem;
					T.Triangles = Sh.Triangles;
					if (T.Problem.IsEmpty())
					{
						// (turned as it will be, then its size, its front at +z: right of the front is -x)
						const double A = FMath::DegreesToRadians(double(T.Turn)), C = FMath::Cos(A), S = FMath::Sin(A);
						FBox2D B(ForceInit);
						TArray<FVector2D> P;
						for (const FVector2f& Q : Sh.Hull) { P.Add(FVector2D(-(Q.X * C - Q.Y * S), Q.X * S + Q.Y * C)); B += P.Last(); }
						const double W0 = B.bIsValid ? B.GetSize().X : 0, D0 = B.bIsValid ? B.GetSize().Y : 0, H0 = Sh.Box.GetSize().Y;
						const double K = Wide > 0 && W0 > 1e-6 ? Wide / W0 : High > 0 && H0 > 1e-6 ? High / H0 : 1.0;
						const double Big = FMath::Max3(W0, D0, H0) * K;
						T.Scale = float(K);
						T.Width = float(W0 * K); T.Depth = float(D0 * K); T.Height = float(H0 * K);
						if (T.bTree && (T.Height > 100.f || T.Height < 0.5f)) T.Problem = FString::Printf(TEXT("it's %s m tall: give its height in metres in mod.json"), *FString::SanitizeFloat(FMath::RoundToDouble(T.Height * 1000.0) / 1000));
						else if (T.bGrass && (T.Height > 4.f || T.Height < 0.03f)) T.Problem = FString::Printf(TEXT("it's %s m tall: give its height in metres in mod.json (0.03 to 4)"), *FString::SanitizeFloat(FMath::RoundToDouble(T.Height * 1000.0) / 1000));
						else if (T.bTurf)
						{
							const FVector2f Stand = Sh.Feet.bIsValid ? Sh.Feet.GetSize() * float(K) : FVector2f::ZeroVector;
							T.Tile = Stand.GetMin();
							if (T.Height < Cut->Lo || T.Height > Cut->Hi) T.Problem = FString::Printf(TEXT("it's %s cm tall: this cut can be %s to %s, so give its height in metres in mod.json"), *FString::SanitizeFloat(FMath::RoundToDouble(T.Height * 1000) / 10, 0), *FString::SanitizeFloat(FMath::RoundToDouble(Cut->Lo * 1000) / 10, 0), *FString::SanitizeFloat(FMath::RoundToDouble(Cut->Hi * 1000) / 10, 0));
							else if (T.Tile < (Key == TEXT("rough") ? .17f : .08f) || Stand.GetMax() > 1.1f || T.Tile < Stand.GetMax() * .7f) T.Problem = FString::Printf(TEXT("its blades stand on %d x %d cm: make it a square patch, %d to 100 cm a side"), FMath::RoundToInt32(Stand.X * 100), FMath::RoundToInt32(Stand.Y * 100), Key == TEXT("rough") ? 20 : 10);
							else if (Sh.bSeeThrough) T.Problem = TEXT("it has see-through parts: mown blades have to be modelled, not cut out of a picture");
						}
						else if (T.bGrass) {}   // (a single upright card has no size on the ground: it needs none)
						else if (Big > MostM || Big < LeastM) T.Problem = FString::Printf(TEXT("it's %s m across: give its width or height in metres in mod.json"), *FString::SanitizeFloat(FMath::RoundToDouble(Big * 1000) / 1000));
						else if (P.Num() < 3 || T.Width < 0.01f || T.Depth < 0.01f) T.Problem = TEXT("it's flat: it has no size on the ground");
						else
						{
							for (FVector2D& Q : P) Q = (Q - B.GetCenter()) / B.GetSize();
							Simplify(P);
							T.Outline = P;
						}
					}
				}
				if (!T.Problem.IsEmpty()) UE_LOG(LogOTGMods, Warning, TEXT("Mod %s: %s can't be used: %s"), *M.Id, *F, *T.Problem);
				M.Things.Add(MoveTemp(T));
			}
		}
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
		auto Exists = [&M](const TCHAR* Sub) { return IFileManager::Get().DirectoryExists(*FPaths::Combine(M.Dir, Sub)); };
		if (!M.Files.Num() && !M.Unused.Num() && !M.Bad.Num() && !Exists(TEXT("buildings")) && !Exists(TEXT("objects")) && !Exists(TEXT("trees")) && !Exists(TEXT("grass")) && !Exists(TEXT("turf")))
		{
			TArray<FString> In;
			IFileManager::Get().FindFiles(In, *FPaths::Combine(M.Dir, TEXT("*")), false, true);
			if (In.Num() == 1) { M.Dir = FPaths::Combine(M.Dir, In[0]); ReadFolder(M); }
		}
		FString Text;
		TSharedPtr<FJsonObject> O;
		if (FFileHelper::LoadFileToString(Text, *FPaths::Combine(M.Dir, TEXT("mod.json")), FFileHelper::EHashOptions::None, FILEREAD_Silent))
		{
			if (FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), O) && O.IsValid())
			{
				FString S;
				if (O->TryGetStringField(TEXT("name"), S) && !Tidy(S, 60).IsEmpty()) M.Name = Tidy(S, 60);
				if (O->TryGetStringField(TEXT("author"), S)) M.Author = Tidy(S, 60);
				if (O->TryGetStringField(TEXT("about"), S)) M.About = Tidy(S, 240);
			}
			else UE_LOG(LogOTGMods, Warning, TEXT("%s: its mod.json can't be read"), *D);
		}
		ReadThings(M, O);
		UE_LOG(LogOTGMods, Display, TEXT("Mod %s: %d picture(s), %d model(s)%s"), *D, M.Files.Num(), M.Things.Num(), Off.Contains(D) ? TEXT(", off") : TEXT(""));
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

TArray<FString> otg::mods::ThingTypes()
{
	TArray<FString> L;
	for (const FMod& M : All()) if (On(M.Id)) for (const FThing& T : M.Things) if (T.Problem.IsEmpty() && !T.IsPlant()) L.Add(T.Type);
	return L;
}

TArray<FString> otg::mods::TreeTypes()
{
	TArray<FString> L;
	for (const FMod& M : All()) if (On(M.Id)) for (const FThing& T : M.Things) if (T.Problem.IsEmpty() && T.bTree) L.AddUnique(T.Tree);
	return L;
}

TArray<const otg::mods::FThing*> otg::mods::TreesOf(const FString& Tree)
{
	TArray<const FThing*> L;
	if (IsTree(Tree))
		for (const FMod& M : All()) if (On(M.Id)) for (const FThing& T : M.Things) if (T.bTree && T.Tree == Tree && T.Problem.IsEmpty()) L.Add(&T);
	return L;
}

TArray<FString> otg::mods::GrassTypes()
{
	TArray<FString> L;
	for (const FMod& M : All()) if (On(M.Id)) for (const FThing& T : M.Things) if (T.Problem.IsEmpty() && T.bGrass) L.AddUnique(T.Tree);
	return L;
}

TArray<const otg::mods::FThing*> otg::mods::GrassOf(const FString& Grass)
{
	TArray<const FThing*> L;
	if (IsGrass(Grass))
		for (const FMod& M : All()) if (On(M.Id)) for (const FThing& T : M.Things) if (T.bGrass && T.Tree == Grass && T.Problem.IsEmpty()) L.Add(&T);
	return L;
}

const otg::mods::FThing* otg::mods::Turf(const FString& Cut)
{
	for (const FMod& M : All())
		if (On(M.Id)) for (const FThing& T : M.Things) if (T.bTurf && T.Problem.IsEmpty() && T.Type.EndsWith(TEXT("/turf/") + Cut, ESearchCase::CaseSensitive)) return &T;
	return nullptr;
}

bool otg::mods::IsGrass(const FString& Plant) { return IsThing(Plant) && Plant.Contains(TEXT("/grass/"), ESearchCase::CaseSensitive); }

bool otg::mods::IsTree(const FString& Model) { return IsThing(Model) && Model.Contains(TEXT("/trees/"), ESearchCase::CaseSensitive); }

bool otg::mods::IsThing(const FString& Type) { return Type.StartsWith(ThingMark, ESearchCase::CaseSensitive); }

const otg::mods::FThing* otg::mods::Thing(const FString& Type)
{
	if (!IsThing(Type)) return nullptr;
	for (const FMod& M : All())
		if (On(M.Id)) for (const FThing& T : M.Things) if (T.Type == Type && T.Problem.IsEmpty()) return &T;
	return nullptr;
}

FString otg::mods::ThingName(const FString& Type)
{
	if (const FThing* T = Thing(Type)) return T->Name;
	if (const TArray<const FThing*> Trees = TreesOf(Type); Trees.Num()) return Trees[0]->Name;
	if (const TArray<const FThing*> Clumps = GrassOf(Type); Clumps.Num()) return Clumps[0]->Name;
	int32 At = INDEX_NONE;
	return Pretty(Type.FindLastChar(TEXT('/'), At) ? Type.Mid(At + 1) : Type) + TEXT(" (mod missing)");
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
		"Your own 3D models (.glb) go in a folder called buildings or objects in here. Put them up in a round: press R, then Structures.%s"
		"Trees go in a folder called trees. In a round, press R, then Trees, and pick yours under Drawn as.%s"
		"Tall grass goes in a folder called grass. In a round, press R, then Grass, and add yours under Add a plant.%s"
		"Blades for the mown grass go in a folder called turf, named for what they replace: green.glb, fringe.glb, fairway.glb, first_cut.glb, rough.glb.%s"
		"The guide has the details: https://github.com/socman1984-hub/BigSplashGolf/blob/main/docs/modding.md%s%s"
		"Changes show the next time you start a round or the range. To share a mod, zip its folder.%s"), NL, NL, NL, NL, *Names, NL, NL, NL, NL, NL, NL, NL, NL, NL, NL, NL, NL, NL, NL),
		*FPaths::Combine(Dir, TEXT("README.txt")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	Scan();
	return bOk ? Dir : FString();
}
