// See OTGGrass.h: the kinds of grass - the game's own, the Megascans plants', derived far kinds -
// their colours, and loading and saving a course's (grass.json).

#include "World/OTGGrass.h"

#include "Course/OTGCourseData.h"
#include "World/OTGKiteDemo.h"
#include "App/OTGMods.h"

#include "Async/Async.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"


// build_course.py TURF_GRASS, as the game grows it (keep the two the same)
const TArray<otg::FGrassKind>& otg::FGrass::DefaultKinds()
{
	static const TArray<FGrassKind> K = [] {
		TArray<FGrassKind> Out;
		auto Add = [&](const TCHAR* Name, const TCHAR* Label, TArray<FString> Masks, float Density, float From, float To, float Jitter, float SLo, float SHi, float PatchM = 0, float PLo = 0, float PHi = 0, bool bInv = false) -> FGrassKind& {
			FGrassKind G;
			G.Name = Name; G.Label = Label; G.Masks = MoveTemp(Masks); G.Density = Density; G.DrawFrom = From; G.DrawTo = To; G.Jitter = Jitter;
			G.ScaleLo = SLo; G.ScaleHi = SHi; G.PatchM = PatchM; G.PatchLo = PLo; G.PatchHi = PHi; G.bInvert = bInv;
			return Out.Add_GetRef(G);
		};
		// the far-off copy of a kind of tall grass: a fifth as many patches, bigger, from 150 m out
		auto Far = [&](const TCHAR* Of) {
			FGrassKind F = *Out.FindByPredicate([Of](const FGrassKind& X) { return X.Name == Of; });
			F.FarOf = F.Name;
			F.Name += TEXT("_far");
			F.Label += TEXT(" (far off)");
			F.Density /= 5;
			F.DrawFrom = 380; F.DrawTo = 450;
			F.ScaleLo *= 1.3f; F.ScaleHi *= 1.3f;
			F.MinDrawM = 150;
			F.CellM = 64;
			Out.Add(F);
		};
		// the mown cuts, each its own blades at its own height (make_turf.py TURF_CUTS): the greens
		// (4-5 mm), the collars round them (1 cm), the fairways and tees (1.5 cm), and the first cut
		// beside them (3 cm, a band 1.5 m wide). Dense and drawn near only: further off the ground,
		// in the same colours and stripes, carries them on. Each grows on its own surface and a
		// little past it; its material folds away any blade not in its cut, so the lines between the
		// cuts are as crisp as the masks
		auto Mown = [&](const TCHAR* Name, const TCHAR* Label, TArray<FString> Masks, float Density, float From, float To) -> FGrassKind& {
			FGrassKind& G = Add(Name, Label, MoveTemp(Masks), Density, From, To, 1.0f, 0.92f, 1.08f);
			G.bMown = true;
			return G;
		};
		// (2500 a 100 m2: one 20 cm square patch to each square of a 20 cm grid - they tile)
		// (off unless a course's designer turns it on, as the fairways: a green is the ground's smooth
		// turf texture - its 5 mm blades read as dark specks standing up over it)
		Mown(TEXT("green"), TEXT("Greens (5 mm)"), { TEXT("green") }, 2500, 14, 24).bOn = false;
		Mown(TEXT("fringe"), TEXT("Collars (1 cm)"), { TEXT("fringe") }, 2500, 18, 30);
		// (off unless a course's designer turns it on: fairways and tees are the ground's turf texture -
		// a mown fairway reads as a smooth carpet, its separate blades as stubble)
		Mown(TEXT("fairway"), TEXT("Fairways and tees (1.1 cm)"), { TEXT("fairway"), TEXT("tee") }, 2500, 24, 38).bOn = false;
		{
			// (the band that keeps the rough back from the fairway's edge, on the mown turf's ground - build_course.py's
			// ground material, FirstCutM - with its own fine, short blades that don't move in the wind (make_turf.py
			// cut1): depth in the ground's texture. Its material folds away any blade past its band, so none stand
			// on the fairway. Its first 3 mm blades, 340 a patch, stood out as a speckled strip)
			FGrassKind& G = Add(TEXT("cut1"), TEXT("First cut (2-3 cm, fine blades)"), { TEXT("rough") }, 1250, 25, 40, 1.0f, 0.9f, 1.1f);
			G.BandM = 1.5f;
		}
		{
			// (its 30 cm patches drawn half as wide again, as tall: as full as 2400 of them for what 940 cost -
			// the GPU's time tracks how many there are, not how wide. And the ground under it in its colour)
			// (jittered a little under half a spacing: fully, some clumps met and left oval bare holes between them)
			// (tuned against reference golf-sim screenshots, 2026-12-09: a dense, even, shorter mat of fine blades - the
			// patches at their true size and twice as many, two thirds the height. It was 2400, scale 0.85-1.2, spread 1.6:
			// wide blades with gaps between, reading as separate spikes)
			// (2026-12-10, against reference golf-sim screenshots of the rough from the ball: mostly the ground's texture - the golf turf pack's
			// rough grass, OTGCourseGround.cpp - with half as many blades, thin (make_turf.py), over it. At 5000 the
			// blades were a dense carpet of dark spikes over all of the ground)
			// (2026-12-12, the player's own pick, which every new course kept coming in too dark without: about 7 cm,
			// height ±17%, 14° bluer, 157% bright - it was 0.54-0.76 (about 9.5 cm), as it grows, 100%)
			FGrassKind& G = Add(TEXT("rough"), TEXT("Rough grass"), { TEXT("rough") }, 2500, 70, 100, 0.6f, 0.38f, 0.535f);
			G.Hue = 14.f;
			G.Bright = 1.57f;
			G.bEven = true;
			G.Spread = 1.0f;
			G.BladeWidth = 1.f;   // (make_turf.py's blades are thin as made now, 1.5-3 mm)
			G.bUnder = true;
			// (half the far-off rough's 200 per 100 m² (+1.6 ms down hole 1 against none; as made +3.1, twice +6.1):
			// the ground under the rough, in its blades' colour far off too, carries the rest of the look for nothing)
			G.FarMul = 0.5f;
		}
		// (Greensward's mats grow only in the deep rough: the rough is our own blades, whose material
		// folds them away exactly on its outline - Greensward's 50 cm mats, cut down to 12.5 cm pieces
		// at an edge, left a staircase round the tees and bunkers, and read darker or lighter than the
		// mown cuts beside them by the angle they were seen from)
		// (a checkout without Greensward's content - it isn't in git - or the Megascans and KiteDemo plants has nothing to grow
		// in the deep rough: bare ground. There the game's own tall grasses carry it - short meadow grass over all of it,
		// tall wild grass in its patches and a few tussocks, in the dark olive-tan build_course.py TURF_GRASS makes them)
		const bool bNoGs = !FPackageName::DoesPackageExist(TEXT("/Greensward/Mats/SM_GS_Rough_20cm_Dense_Dry10"));
		const bool bGs = !bNoGs && !FParse::Param(FCommandLine::Get(), TEXT("oldgrass"));
		// (Greensward's mats in the deep rough only when asked, -gsdeep, or the designer ticks them: spread
		// sparse, each 50 cm mat stretched to 1.8 m, they lay on the ground as squares with straight
		// sides and a dark line along each base - the game's own grasses in loose drifts in their place)
		const bool bGsDeep = bGs && FParse::Param(FCommandLine::Get(), TEXT("gsdeep"));
		// the rough far off, 80 to 400 m: fewer, wider blades in bigger patches (make_turf.py's
		// rough_far), so the rough keeps a grass texture past where its near blades go - it ended in a
		// bare band at 100 m, and at 220 m the rough round a long hole's green was the ground's flat,
		// paler texture. Off with the other far kinds (OTG.Grass.Far 0)
		{
			FGrassKind& G = Add(TEXT("rough_far"), TEXT("Rough grass (far off)"), { TEXT("rough") }, 200, 330, 400, 1.0f, 1.1f, 1.45f);
			G.MinDrawM = 80;
			G.CellM = 48;
			G.FarOf = TEXT("rough");
			G.bEven = true;
		}
		// tufts through the rough: taller clumps of the same grass in the same colours (build_course.py's
		// rough_clump) - a kept rough is one even green; the Megascans clumps here before came in their
		// own straw and lime. Kept a little inside it, clear of the fairways
		{
			FGrassKind& G = Add(TEXT("rough_clump"), TEXT("Rough tufts"), { TEXT("rough") }, 70, 60, 90, 1.0f, 0.75f, 1.3f);
			G.Margin = 0.3f;
			G.bEven = true;
			G.bOn = false;   // (off: an even mat, no taller tufts through it - the grass designer turns them on)
		}
		// the tall grass, Megascans plants in drifts, kept low and dense as the heathland rough round a
		// links or heath course is - knee high, 30 to 60 cm, not the 1 to 2 m of a hay meadow: fescue
		// (tall grass, its meshes 60-105 cm, at under half size) in its patches, wild and tundra grass
		// in the others, each out to 450 m (their own billboards far off), and our short meadow grass
		// under them as a base. (Wheat grass and rough meadow grass, 1.2-1.7 m with seed heads, are
		// out: too tall however they're scaled.) Their colours: make_game_assets.py's fab_tints
		Add(TEXT("native_short"), TEXT("Short meadow grass"), { TEXT("native") }, bNoGs ? 800 : 520, 110, 160, 1.0f, 0.75f, 1.25f, bNoGs ? 0 : 16, 0.31f, 0.39f, true).bOn = !bGsDeep;
		// the deep rough (Greensward's, as DZ Grasses' showcase has it): its rough mats over all the
		// tall grass's ground, 15 to 30 cm, so the rough meets it in a clear step up in height - the
		// plants above grow through it. Its own greyer green with paler tips, varying across the
		// ground (variety belongs in the deep rough); in place of our short meadow grass
		if (bGs)
		{
			// (50 per 100 m²: its mats each spread over 1.4 m, wider blades scattered at all angles - wilder
			// than the even carpet a mat a tile gave, 400; 16 spread them over 2.5 m, blades 5 times as wide,
			// too big beside everything else. OTGGrass.cpp Place)
			FGrassKind& G = Add(TEXT("deep_rough"), TEXT("Deep rough (Greensward)"), { TEXT("native") }, 50, 65, 90, 1.0f, 0.9f, 1.15f);
			// (out to 90 m: as far as its step up from the rough shows; the ground and the tall plants
			// carry it on - 140 m cost a millisecond on a course with a lot of it)
			G.GsMats = { TEXT("Rough_20cm_Dense_Dry10"), TEXT("Rough_20cm_Medium_Dry00"), TEXT("Rough_30cm_Medium_Dry10"), TEXT("Rough_15cm_Dense_Dry10") };
			G.TileCm = 50;
			G.CellM = 32;
			G.bOn = bGsDeep;
		}
		{
			// (out to 60 m: further off its pale tufts ran together into cream-yellow drifts across the
			// tall grass, looking into the sun most of all; the wild grass carries the drifts on)
			FGrassKind& G = Add(TEXT("fescue"), TEXT("Fescue (Megascans)"), { TEXT("native") }, 560, 40, 60, 1.0f, 0.42f, 0.6f, 22, 0.33f, 0.40f, false);
			G.Fab = { TEXT("Tall_Grass_rbEkI"), TEXT("Tall_Grass_rbEkP"), TEXT("Tall_Grass_rbEla") };
			G.Margin = 0.5f;
			G.CellM = 48;
		}
		{
			FGrassKind& G = Add(TEXT("meadow"), TEXT("Wild and tundra grass (Megascans)"), { TEXT("native") }, 480, 250, 400, 1.0f, 0.5f, 0.72f, 22, 0.33f, 0.40f, true);
			G.Fab = { TEXT("Wild_Grass_vczndjqja"), TEXT("Tundra_Grass_wk2oaeyqx"), TEXT("Grass_smdrailr"), TEXT("Grass_slBm1") };
			G.Margin = 0.6f;
			G.CellM = 48;
		}
		Far(TEXT("native_short"));
		// (the wildflowers only near: out to 70-100 m their patches read from afar as yellow and white
		// blotches across the tall grass). KiteDemo's modelled flowers - buttercups, yarrow, field
		// scabious (OTGKiteDemo.h); our own made ones were a flat card for each head, a scatter of yellow
		// diamonds over the deep rough. Same names, so a course's saved grass still finds them
		{
			FGrassKind& G = Add(TEXT("flowers_yellow"), TEXT("Yellow wildflowers (buttercups)"), { TEXT("native") }, 50, 30, 45, 1.0f, 0.8f, 1.2f, 10, 0.42f, 0.48f, false);
			G.Fab = { TEXT("kite_buttercup") };
		}
		{
			FGrassKind& G = Add(TEXT("flowers_white"), TEXT("White wildflowers (yarrow)"), { TEXT("native") }, 60, 30, 45, 1.0f, 0.8f, 1.2f, 9, 0.42f, 0.48f, false);
			G.Fab = { TEXT("kite_yarrow") };
		}
		{
			FGrassKind& G = Add(TEXT("flowers_purple"), TEXT("Purple wildflowers (field scabious)"), { TEXT("native") }, 50, 30, 45, 1.0f, 0.8f, 1.2f, 9, 0.42f, 0.48f, false);
			G.Fab = { TEXT("kite_scabious") };
		}
		// heather in its own patches through the tall grass, thinning out at their edges (KiteDemo's: knee
		// high, its own colour; none where the pack isn't in the game). Off unless the grass designer
		// turns it on: its pink and purple drifts under the trees looked out of place on most courses
		{
			FGrassKind& G = Add(TEXT("heather"), TEXT("Heather"), { TEXT("native") }, 180, 105, 150, 1.0f, 0.8f, 1.25f, 18, 0.34f, 0.46f, false);
			G.Fab = { TEXT("kite_heather") };
			G.Margin = 0.6f;
			G.bOn = false;
		}
		// The golf turf pack's tufts (Content/GolfTurf/Grass, where it's in the game): each cut's own short blades
		// near the camera, as the pack has them - its density, sizes and distances (its LGT_GT_* grass types) -
		// over its own ground textures (build_course.py GOLF_TURF), which carry them on further off. Small
		// cells: they're drawn only a few metres out. The first cut's in the band beside the fairways, the
		// lip's round the bunkers. All off by default (see below)
		if (FPackageName::DoesPackageExist(TEXT("/Game/GolfTurf/Grass/SM_GT_Tuft_Fairway")))
		{
			auto Gt = [&](const TCHAR* Name, const TCHAR* Label, const TCHAR* Tuft, TArray<FString> Masks, float Density, float From, float To, float SLo, float SHi, float Cell) -> FGrassKind& {
				FGrassKind& G = Add(Name, Label, MoveTemp(Masks), Density, From, To, 1.0f, SLo, SHi);
				G.Fab = { FString(TEXT("gt_")) + Tuft };
				// (all off for now, unless a course's designer turns one on: their blades read too thick
				// beside ours - the game's own blades grow as before)
				G.bOn = false;
				G.CellM = Cell;
				return G;
			};
			// (the greens', fairways' and tee boxes' off unless a course's designer turns them on: the ground's own
			// texture is all those need, and their blades cost frame rate for nothing seen)
			auto Off = [](FGrassKind& G) { G.bOnOwn = true; G.bOn = false; };
			Off(Gt(TEXT("gt_green"), TEXT("Greens, golf turf tufts (6 mm)"), TEXT("Green"), { TEXT("green") }, 1000, 2, 3.5f, 0.95f, 1.05f, 4));
			Gt(TEXT("gt_fringe"), TEXT("Collars, golf turf tufts (1.5 cm)"), TEXT("Fringe"), { TEXT("fringe") }, 1000, 2.5f, 4.5f, 0.9f, 1.1f, 4).bOnOwn = true;
			Off(Gt(TEXT("gt_fairway"), TEXT("Fairways, golf turf tufts (1.6 cm)"), TEXT("Fairway"), { TEXT("fairway") }, 1000, 3, 5, 0.9f, 1.1f, 4));
			Off(Gt(TEXT("gt_tee"), TEXT("Tee boxes, golf turf tufts (1.3 cm)"), TEXT("Tee"), { TEXT("tee") }, 1000, 2.5f, 4.5f, 0.9f, 1.1f, 4));
			Gt(TEXT("gt_semirough"), TEXT("First cut, golf turf tufts (4 cm)"), TEXT("SemiRough"), { TEXT("rough") }, 900, 8, 15, 0.85f, 1.15f, 8).BandM = 1.5f;
			{
				FGrassKind& G = Gt(TEXT("gt_rough"), TEXT("Rough, golf turf tufts (8 cm)"), TEXT("Rough"), { TEXT("rough") }, 1000, 13, 23, 0.85f, 1.2f, 8);
				G.bEven = true;
				G.bOn = false;
			}
			Gt(TEXT("gt_bunker_lip"), TEXT("Bunker lips, golf turf tufts (12 cm)"), TEXT("BunkerLip"), { TEXT("rough"), TEXT("fairway"), TEXT("fringe"), TEXT("tee") }, 1000, 30, 45, 0.9f, 1.4f, 16).RimM = 1.0f;
		}
		// the game's other tall grasses (TURF_GRASS: made, not grown unless the designer picks them)
		// (both a dry tan-brown: in the deep rough's own colour - on a course drawn from an aerial photo its grey olive,
		// OTG.Photo.Native - they read grey-white in the sun from the tee, 2026-12-11 at Majestic Springs 1st; 25° golder
		// read orange and fake there, 6° bluer at the same strength and brightness a natural straw, set by eye in the designer)
		auto Tan = [](FGrassKind& G) -> FGrassKind& { G.Hue = 6; G.Sat = 1.6f; G.Bright = 0.7f; return G; };
		Tan(Add(TEXT("native"), TEXT("Tall wild grass"), { TEXT("native") }, bNoGs ? 600 : 320, 140, 200, 1.0f, 0.7f, 1.3f, 16, 0.31f, 0.39f, false)).bOn = !bGsDeep;
		Far(TEXT("native"));
		Add(TEXT("fescue_gold"), TEXT("Golden fescue, gone over"), { TEXT("native") }, 280, 140, 200, 1.0f, 0.6f, 1.4f, 22, 0.34f, 0.39f, false).bOn = false;
		Far(TEXT("fescue_gold"));
		Tan(Add(TEXT("tussock"), TEXT("Tussocks"), { TEXT("native") }, 90, 110, 160, 1.0f, 0.6f, 1.5f)).bOn = !bGsDeep;
		Far(TEXT("tussock"));
		return Out;
	}();
	return K;
}

