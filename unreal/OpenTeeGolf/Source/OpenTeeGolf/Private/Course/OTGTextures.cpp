// See OTGTextures.h.

#include "Course/OTGTextures.h"

#include "Engine/Texture2D.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "TextureResource.h"
#include "Async/ParallelFor.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "HAL/PlatformTime.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGTextures, Log, All);

namespace
{
	// Half the size, each pixel the mean of the four under it (Channels bytes a pixel)
	TArray<uint8> Halve(const TArray<uint8>& Src, int32 W, int32 H, int32 Channels, int32& OutW, int32& OutH)
	{
		OutW = FMath::Max(1, W / 2);
		OutH = FMath::Max(1, H / 2);
		TArray<uint8> Out;
		Out.SetNumUninitialized(OutW * OutH * Channels);
		for (int32 y = 0; y < OutH; y++)
		{
			const int32 y0 = FMath::Min(y * 2, H - 1), y1 = FMath::Min(y * 2 + 1, H - 1);
			for (int32 x = 0; x < OutW; x++)
			{
				const int32 x0 = FMath::Min(x * 2, W - 1), x1 = FMath::Min(x * 2 + 1, W - 1);
				for (int32 c = 0; c < Channels; c++)
				{
					const int32 Sum = Src[(y0 * W + x0) * Channels + c] + Src[(y0 * W + x1) * Channels + c] + Src[(y1 * W + x0) * Channels + c] + Src[(y1 * W + x1) * Channels + c];
					Out[(y * OutW + x) * Channels + c] = uint8((Sum + 2) / 4);
				}
			}
		}
		return Out;
	}
}

// The aerial photo's colours brought towards Sentinel-2's (photo_colour.png beside photo.jpg: the
// export's photoColour, or scripts/photo-colour.py for an older export). Aerial photos come processed
// bright, pale and minty, a patchwork of photos taken at different times; Sentinel-2 cloudless is one
// even mosaic with truer colour - but a dark one, so its brightness is taken only part way (in
// proportion: OTG.Photo.Brightness 0.5, halfway on a log scale) while its colour, the balance between
// red, green and blue, is taken in full (OTG.Photo.Colour). -rawphoto: the photo as downloaded.
static TAutoConsoleVariable<float> CVarPhotoColour(TEXT("OTG.Photo.Colour"), 1.f, TEXT("The aerial photo's colour balance taken from Sentinel-2: 0 as downloaded, 1 Sentinel-2's (read as a course loads)"));
static TAutoConsoleVariable<float> CVarPhotoBrightness(TEXT("OTG.Photo.Brightness"), 0.5f, TEXT("The aerial photo's brightness taken towards Sentinel-2's: 0 as downloaded, 1 all the way (read as a course loads)"));

