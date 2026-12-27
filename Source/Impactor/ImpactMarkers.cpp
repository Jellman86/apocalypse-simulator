#include "ImpactMarkers.h"

#include "ImpactFluid.h"
#include "ImpactMap.h"
#include "ImpactMode.h"
#include "ImpactScene.h"
#include "ImpactText.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "SceneView.h"
#include "Widgets/SViewport.h"

using namespace ImpactText;

static constexpr double R = impact::kEarthRadiusM;
static const FVector Centre(0, 0, -R);

// One frame's drawing, with the way from places to points on the screen.
struct SPlaceMarkers::FCanvas
{
	const AImpactScene& Scene;
	const AImpactController& Player;
	const AImpactPawn& Rig;
	const FGeometry& Geometry;
	FSlateWindowElementList& Out;
	mutable int32 Layer;
	const SPlaceMarkers& Widget;
	FVector2D Size, Scale; // of the widget, and of one pixel in it
	FMatrix ToScreen;
	FIntRect View;
	FVector Eye; // from Earth's centre
	mutable TArray<FBox2D> Taken; // by labels

	FVector2D Local(const FVector2D& Pixel) const { return Pixel * Scale; }
	bool Project(const FVector& FromCentre, FVector2D& At) const
	{
		FVector2D Pixel;
		if (!FSceneView::ProjectWorldToScreen((Centre + FromCentre) * 100, View, ToScreen, Pixel))
			return false;
		At = Local(Pixel);
		return true;
	}
	bool OnGround(const FVector& Direction, FVector2D& At) const { return FVector::DotProduct(Eye, Direction) > R && Project(Direction * R, At); }

	void Line(const TArray<FVector2D>& Points, const FLinearColor& Colour) const
	{
		// A dark edge keeps the lines visible over desert, cloud and ice.
		FSlateDrawElement::MakeLines(Out, Layer, Geometry.ToPaintGeometry(), Points, ESlateDrawEffect::None, FLinearColor(0, 0, 0, 0.6f), true, 4);
		FSlateDrawElement::MakeLines(Out, Layer + 1, Geometry.ToPaintGeometry(), Points, ESlateDrawEffect::None, Colour, true, 2);
	}
	void Ring(const FVector2D& At, double Radius, const FLinearColor& Colour) const
	{
		TArray<FVector2D> Points;
		for (int32 i = 0; i <= 32; ++i)
			Points.Add(At + FVector2D(Radius, 0).GetRotated(i * 360.0 / 32));
		Line(Points, Colour);
		Taken.Add(FBox2D(At - Radius - 2, At + Radius + 2));
	}
	// Measured at the size it is drawn, because small text does not scale evenly.
	FVector2D Measure(const FString& Text, const FSlateFontInfo& Font) const
	{
		return FVector2D(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, Font, Geometry.Scale)) / Geometry.Scale;
	}
	void Label(const FVector2D& At, const FString& Text, bool bBelow) const
	{
		const FVector2D Box = Measure(Text, Font(10, true)) + FVector2D(14, 8);
		FVector2D Corner = At + (bBelow ? FVector2D(-Box.X / 2, 16) : FVector2D(22, -Box.Y / 2));
		if (Corner.X + Box.X > Size.X)
			Corner.X = At.X - 22 - Box.X;
		Corner.Y = FMath::Clamp(Corner.Y, 0.0, Size.Y - Box.Y);
		// Under the labels and rings already there.
		for (bool bFree = false; !bFree;)
		{
			bFree = true;
			for (const FBox2D& Other : Taken)
				if (Corner.X < Other.Max.X && Corner.X + Box.X > Other.Min.X && Corner.Y < Other.Max.Y && Corner.Y + Box.Y > Other.Min.Y)
					Corner.Y = Other.Max.Y + 3, bFree = false;
		}
		Taken.Add(FBox2D(Corner, Corner + Box));
		FSlateDrawElement::MakeBox(Out, Layer + 2, Geometry.ToPaintGeometry(Box, FSlateLayoutTransform(Corner)), &Widget.LabelBrush, ESlateDrawEffect::None, Widget.LabelBrush.GetTint(FWidgetStyle()));
		FSlateDrawElement::MakeText(Out, Layer + 3, Geometry.ToPaintGeometry(Box, FSlateLayoutTransform(Corner + FVector2D(7, 4))), Text, Font(10, true), ESlateDrawEffect::None, Ink);
	}
};