otg::FGrassKind otg::FGrass::PlantKind(const FString& Folder)
{
	FGrassKind G;
	G.Name = TEXT("fab_") + Folder;
	if (otg::mods::IsThing(Folder))
	{
		// (a mod's: as many as cover a patch of ground, by how wide its clumps are; seen as far as they're tall)
		G.Name = G.Name.Replace(TEXT("@"), TEXT("_"));   // (a biome's kinds end in @<biome>)
		G.Label = otg::mods::ThingName(Folder);
		float High = 0, Wide = 0;
		const TArray<const otg::mods::FThing*> L = otg::mods::GrassOf(Folder);
		for (const otg::mods::FThing* T : L) { High += T->Height / L.Num(); Wide += FMath::Max(T->Width, T->Depth) / L.Num(); }
		if (L.Num()) G.Label += TEXT(" (mod)");
		G.ModM = High;
		G.Masks = { TEXT("native") };
		const float W = FMath::Clamp(Wide > 0 ? Wide : .5f, .1f, 3.f);
		G.Density = FMath::RoundToFloat(FMath::Clamp(120.f / (W * W), 30.f, 600.f));
		G.DrawTo = FMath::RoundToFloat(FMath::Clamp((High > 0 ? High : .5f) * 200.f, 60.f, 200.f)); G.DrawFrom = G.DrawTo * .7f;
		G.ScaleLo = .8f; G.ScaleHi = 1.2f;
		G.PatchM = 22; G.PatchLo = 0.33f; G.PatchHi = 0.40f;
		G.Margin = FMath::Clamp(W / 2, .1f, 1.5f);
		G.CellM = 16;
		G.Fab = { Folder };
		G.bAdded = true;
		return G;
	}
	if (const otgkite::FPlant* P = otgkite::Plant(Folder))
	{
		// (a KiteDemo or Greenleaf plant: its own numbers - they're real sizes, and some are thousands of triangles)
		G.Label = FString::Printf(TEXT("%s (%s)"), P->Label, P->Pack);
		G.Masks = { P->Mask };
		G.Density = P->Density; G.DrawTo = P->DrawTo; G.DrawFrom = P->DrawTo * 0.7f;
		G.ScaleLo = P->ScaleLo; G.ScaleHi = P->ScaleHi;
		G.PatchM = P->PatchM; G.PatchLo = P->PatchLo; G.PatchHi = P->PatchHi;
		G.Margin = P->Margin;
		G.CellM = P->CellM;
		G.Fab = { Folder };
		G.bAdded = true;
		return G;
	}
	// (Wild_Grass_vlkhcbxia: "Wild grass")
	FString L = Folder;
	int32 Us;
	if (L.FindLastChar(TEXT('_'), Us) && L.Len() - Us > 6) L = L.Left(Us);
	L = L.Replace(TEXT("_"), TEXT(" ")).ToLower();
	if (L.Len()) L[0] = FChar::ToUpper(L[0]);
	G.Label = L + TEXT(" (Megascans)");
	G.Masks = { TEXT("native") };
	G.Density = 200; G.DrawFrom = 250; G.DrawTo = 400;
	G.ScaleLo = 0.45f; G.ScaleHi = 0.65f;
	G.PatchM = 22; G.PatchLo = 0.33f; G.PatchHi = 0.40f;
	G.Margin = 0.6f;
	G.CellM = 48;
	G.Fab = { Folder };
	G.bAdded = true;
	return G;
}

