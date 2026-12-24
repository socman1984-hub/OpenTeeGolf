// FOTGCourseWater (see OTGCourseParts.h), continued: Easy Waterscape for the sea and the ponds, in
// place of Tidewright's (OTGWater.cpp), when its pack is in the project.
//
// Easy Waterscape is a Fab pack, sold separately: its files aren't in the repository (Content/ is
// ignored) and only the released game carries it, cooked (make_game_assets.py: chunk 8). A build from
// the source without it has Tidewright's sea and lakes, as before. Nothing here names its classes: its
// actor is a Blueprint, found by path, and driven by its variables' names - each one looked for, and
// logged once if this copy of the pack hasn't got it (the water still comes up, that variable left as
// the pack has it). -ewsdump logs every variable the actor has, its type and its value.
//
// - The sea: one Easy Waterscape actor at the sea's level, its waves following the camera out to the
//   horizon, the swell running the export's way. Its CoastMaker reads the coast once, from above, for
//   the surf. The beach (AddBeach) is laid as under Tidewright's.
// - A pond: every one (OTG.Ews.Lakes, OTG.Ews.LakeArea can limit them), in the pack's custom mesh
//   mode - its water on the pond's own sheet (PondSheet), as the still ponds lie. The pack's lake mode
//   is a rectangle, and on every course so far lower ground beside each pond would be under it. The
//   ponds share one simulation, the first's (the pack's way with more than one water). Every creek
//   stays Tidewright's.
// - One simulation, so a course with both has calm ponds or the pack's sea, not both: its ponds have
//   it, and its sea is Tidewright's (TPC Sawgrass: 32 ponds, the sea off past the course). A pond can't
//   calm the sea's waves for itself - its height and shading settings are the simulation's.
//
// -tidewright: Tidewright's sea and lakes, as before. Simple (cartoon) graphics: Tidewright's too.

#include "World/OTGRuntimeCourse.h"
#include "World/OTGShoreline.h"
#include "World/OTGScenery.h"

#include "Course/OTGCourseData.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "EngineUtils.h"
#include "Glb/OTGGlb.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "UObject/UnrealType.h"
#include "App/OTGPrefs.h"
#include "Engine/StaticMesh.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "Algo/Reverse.h"
#include "Components/PrimitiveComponent.h"
#include "Materials/MaterialInstance.h"
#include "Materials/MaterialInstanceDynamic.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGEws, Log, All);

static TAutoConsoleVariable<int32> CVarEwsLakes(TEXT("OTG.Ews.Lakes"), 500, TEXT("Ponds drawn with Easy Waterscape, the biggest first (they share one wave simulation, the first's; read as the course is built)"));
static TAutoConsoleVariable<float> CVarEwsPondWind(TEXT("OTG.Ews.PondWind"), 2.5f, TEXT("The breeze (m/s) the ponds' ripples are made by (read as the course is built)"));
static TAutoConsoleVariable<float> CVarEwsPondHeight(TEXT("OTG.Ews.PondHeight"), 0.12f, TEXT("How far the ponds' ripples move their surface (x the simulation's; read as the course is built)"));
static TAutoConsoleVariable<float> CVarEwsRunup(TEXT("OTG.Ews.Runup"), 10.f, TEXT("How far up the beach (cm) the sea's surf runs (read as the course is built)"));
static TAutoConsoleVariable<int32> CVarEwsCoastAt(TEXT("OTG.Ews.CoastAt"), 1, TEXT("Where the sea's coast is read from: 1 the sea's middle in the world, 0 the pack's own (which read nowhere near the course: no surf)"));
static TAutoConsoleVariable<float> CVarEwsSwellTurn(TEXT("OTG.Ews.SwellTurn"), 0.f, TEXT("(testing) degrees added to the sea's swell direction"));
static TAutoConsoleVariable<int32> CVarEwsPondPush(TEXT("OTG.Ews.PondPush"), 0, TEXT("(testing) 1: push the ponds' wave settings to the simulation after it's made"));
static TAutoConsoleVariable<float> CVarEwsPondPatch(TEXT("OTG.Ews.PondPatch"), 40.f, TEXT("The size (m) of the ponds' wave simulation's repeating patch: smaller, finer ripples (read as the course is built)"));
static TAutoConsoleVariable<float> CVarEwsPondSpeed(TEXT("OTG.Ews.PondSpeed"), 0.25f, TEXT("How fast the ponds' waves move (the pack's scale: 10 its ocean; read as the course is built)"));
static TAutoConsoleVariable<float> CVarEwsPondRipple(TEXT("OTG.Ews.PondRipple"), 0.3f, TEXT("How fast the ripples slide over the ponds, x the pack's (read as the course is built)"));
static TAutoConsoleVariable<float> CVarEwsPondEdge(TEXT("OTG.Ews.PondEdge"), 100.f, TEXT("How far (cm) a pond's water runs on under its bank past its outline (read as the course is built)"));
static TAutoConsoleVariable<float> CVarEwsCalm(TEXT("OTG.Ews.Calm"), 3200.f, TEXT("How far out from the shore (cm) the sea's waves are calmed (read as the course is built)"));
static TAutoConsoleVariable<float> CVarEwsPondChop(TEXT("OTG.Ews.PondChop"), 1.5f, TEXT("How sharp the ponds' waves are: low, rounded and calm (read as the course is built)"));
static TAutoConsoleVariable<float> CVarEwsPondNormal(TEXT("OTG.Ews.PondNormal"), 0.3f, TEXT("How strongly the ponds' waves bend their light: low, a smoother mirror (read as the course is built)"));
static TAutoConsoleVariable<float> CVarEwsPondAbsorb(TEXT("OTG.Ews.PondAbsorb"), 0.03f, TEXT("How murky the ponds are: their absorption is this / OTG.Ews.PondAbsorbColor squared - higher, the bed hidden sooner (the pack's sea: 0.2 / 33,108,300 squared, nearly clear; read as the course is built)"));
static TAutoConsoleVariable<FString> CVarEwsPondAbsorbColor(TEXT("OTG.Ews.PondAbsorbColor"), TEXT("0.8,1.0,0.6"), TEXT("How far each of red, green and blue carries through the ponds' water (the pack's scale: higher, clearer) - blue lost first, then red: the deep water olive (read as the course is built)"));
static TAutoConsoleVariable<float> CVarEwsPondFoamOpacity(TEXT("OTG.Ews.PondFoamOpacity"), 0.f, TEXT("How opaque the ponds' water is where the pack's foam mask is (its material's OpacityFoam, 1): at 1 the water past the shallows turned opaque all at once, the bed cut off in a hard line"));
static TAutoConsoleVariable<float> CVarEwsPondShineLow(TEXT("OTG.Ews.PondShineLow"), 0.035f, TEXT("How much of the sky a pond mirrors seen low across the course (its material's specular: 0.25 and up all of it, a flat white shape under a grey sky)"));
static TAutoConsoleVariable<float> CVarEwsPondShine(TEXT("OTG.Ews.PondShine"), 0.5f, TEXT("How much of the sky a pond mirrors seen from above (its material's specular)"));
static TAutoConsoleVariable<float> CVarEwsPondRough(TEXT("OTG.Ews.PondRough"), 0.04f, TEXT("How rough the ponds' water is"));
static TAutoConsoleVariable<float> CVarEwsLakeArea(TEXT("OTG.Ews.LakeArea"), 0.f, TEXT("The smallest pond (square metres) drawn with Easy Waterscape"));