void SPlaceMarkers::Construct(const FArguments& Args)
{
	Scene = Args._Scene;
	ShowGroundZero = Args._ShowGroundZero;
	ShowObserver = Args._ShowObserver;
	LabelBrush = FSlateRoundedBoxBrush(FLinearColor(0.012f, 0.016f, 0.024f, 0.86f), 4.0f);
	TagBrush = FSlateRoundedBoxBrush(FLinearColor(0.38f, 0.018f, 0.012f, 0.95f), 3.0f);
	FlashBrush = FSlateRoundedBoxBrush(FLinearColor::White, 14.0f);
	DotBrush = FSlateRoundedBoxBrush(FLinearColor::White, 2.5f, FLinearColor(0, 0, 0, 0.7f), 1.0f);
	Above = Args._Above;
	SetCanTick(false);
	SetVisibility(EVisibility::HitTestInvisible);
}

int32 SPlaceMarkers::OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const
{
	const AImpactScene* Source = Scene.Get();
	const AImpactController* Player = Source ? Source->GetWorld()->GetFirstPlayerController<AImpactController>() : nullptr;
	const AImpactPawn* Rig = Player ? Cast<AImpactPawn>(Player->GetPawn()) : nullptr;
	const ULocalPlayer* User = Player ? Player->GetLocalPlayer() : nullptr;
	int32 Width = 0, Height = 0;
	if (User)
		Player->GetViewportSize(Width, Height);
	FSceneViewProjectionData Lens;
	if (Width <= 0 || Height <= 0 || !Rig || !User->ViewportClient || !User->GetProjectionData(User->ViewportClient->Viewport, Lens))
		return Layer;
	FVector Eye;
	FRotator Look;
	Player->GetPlayerViewPoint(Eye, Look);
	const FVector2D Size = Geometry.GetLocalSize();
	const FCanvas Canvas{*Source, *Player, *Rig, Geometry, Out, Layer + 3, *this, Size, Size / FVector2D(Width, Height), Lens.ComputeViewProjectionMatrix(), Lens.GetConstrainedViewRect(), Eye / 100 - Centre, {}};
	const bool bRings = Source->bShowRings && (Rig->IsMap() || Rig->IsPlanet());
	if (bRings)
		DrawRings(Canvas);
	if (Source->IsNuclear() && (Rig->IsMap() || Rig->IsPlanet()))
		DrawBombs(Canvas);
	if (ShowGroundZero.Get(false))
		DrawGroundZero(Canvas);
	if (ShowObserver.Get(false) || Rig->IsAtHome())
		DrawObserver(Canvas);
	if (!Source->IsNuclear() && (Source->GetSetup() == AImpactScene::ESetup::Path || (Source->GetSetup() == AImpactScene::ESetup::None && Source->GetTime() < 0 && !Rig->IsAtHome())))
		DrawWayIn(Canvas);
	DrawCursor(Canvas);
	if (bRings)
		DrawRingNames(Canvas);
	const int32 Top = Canvas.Layer;
	Canvas.Layer = Layer; // underneath, and out of the way of the rest
	if (Source->bShowPlaces && !Rig->IsAtHome())
		DrawTowns(Canvas);
	return Top;
}

TArray<FBox2D> SPlaceMarkers::Cards(const FGeometry& Geometry) const
{
	TArray<FBox2D> Boxes;
	for (const TWeakPtr<SWidget>& Weak : Above)
		if (const TSharedPtr<SWidget> Card = Weak.Pin(); Card && Card->GetVisibility().IsVisible())
		{
			const FGeometry& Shape = Card->GetTickSpaceGeometry();
			Boxes.Add(FBox2D(FVector2D(Geometry.AbsoluteToLocal(Shape.LocalToAbsolute(FVector2D::ZeroVector))), FVector2D(Geometry.AbsoluteToLocal(Shape.LocalToAbsolute(Shape.GetLocalSize())))));
		}
	return Boxes;
}

// A point on the ground this far from ground zero. Turn 0 is the way the asteroid travels, and it grows to the right.
static FVector Around(double DistanceM, double Turn)
{
	const double Angle = DistanceM / R;
	return FVector(FMath::Sin(Angle) * FMath::Cos(Turn), FMath::Sin(Angle) * FMath::Sin(Turn), FMath::Cos(Angle));
}