void otg::FGrass::Derive(TArray<FGrassKind>& Kinds)
{
	const TArray<FGrassKind>& Def = DefaultKinds();
	auto DefOf = [&](const FString& N) { return Def.FindByPredicate([&](const FGrassKind& X) { return X.Name == N; }); };
	for (FGrassKind& F : Kinds)
	{
		if (F.FarOf.IsEmpty()) continue;
		const FGrassKind* P = Kinds.FindByPredicate([&](const FGrassKind& X) { return X.Name == F.FarOf; });
		const FGrassKind* DF = DefOf(F.Name);
		const FGrassKind* DP = DefOf(F.FarOf);
		if (!P || !DF || !DP) continue;
		// (as many, as tall, as its near kind is against the game's own, and starting where it ends)
		F.bOn = P->bOn;
		F.Masks = P->Masks;
		F.Density = DF->Density * P->Density / FMath::Max(1.f, DP->Density);
		if (F.FarOf == TEXT("rough"))
		{
			F.Density = DF->Density * P->FarMul;
			// (and none at all when the near rough's set to none: until 2026-12-11 its far blades went on growing from
			// 80 m out, "How many: none" leaving scattered blades down the hole)
			F.bOn = P->bOn && P->FarMul > 0 && P->Density > 0;
		}
		const float S = (P->ScaleLo + P->ScaleHi) / FMath::Max(0.01f, DP->ScaleLo + DP->ScaleHi);
		F.ScaleLo = DF->ScaleLo * S; F.ScaleHi = DF->ScaleHi * S;
		F.MinDrawM = DF->MinDrawM * P->DrawTo / FMath::Max(1.f, DP->DrawTo);
		F.DrawTo = FMath::Max(DF->DrawTo, F.MinDrawM + 60);
		F.DrawFrom = F.DrawTo - (DF->DrawTo - DF->DrawFrom);
		F.PatchM = P->PatchM; F.PatchLo = P->PatchLo; F.PatchHi = P->PatchHi; F.bInvert = P->bInvert;
		F.Hue = P->Hue; F.Sat = P->Sat; F.Bright = P->Bright;
	}
}