namespace
{
	const TCHAR* EwsPath = TEXT("/Game/EasyWaterscape/Blueprints/BP_EasyWaterscape");
	const TCHAR* EwsPresets = TEXT("/Game/EasyWaterscape/Presets/");
	constexpr double LiftCm = 3;   // (as OTGWater.cpp's)

	UClass* EwsClass()
	{
		static TWeakObjectPtr<UClass> Cached;
		static bool bLooked = false;
		if (!bLooked)
		{
			bLooked = true;
			// (asked first, so a build without the pack logs no load failure)
			if (FPackageName::DoesPackageExist(EwsPath))
			{
				Cached = LoadClass<AActor>(nullptr, *(FString(EwsPath) + TEXT(".") + FPackageName::GetShortName(EwsPath) + TEXT("_C")));
				if (!Cached.IsValid()) UE_LOG(LogOTGEws, Warning, TEXT("Easy Waterscape: %s is there but its actor didn't load - Tidewright's water"), EwsPath);
			}
			else UE_LOG(LogOTGEws, Display, TEXT("No Easy Waterscape (%s): Tidewright's sea and lakes"), EwsPath);
		}
		return Cached.Get();
	}

	UObject* Preset(const TCHAR* Name)
	{
		const FString Path = FString(EwsPresets) + Name;
		if (!FPackageName::DoesPackageExist(Path)) return nullptr;
		return LoadObject<UObject>(nullptr, *(Path + TEXT(".") + Name));
	}

	// (each missing variable said once)
	FProperty* Var(UObject* O, const TCHAR* Name)
	{
		if (!O) return nullptr;
		FProperty* P = O->GetClass()->FindPropertyByName(FName(Name));
		if (!P)
		{
			static TSet<FString> Said;
			const FString Key = O->GetClass()->GetName() + TEXT(".") + Name;
			if (!Said.Contains(Key)) { Said.Add(Key); UE_LOG(LogOTGEws, Warning, TEXT("Easy Waterscape: no %s in this copy of the pack"), *Key); }
		}
		return P;
	}

	void SetNum(UObject* O, const TCHAR* Name, double V)
	{
		FProperty* P = Var(O, Name);
		if (!P) return;
		void* A = P->ContainerPtrToValuePtr<void>(O);
		if (FDoubleProperty* D = CastField<FDoubleProperty>(P)) D->SetPropertyValue(A, V);
		else if (FFloatProperty* F = CastField<FFloatProperty>(P)) F->SetPropertyValue(A, float(V));
		else if (FIntProperty* I = CastField<FIntProperty>(P)) I->SetPropertyValue(A, int32(FMath::RoundToInt(V)));
		else if (FByteProperty* B = CastField<FByteProperty>(P)) B->SetPropertyValue(A, uint8(FMath::RoundToInt(V)));
		else if (FEnumProperty* E = CastField<FEnumProperty>(P)) E->GetUnderlyingProperty()->SetIntPropertyValue(A, int64(FMath::RoundToInt(V)));
	}

	void SetBool(UObject* O, const TCHAR* Name, bool V)
	{
		if (FBoolProperty* B = CastField<FBoolProperty>(Var(O, Name))) B->SetPropertyValue_InContainer(O, V);
	}

	void SetObj(UObject* O, const TCHAR* Name, UObject* V)
	{
		if (FObjectPropertyBase* P = CastField<FObjectPropertyBase>(Var(O, Name))) P->SetObjectPropertyValue_InContainer(O, V);
	}

	// (any variable from its text, as the editor's copy and paste writes it: a colour, a vector, an enum)
	void SetText(UObject* O, const TCHAR* Name, const TCHAR* Text)
	{
		if (FProperty* P = Var(O, Name)) P->ImportText_InContainer(Text, O, O, PPF_None);
	}

