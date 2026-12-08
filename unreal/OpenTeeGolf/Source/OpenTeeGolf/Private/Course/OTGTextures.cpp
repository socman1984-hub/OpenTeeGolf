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
	while (W > MaxSize || H > MaxSize)
	{
		int32 NW, NH;
		Top = Halve(Top, W, H, Ch, NW, NH);
		W = NW; H = NH;
	}
	if (Kind == ETexKind::Photo && FPaths::GetCleanFilename(File) == TEXT("photo.jpg")) ColourPhoto(Top, W, H, File);
	if (OutPixels) { OutPixels->W = W; OutPixels->H = H; OutPixels->Channels = Ch; OutPixels->Pixels = Top; }
	FPicture Pic;
	Pic.W = W; Pic.H = H; Pic.Channels = Ch; Pic.Pixels = MoveTemp(Top);
	UTexture2D* T = MakeTexture(Pic, Kind, Outer);
	if (T) UE_LOG(LogOTGTextures, Display, TEXT("%s: %d x %d, %d mips"), *FPaths::GetCleanFilename(File), W, H, T->GetPlatformData()->Mips.Num());
	return T;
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
