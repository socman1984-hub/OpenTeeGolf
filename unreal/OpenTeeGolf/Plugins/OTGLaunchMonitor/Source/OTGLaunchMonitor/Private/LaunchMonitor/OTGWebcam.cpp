// See OTGWebcam.h.

#include "OTGWebcam.h"

#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "HAL/RunnableThread.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "LaunchMonitor/OTGLMOutbox.h"
#include "Misc/ScopeLock.h"
#include "Modules/ModuleManager.h"

#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

namespace
{
#if PLATFORM_WINDOWS
	template <typename T> void Release(T*& P) { if (P) { P->Release(); P = nullptr; } }

	// Media Foundation up for the calling thread while this lives (COM too)
	struct FMfScope
	{
		bool bCom = false, bMf = false;
		FMfScope()
		{
			const HRESULT Hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
			bCom = SUCCEEDED(Hr);   // (RPC_E_CHANGED_MODE: already up another way - fine, nothing to undo)
			bMf = SUCCEEDED(MFStartup(MF_VERSION, MFSTARTUP_LITE));
		}
		~FMfScope()
		{
			if (bMf) MFShutdown();
			if (bCom) CoUninitialize();
		}
	};

	FString AttrString(IMFActivate* A, const GUID& Key)
	{
		WCHAR* S = nullptr;
		UINT32 N = 0;
		FString Out;
		if (SUCCEEDED(A->GetAllocatedString(Key, &S, &N)) && S) { Out = FString(S); CoTaskMemFree(S); }
		return Out;
	}
#endif
}

TArray<FOTGWebcam::FCamera> FOTGWebcam::List()
{
	TArray<FCamera> Out;
#if PLATFORM_WINDOWS
	FMfScope Mf;
	if (!Mf.bMf) return Out;
	IMFAttributes* Attr = nullptr;
	if (FAILED(MFCreateAttributes(&Attr, 1))) return Out;
	Attr->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE, MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID);
	IMFActivate** Devices = nullptr;
	UINT32 Count = 0;
	if (SUCCEEDED(MFEnumDeviceSources(Attr, &Devices, &Count)))
	{
		for (UINT32 i = 0; i < Count; i++)
		{
			FCamera C;
			C.Id = AttrString(Devices[i], MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_SYMBOLIC_LINK);
			C.Name = AttrString(Devices[i], MF_DEVSOURCE_ATTRIBUTE_FRIENDLY_NAME);
			if (!C.Id.IsEmpty()) Out.Add(C);
			Devices[i]->Release();
		}
		CoTaskMemFree(Devices);
	}
	Attr->Release();
#endif
	return Out;
}

FOTGWebcam::FOTGWebcam(const FString& InId)
	: Id(InId)
{
	Images = &FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
}

FOTGWebcam::~FOTGWebcam()
{
	Shutdown();
}

void FOTGWebcam::Start()
{
	if (!Thread) Thread = FRunnableThread::Create(this, TEXT("OTG webcam"), 0, TPri_BelowNormal);
}

void FOTGWebcam::Shutdown()
{
	bRunning = false;
	if (!Thread) return;
	Thread->Kill(true);
	delete Thread;
	Thread = nullptr;
}

FString FOTGWebcam::GetError() const
{
	FScopeLock L(&Lock);
	return Error;
}

void FOTGWebcam::SetError(const FString& E)
{
	FScopeLock L(&Lock);
	if (E != Error && !E.IsEmpty()) UE_LOG(LogOTGLM, Warning, TEXT("Webcam: %s"), *E);
	Error = E;
}

void FOTGWebcam::Recent(double From, double To, TArray<TArray<uint8>>& OutJpegs, TArray<double>& OutAt) const
{
	FScopeLock L(&Lock);
	for (const FKept& K : Kept)
		if (K.At >= From && K.At <= To) { OutJpegs.Add(K.Jpeg); OutAt.Add(K.At); }
}