	// (a Blueprint function of no arguments, when there is one - each missing one said once)
	void Call(UObject* O, const TCHAR* Name)
	{
		if (!O) return;
		UFunction* F = O->FindFunction(FName(Name));
		if (F && F->NumParms == 0) { O->ProcessEvent(F, nullptr); return; }
		static TSet<FString> Said;
		const FString Key = O->GetClass()->GetName() + TEXT(".") + Name;
		if (!Said.Contains(Key)) { Said.Add(Key); UE_LOG(LogOTGEws, Warning, TEXT("Easy Waterscape: no %s() of no arguments in this copy of the pack"), *Key); }
	}

	// Every variable the pack's actor adds (not AActor's), its type and value - for finding what to set
	void Dump(UObject* O, const TCHAR* What)
	{
		UE_LOG(LogOTGEws, Display, TEXT("Easy Waterscape %s (%s):"), What, *O->GetClass()->GetPathName());
		for (TFieldIterator<FProperty> It(O->GetClass()); It; ++It)
		{
			if (It->GetOwnerClass() && It->GetOwnerClass()->IsNative()) continue;
			FString V;
			It->ExportTextItem_InContainer(V, O, nullptr, nullptr, PPF_None);
			if (V.Len() > 4000) V = V.Left(4000) + TEXT("...");
			UE_LOG(LogOTGEws, Display, TEXT("  var %s : %s = %s"), *It->GetName(), *It->GetCPPType(), *V);
		}
		for (TFieldIterator<UFunction> It(O->GetClass(), EFieldIteratorFlags::ExcludeSuper); It; ++It)
			UE_LOG(LogOTGEws, Display, TEXT("  fn %s (%d parms)"), *It->GetName(), It->NumParms);
	}

	// The parameters its water is drawn with, as its materials have them (-ewsdump): which of its variables
	// reach the material, and as what
	void DumpMaterials(AActor* A)
	{
		if (!A) return;
		TArray<UPrimitiveComponent*> Prims;
		A->GetComponents(Prims);
		for (UPrimitiveComponent* C : Prims)
			for (int32 i = 0; i < C->GetNumMaterials(); i++)
			{
				UMaterialInstance* MI = Cast<UMaterialInstance>(C->GetMaterial(i));
				if (!MI) continue;
				UE_LOG(LogOTGEws, Display, TEXT("Easy Waterscape material %s on %s:"), *MI->GetName(), *C->GetName());
				TArray<FMaterialParameterInfo> Info;
				TArray<FGuid> Ids;
				MI->GetAllScalarParameterInfo(Info, Ids);
				for (const FMaterialParameterInfo& P : Info)
				{
					float V = 0;
					if (MI->GetScalarParameterValue(P, V)) UE_LOG(LogOTGEws, Display, TEXT("  scalar %s = %g"), *P.Name.ToString(), V);
				}
				MI->GetAllVectorParameterInfo(Info, Ids);
				for (const FMaterialParameterInfo& P : Info)
				{
					FLinearColor V;
					if (MI->GetVectorParameterValue(P, V)) UE_LOG(LogOTGEws, Display, TEXT("  vector %s = %s"), *P.Name.ToString(), *V.ToString());
				}
			}
	}

	// (testing: a parameter of every pond's material set as it stands - finding what drives what)
	FAutoConsoleCommandWithWorldAndArgs EwsParamCmd(TEXT("OTG.Ews.Param"), TEXT("OTG.Ews.Param <name as -ewsdump has it, spaces and all> <value | r,g,b>: (testing) a parameter of the ponds' materials"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World) {
			if (!World || !EwsClass() || A.Num() < 2) return;
			const FName Name(*FString::Join(TArrayView<const FString>(A).LeftChop(1), TEXT(" ")));
			TArray<FString> V;
			A.Last().ParseIntoArray(V, TEXT(","));
			for (TActorIterator<AActor> It(World, EwsClass()); It; ++It)
			{
				TInlineComponentArray<UPrimitiveComponent*> Prims(*It);
				for (UPrimitiveComponent* C : Prims)
					for (int32 i = 0; i < C->GetNumMaterials(); i++)
						if (UMaterialInstanceDynamic* M = Cast<UMaterialInstanceDynamic>(C->GetMaterial(i)))
						{
							if (V.Num() == 3) M->SetVectorParameterValue(Name, FLinearColor(FCString::Atof(*V[0]), FCString::Atof(*V[1]), FCString::Atof(*V[2])));
							else M->SetScalarParameterValue(Name, FCString::Atof(*A.Last()));
						}
			}
		}));

	// (a swamp's thick with it: brown from the ground too, where another pond shows only the sky)
	float Sediment(const FOTGShoreline* Look) { return Look && Look->bSwamp ? 24.f : 6.67f; }

	// A pond's water in a shoreline's colours (null: the ponds' own), in the actor's variables - which its
	// materials are made from. OutAbsorb: how far each colour carries; returns how murky it is
	double PondColours(AActor* W, const FOTGShoreline* Look, FLinearColor* OutAbsorb = nullptr)
	{
		// EWS exposes separate lighting terms for the same sediment colour.
		auto Tint = [W](const TCHAR* Key, FLinearColor C)
		{
			SetText(W, Key, *FString::Printf(TEXT("(R=%.6f,G=%.6f,B=%.6f,A=1.0)"), C.R, C.G, C.B));
		};
		Tint(TEXT("ColorMain"), Look ? Look->Scatter*4.45f : FLinearColor(.020f,.026f,.012f));
		Tint(TEXT("ColorFacingSun"), Look ? Look->Scatter*6.6f : FLinearColor(.030f,.040f,.016f));
		Tint(TEXT("ColorDeep"), Look ? Look->Scatter*.64f : FLinearColor(.003f,.004f,.002f));
		Tint(TEXT("ScatteringColor"), Look ? Look->Scatter*Sediment(Look) : FLinearColor(.030f,.040f,.020f));
		// (as rough all over, its currents, foam and gusts too: PondShine)
		for (const TCHAR* K : { TEXT("Roughness"), TEXT("CurrentsRoughness"), TEXT("GlobalFoamRoughness") }) SetNum(W, K, CVarEwsPondRough.GetValueOnGameThread());
		SetNum(W, TEXT("GustRoughnessMultiplier"), 0.0);
		// EWS divides intensity by the square of each channel's travel distance.
		const FString AbsorbColor=CVarEwsPondAbsorbColor.GetValueOnGameThread();
		FLinearColor Carries(.8f,1.f,.6f);
		if (Look && (Look->bSwamp || AbsorbColor==TEXT("0.8,1.0,0.6")))
		{
			const auto& Coeff=Look->Absorption;
			Carries=FLinearColor(FMath::Sqrt(Coeff.G/Coeff.R),1.f,FMath::Sqrt(Coeff.G/Coeff.B));
		}
		else
		{
			TArray<FString> Rgb;
			AbsorbColor.ParseIntoArray(Rgb, TEXT(","));
			if (Rgb.Num() == 3) Carries=FLinearColor(FCString::Atof(*Rgb[0]),FCString::Atof(*Rgb[1]),FCString::Atof(*Rgb[2]));
		}
		Tint(TEXT("AbsorptionColor"), Carries);
		const double Murk = CVarEwsPondAbsorb.GetValueOnGameThread() * (Look ? Look->Absorption.G/1.05f : 1.f);
		SetNum(W, TEXT("AbsorptionIntensity"), Murk);
		if (OutAbsorb) *OutAbsorb = Carries;
		return Murk;
	}

	// One Easy Waterscape actor, its variables set before its construction script runs
	AActor* Spawn(UWorld* World, const FVector& At, TFunctionRef<void(AActor*)> Set)
	{
		UClass* K = EwsClass();
		if (!K || !World) return nullptr;
		FActorSpawnParameters SP;
		SP.bDeferConstruction = true;
		AActor* A = World->SpawnActor<AActor>(K, FTransform(At), SP);
		if (!A) return nullptr;
		static bool bDumped = false;
		if (!bDumped && FParse::Param(FCommandLine::Get(), TEXT("ewsdump")))
		{
			bDumped = true;
			Dump(A, TEXT("actor"));
			if (UObject* P = Preset(TEXT("GentleSea"))) Dump(P, TEXT("preset"));
		}
		// (the camera never goes under: AOTGRound::UpdateCamera)
		SetBool(A, TEXT("bEnableUnderwater-BETA"), false);
		Set(A);
		A->FinishSpawning(FTransform(At));
		return A;
	}
}