// The edges of everywhere an effect reaches in the end, as directions from Earth's centre in the scene's axes. Around
// one place that is a circle.
static void ForEachEdge(const AImpactScene& Scene, TFunctionRef<void(const impact::Zone&, TConstArrayView<TArray<FVector3f>>)> Use)
{
	const std::vector<impact::Zone>& Zones = Scene.Zones();
	for (int32 i = 0; i < static_cast<int32>(Zones.size()); ++i)
	{
		if (!Scene.IsRingOn(Zones[i]))
			continue;
		if (Scene.IsNuclear())
		{
			const FMatrix44f ToScene(FMatrix(Scene.FromEarth(FVector(1, 0, 0)), Scene.FromEarth(FVector(0, 1, 0)), Scene.FromEarth(FVector(0, 0, 1)), FVector::ZeroVector));
			TArray<TArray<FVector3f>> Lines = Scene.Attack().Reach()->Edges[i].Lines;
			for (TArray<FVector3f>& Line : Lines)
				for (FVector3f& Point : Line)
					Point = ToScene.TransformVector(Point);
			Use(Zones[i], Lines);
			continue;
		}
		constexpr int32 Steps = 360;
		TArray<FVector3f> Circle;
		for (int32 k = 0; k <= Steps; ++k)
		{
			const double Turn = UE_DOUBLE_TWO_PI * (k % Steps) / Steps;
			Circle.Add(FVector3f(Around(Scene.EdgeOf(Zones[i], Turn), Turn)));
		}
		Use(Zones[i], MakeArrayView(&Circle, 1));
	}
}

void SPlaceMarkers::DrawRings(const FCanvas& Canvas) const
{
	const FBox2D Screen(FVector2D::ZeroVector, Canvas.Size);
	ForEachEdge(Canvas.Scene, [&](const impact::Zone& Zone, TConstArrayView<TArray<FVector3f>> Lines) {
		TArray<FVector2D> Points;
		const auto Finish = [&] {
			if (Points.Num() > 1)
				Canvas.Line(Points, RingColour(Zone.kind));
			Points.Reset();
		};
		for (const TArray<FVector3f>& Line : Lines)
		{
			for (int32 i = 0; i < Line.Num(); ++i)
			{
				FVector2D At;
				if (!Canvas.OnGround(FVector(Line[i]), At))
				{
					Finish(); // over the horizon
					continue;
				}
				if (Points.Num() > 0 && i + 1 < Line.Num() && FVector2D::DistSquared(Points.Last(), At) < 2.25)
					continue; // too close to see
				// Only the stretches that cross the screen, because the rest can be very far off it.
				if (Points.Num() > 0 && !FBox2D(FVector2D::Min(Points.Last(), At), FVector2D::Max(Points.Last(), At)).Intersect(Screen))
					Finish();
				Points.Add(At);
			}
			Finish();
		}
	});
	Canvas.Layer += 2;
}

// A dot for every explosion, lit once it has gone off.
void SPlaceMarkers::DrawBombs(const FCanvas& Canvas) const
{
	const AImpactScene& S = Canvas.Scene;
	const std::vector<impact::Burst>& Bursts = S.Attack().Strike().bursts();
	const bool bMany = Bursts.size() > 1;
	const FBox2D Screen(FVector2D(-20, -20), Canvas.Size + 20);
	const bool bRunning = S.GetSetup() == AImpactScene::ESetup::None;
	for (int32 i = 0; bMany && i < static_cast<int32>(Bursts.size()); ++i)
	{
		FVector2D At;
		if (!Canvas.OnGround(S.FromEarth(FVector(S.Attack().Places()[i])), At) || !Screen.IsInside(At))
			continue;
		// A flash that takes about two seconds to fade, however fast time is running.
		const double Since = S.GetTime() - Bursts[i].seconds, Flash = bRunning && Since >= 0 ? FMath::Exp(-Since / FMath::Max(1.0, S.Rate)) : 0;
		const FVector2D Dot(FVector2D(5) + 22 * Flash);
		const FLinearColor Colour = !bRunning || Since >= 0 ? FMath::Lerp(Accent, FLinearColor(1, 0.97f, 0.85f), static_cast<float>(Flash)) : FLinearColor(0.75f, 0.75f, 0.75f, 0.8f);
		FSlateDrawElement::MakeBox(Canvas.Out, Canvas.Layer, Canvas.Geometry.ToPaintGeometry(Dot, FSlateLayoutTransform(At - Dot / 2)), Flash > 0.05 ? &FlashBrush : &DotBrush, ESlateDrawEffect::None, Colour);
	}
	Canvas.Layer += 1;
}