void FOTGWebcam::Picture(const uint8* Top, int32 Pitch, int32 W, int32 H)
{
	// (halved while it's over 960 wide: a swing needs no more, and it keeps the JPEGs small)
	const int32 Step = W > 960 ? 2 : 1;
	const int32 OW = W / Step, OH = H / Step;
	TArray<FColor> Px;
	Px.SetNumUninitialized(OW * OH);
	for (int32 y = 0; y < OH; y++)
	{
		const uint8* Row = Top + int64(y * Step) * Pitch;
		for (int32 x = 0; x < OW; x++)
		{
			const uint8* P = Row + x * Step * 4;
			Px[y * OW + x] = FColor(P[2], P[1], P[0], 255);
		}
	}
	TSharedPtr<IImageWrapper> J = Images ? Images->CreateImageWrapper(EImageFormat::JPEG) : nullptr;
	if (!J.IsValid() || !J->SetRaw(Px.GetData(), Px.Num() * 4, OW, OH, ERGBFormat::BGRA, 8)) return;
	const TArray64<uint8>& Bytes = J->GetCompressed(80);
	const double Now = FPlatformTime::Seconds();
	FScopeLock L(&Lock);
	if (Serial == 0) UE_LOG(LogOTGLM, Display, TEXT("Webcam: first picture (%dx%d, kept at %dx%d)"), W, H, OW, OH);
	FKept& K = Kept.AddDefaulted_GetRef();
	K.At = Now;
	K.Jpeg = TArray<uint8>(Bytes.GetData(), int32(Bytes.Num()));
	int32 Old = 0;
	while (Old < Kept.Num() && Kept[Old].At < Now - 8.0) Old++;
	if (Old) Kept.RemoveAt(0, Old);
	Serial++;
}