// A pond's water as one smooth-edged sheet: its rounded outline (Round, cm) pushed Out cm outward, under
// the bank, and filled (ear clipping). The square-celled sheet (PondSheet, the still ponds') ran 2.5 m
// on under the bank in metre squares, and where a bank was low its steps stood above the grass - a
// jagged waterline; the pack's water has a hard edge, where Tidewright's faded
namespace
{
	void SmoothSheet(const TArray<FVector2D>& Round, double Out, TArray<FVector2D>& OutXY, TArray<int32>& OutTri)
	{
		OutXY.Reset(); OutTri.Reset();
		// (about a point a metre along it)
		TArray<FVector2D> P;
		for (const FVector2D& Q : Round) if (!P.Num() || FVector2D::Distance(P.Last(), Q) >= 90.0) P.Add(Q);
		if (P.Num() > 3 && FVector2D::Distance(P.Last(), P[0]) < 90.0) P.Pop();
		const int32 N = P.Num();
		if (N < 3) return;
		double A2 = 0;
		for (int32 i = 0, j = N - 1; i < N; j = i++) A2 += P[j].X * P[i].Y - P[i].X * P[j].Y;
		if (A2 < 0) Algo::Reverse(P);   // (counter-clockwise from here)
		// pushed out: each point along the outward normal, the two edges' at it averaged
		for (int32 i = 0; i < N; i++)
		{
			const FVector2D D = (P[(i + 1) % N] - P[(i + N - 1) % N]).GetSafeNormal();
			OutXY.Add(P[i] + FVector2D(D.Y, -D.X) * Out);
		}
		// ear clipping
		TArray<int32> V;
		for (int32 i = 0; i < N; i++) V.Add(i);
		auto Cross = [&](int32 a, int32 b, int32 c) { const FVector2D& A = OutXY[a]; const FVector2D& B = OutXY[b]; const FVector2D& C = OutXY[c]; return (B.X - A.X) * (C.Y - A.Y) - (B.Y - A.Y) * (C.X - A.X); };
		auto Inside = [&](int32 a, int32 b, int32 c, int32 p) { return Cross(a, b, p) >= 0 && Cross(b, c, p) >= 0 && Cross(c, a, p) >= 0; };
		int32 Guard = 0;
		while (V.Num() > 3 && Guard++ < N * N)
		{
			bool bCut = false;
			for (int32 k = 0; k < V.Num(); k++)
			{
				const int32 a = V[(k + V.Num() - 1) % V.Num()], b = V[k], c = V[(k + 1) % V.Num()];
				if (Cross(a, b, c) <= 1e-6) continue;   // (a reflex corner, or none)
				bool bEar = true;
				for (int32 m : V) if (m != a && m != b && m != c && Inside(a, b, c, m)) { bEar = false; break; }
				if (!bEar) continue;
				OutTri.Append({ a, c, b });   // (facing up, as PondSheet's)
				V.RemoveAt(k);
				bCut = true;
				break;
			}
			if (!bCut) break;   // (a pushed outline crossing itself: the rest as a fan)
		}
		for (int32 k = 1; k + 1 < V.Num(); k++) OutTri.Append({ V[0], V[k + 1], V[k] });
	}
}