namespace
{
	bool Decode(const FString& File, bool bGrey, TArray<uint8>& Out, int32& W, int32& H)
	{
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *File)) return false;
		IImageWrapperModule& Module = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
		const EImageFormat Format = Module.DetectImageFormat(Bytes.GetData(), Bytes.Num());
		TSharedPtr<IImageWrapper> Img = Module.CreateImageWrapper(Format);
		TArray64<uint8> Raw;
		if (!Img.IsValid() || !Img->SetCompressed(Bytes.GetData(), Bytes.Num()) || !Img->GetRaw(bGrey ? ERGBFormat::Gray : ERGBFormat::BGRA, 8, Raw))
		{
			UE_LOG(LogOTGTextures, Warning, TEXT("Can't decode %s"), *File);
			return false;
		}
		W = Img->GetWidth(); H = Img->GetHeight();
		Out = TArray<uint8>(Raw.GetData(), static_cast<int32>(Raw.Num()));
		return true;
	}

	// (BGRA pixels, W x H, multiplied by the correction: its value / 160 a channel, bilinear)
	void ColourPhoto(TArray<uint8>& Px, int32 W, int32 H, const FString& PhotoFile)
	{
		if (FParse::Param(FCommandLine::Get(), TEXT("rawphoto"))) return;
		const float Kc = FMath::Max(0.f, CVarPhotoColour.GetValueOnAnyThread()), Kl = FMath::Max(0.f, CVarPhotoBrightness.GetValueOnAnyThread());
		if (Kc <= 0 && Kl <= 0) return;
		TArray<uint8> G;
		int32 GW = 0, GH = 0;
		const FString File = FPaths::Combine(FPaths::GetPath(PhotoFile), TEXT("photo_colour.png"));
		if (!FPaths::FileExists(File) || !Decode(File, false, G, GW, GH) || GW < 2 || GH < 2) return;
		// (each of the map's pixels as the three gains, its brightness taken Kl of the way, its balance Kc)
		TArray<FVector3f> Gain;
		Gain.SetNumUninitialized(GW * GH);
		for (int32 q = 0; q < GW * GH; q++)
		{
			const FVector3f Gq(G[q * 4 + 2] / 160.f, G[q * 4 + 1] / 160.f, G[q * 4] / 160.f);   // (R G B)
			const float L = FMath::Max(0.299f * Gq.X + 0.587f * Gq.Y + 0.114f * Gq.Z, 0.01f);
			const float Lk = FMath::Pow(L, Kl);
			Gain[q] = FVector3f(FMath::Pow(Gq.X / L, Kc), FMath::Pow(Gq.Y / L, Kc), FMath::Pow(Gq.Z / L, Kc)) * Lk;
		}
		ParallelFor(H, [&](int32 j)
		{
			const float V = FMath::Clamp((j + 0.5f) / H * GH - 0.5f, 0.f, GH - 1.001f);
			const int32 j0 = int32(V);
			const float Fv = V - j0;
			for (int32 i = 0; i < W; i++)
			{
				const float U = FMath::Clamp((i + 0.5f) / W * GW - 0.5f, 0.f, GW - 1.001f);
				const int32 i0 = int32(U);
				const float Fu = U - i0;
				const FVector3f A = FMath::Lerp(Gain[j0 * GW + i0], Gain[j0 * GW + i0 + 1], Fu), B = FMath::Lerp(Gain[(j0 + 1) * GW + i0], Gain[(j0 + 1) * GW + i0 + 1], Fu);
				const FVector3f K = FMath::Lerp(A, B, Fv);
				uint8* P = &Px[(int64(j) * W + i) * 4];
				P[2] = uint8(FMath::Clamp(FMath::RoundToInt(P[2] * K.X), 0, 255));
				P[1] = uint8(FMath::Clamp(FMath::RoundToInt(P[1] * K.Y), 0, 255));
				P[0] = uint8(FMath::Clamp(FMath::RoundToInt(P[0] * K.Z), 0, 255));
			}
		});
		UE_LOG(LogOTGTextures, Display, TEXT("%s: colours brought towards Sentinel-2's (colour %.2f, brightness %.2f)"), *FPaths::GetCleanFilename(PhotoFile), Kc, Kl);
	}
}

// The photo's greens - its grass and trees - turned to the olive of grass as a camera sees it
// (golf sims that read as real, measured 2026-12-08: mown turf on screen at hue 62-68 degrees, red
// about 0.9 of the green and blue under a fifth of it, linear; Sentinel-2's greens are blue-green,
// red under a quarter of the green). The greens' average red and blue, as shares of their green,
// taken OTG.Photo.Warm of the way (on a log scale) to OTG.Photo.WarmRed / WarmBlue - each pixel by
// as much as it is green, so roads, sand, water and roofs keep their colour. Each pixel's own red and
// blue against that average are kept only in part (OTG.Photo.WarmKeep): turned by one gain, the
// photo's drier patches went brown. The minimap, the editor's and menus' photos and the turf with
// 'Aerial photo colors' all take it from here.
static TAutoConsoleVariable<float> CVarPhotoWarm(TEXT("OTG.Photo.Warm"), 0.f, TEXT("The aerial photo's greens turned to grass's olive (off: OTG.Photo.Look, each surface to its summer colour, does this now): 0 as they are, 1 all the way to OTG.Photo.WarmRed / WarmBlue (read as a course loads)"));
static TAutoConsoleVariable<float> CVarPhotoWarmRed(TEXT("OTG.Photo.WarmRed"), 1.0f, TEXT("The aerial photo's greens: their red as a share of their green (linear) once turned (OTG.Photo.Warm; lit turf shows less red than its map)"));
static TAutoConsoleVariable<float> CVarPhotoWarmBlue(TEXT("OTG.Photo.WarmBlue"), 0.06f, TEXT("The aerial photo's greens: their blue as a share of their green (linear) once turned (OTG.Photo.Warm; the sky's light adds blue)"));
static TAutoConsoleVariable<float> CVarPhotoWarmKeep(TEXT("OTG.Photo.WarmKeep"), 0.5f, TEXT("The aerial photo's greens: how much of each pixel's own red and blue, against the greens' average, is kept once turned (1: all, 0: none - one hue)"));