uint32 FOTGWebcam::Run()
{
#if PLATFORM_WINDOWS
	FMfScope Mf;
	if (!Mf.bMf) { SetError(TEXT("Windows Media Foundation isn't available")); return 0; }
	while (bRunning)
	{
		IMFAttributes* Attr = nullptr;
		IMFMediaSource* Source = nullptr;
		IMFSourceReader* Reader = nullptr;
		IMFAttributes* ReaderAttr = nullptr;
		auto Done = [&]() { Release(Reader); Release(ReaderAttr); if (Source) Source->Shutdown(); Release(Source); Release(Attr); };
		// the camera, by its link
		bool bOk = SUCCEEDED(MFCreateAttributes(&Attr, 2))
			&& SUCCEEDED(Attr->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE, MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID))
			&& SUCCEEDED(Attr->SetString(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_SYMBOLIC_LINK, *Id))
			&& SUCCEEDED(MFCreateDeviceSource(Attr, &Source));
		if (!bOk) { SetError(TEXT("the webcam isn't there (unplugged, or another program has it)")); Done(); FPlatformProcess::Sleep(2.f); continue; }
		// a reader that turns whatever the camera sends (YUV, MJPG) into BGRA
		bOk = SUCCEEDED(MFCreateAttributes(&ReaderAttr, 1))
			&& SUCCEEDED(ReaderAttr->SetUINT32(MF_SOURCE_READER_ENABLE_ADVANCED_VIDEO_PROCESSING, 1))
			&& SUCCEEDED(MFCreateSourceReaderFromMediaSource(Source, ReaderAttr, &Reader));
		if (!bOk) { SetError(TEXT("couldn't read from the webcam")); Done(); FPlatformProcess::Sleep(2.f); continue; }
		const DWORD Stream = DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM);
		// (its own format with the most pictures a second, up to 1280 x 720 - then the biggest)
		{
			IMFMediaType* Best = nullptr;
			double BestScore = -1;
			for (DWORD i = 0;; i++)
			{
				IMFMediaType* T = nullptr;
				if (FAILED(Reader->GetNativeMediaType(Stream, i, &T))) break;
				UINT32 W = 0, H = 0, N = 0, D = 1;
				MFGetAttributeSize(T, MF_MT_FRAME_SIZE, &W, &H);
				MFGetAttributeRatio(T, MF_MT_FRAME_RATE, &N, &D);
				const double Fps = D ? double(N) / D : 0;
				const double Score = (W <= 1280 && H <= 720 ? 1e7 : 0) + FMath::Min(Fps, 60.0) * 1e5 + double(W) * H / 100.0;
				if (Score > BestScore) { BestScore = Score; Release(Best); Best = T; }
				else T->Release();
			}
			if (Best) { Reader->SetCurrentMediaType(Stream, nullptr, Best); Best->Release(); }
		}
		IMFMediaType* Out = nullptr;
		bOk = SUCCEEDED(MFCreateMediaType(&Out))
			&& SUCCEEDED(Out->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video))
			&& SUCCEEDED(Out->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32))
			&& SUCCEEDED(Reader->SetCurrentMediaType(Stream, nullptr, Out));
		Release(Out);
		UINT32 W = 0, H = 0;
		LONG Stride = 0;
		if (bOk)
		{
			IMFMediaType* Cur = nullptr;
			if (SUCCEEDED(Reader->GetCurrentMediaType(Stream, &Cur)))
			{
				MFGetAttributeSize(Cur, MF_MT_FRAME_SIZE, &W, &H);
				UINT32 S = 0;
				if (SUCCEEDED(Cur->GetUINT32(MF_MT_DEFAULT_STRIDE, &S))) Stride = LONG(S);
				Cur->Release();
			}
		}
		if (!bOk || !W || !H) { SetError(TEXT("the webcam won't give pictures the game can use")); Done(); FPlatformProcess::Sleep(2.f); continue; }
		if (!Stride) Stride = -LONG(W * 4);   // (RGB32 is stored bottom row first unless it says otherwise)
		SetError(FString());
		// pictures, one after another, until stopped or the camera goes
		double Last = 0;
		while (bRunning)
		{
			DWORD Flags = 0;
			LONGLONG Ts = 0;
			IMFSample* Sample = nullptr;
			if (FAILED(Reader->ReadSample(Stream, 0, nullptr, &Flags, &Ts, &Sample)) || (Flags & (MF_SOURCE_READERF_ERROR | MF_SOURCE_READERF_ENDOFSTREAM)))
			{
				Release(Sample);
				SetError(TEXT("the webcam stopped (unplugged?)"));
				break;
			}
			if (!Sample) continue;
			const double Now = FPlatformTime::Seconds();
			// (at most 30 a second kept)
			if (Now - Last >= 1.0 / 31)
			{
				Last = Now;
				IMFMediaBuffer* Buf = nullptr;
				if (SUCCEEDED(Sample->ConvertToContiguousBuffer(&Buf)))
				{
					IMF2DBuffer* B2 = nullptr;
					BYTE* Scan0 = nullptr;
					LONG Pitch = 0;
					if (SUCCEEDED(Buf->QueryInterface(IID_PPV_ARGS(&B2))) && SUCCEEDED(B2->Lock2D(&Scan0, &Pitch)))
					{
						Picture(Scan0, int32(Pitch), int32(W), int32(H));
						B2->Unlock2D();
					}
					else
					{
						BYTE* Data = nullptr;
						DWORD Len = 0;
						if (SUCCEEDED(Buf->Lock(&Data, nullptr, &Len)))
						{
							if (Len >= DWORD(FMath::Abs(Stride)) * H)
								Picture(Stride < 0 ? Data + int64(-Stride) * (H - 1) : Data, int32(Stride), int32(W), int32(H));
							Buf->Unlock();
						}
					}
					Release(B2);
					Buf->Release();
				}
			}
			Sample->Release();
		}
		Done();
		if (bRunning) FPlatformProcess::Sleep(2.f);
	}
#else
	SetError(TEXT("webcams work on Windows only"));
#endif
	return 0;
}