bool FOTGCourseWater::EwsWanted()
{
	if (FParse::Param(FCommandLine::Get(), TEXT("tidewright")) || FParse::Param(FCommandLine::Get(), TEXT("oldwater"))) return false;
	if (otg::prefs::Cartoon())
	{
		static bool bSaid = false;
		if (!bSaid) { bSaid = true; UE_LOG(LogOTGEws, Display, TEXT("Simple graphics: Tidewright's water, flat, not Easy Waterscape's")); }
		return false;   // (UpdateTidewright makes it flat)
	}
	return EwsClass() != nullptr;
}

bool FOTGCourseWater::BuildEwsSea(const otg::FGlbMesh& Mesh, const FBox& Box, const FVector2D& Swell, double LevelM)
{
	if (!EwsWanted()) return false;
	// (the ponds have the one simulation: BuildWater ran first)
	if (EwsLakes.Num()) { UE_LOG(LogOTGEws, Display, TEXT("The ponds are Easy Waterscape's: the sea Tidewright's")); return false; }
	const double Level = LevelM * 100.0;
	const FSeaGrid G = MakeSeaGrid(Mesh, Box, Level);
	// (the swell's way, degrees round from the level's +x: in from the open sea, from the middle of the
	// sea toward the middle of the course - the export's swell, through its mirrorings, pointed out to
	// sea at Pebble Beach, the surf running away from the shore)
	FVector2D SeaMid(0, 0);
	for (const FVector3f& V : Mesh.Positions) SeaMid += FVector2D(V.X * 100.0, V.Z * 100.0);
	SeaMid /= FMath::Max(1, Mesh.Positions.Num());
	const FVector2D In = FVector2D(Course->LandCm * 0.5, Course->LandCm * 0.5) - SeaMid;
	const double SwellDeg = In.IsNearlyZero() ? 0.0 : FMath::RadiansToDegrees(FMath::Atan2(In.Y, In.X));
	UE_LOG(LogOTGEws, Display, TEXT("Sea: the swell in toward the course at %.0f degrees (the export's %.0f)"), SwellDeg, Swell.IsNearlyZero() ? 0.0 : FMath::RadiansToDegrees(FMath::Atan2(Swell.Y, Swell.X)));
	AActor* A = Spawn(Course->GetWorld(), G.Centre, [&](AActor* W)
	{
		SetObj(W, TEXT("ActivePreset"), Preset(TEXT("GentleSea")));
		// (the CoastMaker over the coast: the grid's area, in km, looking down from over the highest
		// ground in it - it reads the coast once, a little after the water's made)
		SetNum(W, TEXT("CoastmakerCoverageSize"), 2.0 * FMath::Max(G.Half.X, G.Half.Y) / 1e5);
		double Top = Level;
		for (double H : G.Gs) Top = FMath::Max(Top, H);
		SetNum(W, TEXT("CoastMakerCaptureHeightZ"), Top - Level + 2000.0);
		SetNum(W, TEXT("CoastMakerDelay"), 2.0);
		// Short sets of breakers near the rocks. Keep fine ripples from
		// overwhelming the swell and the reflected sky at grazing angles.
		SetNum(W, TEXT("CoastwaveDistanceFromShore"), 4200.);
		SetNum(W, TEXT("Coastwave Amount"), 4.);
		SetNum(W, TEXT("CoastwaveFoamTrailLength"), .62);
		SetNum(W, TEXT("CoastwaveFoamIntensity"), 1.55);
		SetNum(W, TEXT("CoastFoamDecay"), .975);
		SetNum(W, TEXT("CoastFoamIntensity"), 1.3);
		SetNum(W, TEXT("WindwardMaskStrength"), .45);
		SetNum(W, TEXT("RippleNormalIntensity"), .32);
		SetNum(W, TEXT("SwellNormalIntensity"), .13);
		SetText(W, TEXT("ColorFacingSun"), TEXT("(R=0.014,G=0.086,B=0.108,A=1.0)"));
		SetText(W, TEXT("ColorMain"), TEXT("(R=0.012,G=0.058,B=0.084,A=1.0)"));
		SetText(W, TEXT("ScatteringColor"), TEXT("(R=0.025,G=0.126,B=0.113,A=1.0)"));
		// (its surf up the beach: the pack's 3 m ran the sea over the grass)
		SetNum(W, TEXT("BeachRunupHeight"), CVarEwsRunup.GetValueOnGameThread());
		// (and its waves calmed over the last stretch to the shore, by the coast it read: the pack's calm
		// range is none, and the swell's crests and foam came up through a low beach's sand)
		SetNum(W, TEXT("CoastlineCalmRangeMin"), 0.0);
		SetNum(W, TEXT("CoastlineCalmRangeMax"), CVarEwsCalm.GetValueOnGameThread());
		// (where the coast is read from: over the sea's middle, in the world. The pack's own (0,0) read a
		// patch nowhere near the course - no surf, and its waves' way through the shallows was nonsense)
		if (CVarEwsCoastAt.GetValueOnGameThread() == 1)
			SetText(W, TEXT("CoveragePosition"), *FString::Printf(TEXT("(X=%f,Y=%f,Z=%f)"), G.Centre.X, G.Centre.Y, G.Centre.Z + 2000.0));
		SetNum(W, TEXT("WindDirection"), SwellDeg + CVarEwsSwellTurn.GetValueOnGameThread());
		SetBool(W, TEXT("CM_DebugLog"), FParse::Param(FCommandLine::Get(), TEXT("ewsdump")));
		SetBool(W, TEXT("CoastmakerCoverage Size Debug"), FParse::Param(FCommandLine::Get(), TEXT("ewsdump")));
	});
	if (!A) return false;
	EwsSea = A;
	// (its CoastMaker reads the coast from above once the level's loaded - but a course is built after
	// that, and it read nothing: run again a few seconds on, the ground drawn)
	FTimerHandle T;
	Course->GetWorld()->GetTimerManager().SetTimer(T, FTimerDelegate::CreateWeakLambda(A, [A]() {
		Call(A, TEXT("CoastMaker"));
		UE_LOG(LogOTGEws, Display, TEXT("Easy Waterscape: the coast read"));
	}), 4.0f, false);
	AddBeach(G, Level);
	UE_LOG(LogOTGEws, Display, TEXT("Easy Waterscape sea at %.2f m, the swell to %.0f degrees, the coast read over %.0f x %.0f m"), LevelM, SwellDeg, G.Half.X / 50.0, G.Half.Y / 50.0);
	return true;
}