static void WarmGreens(TArray<uint8>& Px, int32 W, int32 H, const FString& PhotoFile)
{
	const float Warm = FMath::Clamp(CVarPhotoWarm.GetValueOnAnyThread(), 0.f, 1.f);
	if (Warm <= 0 || W < 2 || H < 2) return;
	float ToLin[256];
	for (int32 i = 0; i < 256; i++) ToLin[i] = FLinearColor::FromSRGBColor(FColor(uint8(i), uint8(i), uint8(i))).R;
	// (how green a pixel is: its green over the larger of red and blue, past them by a third of the
	// green counted in full)
	auto Greenness = [](float R, float G, float B) { return G > 1e-4f ? FMath::Clamp((G - FMath::Max(R, B)) / G * 3.f, 0.f, 1.f) : 0.f; };
	double SR = 0, SG = 0, SB = 0;
	for (int64 q = 0; q < int64(W) * H; q += 7)
	{
		const uint8* P = &Px[q * 4];
		const float R = ToLin[P[2]], G = ToLin[P[1]], B = ToLin[P[0]];
		const float Wg = Greenness(R, G, B);
		SR += R * Wg; SG += G * Wg; SB += B * Wg;
	}
	if (SG < 1e-3) return;
	const float Red = float(SR / SG), Blue = float(SB / SG);
	// (the greens' red and blue shares once turned, and how much of each pixel's own is kept)
	const float TR = Red * FMath::Pow(FMath::Max(CVarPhotoWarmRed.GetValueOnAnyThread(), 0.01f) / FMath::Max(Red, 0.01f), Warm);
	const float TB = Blue * FMath::Pow(FMath::Max(CVarPhotoWarmBlue.GetValueOnAnyThread(), 0.01f) / FMath::Max(Blue, 0.01f), Warm);
	const float Keep = FMath::Lerp(1.f, FMath::Clamp(CVarPhotoWarmKeep.GetValueOnAnyThread(), 0.f, 1.f), Warm);
	const float AR = FMath::Max(Red, 0.01f), AB = FMath::Max(Blue, 0.01f);
	ParallelFor(H, [&](int32 j)
	{
		for (int32 i = 0; i < W; i++)
		{
			uint8* P = &Px[(int64(j) * W + i) * 4];
			const float R = ToLin[P[2]], G = ToLin[P[1]], B = ToLin[P[0]];
			const float Wg = Greenness(R, G, B);
			if (Wg <= 0) continue;
			const float Rs = R / G, Bs = B / G;
			const float Rt = TR * FMath::Pow(FMath::Max(Rs, 0.001f) / AR, Keep), Bt = TB * FMath::Pow(FMath::Max(Bs, 0.001f) / AB, Keep);
			P[2] = FLinearColor(G * FMath::Lerp(Rs, Rt, Wg), 0, 0).ToFColorSRGB().R;
			P[0] = FLinearColor(G * FMath::Lerp(Bs, Bt, Wg), 0, 0).ToFColorSRGB().R;
		}
	});
	UE_LOG(LogOTGTextures, Display, TEXT("%s: greens turned to grass's olive - red %.2f -> %.2f, blue %.2f -> %.2f of their green, %.2f of each pixel's own kept (warm %.2f)"), *FPaths::GetCleanFilename(PhotoFile), Red, TR, Blue, TB, Keep, Warm);
}