// Each at the top of its ring, or at the nearest place around it with room. On the map the waves on their way have a
// name too, which moves with them.
void SPlaceMarkers::DrawRingNames(const FCanvas& Canvas) const
{
	const AImpactScene& S = Canvas.Scene;
	FVector2D Middle;
	if (!Canvas.Project(FVector(0, 0, R), Middle))
		return;
	TArray<FBox2D> Full = Canvas.Taken;
	Full.Append(Cards(Canvas.Geometry));
	const FBox2D Screen(FVector2D(4, 4), Canvas.Size - 4);
	const FSlateFontInfo Used = Font(9);
	struct FSpot
	{
		FVector2D At;
		double Off; // how badly it suits, from straight up in turns
	};
	const FSlateFontInfo Small = Font(8, true);
	const auto Name = [&](TConstArrayView<TArray<FVector3f>> Lines, const FString& Text, const FLinearColor& Colour, const FString& Tag = FString()) {
		TArray<FSpot> Spots;
		double Widest = 0;
		int32 All = 0;
		for (const TArray<FVector3f>& Line : Lines)
			All += Line.Num();
		const int32 Step = FMath::Max(1, All / 300);
		int32 Count = 0;
		for (const TArray<FVector3f>& Line : Lines)
			for (const FVector3f& Point : Line)
			{
				FVector2D At;
				if (Count++ % Step != 0 || !Canvas.OnGround(FVector(Point), At))
					continue;
				const FVector2D Way = At - Middle;
				Widest = FMath::Max(Widest, Way.Size());
				Spots.Add({At, FMath::Abs(FMath::Atan2(Way.X, -Way.Y))});
			}
		if (Widest < 12)
			return; // too small to see
		Spots.Sort([](const FSpot& A, const FSpot& B) { return A.Off < B.Off; });
		const FVector2D Words = Canvas.Measure(Text, Used), Said = Tag.IsEmpty() ? FVector2D::ZeroVector : Canvas.Measure(Tag, Small) + FVector2D(10, 0);
		const FVector2D Size = Words + FVector2D(20 + (Tag.IsEmpty() ? 0 : Said.X + 4), 6);
		for (const FSpot& Spot : Spots)
		{
			const FBox2D Box(Spot.At - Size / 2, Spot.At + Size / 2);
			if (!Screen.IsInside(Box) || Full.ContainsByPredicate([&Box](const FBox2D& Other) { return Other.Intersect(Box); }))
				continue;
			Full.Add(Box);
			Canvas.Taken.Add(Box);
			FSlateDrawElement::MakeBox(Canvas.Out, Canvas.Layer, Canvas.Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Box.Min)), &LabelBrush, ESlateDrawEffect::None, LabelBrush.GetTint(FWidgetStyle()));
			const FVector2D Dot(8, 8);
			FSlateDrawElement::MakeBox(Canvas.Out, Canvas.Layer + 1, Canvas.Geometry.ToPaintGeometry(Dot, FSlateLayoutTransform(FVector2D(Box.Min.X + 5, Spot.At.Y - Dot.Y / 2))), &DotBrush, ESlateDrawEffect::None, Colour);
			FSlateDrawElement::MakeText(Canvas.Out, Canvas.Layer + 1, Canvas.Geometry.ToPaintGeometry(Words, FSlateLayoutTransform(Box.Min + FVector2D(16, 3))), Text, Used, ESlateDrawEffect::None, Ink);
			if (!Tag.IsEmpty())
			{
				const FVector2D Chip(Said.X, Size.Y - 4), Corner(Box.Max.X - Said.X - 2, Box.Min.Y + 2);
				FSlateDrawElement::MakeBox(Canvas.Out, Canvas.Layer + 1, Canvas.Geometry.ToPaintGeometry(Chip, FSlateLayoutTransform(Corner)), &TagBrush, ESlateDrawEffect::None, TagBrush.GetTint(FWidgetStyle()));
				FSlateDrawElement::MakeText(Canvas.Out, Canvas.Layer + 2, Canvas.Geometry.ToPaintGeometry(Chip, FSlateLayoutTransform(Corner + FVector2D(5, (Chip.Y - Said.Y) / 2))), Tag, Small, ESlateDrawEffect::None, FLinearColor::White);
			}
			break;
		}
	};
	// The furthest for many explosions of different sizes says little about any of them.
	const bool bFar = !S.IsNuclear() || !S.Attack().War();
	ForEachEdge(S, [&](const impact::Zone& Zone, TConstArrayView<TArray<FVector3f>> Lines) {
		const TOptional<FImpactShare> Killed = S.KilledIn(static_cast<int32>(&Zone - S.Zones().data()));
		const FString Share = Killed ? Killed->Text() : FString();
		Name(Lines, FString(UTF8_TO_TCHAR(Zone.name)) + (bFar ? TEXT("  ") + S.ReachOf(Zone) : FString()), RingColour(Zone.kind), Share.IsEmpty() ? FString() : Share + TEXT("  die"));
	});
	if (Canvas.Rig.IsMap() && S.GetSetup() == AImpactScene::ESetup::None && S.GetTime() > 0)
	{
		const auto Moving = [&](double RadiusM, const TCHAR* Text) {
			TArray<FVector3f> Circle;
			for (int32 k = 0; k < 72; ++k)
				Circle.Add(FVector3f(Around(RadiusM, UE_DOUBLE_TWO_PI * k / 72)));
			Name(MakeArrayView(&Circle, 1), Text, Ink);
		};
		if (S.bShowBlast && S.BlastNowM() > 0)
			Moving(S.BlastNowM(), TEXT("Air blast now"));
		if (S.HasShaking() && S.ShakingNowM() < 3.1 * R)
			Moving(S.ShakingNowM(), TEXT("Shaking now"));
	}
	Canvas.Layer += 2;
}