// Each lake's place by size, biggest first (Outlines: cm), among those big enough for Easy Waterscape
// (OTG.Ews.LakeArea); the rest MAX_int32
TArray<int32> FOTGCourseWater::EwsLakeRanks(const TArray<TArray<FVector>>& Outlines)
{
	TArray<int32> Rank;
	Rank.Init(MAX_int32, Outlines.Num());
	TArray<TPair<double, int32>> Big;
	for (int32 i = 0; i < Outlines.Num(); i++)
	{
		double A = 0;
		const TArray<FVector>& P = Outlines[i];
		for (int32 a = 0, b = P.Num() - 1; a < P.Num(); b = a++) A += P[b].X * P[a].Y - P[a].X * P[b].Y;
		A = FMath::Abs(A) * 0.5 / 1e4;
		if (A >= CVarEwsLakeArea.GetValueOnGameThread()) Big.Add({ A, i });
	}
	Big.Sort([](const auto& X, const auto& Y) { return X.Key > Y.Key; });
	for (int32 r = 0; r < Big.Num(); r++) Rank[Big[r].Value] = r;
	return Rank;
}

// A pond (Round: its rounded outline, cm in the level's frame - LiftPondBanks; Level: its water, cm),
// in the pack's custom mesh mode: its water laid on the pond's own sheet (PondSheet - the still ponds'),
// not a rectangle. Rank: its place by size (EwsLakeRanks) - every pond, unless OTG.Ews.Lakes says fewer
bool FOTGCourseWater::BuildEwsPond(const TArray<FVector2D>& Round, double Level, int32 Rank)
{
	if (!EwsWanted() || Rank >= CVarEwsLakes.GetValueOnGameThread() || Round.Num() < 3) return false;
	TArray<FVector2D> XY;
	TArray<int32> Tri;
	SmoothSheet(Round, CVarEwsPondEdge.GetValueOnGameThread(), XY, Tri);
	if (!Tri.Num()) return false;
	const int32 Index = EwsLakes.Num();
	const FVector O = Course->Data->LevelOrigin;
	const FBox2D Box(Round);
	const FVector2D C = Box.GetCenter();
	const FVector At = O + FVector(C.X, C.Y, Level + LiftCm);

	// the sheet as a static mesh, round the actor (the water's level is the actor's height)
	FMeshDescription MD;
	FStaticMeshAttributes Attr(MD);
	Attr.Register();
	auto Pos = Attr.GetVertexPositions();
	auto Nrm = Attr.GetVertexInstanceNormals();
	auto Tan = Attr.GetVertexInstanceTangents();
	auto Sign = Attr.GetVertexInstanceBinormalSigns();
	auto UV = Attr.GetVertexInstanceUVs();
	const FPolygonGroupID Grp = MD.CreatePolygonGroup();
	Attr.GetPolygonGroupMaterialSlotNames()[Grp] = TEXT("Water");
	TArray<FVertexInstanceID> Inst;
	Inst.SetNum(XY.Num());
	for (int32 i = 0; i < XY.Num(); i++)
	{
		const FVertexID V = MD.CreateVertex();
		Pos[V] = FVector3f(FVector(XY[i] - C, 0));
		const FVertexInstanceID VI = MD.CreateVertexInstance(V);
		Nrm[VI] = FVector3f(0, 0, 1);
		Tan[VI] = FVector3f(1, 0, 0);
		Sign[VI] = 1.f;
		UV.Set(VI, 0, FVector2f(XY[i] * 0.01));
		Inst[i] = VI;
	}
	for (int32 t = 0; t + 2 < Tri.Num(); t += 3)
		MD.CreateTriangle(Grp, { Inst[Tri[t]], Inst[Tri[t + 1]], Inst[Tri[t + 2]] });
	UStaticMesh* Mesh = NewObject<UStaticMesh>(Course);
	Mesh->GetStaticMaterials().Add(FStaticMaterial(nullptr, TEXT("Water")));
	UStaticMesh::FBuildMeshDescriptionsParams Params;
	Params.bBuildSimpleCollision = false;
	Params.bFastBuild = true;
	Mesh->bSupportRayTracing = false;   // (the water's kept out of ray tracing: UpdateTidewright)
	Mesh->BuildFromMeshDescriptions({ &MD }, Params);

	AActor* A = Spawn(Course->GetWorld(), At, [&](AActor* W)
	{
		SetText(W, TEXT("MeshMode"), TEXT("NewEnumerator2"));   // (Custom: CustomMesh)
		SetObj(W, TEXT("CustomMesh"), Mesh);
		// (one simulation for every pond: the first's - the pack's own way with more than one water. The
		// others take its waves: a pond's ripples, all alike)
		// (no preset - it holds every wave setting at its own - but a pond's: a gentle breeze over a short
		// stretch of water, small waves that move the surface only a little, so its edge stays where the
		// bank meets it. CalmLake's waves were a small sea's, rising and falling over the banks; 3 m/s and a
		// fifth of the height was a mirror, too still)
		SetObj(W, TEXT("ActivePreset"), nullptr);
		SetBool(W, TEXT("Simulate Waves"), Index == 0);
		SetNum(W, TEXT("WindSpeed"), CVarEwsPondWind.GetValueOnGameThread());
		SetNum(W, TEXT("Fetch"), 1.0);
		// (and simulated over a pond-sized patch: the pack's 2 km one had cells metres across, and a
		// breeze's ripples - a metre or less long - fell between them: a mirror)
		SetNum(W, TEXT("PatchSize"), CVarEwsPondPatch.GetValueOnGameThread());
		SetNum(W, TEXT("Amplitude"), 1.0);
		SetNum(W, TEXT("Height Intensity"), CVarEwsPondHeight.GetValueOnGameThread());
		SetNum(W, TEXT("Choppiness"), CVarEwsPondChop.GetValueOnGameThread());
		SetNum(W, TEXT("NormalStrength"), CVarEwsPondNormal.GetValueOnGameThread());
		SetNum(W, TEXT("SwellNormalIntensity"), 0.0);
		// (how fast the waves play: on a pond-sized patch the pack's ocean pace, or most of it, raced -
		// ripples flickering across the water. Measured, the water's change in 0.2 s: 0.1 barely, 0.3
		// clearly, 0.6 and up as fast as at 6)
		SetNum(W, TEXT("WaveSpeed"), CVarEwsPondSpeed.GetValueOnGameThread());
		// (and the ripples and gusts the pack slides over the surface, slowed with them: RippleSpeed 3,
		// GustDistortionSpeed 1 and GustPanningSpeed its own, times OTG.Ews.PondRipple)
		const double Rp = CVarEwsPondRipple.GetValueOnGameThread();
		SetNum(W, TEXT("RippleSpeed"), 3.0 * Rp);
		SetNum(W, TEXT("GustDistortionSpeed"), 1.0 * Rp);
		SetNum(W, TEXT("CausticsDistortionSpeed"), 0.2 * Rp);
		// (a pond: no coast read, no foam - the grass grows to the water)
		SetBool(W, TEXT("RunCoastMakerAtRuntime"), false);
		SetBool(W, TEXT("UseFFTFoam"), false);
		SetBool(W, TEXT("Coastline Foam FFT"), false);
		// (and no surf or foam of the pack's: on a course with its sea, the coast read and foam came out
		// white on the ponds)
		for (const TCHAR* K : { TEXT("FoamIntensity"), TEXT("CoastFoamIntensity"), TEXT("CoastwaveFoamIntensity"), TEXT("Coastwave Amount"),
			TEXT("CoastlineWavesStrength"), TEXT("CrestFoamTextureStrength"), TEXT("Caustics Intensity") })
			SetNum(W, K, 0.0);
		PondColours(W, Shore.Get());
	});
	if (!A) return false;
	EwsLakes.Add(A);
	// (its water see-through all the way, the murk alone hiding the bed: the pack's material turns its water
	// opaque - OpacityFoam - wherever its foam mask is, and on a pond that cut the bed off in a hard line a
	// metre or two out. Again a little later: the actor makes its materials again as it starts)
	{
		const float Fo = CVarEwsPondFoamOpacity.GetValueOnGameThread();
		auto Apply = [Fo](AActor* W) {
			if (!W) return;
			TArray<UPrimitiveComponent*> Prims;
			W->GetComponents(Prims);
			for (UPrimitiveComponent* C : Prims)
				for (int32 i = 0; i < C->GetNumMaterials(); i++)
					if (UMaterialInstanceDynamic* M = Cast<UMaterialInstanceDynamic>(C->GetMaterial(i))) M->SetScalarParameterValue(TEXT("OpacityFoam"), Fo);
		};
		Apply(A);
		TWeakObjectPtr<AActor> Weak(A);
		for (const float T : { 1.f, 5.f })
		{
			FTimerHandle H;
			Course->GetWorld()->GetTimerManager().SetTimer(H, FTimerDelegate::CreateLambda([Weak, Apply]() { Apply(Weak.Get()); }), T, false);
		}
	}
	// (testing, OTG.Ews.PondPush 1: the wave settings pushed to its simulation once it's made, and what
	// it has, logged)
	if (Index == 0)
	{
		if (FParse::Param(FCommandLine::Get(), TEXT("ewsdump")))
		{
			FTimerHandle H;
			TWeakObjectPtr<AActor> Weak(A);
			Course->GetWorld()->GetTimerManager().SetTimer(H, FTimerDelegate::CreateLambda([Weak]() { DumpMaterials(Weak.Get()); }), 8.f, false);
		}
		if (CVarEwsPondPush.GetValueOnGameThread() == 1) { Call(A, TEXT("JONSWAPVariables")); Call(A, TEXT("PushOceanParamsToNiagara")); }
		auto Num = [A](const TCHAR* N) { FProperty* P = A->GetClass()->FindPropertyByName(FName(N)); FString V; if (P) P->ExportTextItem_InContainer(V, A, nullptr, nullptr, PPF_None); return V; };
		UE_LOG(LogOTGEws, Display, TEXT("Pond waves: wind %s, fetch %s, height %s, chop %s, normals %s, preset %s, simulating %s, running %s"), *Num(TEXT("WindSpeed")), *Num(TEXT("Fetch")),
			*Num(TEXT("Height Intensity")), *Num(TEXT("Choppiness")), *Num(TEXT("NormalStrength")), *Num(TEXT("ActivePreset")), *Num(TEXT("Simulate Waves")), *Num(TEXT("bIsRunning")));
	}
	TArray<FVector2D> World;
	for (const FVector2D& P : Round) World.Add(FVector2D(O) + P);
	EwsLakeOutlines.Add(MoveTemp(World));
	UE_LOG(LogOTGEws, Display, TEXT("Easy Waterscape pond %d at %s: %.0f x %.0f m, %d triangles%s"), Index + 1, *At.ToString(), Box.GetSize().X / 100.0, Box.GetSize().Y / 100.0, Tri.Num() / 3, Index == 0 ? TEXT(" (its waves the others')") : TEXT(""));
	return true;
}

