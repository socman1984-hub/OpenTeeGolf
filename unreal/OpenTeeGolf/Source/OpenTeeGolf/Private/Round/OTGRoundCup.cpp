// The active hole. All dimensions are in centimetres relative to the green.
#include "Round/OTGRound.h"
#include "World/OTGRuntimeCourse.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "Round/OTGRoundShared.h"

namespace
{
	constexpr double Radius = 5.4; // OTGBallPhysics CUP_RADIUS
	constexpr int32 Sides = 192;

	// Sweep the cross-section from the turf down the wall and in along
	// the floor. Vertex colours include the falloff of skylight with depth.
	struct FCupBuilder
	{
		TArray<FVector> Positions, Normals;
		TArray<FLinearColor> Colours;
		TArray<int32> Indices;
		TArray<FProcMeshTangent> Tangents;
		TArray<FVector> Radial;
		TArray<double> Height;
		FRandomStream Rng{5181};
		int32 Last = INDEX_NONE;
		int32 Steps = Sides;

		void Ring(double R, double Z, double Up, FLinearColor Colour, double Grain = 0,
			double Follow = 0, double Ragged = 0, double Jitter = 0)
		{
			const int32 Start = Positions.Num();
			for (int32 I = 0; I < Steps; ++I)
			{
				const int32 K = I * Sides / Steps;
				const FVector& D = Radial[K];
				const double H = Z + Follow * Height[K] + Ragged * Rng.FRandRange(-1.f, 1.f);
				Positions.Add(D * (R + Jitter * Rng.FRandRange(-1.f, 1.f)) + FVector(0, 0, H));
				Normals.Add(FVector::UpVector * Up - D * FMath::Sqrt(1.0 - Up * Up));
				Tangents.Emplace(FVector(-D.Y, D.X, 0), false);
				FLinearColor C = Colour * (1.f + float(Grain) * Rng.FRandRange(-1.f, 1.f));
				C.A = Colour.A; // roughness
				Colours.Add(C);
				if (Last == INDEX_NONE) continue;
				const int32 J = (I + 1) % Steps;
				Indices.Append({ Last + I, Start + I, Last + J, Last + J, Start + I, Start + J });
			}
			Last = Start;
		}