UTexture2D* otg::LoadTexture(const FString& File, ETexKind Kind, int32 MaxSize, UObject* Outer)
{
	return LoadTexture(File, Kind, MaxSize, Outer, nullptr);
}

UTexture2D* otg::LoadTexture(const FString& File, ETexKind Kind, int32 MaxSize, UObject* Outer, FPicture* OutPixels)
{
	const bool bGrey = Kind == ETexKind::Mask;
	TArray<uint8> Top;
	int32 W = 0, H = 0;
	if (!Decode(File, bGrey, Top, W, H)) return nullptr;
	const int32 Ch = bGrey ? 1 : 4;
	// (no bigger than MaxSize: halved until it fits)
	// (the mowing directions by leaving out every other pixel: two averaged are a third way neither was mown)
	const bool bPick = FPaths::GetCleanFilename(File) == TEXT("layer_mow.png");
	while (W > MaxSize || H > MaxSize)
	{
		int32 NW, NH;
		if (bPick)
		{
			NW = FMath::Max(1, W / 2); NH = FMath::Max(1, H / 2);
			TArray<uint8> Out;
			Out.SetNumUninitialized(NW * NH * Ch);
			for (int32 y = 0; y < NH; y++)
				for (int32 x = 0; x < NW; x++)
					FMemory::Memcpy(&Out[(y * NW + x) * Ch], &Top[(FMath::Min(y * 2, H - 1) * W + FMath::Min(x * 2, W - 1)) * Ch], Ch);
			Top = MoveTemp(Out);
			W = NW; H = NH;
			continue;
		}
		Top = Halve(Top, W, H, Ch, NW, NH);
		W = NW; H = NH;
	}
	if (Kind == ETexKind::Photo && FPaths::GetCleanFilename(File) == TEXT("photo.jpg"))
	{
		ColourPhoto(Top, W, H, File);
		if (!FParse::Param(FCommandLine::Get(), TEXT("rawphoto"))) WarmGreens(Top, W, H, File);
	}
	FPicture Pic;
	Pic.W = W; Pic.H = H; Pic.Channels = Ch; Pic.Pixels = MoveTemp(Top);
	UTexture2D* T = MakeTexture(Pic, Kind, Outer);
	// MakeTexture only borrows the pixels. Keep the decoded buffer itself for
	// CPU sampling (a second copy of the nearby landscape would cost 64 MiB).
	if (OutPixels) *OutPixels = MoveTemp(Pic);
	if (T) UE_LOG(LogOTGTextures, Display, TEXT("%s: %d x %d, %d mips"), *FPaths::GetCleanFilename(File), W, H, T->GetPlatformData()->Mips.Num());
	return T;
}

bool otg::LoadMaskPixels(const FString& File, int32 MaxSize, FPicture& OutPixels)
{
	TArray<uint8> Top;
	int32 W = 0, H = 0;
	if (!Decode(File, true, Top, W, H)) return false;
	// (no bigger than MaxSize: halved until it fits, as LoadTexture does)
	while (W > MaxSize || H > MaxSize)
	{
		int32 NW, NH;
		Top = Halve(Top, W, H, 1, NW, NH);
		W = NW; H = NH;
	}
	OutPixels.W = W; OutPixels.H = H; OutPixels.Channels = 1; OutPixels.Pixels = MoveTemp(Top);
	UE_LOG(LogOTGTextures, Display, TEXT("%s: %d x %d, packed"), *FPaths::GetCleanFilename(File), W, H);
	return true;
}