// A pond that's there already in another shoreline's colours (a swamp's, or back: ApplyPondTypes): its
// variables, and the materials it has now - and again a little later, as it makes its materials again as it
// starts. A swamp's water lies still too: the breeze's ripples over it nearly gone (its waves are the
// ponds' shared ones)
void FOTGCourseWater::TintEwsPond(AActor* Pond, const FOTGShoreline* Look)
{
	if (!Pond) return;
	FLinearColor Carries;
	const float Murk = float(PondColours(Pond, Look, &Carries));
	const FLinearColor Silt = Look ? Look->Scatter*Sediment(Look) : FLinearColor(.030f,.040f,.020f);
	const bool bSwamp = Look && Look->bSwamp;
	auto Apply = [=](AActor* W)
	{
		if (!W) return;
		TInlineComponentArray<UPrimitiveComponent*> Prims(W);
		for (UPrimitiveComponent* C : Prims)
			for (int32 i = 0; i < C->GetNumMaterials(); i++)
				if (UMaterialInstanceDynamic* M = Cast<UMaterialInstanceDynamic>(C->GetMaterial(i)))
				{
					M->SetScalarParameterValue(TEXT("SingleLayerWater - Absorption Intensity-(BP)"), Murk);
					M->SetVectorParameterValue(TEXT("Water - Absorption-(BP)"), Carries);
					M->SetVectorParameterValue(TEXT("Water - Scattering Color-(BP)"), Silt);
					M->SetScalarParameterValue(TEXT("WindRippleNormalIntensity-(BP)"), bSwamp ? .35f : 1.f);
				}
	};
	Apply(Pond);
	// (each time as the pond is then: another type picked in between isn't undone)
	static TMap<TWeakObjectPtr<AActor>, int32> Turn;
	const int32 Mine = ++Turn.FindOrAdd(Pond);
	for (const float T : { 1.2f, 5.2f })
	{
		FTimerHandle H;
		Pond->GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(Pond, [Pond, Apply, Mine]() { if (Turn.FindRef(Pond) == Mine) Apply(Pond); }), T, false);
	}
}