// The largest towns in view, as many as fit without covering each other.
void SPlaceMarkers::DrawTowns(const FCanvas& Canvas) const
{
	const FImpactPlaces* Places = FImpactPlaces::Get();
	if (!Places)
		return;
	constexpr int32 MostLabels = 32, MostTried = 5000;
	const AImpactScene& S = Canvas.Scene;
	const double Height = Canvas.Eye.Size();
	const FVector3f Below(S.ToEarth(Canvas.Eye / Height));
	// Not quite to the horizon, where names would pile up.
	const float Horizon = static_cast<float>(FMath::Cos(0.93 * FMath::Acos(FMath::Min(1.0, R / Height))));
	const FVector X = S.FromEarth(FVector(1, 0, 0)), Y = S.FromEarth(FVector(0, 1, 0)), Z = S.FromEarth(FVector(0, 0, 1));
	// Gone once the crater reaches them.
	const double CraterM = S.IsNuclear() ? (S.SinceBurst() <= 0 ? 0 : S.Attack().Bomb().summary().craterRadiusM.best) : S.GetTime() <= 0 ? 0 : (S.IsFluid() ? S.GetFluid()->Progress().widestCavityM : S.Sim().summary().craterDiameterM.best) / 2;
	const double Crater = CraterM > 0 ? FMath::Cos(CraterM / R) : 2;
	// Nor in front of the asteroid.
	const FVector Rock = S.AsteroidAt(FMath::Min(S.GetTime(), 0.0)) - Centre;
	const bool bRock = !S.IsNuclear() && (S.GetSetup() == AImpactScene::ESetup::Asteroid || S.GetTime() < 0);
	const FVector ToRock = (S.GetSetup() == AImpactScene::ESetup::Asteroid ? S.SuggestedTarget() - Centre : Rock) - Canvas.Eye;
	const double RockM = 0.55 * S.GetScenario().diameterM;
	const auto Behind = [&](const FVector& FromCentre) {
		const FVector Ray = (FromCentre - Canvas.Eye).GetSafeNormal();
		const double Along = FVector::DotProduct(ToRock, Ray);
		return bRock && Along > 0 && Along < FVector::Distance(FromCentre, Canvas.Eye) && (ToRock - Ray * Along).Size() < RockM;
	};
	const FSlateFontInfo Small = Font(8), Large = Font(10);
	const FBox2D Screen(FVector2D(4, 4), Canvas.Size - 4);
	Canvas.Taken.Append(Cards(Canvas.Geometry));
	int32 Drawn = 0, Tried = 0;
	for (const FImpactPlaces::FPlace& P : Places->All())
	{
		if (FVector3f::DotProduct(P.Out, Below) < Horizon)
			continue;
		const FVector Out3 = X * P.Out.X + Y * P.Out.Y + Z * P.Out.Z;
		FVector2D At;
		if (Out3.Z > Crater || !Canvas.Project(Out3 * R, At) || !Screen.IsInside(At) || Behind(Out3 * R))
			continue;
		if (++Tried > MostTried)
			break;
		const FSlateFontInfo& Used = P.People > 3000000 ? Large : Small;
		const FVector2D Text = Canvas.Measure(P.Name, Used), Corner = At + FVector2D(6, -Text.Y / 2);
		const FBox2D Box(FVector2D(At.X - 6, Corner.Y - 3), Corner + Text + FVector2D(6, 3));
		if (Canvas.Taken.ContainsByPredicate([&Box](const FBox2D& Other) { return Other.Intersect(Box); }))
			continue;
		Canvas.Taken.Add(Box);
		const FVector2D Dot(5, 5);
		FSlateDrawElement::MakeBox(Canvas.Out, Canvas.Layer, Canvas.Geometry.ToPaintGeometry(Dot, FSlateLayoutTransform(At - Dot / 2)), &DotBrush, ESlateDrawEffect::None, FLinearColor::White);
		FSlateDrawElement::MakeText(Canvas.Out, Canvas.Layer, Canvas.Geometry.ToPaintGeometry(Text, FSlateLayoutTransform(Corner + FVector2D(1, 1))), P.Name, Used, ESlateDrawEffect::None, FLinearColor(0, 0, 0, 0.9f));
		FSlateDrawElement::MakeText(Canvas.Out, Canvas.Layer + 1, Canvas.Geometry.ToPaintGeometry(Text, FSlateLayoutTransform(Corner)), P.Name, Used, ESlateDrawEffect::None, FLinearColor(1, 1, 1, 0.92f));
		if (++Drawn >= MostLabels)
			break;
	}
}