void otg::FGrassKind::ClampColour()
{
	Hue = FMath::IsFinite(Hue) ? FMath::Clamp(Hue, -HueMax, HueMax) : 0.f;
	Sat = FMath::IsFinite(Sat) ? FMath::Clamp(Sat, SatLo, SatHi) : 1.f;
	Bright = FMath::IsFinite(Bright) ? FMath::Clamp(Bright, BrightLo, BrightHi) : 1.f;
}

FLinearColor otg::FGrassKind::TintFor(const FLinearColor& Ref) const
{
	if (IsOwnColour()) return FLinearColor::White;
	// (the reference colour turned in HSV, then what each channel must be multiplied by to get there:
	// kept within reason, so a channel near nothing isn't blown up)
	FLinearColor H = Ref.LinearRGBToHSV();
	H.R = FMath::Fmod(H.R + Hue + 360.f, 360.f);
	H.G = FMath::Clamp(H.G * Sat, 0.f, 1.f);
	H.B *= Bright;
	const FLinearColor To = H.HSVToLinearRGB();
	auto Ch = [](float T, float R) { return FMath::Clamp(T / FMath::Max(R, 0.002f), 0.15f, 4.f); };
	return FLinearColor(Ch(To.R, Ref.R), Ch(To.G, Ref.G), Ch(To.B, Ref.B), 1.f);
}

