// Produce the overview from the same data the ball plays on, also for offline courses and packs.
#include "UI/Menus/SOTGMainMenu.h"
#include "UI/Menus/OTGMenuTheme.h"
#include "Course/OTGCourseData.h"
#include "Course/OTGTextures.h"
#include "Physics/OTGBallPhysics.h"
#include "Engine/Texture2D.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SOverlay.h"

namespace otg::menu
{
	UTexture2D* DrawLayout(const UOTGCourseData& Course)
	{
		using otg::Surface;
		if (Course.SurfaceRes <= 0 || Course.Surfaces.IsEmpty() ||
			int64(Course.SurfaceW) * Course.SurfaceH != Course.Surfaces.Num()) return nullptr;

		// Fit the playable holes rather than the often much larger square aerial export.
		FBox2D Bounds(ForceInit);
		for (const FOTGHole& H : Course.Holes)
		{
			Bounds += FVector2D(H.GreenCenter.X, H.GreenCenter.Z);
			for (const auto& Tee : H.Tees) Bounds += FVector2D(Tee.Value.X, Tee.Value.Z);
			for (const FVector& P : H.Aims) Bounds += FVector2D(P.X, P.Z);
		}
		if (!Bounds.bIsValid || Bounds.GetSize().Size() < 1) return nullptr;
		const FVector2D Center = Bounds.GetCenter();
		const bool Rotate = Bounds.GetSize().Y > Bounds.GetSize().X;
		const double W = Rotate ? Bounds.GetSize().Y : Bounds.GetSize().X;
		const double Ht = Rotate ? Bounds.GetSize().X : Bounds.GetSize().Y;
		constexpr int32 Width = 1024, Height = 768;
		const double Scale = FMath::Min(Width / (W + 120), Height / (Ht + 120));
		otg::FPicture Pic;
		Pic.W = Width; Pic.H = Height; Pic.Channels = 4;
		Pic.Pixels.SetNumUninitialized(Width * Height * 4);
		auto Pixel = [&](int32 X, int32 Y, FColor Color) {
			if (X < 0 || Y < 0 || X >= Width || Y >= Height) return;
			const int32 At = (Y * Width + X) * 4;
			Pic.Pixels[At] = Color.B; Pic.Pixels[At+1] = Color.G;
			Pic.Pixels[At+2] = Color.R;
			const int32 Edge = FMath::Min(FMath::Min(X,Width-1-X),FMath::Min(Y,Height-1-Y));
			Pic.Pixels[At+3] = uint8(255 * FMath::SmoothStep(0.f,50.f,float(Edge)));
		};
		for (int32 Y = 0; Y < Height; ++Y)
		{
			for (int32 X = 0; X < Width; ++X)
			{
				const double U = (X - Width/2) / Scale, V = (Y - Height/2) / Scale;
				const double East = Center.X + (Rotate ? V : U), North = Center.Y + (Rotate ? U : -V);
				FColor C;
				switch (Surface(Course.SurfaceCodeAt(East, North)))
				{
				case Surface::Green: C = FColor(206,242,121); break;
				case Surface::Tee: C = FColor(158,207,133); break;
				case Surface::Fringe: C = FColor(119,172,90); break;
				case Surface::Fairway: C = ((X+Y)/13)%2 ? FColor(146,191,113) : FColor(161,202,128); break;
				case Surface::Sand: C = FColor(250,225,170); break;
				case Surface::Water: C = FColor(61,145,161); break;
				case Surface::Path: C = FColor(107,133,106); break;
				default:
				{
					const double Z = Course.GroundAt(East, North);
					const bool Line = Z != 0 && FMath::Abs(FMath::Fmod(Z, 3.0)) < .10;
					C = Line ? FColor(59,104,75) : FColor(33,75,58);
					break;
				}
				}
				Pixel(X,Y,C);
			}
		}
		auto Project = [&](double X, double Z) {
			X -= Center.X; Z -= Center.Y;
			return FIntPoint(Width/2 + FMath::RoundToInt32(Scale*(Rotate ? Z : X)),
				Height/2 + FMath::RoundToInt32(Scale*(Rotate ? X : -Z)));
		};
		auto Dot = [&](FIntPoint P, int32 Radius, FColor C) {
			for (int32 Y = -Radius; Y <= Radius; ++Y)
				for (int32 X = -Radius; X <= Radius; ++X)
					if (X*X + Y*Y <= Radius*Radius) Pixel(P.X+X, P.Y+Y, C);
		};
		for (const FOTGTreeShape& Tree : Course.Trees)
		{
			const FIntPoint P = Project(Tree.X, Tree.Z);
			Dot(P, FMath::Clamp(FMath::RoundToInt32(Tree.C * Scale), 2, 7),
				(P.X & 1) ? FColor(21,54,43) : FColor(24,64,50));
		}
		if (Course.Holes[0].Tees.Num())
		{
			const FVector Tee = Course.Holes[0].Tees.CreateConstIterator().Value();
			const FIntPoint P = Project(Tee.X,Tee.Z);
			Dot(P, 10, FColor(9,23,19)); Dot(P, 6, FColor(210,250,114));
			for (int Y = 0; Y < 48; ++Y)
			{
				for (int X = -1; X <= 1; ++X) Pixel(P.X+X, P.Y-Y, FColor::White);
				for (int X = 2; X < 32 - 3*FMath::Abs(38-Y); ++X) Pixel(P.X+X,P.Y-Y,FColor(210,250,114));
			}
		}
		return otg::MakeTexture(Pic, otg::ETexKind::Photo, GetTransientPackage());
	}
}

