// The runtime course's water (see OTGRuntimeCourse.h): the ponds and streams, the sea, and the
// ponds' masks drawn again round the water as built. (The Tidewright water itself: OTGWater.cpp.)

#include "World/OTGRuntimeCourse.h"
#include "World/OTGShoreline.h"
#include "Physics/OTGBallPhysics.h"

#include "Course/OTGCourseData.h"
#include "Glb/OTGGlb.h"
#include "World/OTGGrass.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "Course/OTGTextures.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "ProceduralMeshComponent.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialParameterCollection.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshResources.h"
#include "Misc/Paths.h"
#include "EngineUtils.h"
#include "World/OTGKiteDemo.h"
#include "World/OTGPalette.h"
#include "HAL/IConsoleManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGRuntimeCourse, Log, All);

#include "World/OTGCourseShared.h"

// The ponds and streams (water.glb): one surface, the game's water on it
void FOTGCourseWater::BuildWater()
{
	if (!bWaterSettled) Course->Ground.SettleWater();
	if (!WaterPos.Num()) return;
	otg::FGlbMesh G;
	G.Positions = WaterPos;   // (flat enough: straight up everywhere - no normals)
	G.Indices = WaterIdx;
	// (the ponds and rivers Tidewright draws - OTGWater.cpp: the game's own water under them gone)
	// (every pond, lake and river is Tidewright water now - OTGWater.cpp - and none of the game's own
	// is drawn; -oldwater draws it as before, for comparison)
	TArray<bool> Gone;
	if (BuildTidewright(Gone)) return;
	UStaticMeshComponent* C = MeshFromGlb(Course, G, Course->Data->LevelOrigin, WaterLiftCm, false, Load<UMaterialInterface>(TEXT("M_Water")));
	C->SetCastShadow(false);
	// (see-through: it mustn't hide what's under it from the renderer - the ground tiles under a
	// pond were culled as hidden, and the water showed the sky)
	C->bUseAsOccluder = false;
	Course->Parts.Add(C);
	UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Water: %d triangles"), G.Indices.Num() / 3);
}

// The sea beside a seaside course (sea.glb, sea.json: none inland), drawn as open sea - M_Sea:
// swells, lines of surf rolling in, foam along the beach, deep blue-green that hides the bed - not
// as a pond. Each point's metres to the shore and depth of the sea bed come in its colours (read
// by the material from its uvs). Past the sea's own surface, out to the horizon, a flat sea at the
// same level (the land round it, where it's at or under the sea, put under it: BuildRealFarLand).
void FOTGCourseWater::BuildSea()
{
	bSea = false;
	otg::FGlbMesh G;
	if (!otg::ReadGlb(FPaths::Combine(Course->Data->ExportDir, TEXT("sea.glb")), G) || !G.Colors.Num()) return;
	UMaterialInterface* Base = Load<UMaterialInterface>(TEXT("M_Sea"));
	if (!Base)
	{
		UE_LOG(LogOTGRuntimeCourse, Warning, TEXT("Sea: no M_Sea - drawn as the ponds are"));
		Base = Load<UMaterialInterface>(TEXT("M_Water"));
	}
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, Course);
	FBox Box(ForceInit);
	for (const FVector3f& P : G.Positions) Box += FVector(P);
	bSea = true;
	SeaLevelM = G.Positions[0].Y;
	FVector2D Swell = FVector2D::ZeroVector;
	const TSharedPtr<FJsonValue> J = ReadJson(FPaths::Combine(Course->Data->ExportDir, TEXT("sea.json")));
	const TSharedPtr<FJsonObject>* Obj = nullptr;
	if (J.IsValid() && J->TryGetObject(Obj))
	{
		double L = 0;
		if ((*Obj)->TryGetNumberField(TEXT("levelMetres"), L)) SeaLevelM = L;
		const TSharedPtr<FJsonObject>* Sw = nullptr;
		if ((*Obj)->TryGetObjectField(TEXT("swell"), Sw))
		{
			Swell = FVector2D((*Sw)->GetNumberField(TEXT("x")), (*Sw)->GetNumberField(TEXT("y")));
			M->SetVectorParameterValue(TEXT("SwellDir"), FLinearColor(Swell.X, Swell.Y, 0, 0));
		}
	}
	// (Easy Waterscape's sea when its pack's here - OTGWaterEws.cpp - or Tidewright's ocean: OTGWater.cpp.
	// -oldwater: the game's own sea, as before)
	if (BuildEwsSea(G, Box, Swell, SeaLevelM)) return;
	if (BuildTidewrightSea(G, Box, Swell, SeaLevelM)) return;
	auto Add = [&](const otg::FGlbMesh& Mesh)
	{
		UStaticMeshComponent* C = MeshFromGlb(Course, Mesh, Course->Data->LevelOrigin, WaterLiftCm, true, M);
		C->SetCastShadow(false);
		C->bUseAsOccluder = false;
		Course->Parts.Add(C);
		return C;
	};
	Add(G);
	// the open sea round it: a flat square 90 km across with the sea's own surface cut out (its
	// bounds: where they're land, the land stands above it), as far from the shore as the material
	// knows (full swell, deep)
	otg::FGlbMesh O;
	const double Far = 45000, Cx = Course->LandCm / 200.0, Cz = Course->LandCm / 200.0, Y = SeaLevelM;
	const double X0 = Box.Min.X, X1 = Box.Max.X, Z0 = Box.Min.Z, Z1 = Box.Max.Z;
	const double Xs[4] = { Cx - Far, X0, X1, Cx + Far }, Zs[4] = { Cz - Far, Z0, Z1, Cz + Far };
	for (int32 j = 0; j < 4; j++)
		for (int32 i = 0; i < 4; i++)
		{
			O.Positions.Add(FVector3f(Xs[i], Y, Zs[j]));
			O.Normals.Add(FVector3f(0, 1, 0));
			O.Colors.Add(FLinearColor(400, -50, 0, 1));
		}
	for (int32 j = 0; j < 3; j++)
		for (int32 i = 0; i < 3; i++)
		{
			if (i == 1 && j == 1) continue;   // (the sea's own surface)
			const int32 A = j * 4 + i, B = A + 1, C = A + 4, D = C + 1;
			for (const FIntVector& T : { FIntVector(A, B, C), FIntVector(B, D, C) })
			{
				// (facing up)
				const FVector3f& Pa = O.Positions[T.X];
				if (FVector3f::CrossProduct(O.Positions[T.Y] - Pa, O.Positions[T.Z] - Pa).Y >= 0) O.Indices.Append({ T.X, T.Y, T.Z });
				else O.Indices.Append({ T.X, T.Z, T.Y });
			}
		}
	UStaticMeshComponent* Open = Add(O);
	Open->SetCullDistance(0);
	UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Sea: %d triangles, at %.2f m"), G.Indices.Num() / 3, SeaLevelM);
}