// With the last 2000 km of the asteroid's path over the ground.
void SPlaceMarkers::DrawGroundZero(const FCanvas& Canvas) const
{
	TArray<FVector2D> Path;
	for (int32 i = Canvas.Scene.IsNuclear() ? 24 : 0; i <= 24; ++i)
	{
		const double Angle = 2.0e6 / R * (1 - i / 24.0);
		FVector2D At;
		if (Canvas.OnGround(FVector(-FMath::Sin(Angle), 0, FMath::Cos(Angle)), At))
			Path.Add(At);
		else
			Path.Reset(); // over the horizon
	}
	if (Path.Num() > 1)
	{
		const FVector2D Tip = Path.Last(), Back = (Path[Path.Num() - 2] - Tip).GetSafeNormal() * 13;
		Canvas.Line(Path, Accent);
		Canvas.Line({Tip + Back.GetRotated(28), Tip, Tip + Back.GetRotated(-28)}, Accent);
	}
	if (Path.Num() > 0)
	{
		Canvas.Ring(Path.Last(), 9, Accent);
		const FString Name = Canvas.Scene.IsNuclear() ? UTF8_TO_TCHAR(Canvas.Scene.Attack().Burst().place.c_str()) : FString();
		Canvas.Label(Path.Last(), Name.IsEmpty() ? TEXT("Ground zero  ") + Latitude(Canvas.Scene.LatitudeDeg) + TEXT("  ") + Longitude(Canvas.Scene.LongitudeDeg) : TEXT("Looking at ") + Name, true);
	}
	Canvas.Layer += 4;
}