const FSlateBrush* SOTGMainMenu::CoursePicture(const FOTGCourseInfo& Info, UOTGCourseData* Course)
{
	CoverCredit.Reset();
	if (bCourseMap && Course)
	{
		if (MappedCourse.Get() != Course)
		{
			MapTexture.Reset(otg::menu::DrawLayout(*Course));
			MappedCourse = Course;
			MapBrush.SetResourceObject(MapTexture.Get());
			MapBrush.ImageSize = FVector2D(1024,768);
		}
		if (MapTexture.IsValid()) return &MapBrush;
	}
	// A personal cover, bundled artwork, a flyover frame or the existing photo provider.
	// A logo is useful for the list, never as the full-screen background.
	TArray<FString> Candidates = otg::menu::Covers(Info.Id, Info.ExportDir);
	const FCard* Card = CardOf(Info.Id);
	if (Card && !Card->bLogo) Candidates.Add(Card->File);
	for (const FString& File : Candidates)
	{
		if (!FPaths::FileExists(File)) continue;
		if (CoverPath != File || !CoverTexture.IsValid())
		{
			UTexture2D* Tex = otg::LoadTexture(File, otg::ETexKind::Photo, 2048, GetTransientPackage());
			if (!Tex) continue;
			CoverTexture.Reset(Tex);
			CoverPath = File;
			CoverBrush.SetResourceObject(Tex);
			CoverBrush.ImageSize = FVector2D(Tex->GetSizeX(), Tex->GetSizeY());
		}
		if (Card && File == Card->File) CoverCredit = Card->Credit;
		return &CoverBrush;
	}
	return PhotoOf(Info.Id, EPhoto::Backdrop);
}

TSharedRef<SWidget> SOTGMainMenu::Scene(const FSlateBrush* Picture, bool bMap)
{
	using namespace otg::menu;
	auto Layers = SNew(SOverlay);
	if (Picture)
	{
		const auto Photo = SNew(SScaleBox).Stretch(bMap ? EStretch::ScaleToFit : EStretch::ScaleToFill)
			.Clipping(EWidgetClipping::ClipToBounds)[SNew(SImage).Image(Picture)];
		if (bMap)
			Layers->AddSlot()[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(.44f)[SNullWidget::NullWidget]
				+ SHorizontalBox::Slot().FillWidth(.56f).Padding(0,90,36,240)[Photo]];
		else Layers->AddSlot()[Photo];
		// Two gradients keep the navigation, title and course strip readable on snow or dark turf.
		const FString Key(TEXT("#menuWash"));
		if (!Photos.Contains(Key))
		{
			otg::FPicture Px;
			Px.W = 128; Px.H = 72; Px.Channels = 4;
			for (int32 Y = 0; Y < Px.H; ++Y)
				for (int32 X = 0; X < Px.W; ++X)
				{
					const float U = X/127.f, V = Y/71.f;
					const float Side = .9f * (1.f-FMath::SmoothStep(.04f,.64f,U));
					const float Top = .88f * (1.f-FMath::SmoothStep(0.f,.25f,V));
					const float Bottom = FMath::SmoothStep(.47f,.96f,V);
					Px.Pixels.Append({14,19,5,uint8(255*(1-(1-Side)*(1-Top)*(1-Bottom)))});
				}
			UTexture2D* Tex = otg::MakeTexture(Px, otg::ETexKind::Photo, GetTransientPackage());
			FolderPhotos.Add(Key,TStrongObjectPtr<UTexture2D>(Tex));
			Photos.Add(Key,MakeShared<FSlateBrush>())->SetResourceObject(Tex);
		}
		Layers->AddSlot()[SNew(SImage).Image(Photos[Key].Get())];
	}
	return otg::ui::Box(Layers, FMargin(0), Forest);
}