UTexture2D* otg::LoadPhotoThumb(const FString& PhotoFile, const FString& CacheFile, int32 Size, UObject* Outer)
{
	if (FPaths::FileExists(CacheFile))
		if (UTexture2D* T = LoadTexture(CacheFile, ETexKind::Photo, Size, Outer)) return T;
	const double T0 = FPlatformTime::Seconds();
	TArray<uint8> Top;
	int32 W = 0, H = 0;
	if (!Decode(PhotoFile, false, Top, W, H)) return nullptr;
	while (W > Size || H > Size)
	{
		int32 NW, NH;
		Top = Halve(Top, W, H, 4, NW, NH);
		W = NW; H = NH;
	}
	ColourPhoto(Top, W, H, PhotoFile);
	if (!FParse::Param(FCommandLine::Get(), TEXT("rawphoto"))) WarmGreens(Top, W, H, PhotoFile);
	// (kept for next time: a small JPEG)
	IImageWrapperModule& Images = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
	TSharedPtr<IImageWrapper> J = Images.CreateImageWrapper(EImageFormat::JPEG);
	if (J.IsValid() && J->SetRaw(Top.GetData(), Top.Num(), W, H, ERGBFormat::BGRA, 8))
	{
		const TArray64<uint8>& Bytes = J->GetCompressed(90);
		FFileHelper::SaveArrayToFile(TArrayView64<const uint8>(Bytes.GetData(), Bytes.Num()), *CacheFile);
	}
	FPicture Pic;
	Pic.W = W; Pic.H = H; Pic.Channels = 4; Pic.Pixels = MoveTemp(Top);
	UE_LOG(LogOTGTextures, Display, TEXT("Thumbnail made from %s (%d x %d, %.0f ms): %s"), *PhotoFile, W, H, (FPlatformTime::Seconds() - T0) * 1000, *FPaths::GetCleanFilename(CacheFile));
	return MakeTexture(Pic, ETexKind::Photo, Outer);
}

UTexture2D* otg::MakeTexture(const FPicture& Pic, ETexKind Kind, UObject* Outer)
{
	const bool bGrey = Kind == ETexKind::Mask;
	const int32 W = Pic.W, H = Pic.H;
	const int32 Ch = bGrey ? 1 : 4;
	if (W <= 0 || H <= 0 || Pic.Channels != Ch || Pic.Pixels.Num() != W * H * Ch) return nullptr;
	const TArray<uint8>& Top = Pic.Pixels;
	UTexture2D* T = UTexture2D::CreateTransient(W, H, bGrey ? PF_G8 : PF_B8G8R8A8, NAME_None);
	if (!T) return nullptr;
	T->SRGB = Kind == ETexKind::Photo;
	T->CompressionSettings = bGrey ? TC_Grayscale : (Kind == ETexKind::Data ? TC_VectorDisplacementmap : TC_Default);
	T->Filter = TF_Trilinear;
	T->AddressX = T->AddressY = TA_Clamp;
	// (a group of its own: DefaultDeviceProfiles.ini caps World's cooked textures at 2048, not these)
	T->LODGroup = TEXTUREGROUP_Project01;
	T->NeverStream = true;
	// the mips, each half the last, down to 1 x 1
	FTexturePlatformData* PD = T->GetPlatformData();
	{
		void* Dst = PD->Mips[0].BulkData.Lock(LOCK_READ_WRITE);
		FMemory::Memcpy(Dst, Top.GetData(), Top.Num());
		PD->Mips[0].BulkData.Unlock();
	}
	TArray<uint8> Level = Top;
	int32 LW = W, LH = H;
	while (LW > 1 || LH > 1)
	{
		int32 NW, NH;
		Level = Halve(Level, LW, LH, Ch, NW, NH);
		LW = NW; LH = NH;
		FTexture2DMipMap* Mip = new FTexture2DMipMap(LW, LH, 1);
		PD->Mips.Add(Mip);
		Mip->BulkData.Lock(LOCK_READ_WRITE);
		void* Dst = Mip->BulkData.Realloc(Level.Num());
		FMemory::Memcpy(Dst, Level.GetData(), Level.Num());
		Mip->BulkData.Unlock();
	}
	T->UpdateResource();
	return T;
}