// How much of the sky each pond mirrors, by how steeply it's seen from From (every frame). Seen a few degrees
// off flat, as from a tee, water at the pack's shine mirrors nearly all of it, and a far pond was a flat pale
// shape - white under a grey sky; from above, the same shine gives it its blue and its clouds.
// The pack's material adds its roughness to its specular, and with distance raises both: so the roughness is one
// all over (its currents, foam and gusts each had their own - pale swirls once the shine's low), taken off
// the specular again, and the distance's part switched off
void FOTGCourseWater::PondShine(const FVector& From)
{
	const double Now = FPlatformTime::Seconds();
	const bool bAll = Now > PondShineAt;   // (all of them now and then: a pond makes its materials again as it starts)
	if (bAll) PondShineAt = Now + 1;
	PondShines.SetNumZeroed(EwsLakes.Num());
	const float Low = CVarEwsPondShineLow.GetValueOnGameThread(), High = FMath::Max(Low, CVarEwsPondShine.GetValueOnGameThread());
	for (int32 i = 0; i < EwsLakes.Num(); i++)
	{
		AActor* W = EwsLakes[i];
		if (!IsValid(W)) continue;
		const FVector D = From - W->GetActorLocation();
		const double Steep = FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(D.Z), FMath::Max(1.0, D.Size2D())));
		const float Shine = FMath::Lerp(Low, High, float(FMath::Square(FMath::SmoothStep(8.0, 26.0, Steep))));
		if (!bAll && FMath::Abs(Shine - PondShines[i]) < .002f) continue;
		PondShines[i] = Shine;
		TInlineComponentArray<UPrimitiveComponent*> Prims(W);
		for (UPrimitiveComponent* C : Prims)
			for (int32 k = 0; k < C->GetNumMaterials(); k++)
				if (UMaterialInstanceDynamic* M = Cast<UMaterialInstanceDynamic>(C->GetMaterial(k)))
				{
					const float Rough = CVarEwsPondRough.GetValueOnGameThread();
					for (const TCHAR* K : { TEXT("SeaRoughness-(BP)"), TEXT("CurrentsRoughness-(BP)"), TEXT("FoamRoughness-(BP)") }) M->SetScalarParameterValue(K, Rough);
					M->SetScalarParameterValue(TEXT("WindGustsRoughnessMultiplier-(BP)"), 0.f);
					M->SetScalarParameterValue(TEXT("DistantWaterRoughnessBlendRange-(BP)"), 1e9f);
					M->SetScalarParameterValue(TEXT("BaseSpecular"), Shine - Rough);
				}
	}
}

// All ponds share the first simulation. Keep the short fetch and bank height.
void FOTGScenery::PondWind(float Strength,float Yaw)
{
	if (Course.Water.EwsLakes.IsEmpty()) return;
	AActor* W=Course.Water.EwsLakes[0];
	if (!IsValid(W)) return;
	SetNum(W,TEXT("WindSpeed"),CVarEwsPondWind.GetValueOnGameThread()*FMath::Lerp(.65f,1.52f,Strength));
	SetNum(W,TEXT("WindDirection"),Yaw);
	Call(W,TEXT("JONSWAPVariables"));
	Call(W,TEXT("PushOceanParamsToNiagara"));
}