void otg::FGrass::SetColours(const TArray<FGrassKind>& Kinds)
{
	for (FGrassKind& K : KindList)
		if (const FGrassKind* N = Kinds.FindByPredicate([&](const FGrassKind& X) { return X.Name == K.Name; }))
		{
			K.Hue = N->Hue; K.Sat = N->Sat; K.Bright = N->Bright;
			K.BladeWidth = N->BladeWidth;   // (drawn by the material: nothing grown again)
		}
}

namespace
{
	TSharedRef<FJsonObject> KindJson(const otg::FGrassKind& K)
	{
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("name"), K.Name);
		O->SetBoolField(TEXT("on"), K.bOn);
		O->SetStringField(TEXT("surface"), K.Masks.Num() ? K.Masks[0] : FString(TEXT("native")));
		O->SetNumberField(TEXT("density"), K.Density);
		O->SetNumberField(TEXT("scaleLo"), K.ScaleLo);
		O->SetNumberField(TEXT("scaleHi"), K.ScaleHi);
		O->SetNumberField(TEXT("drawTo"), K.DrawTo);
		O->SetNumberField(TEXT("patchM"), K.PatchM);
		O->SetNumberField(TEXT("patchLo"), K.PatchLo);
		O->SetNumberField(TEXT("patchHi"), K.PatchHi);
		O->SetBoolField(TEXT("invert"), K.bInvert);
		O->SetNumberField(TEXT("margin"), K.Margin);
		if (K.CanSpread()) O->SetNumberField(TEXT("spread"), K.Spread);
		if (K.Name == TEXT("rough")) { O->SetBoolField(TEXT("groundUnder"), K.bUnder); O->SetNumberField(TEXT("far"), K.FarMul); O->SetNumberField(TEXT("bladeWidth"), K.BladeWidth); }
		if (!K.IsOwnColour())
		{
			O->SetNumberField(TEXT("hue"), K.Hue);
			O->SetNumberField(TEXT("saturation"), K.Sat);
			O->SetNumberField(TEXT("brightness"), K.Bright);
		}
		if (K.bAdded)
		{
			TArray<TSharedPtr<FJsonValue>> F;
			for (const FString& P : K.Fab) F.Add(MakeShared<FJsonValueString>(P));
			O->SetArrayField(TEXT("fab"), F);
			O->SetStringField(TEXT("label"), K.Label);
			if (K.IsMod()) O->SetNumberField(TEXT("modHeight"), K.ModM);
		}
		return O;
	}

	// (a biome's kind under its own name: "fescue@2" saved as "fescue")
	otg::FGrassKind BaseKind(const otg::FGrassKind& K)
	{
		otg::FGrassKind B = K;
		B.Name = K.BaseName();
		if (!B.FarOf.IsEmpty()) { int32 At; if (B.FarOf.FindChar(TEXT('@'), At)) B.FarOf = B.FarOf.Left(At); }
		B.Biome = -1;
		return B;
	}
}