		void Build(UProceduralMeshComponent* Mesh, AOTGRuntimeCourse* Course, const FVector& Centre)
		{
			for (int32 I = 0; I < Sides; ++I)
			{
				const double A = 2.0 * UE_DOUBLE_PI * I / Sides;
				const FVector D(FMath::Cos(A), FMath::Sin(A), 0);
				Radial.Add(D);
				Height.Add(Course->CupSurfaceZ(Centre + Radius * D) - Centre.Z);
			}

			// Short cut leaves at the edge, roots and an irregular coat of
			// white hole paint. A little bare soil shows above the liner.
			Ring(5.51, -0.045, 1, {0.045f,0.067f,0.014f,0.94f}, 0.35, 1, 0.02, 0.04);
			Ring(5.39, 0.025, 0.85, {0.056f,0.076f,0.015f,0.92f}, 0.42, 1, 0.035, 0.055);
			Ring(5.36, -0.11, 0.35, {0.115f,0.080f,0.032f,0.96f}, 0.45, 1, 0.055, 0.045);
			Ring(5.37, -0.21, 0.15, {0.52f,0.48f,0.38f,0.92f}, 0.39, 1, 0.045, 0.035);
			for (int32 Row = 0; Row < 9; ++Row)
			{
				const float V = 0.78f - 0.047f * Row;
				Ring(5.38, -0.35 - Row * 0.23, 0, {V,V*0.97f,V*0.88f,0.89f}, 0.19, 1 - Row / 10.0, 0.08, 0.047);
			}
			Ring(5.39, -2.37, 0, {0.19f,0.15f,0.094f,0.95f}, 0.55, 0.1, 0.11, 0.035);
			Ring(5.39, -2.65, 0, {0.043f,0.027f,0.015f,0.97f}, 0.4);

			// A rolled plastic lip, shadowed wall and radiused floor.
			Ring(5.30, -2.56, 0.8, {0.53f,0.52f,0.49f,0.54f});
			Ring(5.20, -2.56, 1, {0.84f,0.83f,0.79f,0.44f});
			Ring(5.12, -2.64, 0.56, {0.66f,0.65f,0.62f,0.46f});
			Ring(5.11, -2.79, 0, {0.53f,0.52f,0.49f,0.49f}, 0.028);
			Ring(5.09, -5.7, 0, {0.26f,0.26f,0.25f,0.54f}, 0.035);
			Ring(5.06, -10.7, 0, {0.095f,0.09f,0.08f,0.63f}, 0.05);
			Ring(4.99, -11.1, 0.35, {0.062f,0.058f,0.05f,0.69f});
			Ring(4.73, -11.35, 0.89, {0.085f,0.08f,0.07f,0.7f});
			Ring(4.52, -11.4, 1, {0.12f,0.115f,0.105f,0.73f});
			Ring(1.55, -11.4, 1, {0.105f,0.10f,0.09f,0.72f});
			Ring(1.35, -11.28, 0.58, {0.045f,0.04f,0.037f,0.67f});
			Ring(1.18, -10.45, 0.22, {0.11f,0.105f,0.09f,0.48f});
			Ring(1.05, -10.35, 1, {0.22f,0.21f,0.19f,0.43f});
			Ring(0.78, -10.35, 1, {0.09f,0.085f,0.08f,0.5f});
			Ring(0.70, -10.50, 0, {0.018f,0.015f,0.012f,0.63f});
			Ring(0.56, -11.9, 0, {0.004f,0.004f,0.004f,0.8f});

			// Bevelled drainage ports around the central flagstick socket.
			Steps = 24;
			for (int32 Port = 0; Port < 8; ++Port)
			{
				const FVector Origin = Radial[Port * Sides / 8] * 3.25;
				const int32 Start = Positions.Num();
				Last = INDEX_NONE;
				Ring(0.61, -11.41, 1, {0.13f,0.12f,0.11f,0.7f});
				Ring(0.54, -11.33, 1, {0.16f,0.15f,0.14f,0.7f});
				Ring(0.46, -11.36, 0.4, {0.018f,0.015f,0.012f,0.9f});
				Ring(0.01, -11.36, 1, {0.004f,0.004f,0.004f,0.9f});
				for (int32 I = Start; I < Positions.Num(); ++I) Positions[I] += Origin;
			}
			Mesh->CreateMeshSection_LinearColor(0, Positions, Indices, Normals, {}, Colours, Tangents, false);
		}
	};
}

void AOTGRound::PlaceCup(const FVector& Centre)
{
	AOTGRuntimeCourse* RC = bMini ? nullptr : CourseOf(GetWorld());
	UMaterialInterface* Material = RC ? LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Game/OpenTeeGolf/Game/Runtime/M_PuttingCup.M_PuttingCup")) : nullptr;
	const bool bOpen = Material && RC->SetCupOpening(Centre, Radius);
	PuttingCup->SetVisibility(bOpen);
	CupMesh->SetVisibility(!bOpen);
	FVector At = Centre;
	if (bOpen)
	{
		At.Z = RC->CupSurfaceZ(Centre);
		PuttingCup->SetWorldLocation(At);
		PuttingCup->SetMaterial(0, Material);
		FCupBuilder().Build(PuttingCup, RC, At);
	}
	else
	{
		// Putt-putt uses its own felt mesh. Also support older game assets.
		CupMesh->SetWorldLocation(At + FVector(0, 0, 0.3));
		CupMesh->SetWorldScale3D(FVector(0.108, 0.108, 0.002));
	}
	const double Top = bMini ? FlagTopCm : 230.0;
	const double Bottom = bOpen ? -12.0 : 0.0;
	const double Width = bOpen ? 0.013 : 0.02;
	PinMesh->SetWorldLocation(At + FVector(0, 0, (Top + Bottom) / 2));
	PinMesh->SetWorldScale3D(FVector(Width, Width, (Top - Bottom) / 100));
}