// The asteroid's path from space as a dotted line, and the asteroid on it once it is on its way.
void SPlaceMarkers::DrawWayIn(const FCanvas& Canvas) const
{
	const AImpactScene& S = Canvas.Scene;
	const auto InView = [&Canvas](const FVector& FromCentre, FVector2D& At) {
		// Not behind the planet.
		const FVector Ray = FromCentre - Canvas.Eye;
		const double Along = FMath::Clamp(-FVector::DotProduct(Canvas.Eye, Ray) / Ray.SizeSquared(), 0.0, 1.0);
		return (Along >= 1 || (Canvas.Eye + Ray * Along).Size() > 0.999 * R) && Canvas.Project(FromCentre, At);
	};
	constexpr double Gap = 9;
	const FVector2D Dot(4, 4);
	double Left = 0;
	TOptional<FVector2D> Last;
	for (const FVector& Point : S.WayIn())
	{
		FVector2D At;
		if (!InView(Point - Centre, At))
		{
			Last.Reset();
			continue;
		}
		if (Last)
		{
			const double Length = FMath::Min(FVector2D::Distance(*Last, At), 4000.0);
			for (; Left < Length; Left += Gap)
			{
				const FVector2D Middle = FMath::Lerp(*Last, At, Left / Length);
				FSlateDrawElement::MakeBox(Canvas.Out, Canvas.Layer, Canvas.Geometry.ToPaintGeometry(Dot, FSlateLayoutTransform(Middle - Dot / 2)), &DotBrush, ESlateDrawEffect::None, Accent);
			}
			Left -= Length;
		}
		Last = At;
	}
	double Speed = 0;
	const FVector Now = S.AsteroidAt(S.GetTime(), &Speed) - Centre;
	FVector2D At;
	if (S.GetSetup() == AImpactScene::ESetup::None && Now.Size() - R > 2 * S.GetScenario().diameterM && InView(Now, At))
	{
		const double Across = S.GetScenario().diameterM * 1.1 / FVector::Distance(Now, Canvas.Eye) * Canvas.Size.X / 2; // about, for a 60 degree view
		Canvas.Ring(At, FMath::Max(8.0, Across), Accent);
		Canvas.Label(At + FVector2D(FMath::Max(0.0, Across - 8), 0), Metres(Now.Size() - R) + TEXT(" up, ") + Num(Speed / 1000) + TEXT(" km/s"), false);
	}
	Canvas.Layer += 4;
}

void SPlaceMarkers::DrawObserver(const FCanvas& Canvas) const
{
	const AImpactScene& S = Canvas.Scene;
	const FVector Up = S.ObserverOut();
	FVector2D At;
	if (!Canvas.Rig.IsAtHome())
	{
		if (Canvas.OnGround(Up, At))
		{
			Canvas.Ring(At, 5, BlastBlue);
			Canvas.Label(At, S.GetHome().Name.IsEmpty() ? TEXT("You, ") + Metres(S.ObserverM) + TEXT(" away") : TEXT("You: ") + S.GetHome().Name, true);
		}
	}
	else
	{
		// From there, the way to look.
		const FVector Way = FVector::VectorPlaneProject(FVector::UpVector - Up, Up).GetSafeNormal();
		if (!Way.IsZero() && Canvas.Project(Canvas.Eye + Way * 1000, At))
		{
			Canvas.Line({At + FVector2D(0, 34), At + FVector2D(0, 10)}, Accent);
			Canvas.Line({At + FVector2D(-6, 17), At + FVector2D(0, 10), At + FVector2D(6, 17)}, Accent);
			Canvas.Label(At + FVector2D(0, 20), (S.IsNuclear() ? TEXT("Explosion, ") : TEXT("Impact, ")) + Metres(S.ObserverM) + TEXT(" that way"), true);
		}
	}
	Canvas.Layer += 4;
}

void SPlaceMarkers::DrawCursor(const FCanvas& Canvas) const
{
	const TSharedPtr<SViewport> View = Canvas.Scene.GetWorld()->GetGameViewport()->GetGameViewportWidget();
	FVector2D Mouse;
	if (!Canvas.Scene.bPicking || !View || !View->IsDirectlyHovered() || !Canvas.Player.GetMousePosition(Mouse.X, Mouse.Y))
		return;
	const FVector2D At = Canvas.Local(Mouse);
	double Lat, Lon;
	if (Canvas.Player.PlaceUnderCursor(Lat, Lon))
	{
		Canvas.Ring(At, 11, Ink);
		for (const FVector2D Way : {FVector2D(1, 0), FVector2D(0, 1), FVector2D(-1, 0), FVector2D(0, -1)})
			Canvas.Line({At + Way * 6, At + Way * 18}, Ink);
		Canvas.Label(At, Latitude(Lat) + TEXT("  ") + Longitude(Lon), false);
	}
	else
		Canvas.Label(At, TEXT("Point at the Earth"), false);
	Canvas.Layer += 4;
}