TSharedRef<FJsonObject> otg::FGrass::KindToJson(const FGrassKind& K)
{
	return KindJson(BaseKind(K));
}

TArray<otg::FGrassKind> otg::FGrass::LoadKinds(const FString& Dir)
{
	TArray<FGrassKind> Out = DefaultKinds();
	FString Text;
	TSharedPtr<FJsonObject> J;
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (!FFileHelper::LoadFileToString(Text, *FPaths::Combine(Dir, TEXT("grass.json"))) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), J)
		|| !J.IsValid() || !J->TryGetArrayField(TEXT("kinds"), List))
		return Out;
	// (version 1 saved every kind's on/off, chosen or not, when heather grew by default: there it stays
	// off - it grows only where the designer has turned it on since)
	double Version = 1;
	J->TryGetNumberField(TEXT("version"), Version);
	for (const TSharedPtr<FJsonValue>& V : *List) ApplyKindJson(Out, V.IsValid() ? V->AsObject() : nullptr, Version);
	Derive(Out);
	return Out;
}

bool otg::FGrass::ApplyKindJson(TArray<FGrassKind>& Out, const TSharedPtr<FJsonObject>& O, double Version)
{
	{
		FString Name;
		if (!O.IsValid() || !O->TryGetStringField(TEXT("name"), Name)) return false;
		FGrassKind* K = Out.FindByPredicate([&](const FGrassKind& X) { return X.Name == Name; });
		if (!K)
		{
			// (a Megascans plant added in the designer)
			const TArray<TSharedPtr<FJsonValue>>* Fab = nullptr;
			if (!Name.StartsWith(TEXT("fab_")) || !O->TryGetArrayField(TEXT("fab"), Fab) || !Fab->Num()) return false;
			FGrassKind A = PlantKind((*Fab)[0]->AsString());
			A.Name = Name;
			// (a mod's by its name as it is now, or as missing. One not grown and not here isn't worth listing)
			if (!A.IsMod()) O->TryGetStringField(TEXT("label"), A.Label);
			else if (!otg::mods::GrassOf(A.Fab[0]).Num())
			{
				bool bGrown = true;
				if (O->TryGetBoolField(TEXT("on"), bGrown) && !bGrown) return false;
				double Tall = 0;
				A.ModM = O->TryGetNumberField(TEXT("modHeight"), Tall) && FMath::IsFinite(Tall) ? FMath::Clamp(float(Tall), .03f, 4.f) : .5f;
			}
			K = &Out.Add_GetRef(A);
		}
		if (!K->FarOf.IsEmpty()) return true;   // (follows its near kind)
		// (and up to version 2 Greensward's mats grew in the deep rough by default, the game's own tall
		// grasses off - saved as they were, chosen or not: there the deep rough takes today's, the
		// game's own grasses, the mats off)
		const bool bOldDeep = Version < 3 && (Name == TEXT("deep_rough") || Name == TEXT("native") || Name == TEXT("tussock"));
		if ((Version >= 2 || Name != TEXT("heather")) && !bOldDeep) O->TryGetBoolField(TEXT("on"), K->bOn);
		FString Surface;
		// (the rough stays one even colour: only kinds in its colours grow on it)
		if (O->TryGetStringField(TEXT("surface"), Surface) && (Surface == TEXT("native") || (Surface == TEXT("rough") && K->bEven))) K->Masks = { Surface };
		auto Num = [&](const TCHAR* F, float& Val, float Lo, float Hi) { double D; if (O->TryGetNumberField(F, D) && FMath::IsFinite(D)) Val = FMath::Clamp(float(D), Lo, Hi); };
		const float From = K->DrawTo > 0 ? K->DrawFrom / K->DrawTo : 0.7f;
		// (a tiled Greensward kind covers its ground: how many there are is the tile's, not saved - an
		// older grass.json's 2400 for the rough meant our 30 cm patches)
		if (!K->IsGreensward()) Num(TEXT("density"), K->Density, 1, 20000);
		// (the first cut's 2500, saved when it had no blades, is its old default: its fine blades, spaced out, are 1250)
		if (Name == TEXT("cut1") && FMath::IsNearlyEqual(K->Density, 2500.f)) K->Density = 1250;
		Num(TEXT("scaleLo"), K->ScaleLo, 0.05f, 5);
		Num(TEXT("scaleHi"), K->ScaleHi, 0.05f, 5);
		// (a distance saved as an old default - saved with the rest, not chosen - becomes the new one:
		// the fescue's 450 m drew it as cream-yellow drifts far off)
		const float DefTo = K->DrawTo;
		Num(TEXT("drawTo"), K->DrawTo, 10, 800);
		if (Name == TEXT("fescue") && FMath::IsNearlyEqual(K->DrawTo, 450.f)) K->DrawTo = DefTo;
		if (Name.StartsWith(TEXT("flowers_")) && FMath::IsNearlyEqual(K->DrawTo, 100.f)) K->DrawTo = DefTo;   // (blotches far off)
		if (Name == TEXT("cut1") && FMath::IsNearlyEqual(K->DrawTo, 60.f)) K->DrawTo = DefTo;   // (its blades fade out by 40 m: the material's)
		K->DrawFrom = K->DrawTo * From;
		Num(TEXT("patchM"), K->PatchM, 0, 200);
		Num(TEXT("patchLo"), K->PatchLo, 0, 1);
		Num(TEXT("patchHi"), K->PatchHi, 0, 1);
		Num(TEXT("margin"), K->Margin, 0, 5);
		if (K->CanSpread()) Num(TEXT("spread"), K->Spread, 0.5f, 3);
		if (Name == TEXT("rough")) { O->TryGetBoolField(TEXT("groundUnder"), K->bUnder); Num(TEXT("far"), K->FarMul, 0, 4); Num(TEXT("bladeWidth"), K->BladeWidth, 0.3f, 3); }
		O->TryGetBoolField(TEXT("invert"), K->bInvert);
		Num(TEXT("hue"), K->Hue, -FGrassKind::HueMax, FGrassKind::HueMax);
		Num(TEXT("saturation"), K->Sat, FGrassKind::SatLo, FGrassKind::SatHi);
		Num(TEXT("brightness"), K->Bright, FGrassKind::BrightLo, FGrassKind::BrightHi);
		// (the rough saved at its old defaults - 0.54-0.76 tall, as it grows - saved with the rest, not chosen:
		// its new ones, about 7 cm, 14° bluer, 157% bright; it came in too dark otherwise)
		if (Name == TEXT("rough"))
		{
			if (FMath::IsNearlyEqual(K->ScaleLo, 0.54f, 0.001f) && FMath::IsNearlyEqual(K->ScaleHi, 0.76f, 0.001f)) { K->ScaleLo = 0.38f; K->ScaleHi = 0.535f; }
			if (K->Hue == 0.f && K->Sat == 1.f && K->Bright == 1.f) { K->Hue = 14.f; K->Bright = 1.57f; }
		}
		if (K->ScaleHi < K->ScaleLo) Swap(K->ScaleLo, K->ScaleHi);
		if (K->PatchM > 0 && K->PatchHi < K->PatchLo + 0.01f) K->PatchHi = K->PatchLo + 0.01f;
	}
	return true;
}

bool otg::FGrass::SaveKinds(const FString& Dir, const TArray<FGrassKind>& Kinds)
{
	const TSharedRef<FJsonObject> J = MakeShared<FJsonObject>();
	J->SetNumberField(TEXT("version"), 3);
	TArray<TSharedPtr<FJsonValue>> List;
	for (const FGrassKind& K : Kinds) if (K.FarOf.IsEmpty() && K.Biome <= 0) List.Add(MakeShared<FJsonValueObject>(KindJson(BaseKind(K))));
	J->SetArrayField(TEXT("kinds"), List);
	FString Text;
	FJsonSerializer::Serialize(J, TJsonWriterFactory<>::Create(&Text));
	return FFileHelper::SaveStringToFile(Text, *FPaths::Combine(Dir, TEXT("grass.json")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}