// The ponds' part of the water mask (the ground's paint - the pond's bed - and no grass on it) drawn
// again from their rounded outlines (LiftPondBanks, which shaped the banks to them): the export's is
// the raw outline, a corner every 5 m - a pale strip of bare bank with straight edges along the
// shore, between where the grass stopped and the water began. Within 3 m of a rounded outline, and
// inside it; the rest (the streams) as it was. A distance field as the export's masks are.
void FOTGCourseWater::RedrawPondMasks()
{
	otg::FPicture* P = Course->MaskPixels.Find(TEXT("water"));
	if (!P || !P->W || !Course->GroundMat || (PondOutlines.IsEmpty() && Joins.IsEmpty() && (!Shore || Rivers.IsEmpty())) || FParse::Param(FCommandLine::Get(), TEXT("oldpondmask"))) return;
	const int32 W = P->W, H = P->H;
	const double Px = Course->LandCm / W, Py = Course->LandCm / H, Reach = 300.0;
	int32 Changed = 0;
	// (the hollow filled between two ponds - PlanCreeks: rough, not the export's water or stream bed. Before
	// the shores are drawn, which then draw over its square samples near the water: drawn after them, it left
	// steps along the shore)
	otg::FPicture* St = Course->MaskPixels.Find(TEXT("stream"));
	otg::FPicture* Ro = Course->MaskPixels.Find(TEXT("rough"));
	const double Step = Course->Data->MetresPerSample * 100.0;
	auto PaintRough = [&](const TArray<FIntPoint>& Cells) {
		for (const FIntPoint& C : Cells)
			for (otg::FPicture* M : { P, St, Ro })
			{
				if (!M || !M->W) continue;
				const double Mx = Course->LandCm / M->W, My = Course->LandCm / M->H;
				const int32 I0 = FMath::Max(0, FMath::FloorToInt((C.X - 0.5) * Step / Mx)), I1 = FMath::Min(M->W - 1, FMath::CeilToInt((C.X + 0.5) * Step / Mx));
				const int32 J0 = FMath::Max(0, FMath::FloorToInt((C.Y - 0.5) * Step / My)), J1 = FMath::Min(M->H - 1, FMath::CeilToInt((C.Y + 0.5) * Step / My));
				for (int32 j = J0; j <= J1; j++) for (int32 i = I0; i <= I1; i++) M->Pixels[j * M->W + i] = M == Ro ? 255 : 0;
			}
	};
	PaintRough(Course->Ground.FillCells);
	bool bReclaimed = false;
	for (int32 k = 0; k < PondOutlines.Num(); k++)
	{
		const TArray<FVector2D>& R = PondOutlines[k];
		if (R.Num() < 3) continue;
		const double Level = PondLevels.IsValidIndex(k) ? PondLevels[k] : -1e9;
		const FBox2D Box = FBox2D(R).ExpandBy(Reach);
		const int32 I0 = FMath::Max(0, FMath::FloorToInt(Box.Min.X / Px)), I1 = FMath::Min(W - 1, FMath::CeilToInt(Box.Max.X / Px));
		const int32 J0 = FMath::Max(0, FMath::FloorToInt(Box.Min.Y / Py)), J1 = FMath::Min(H - 1, FMath::CeilToInt(Box.Max.Y / Py));
		for (int32 j = J0; j <= J1; j++)
			for (int32 i = I0; i <= I1; i++)
			{
				const FVector2D Q((i + 0.5) * Px, (j + 0.5) * Py);
				bool bIn = false;
				double D2 = TNumericLimits<double>::Max();
				for (int32 a = 0, b = R.Num() - 1; a < R.Num(); b = a++)
				{
					const FVector2D& Pa = R[a]; const FVector2D& Pb = R[b];
					if ((Pa.Y > Q.Y) != (Pb.Y > Q.Y) && Q.X < (Pb.X - Pa.X) * (Q.Y - Pa.Y) / (Pb.Y - Pa.Y) + Pa.X) bIn = !bIn;
					const FVector2D AB = Pb - Pa;
					const double T = FMath::Clamp(FVector2D::DotProduct(Q - Pa, AB) / FMath::Max(AB.SizeSquared(), 1e-6), 0.0, 1.0);
					D2 = FMath::Min(D2, FVector2D::DistSquared(Q, Pa + AB * T));
				}
				const double D = FMath::Sqrt(D2);
				if (!bIn && D > Reach) continue;
				// (the shore just under the water - drawn dark, the water over it - only where the ground
				// is: on a bank standing well over the water, a berm holding the pond, it showed black)
				// (not within a metre of the outline: LiftPondBanks made that one even slope through the water,
				// and cut to nothing there - right at the waterline - the field's edge followed the mask's
				// half-metre pixels, the bed and the wet bank meeting in steps all along the shore)
				double Distance = D;
				if (!bIn && Shore && !Shore->bDesigned)
				{
					// Rounding a corner exposes some of the old pond footprint.
					// Supply turf under the wet blend so the dark aerial water
					// doesn't show through a hole in the export's rough mask.
					const int32 Idx = j * W + i;
					if (Ro && Ro->W == W && Ro->H == H && Ro->Pixels[Idx] < 150 && P->Pixels[Idx] > 89)
					{
						const auto& Data = *Course->Data;
						const auto Lie = otg::Surface(Data.SurfaceCodeAt(Data.HeightX0 + Q.X*.01, Data.HeightZ1 - Q.Y*.01));
						if (Lie == otg::Surface::Water || Lie == otg::Surface::None || Lie == otg::Surface::Rough)
						{
							Ro->Pixels[Idx] = 150;
							bReclaimed = true;
						}
					}
					// Keep the zero crossing fixed. Vary only the dry falloff.
					const double Width = FMath::Clamp(Shore->BankWidth * (.95 + .57 * FMath::PerlinNoise2D(Q/550.)
						+ .23 * FMath::PerlinNoise2D(Q/185.)), .4, 1.7);
					Distance *= FMath::Lerp(1., 1./Width, FMath::SmoothStep(8., 45., D));
					if (D > 60. && Course->Ground.GroundAt(Q.X,Q.Y) > Level + 4.)
						Distance = FMath::Lerp(Distance, 300., FMath::SmoothStep(65., 155., D));
				}
				else if (!bIn && D > 100.0 && Course->Ground.GroundAt(Q.X, Q.Y) > Level + 4.0) Distance = 300.;
				const double S = (bIn ? 1.0 : -1.0) * Distance / 600.0;
				P->Pixels[j * W + i] = uint8(FMath::Clamp(0.5 + S, 0.0, 1.0) * 255.0 + 0.5);
				Changed++;
			}
	}
	// (a berm holding a pond over a creek's channel or a ditch - HoldPonds: rough, not the export's water
	// and stream bed there. With those only cleared, no surface was left and the ground fell back to
	// the aerial photo, the dark water of the channel: a black patch)
	PaintRough(Course->Ground.BermCells);
	// (the creeks laid between two ponds, and the gaps joined between a river's pieces - PlanCreeks: in none
	// of the export's masks - drawn into the stream and water masks and taken off the rough's: their bed
	// painted under the water, no grass growing up through it. A distance field as the others: 0.5 on the
	// edge, 1/6 a metre in or out)
	int32 LinkPx = 0;
	TArray<const FCreek*> Linked;
	for (const FCreek& Cr : Creeks) if (Cr.bLink) Linked.Add(&Cr);
	for (const FCreek& Cr : Joins) Linked.Add(&Cr);
	if (St && St->W)
		for (const FCreek* CrP : Linked)
		{
			const FCreek& Cr = *CrP;
			if (Cr.Pts.Num() < 2) continue;
			const double Half = Cr.W[0] * 0.5;
			// (a river's joined gap: into the mask its pieces are in - the export draws its rivers' beds in the
			// water mask, its narrow streams' in the stream mask: the other's bed showed in another colour)
			bool bStream = true, bWater = true;
			if (Joins.Num() && CrP >= Joins.GetData() && CrP < Joins.GetData() + Joins.Num())
			{
				auto At = [&](const otg::FPicture* M, const FVector& V) {
					const int32 i = FMath::Clamp(FMath::FloorToInt(V.X / Course->LandCm * M->W), 0, M->W - 1), j = FMath::Clamp(FMath::FloorToInt(V.Y / Course->LandCm * M->H), 0, M->H - 1);
					return M->Pixels[j * M->W + i];
				};
				const int32 Sv = At(St, Cr.Pts[0]) + At(St, Cr.Pts.Last()), Wv = At(P, Cr.Pts[0]) + At(P, Cr.Pts.Last());
				bStream = Sv >= Wv;
				bWater = !bStream;
			}
			FBox2D B(ForceInit);
			for (const FVector& V : Cr.Pts) B += FVector2D(V);
			B = B.ExpandBy(Half + Reach);
			const double Mx = Course->LandCm / St->W, My = Course->LandCm / St->H;
			const bool bRough = Ro && Ro->W == St->W && Ro->H == St->H;
			const int32 I0 = FMath::Max(0, FMath::FloorToInt(B.Min.X / Mx)), I1 = FMath::Min(St->W - 1, FMath::CeilToInt(B.Max.X / Mx));
			const int32 J0 = FMath::Max(0, FMath::FloorToInt(B.Min.Y / My)), J1 = FMath::Min(St->H - 1, FMath::CeilToInt(B.Max.Y / My));
			for (int32 j = J0; j <= J1; j++)
				for (int32 i = I0; i <= I1; i++)
				{
					const FVector2D Q((i + 0.5) * Mx, (j + 0.5) * My);
					double D = TNumericLimits<double>::Max(), Zw = 0;
					for (int32 a = 0; a + 1 < Cr.Pts.Num(); a++)
					{
						const FVector2D A(Cr.Pts[a]), AB = FVector2D(Cr.Pts[a + 1]) - A;
						const double T = FMath::Clamp(FVector2D::DotProduct(Q - A, AB) / FMath::Max(AB.SizeSquared(), 1e-6), 0.0, 1.0);
						const double Da = FVector2D::Distance(Q, A + AB * T);
						if (Da < D) { D = Da; Zw = FMath::Lerp(Cr.Pts[a].Z, Cr.Pts[a + 1].Z, T); }
					}
					// (only where the ground's under its water: past a pond's edge, on its bank, a dry bed showed)
					if (D > Half + Reach || Course->Ground.GroundAt(Q.X, Q.Y) > Zw + 4.0) continue;
					const uint8 V = uint8(FMath::Clamp(0.5 + (Half - D) / 600.0, 0.0, 1.0) * 255.0 + 0.5);
					if (bStream) { uint8& Sp = St->Pixels[j * St->W + i]; Sp = FMath::Max(Sp, V); }
					if (bWater && P->W == St->W && P->H == St->H) { uint8& Wp = P->Pixels[j * W + i]; Wp = FMath::Max(Wp, V); }   // (and the water's: a bed, not grass, under it)
					if (bRough) { uint8& Rp = Ro->Pixels[j * Ro->W + i]; Rp = FMath::Min(Rp, uint8(255 - V)); }
					LinkPx++;
				}
		}
	if (UTexture2D* T = otg::MakeTexture(*P, otg::ETexKind::Mask, Course))
	{
		Course->Textures.Add(TEXT("Mask_water"), T);
		Course->GroundMat->SetTextureParameterValue(TEXT("Mask_water"), T);
	}
	if (Course->Ground.BermCells.Num() || Course->Ground.FillCells.Num() || LinkPx || bReclaimed)
		for (const TPair<const TCHAR*, otg::FPicture*> KV : { TPair<const TCHAR*, otg::FPicture*>(TEXT("Mask_stream"), St), TPair<const TCHAR*, otg::FPicture*>(TEXT("Mask_rough"), Ro) })
			if (KV.Value && KV.Value->W)
				if (UTexture2D* T = otg::MakeTexture(*KV.Value, otg::ETexKind::Mask, Course))
				{
					Course->Textures.Add(KV.Key, T);
					Course->GroundMat->SetTextureParameterValue(KV.Key, T);
				}
	UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Ponds: the water mask drawn from their rounded outlines (%d pixels)"), Changed);
}
