#include "ImpactMarkers.h"

#include "ImpactCloud.h"
#include "ImpactFluid.h"
#include "ImpactMap.h"
#include "ImpactMode.h"
#include "ImpactOverlay.h"
#include "ImpactScene.h"
#include "ImpactWidgets.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "SceneView.h"
#include "Widgets/SViewport.h"

#include <algorithm>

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
	FVector2D Scale; // size of one pixel in the widget
	FBox2D Area;	 // the part of the widget that the picture takes up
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
	bool OnGround(const FVector& Direction, FVector2D& At) const { return FVector::DotProduct(Eye, Direction) > R && Project(Direction * (R + Scene.HillM(Direction)), At); }

	void Line(const TArray<FVector2D>& Points, const FLinearColor& Colour) const
	{
		if (!ImpactUi::HasLength(Points))
			return; // a ring that is smaller than a pixel from here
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
	FVector2D Measure(const FString& Text, const FSlateFontInfo& Used) const { return ImpactUi::Measure(Text, Used, Geometry.Scale); }
	void Box(const FBox2D& Where, const FLinearColor& Colour, int32 Up = 0, const FSlateBrush* Brush = nullptr) const
	{
		FSlateDrawElement::MakeBox(Out, Layer + Up, Geometry.ToPaintGeometry(Where.GetSize(), FSlateLayoutTransform(Where.Min)), Brush ? Brush : &ImpactUi::FLook::Get().White, ESlateDrawEffect::None, Colour);
	}
	void Dot(const FVector2D& At, double Across, const FLinearColor& Colour, const FSlateBrush* Brush) const { Box(FBox2D(At - Across / 2, At + Across / 2), Colour, 0, Brush); }
	// White on a dark edge, so that it can be read over anything.
	void Write(const FVector2D& Corner, const FString& Text, FSlateFontInfo Used, const FLinearColor& Colour = Ink, int32 Up = 1, bool bEdge = true) const
	{
		if (bEdge)
			Used.OutlineSettings = FFontOutlineSettings(1, FLinearColor(0, 0, 0, 0.75f));
		FSlateDrawElement::MakeText(Out, Layer + Up, Geometry.ToPaintGeometry(Measure(Text, Used), FSlateLayoutTransform(Corner)), Text, Used, ESlateDrawEffect::None, Colour);
	}
	bool IsFree(const FBox2D& Wanted) const
	{
		return !Taken.ContainsByPredicate([&Wanted](const FBox2D& Other) { return Other.Intersect(Wanted); });
	}
	// The name of something at a point: to the right of it, to the left, above, below, or a little further off.
	// To the right of it or to the left, or else above or below. Or right below, for what lies across.
	void Label(const FVector2D& At, const FString& Text, double Gap = 13, bool bBelow = false) const
	{
		const FSlateFontInfo Used = Font(15, true);
		const FVector2D Words = Measure(Text, Used);
		const auto Try = [&](const FVector2D& Corner) {
			const FBox2D Where(Corner - FVector2D(4, 1), Corner + Words + FVector2D(4, 1));
			if (!Area.IsInside(Where) || !IsFree(Where))
				return false;
			Taken.Add(Where);
			if (Scene.bLookFromHome) // over a bright sky or the flash
				Box(Where, Dark.CopyWithNewOpacity(0.55f));
			Write(Corner, Text, Used);
			return true;
		};
		const double X = FMath::Clamp(At.X - Words.X / 2, Area.Min.X + 6, FMath::Max(Area.Min.X + 6, Area.Max.X - Words.X - 6));
		if (bBelow ? Try(FVector2D(X, At.Y + Gap)) : Try(At + FVector2D(Gap, -Words.Y / 2)) || Try(At + FVector2D(-Gap - Words.X, -Words.Y / 2)))
			return;
		for (int32 i = 0; i < 6; ++i)
			if (Try(FVector2D(X, At.Y - Gap - Words.Y - i * (Words.Y + 2))) || Try(FVector2D(X, At.Y + Gap + i * (Words.Y + 2))))
				return;
	}
};

void SPlaceMarkers::Construct(const FArguments& Args)
{
	Scene = Args._Scene;
	FlashBrush = FSlateRoundedBoxBrush(FLinearColor::White, 14.0f);
	DotBrush = FSlateRoundedBoxBrush(FLinearColor::White, 2.5f, FLinearColor(0, 0, 0, 0.7f), 1.0f);
	Above = Args._Above, Alone = Args._Alone, AlwaysAbove = Args._AlwaysAbove;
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
	const FVector2D Scale = Geometry.GetLocalSize() / FVector2D(Width, Height);
	const FIntRect View = Lens.GetConstrainedViewRect();
	const FCanvas Canvas{*Source, *Player, *Rig, Geometry, Out, Layer + 3, *this, Scale, FBox2D(FVector2D(View.Min) * Scale, FVector2D(View.Max) * Scale), Lens.ComputeViewProjectionMatrix(), View, Eye / 100 - Centre, {}};
	Canvas.Taken = Cards(Geometry);
	if (Rig->IsOrbits()) // which shows something else in front of the Earth
		return Layer;
	const bool bGlobe = !Source->bNothingYet && (Rig->IsMap() || Rig->IsPlanet()), bRings = Source->bShowRings && bGlobe && !Source->IsOverlayOn();
	if (bRings)
		DrawRings(Canvas);
	if (Source->IsNuclear() && bGlobe)
		DrawBombs(Canvas);
	if (Source->IsComet() && bGlobe)
		DrawPieces(Canvas);
	if (Source->IsQuake() && bGlobe)
		DrawFault(Canvas);
	if (Source->IsStar() && bGlobe)
		DrawHorizon(Canvas);
	if (Source->IsSolar() && bGlobe && Source->GetSetup() == AImpactScene::ESetup::None)
	{
		DrawJourney(Canvas);
		DrawStorm(Canvas);
	}
	const bool bFalling = !Source->bNothingYet && Source->IsRock() && !Rig->IsAtHome() && (Source->GetSetup() != AImpactScene::ESetup::None || Source->GetTime() < 0);
	if (bGlobe && !Source->IsSolar() && !Source->IsEverywhere())
		DrawGroundZero(Canvas);
	if (bGlobe || Rig->IsAtHome())
		DrawObserver(Canvas);
	if (bFalling)
		DrawWayIn(Canvas);
	if (!bGlobe && Source->HasCloud() && Source->bShowMushroom && !Source->GetCloud()->IsOpen())
		DrawFog(Canvas);
	if (Source->IsMoon() && Rig->IsPlanet() && Source->GetSetup() == AImpactScene::ESetup::None)
		DrawMoon(Canvas);
	if (Source->IsOverlayOn())
		DrawStops(Canvas);
	if (bRings || (Source->IsQuake() && bGlobe))
		DrawRingNames(Canvas, bRings);
	const int32 Top = Canvas.Layer;
	Canvas.Layer = bGlobe ? Top : Layer; // out of the way of the other words, but never crossed out by the rings
	if (Source->bShowPlaces && !Rig->IsAtHome())
		DrawTowns(Canvas);
	Canvas.Layer = Top;
	DrawPointer(Canvas); // in front of all names
	return Canvas.Layer + 2;
}

TArray<FBox2D> SPlaceMarkers::Cards(const FGeometry& Geometry) const
{
	TArray<FBox2D> Boxes;
	for (const TWeakPtr<SWidget>& Weak : Above)
		if (const TSharedPtr<SWidget> Card = Weak.Pin(); Card && Card->GetVisibility().IsVisible() && (!Alone || !Alone() || Weak == AlwaysAbove))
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

static FMatrix44f FromEarth(const AImpactScene& Scene) { return FMatrix44f(FMatrix(Scene.FromEarth(FVector(1, 0, 0)), Scene.FromEarth(FVector(0, 1, 0)), Scene.FromEarth(FVector(0, 0, 1)), FVector::ZeroVector)); }

// How far the waves of an earthquake have got, as directions from Earth's centre in the scene's axes. Empty before they
// come out of the ground.
static TArray<FVector3f> Front(const AImpactScene& Scene, bool bStrong)
{
	constexpr int32 Steps = 180;
	TArray<FVector3f> Out;
	const std::vector<double> Far = Scene.Tremor().Quake().front(bStrong, Scene.GetTime(), Steps);
	if (*std::max_element(Far.begin(), Far.end()) <= 0)
		return Out;
	for (int32 k = 0; k <= Steps; ++k)
		Out.Add(FVector3f(Around(Far[k % Steps], UE_DOUBLE_TWO_PI * k / Steps - FMath::DegreesToRadians(Scene.HeadingDeg))));
	return Out;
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
		if (!Scene.IsRock() || Scene.IsComet())
		{
			const FMatrix44f ToScene = FromEarth(Scene);
			TArray<TArray<FVector3f>> Lines = (*Scene.Edges())[i].Lines;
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

void SPlaceMarkers::DrawOnGround(const FCanvas& Canvas, TConstArrayView<FVector3f> Line, const FLinearColor& Colour) const
{
	TArray<FVector2D> Points;
	const auto Finish = [&] {
		Canvas.Line(Points, Colour);
		Points.Reset();
	};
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
		if (Points.Num() > 0 && !FBox2D(FVector2D::Min(Points.Last(), At), FVector2D::Max(Points.Last(), At)).Intersect(Canvas.Area))
			Finish();
		Points.Add(At);
	}
	Finish();
}

void SPlaceMarkers::DrawRings(const FCanvas& Canvas) const
{
	ForEachEdge(Canvas.Scene, [&](const impact::Zone& Zone, TConstArrayView<TArray<FVector3f>> Lines) {
		for (const TArray<FVector3f>& Line : Lines)
			DrawOnGround(Canvas, Line, RingColour(Zone.kind));
	});
	Canvas.Layer += 2;
}

// What breaks of the fault, seen from above, and how far the waves from it have got.
void SPlaceMarkers::DrawFault(const FCanvas& Canvas) const
{
	const AImpactScene& S = Canvas.Scene;
	TArray<FVector3f> Edge = S.Tremor().Outline();
	const FMatrix44f ToScene = FromEarth(S);
	for (FVector3f& Point : Edge)
		Point = ToScene.TransformVector(Point);
	DrawOnGround(Canvas, Edge, Ink);
	// Named below it on the screen: the names of the rings are at the top of theirs.
	FBox2D Covers(ForceInit);
	for (const FVector3f& Point : Edge)
		if (FVector2D At; Canvas.OnGround(FVector(Point), At) && Canvas.Area.IsInside(At))
			Covers += At;
	if (Covers.bIsValid)
		Canvas.Label(FVector2D(Covers.GetCenter().X, Covers.Max.Y), ImpactText::Say(TEXT("The part that breaks")), 12, true);
	if (S.GetSetup() == AImpactScene::ESetup::None && S.GetTime() > 0)
		for (const bool bStrong : {false, true})
			DrawOnGround(Canvas, Front(S, bStrong), bStrong ? Ink : Ink.CopyWithNewOpacity(0.55f));
	Canvas.Layer += 2;
}

// Where the star sets at the moment that its rays arrive. Those that last for days find every side of the Earth in turn.
void SPlaceMarkers::DrawHorizon(const FCanvas& Canvas) const
{
	const AImpactScene& S = Canvas.Scene;
	if (S.Shine().Scenario().seconds >= 86400 || (S.GetSetup() == AImpactScene::ESetup::None && S.GetTime() > S.Shine().Scenario().seconds + 30))
		return;
	TArray<FVector3f> Edge;
	for (int32 i = 0; i <= 180; ++i)
		Edge.Add(FVector3f(Around(UE_DOUBLE_HALF_PI * R, UE_DOUBLE_TWO_PI * i / 180)));
	DrawOnGround(Canvas, Edge, Ink);
	FVector2D Lowest(0, -UE_BIG_NUMBER);
	for (const FVector3f& Point : Edge)
		if (FVector2D At; Canvas.OnGround(FVector(Point), At) && Canvas.Area.IsInside(At) && At.Y > Lowest.Y)
			Lowest = At;
	if (Lowest.Y > Canvas.Area.Min.Y)
		Canvas.Label(Lowest, ImpactText::Say(TEXT("The rays only hit this side")), 8);
	Canvas.Layer += 2;
}

// While the flare lasts, the part of the Earth where short-wave radio is dead. On the plain map also how far the lights
// stand overhead; from space they can be seen themselves.
void SPlaceMarkers::DrawStorm(const FCanvas& Canvas) const
{
	const AImpactScene& S = Canvas.Scene;
	const impact::SolarStorm& Storm = S.Solar().Storm();
	// A circle at this many degrees around a direction, named in the middle or at its lowest point.
	const auto Circle = [&](const FVector& Middle, double Deg, const FString& Name, bool bInside = false) {
		const FVector Side = FVector::CrossProduct(Middle, FMath::Abs(Middle.Z) < 0.9 ? FVector::UpVector : FVector::ForwardVector).GetSafeNormal(), Other = FVector::CrossProduct(Middle, Side);
		const double Angle = FMath::DegreesToRadians(Deg);
		TArray<FVector3f> Edge;
		for (int32 i = 0; i <= 180; ++i)
			Edge.Add(FVector3f(Middle * FMath::Cos(Angle) + (Side * FMath::Cos(UE_DOUBLE_TWO_PI * i / 180) + Other * FMath::Sin(UE_DOUBLE_TWO_PI * i / 180)) * FMath::Sin(Angle)));
		DrawOnGround(Canvas, Edge, Ink);
		FVector2D Lowest(0, -UE_BIG_NUMBER);
		for (const FVector3f& Point : Edge)
			if (FVector2D At; Canvas.OnGround(FVector(Point), At) && Canvas.Area.IsInside(At) && At.Y > Lowest.Y)
				Lowest = At;
		if (FVector2D At; bInside && Canvas.OnGround(Middle, At) && Canvas.Area.IsInside(At))
			Canvas.Label(FVector2D(At.X, FMath::Min(At.Y, Canvas.Area.Max.Y - 150)), Name, 8); // clear of the way of the cloud
		else if (Lowest.Y > Canvas.Area.Min.Y)
			Canvas.Label(Lowest, Name, 8);
	};
	if (S.IsOverlayOn())
		return;
	constexpr double Dead = 10; // MHz: most of what ships and aircraft talk on far from land is below that
	const FVector2D Noon = AImpactScene::PlaceOf(S.Solar().ToSun(S.GetTime()));
	if (const double Most = Storm.radioMHz(Noon.X, Noon.Y, S.GetTime()); Most > 1.05 * Dead)
		Circle(S.ToSun(), FMath::RadiansToDegrees(FMath::Acos(FMath::Pow(Dead / Most, 1 / 0.75))), Say(TEXT("Short-wave radio is dead in here")), true); // the same law as in SolarStorm::radioMHz
	if (Canvas.Rig.IsMap() && S.GetTime() >= Storm.arrivalSeconds())
	{
		const double Edge = 90 - Storm.lightsEdge(Storm.strengthNt(S.GetTime()));
		const FVector Pole = S.FromEarth(FImpactSun::ToMagneticPole());
		Circle(Pole, Edge, Say(TEXT("Northern lights overhead down to here")));
		Circle(-Pole, Edge, Say(TEXT("Southern lights overhead up to here")));
	}
	Canvas.Layer += 2;
}

// The cloud between the Sun and the Earth, to scale but for the size of the two.
void SPlaceMarkers::DrawJourney(const FCanvas& Canvas) const
{
	const AImpactScene& S = Canvas.Scene;
	const impact::SolarStorm& Storm = S.Solar().Storm();
	const double Now = S.GetTime(), Hits = Storm.arrivalSeconds(), Gone = Hits + Storm.passingSeconds();
	if (Now > Gone)
		return;
	const double Wide = FMath::Min(460.0, 0.6 * Canvas.Area.GetSize().X), X0 = Canvas.Area.GetCenter().X - Wide / 2, Y = Canvas.Area.Max.Y - 56;
	const auto At = [&](double Share) { return FVector2D(X0 + Wide * Share, Y); };
	// It left when the flare did, which is seen here some minutes late. The speed is the average for the way.
	const double Late = 499, Front = FMath::Max(0.0, (Now + Late) / (Hits + Late));
	const double Thick = Storm.passingSeconds() * Storm.arrivalKmS() / 1.495979e8, Back = FMath::Max(0.0, Now < Hits ? Front - Thick * FMath::Min(1.0, Front) : 1 - Thick * (Gone - Now) / Storm.passingSeconds());
	// Something dark behind it, because the colours of the map can be bright.
	Canvas.Box(FBox2D(FVector2D(X0 - 24, Y - 42), FVector2D(X0 + Wide + 24, Y + 33)), Dark.CopyWithNewOpacity(0.55f), 0);
	Canvas.Layer += 1;
	Canvas.Line({At(0.02), At(0.98)}, Ink.CopyWithNewOpacity(0.45f));
	if (Front > 0.01)
		Canvas.Box(FBox2D(At(FMath::Min(Back, 1.0)) - FVector2D(0, 6), At(FMath::Min(Front, 1.0)) + FVector2D(0, 6)), FLinearColor(1, 0.62f, 0.32f, 0.85f), 1);
	Canvas.Layer += 2;
	Canvas.Dot(At(0), 18, FLinearColor(1, 0.95f, 0.82f), &FlashBrush);
	Canvas.Ring(At(1), 6, Ink);
	const FSlateFontInfo Used = Font(15, true), Small = Font(14);
	const FString Said = Now < 0 ? Say(TEXT("The Sun flares up")) : Now < Hits ? Say(TEXT("The cloud gets here in {0}"), {ImpactText::Seconds(Hits - Now)}) : Say(TEXT("The cloud is passing the Earth"));
	const FVector2D Size = Canvas.Measure(Said, Used);
	Canvas.Write(FVector2D(Canvas.Area.GetCenter().X - Size.X / 2, Y - 14 - Size.Y), Said, Used);
	for (const bool bEarth : {false, true})
	{
		const FString Name = bEarth ? Say(TEXT("Earth")) : Say(TEXT("Sun"));
		const FVector2D Words = Canvas.Measure(Name, Small);
		Canvas.Write(At(bEarth ? 1 : 0) + FVector2D(-Words.X / 2, 9), Name, Small);
	}
	Canvas.Taken.Add(FBox2D(FVector2D(X0 - 24, Y - 20 - Size.Y), FVector2D(X0 + Wide + 24, Y + 32)));
	Canvas.Layer += 3;
}

// A dot for every explosion, lit once it has gone off.
void SPlaceMarkers::DrawBombs(const FCanvas& Canvas) const
{
	const AImpactScene& S = Canvas.Scene;
	const std::vector<impact::Burst>& Bursts = S.Attack().Strike().bursts();
	const bool bMany = Bursts.size() > 1;
	const FBox2D Screen = Canvas.Area.ExpandBy(20);
	const bool bRunning = S.GetSetup() == AImpactScene::ESetup::None;
	for (int32 i = 0; bMany && i < static_cast<int32>(Bursts.size()); ++i)
	{
		FVector2D At;
		if (!Canvas.OnGround(S.FromEarth(FVector(S.Attack().Places()[i])), At) || !Screen.IsInside(At))
			continue;
		// A flash that takes about two seconds to fade, however fast time is running.
		const double Since = S.GetTime() - Bursts[i].seconds, Flash = bRunning && Since >= 0 ? FMath::Exp(-Since / FMath::Max(1.0, S.Rate)) : 0;
		const FLinearColor Colour = bRunning && Since < 0 ? FLinearColor(0.6f, 0.6f, 0.6f, 0.8f) : FLinearColor(1, 0.97f, 0.9f);
		Canvas.Dot(At, 5 + 22 * Flash, Colour, Flash > 0.05 ? &FlashBrush : &DotBrush);
	}
	Canvas.Layer += 1;
}

// Where the other pieces of a comet hit, with their numbers. Those that are still to come at the moment shown are grey.
void SPlaceMarkers::DrawPieces(const FCanvas& Canvas) const
{
	const AImpactScene& S = Canvas.Scene;
	const std::vector<impact::CometPiece>& All = S.Comet().Pieces();
	const bool bRunning = S.GetSetup() == AImpactScene::ESetup::None;
	const double Now = S.SinceFirst() + S.GetTime();
	for (int32 i = 0; i < static_cast<int32>(All.size()); ++i)
	{
		FVector2D At;
		if (i == S.Comet().Shown || !Canvas.OnGround(S.FromEarth(FRotator(All[i].latitudeDeg, All[i].longitudeDeg, 0).Vector()), At) || !Canvas.Area.IsInside(At))
			continue;
		Canvas.Dot(At, 5, bRunning && All[i].seconds > Now ? FLinearColor(0.6f, 0.6f, 0.6f, 0.8f) : FLinearColor(1, 0.97f, 0.9f), &DotBrush);
		Canvas.Label(At, FString::FromInt(i + 1));
	}
	Canvas.Layer += 1;
}

// Each at the top of its ring, or at the nearest place around it with room. On the map the waves on their way have a
// name too, which moves with them.
void SPlaceMarkers::DrawRingNames(const FCanvas& Canvas, bool bRings) const
{
	const AImpactScene& S = Canvas.Scene;
	FVector2D Middle;
	if (!Canvas.Project(FVector(0, 0, R), Middle))
		return;
	const FBox2D Screen = Canvas.Area.ExpandBy(-4);
	const FSlateFontInfo Used = Font(14), Loud = Font(13, true);
	struct FSpot
	{
		FVector2D At;
		double Off; // how badly it suits: the angle from straight up, or from straight down
	};
	int32 Named = 0; // the names take turns above and below, so that they do not hide everything on one side
	const auto Name = [&](TConstArrayView<TArray<FVector3f>> Lines, const FString& Text, const FLinearColor& Colour, const FString& Tag = FString()) {
		const double Up = Named % 2 ? 1 : -1;
		TArray<FSpot> Spots;
		double Widest = 0; // of any one of the lines
		int32 All = 0;
		for (const TArray<FVector3f>& Line : Lines)
			All += Line.Num();
		const int32 Step = FMath::Max(1, All / 300);
		int32 Count = 0;
		for (const TArray<FVector3f>& Line : Lines)
		{
			FBox2D Covers(ForceInit);
			for (const FVector3f& Point : Line)
			{
				FVector2D At;
				if (Count++ % Step != 0 || !Canvas.OnGround(FVector(Point), At))
					continue;
				const FVector2D Way = At - Middle;
				Covers += At;
				Spots.Add({At, FMath::Abs(FMath::Atan2(Way.X, Up * Way.Y))});
			}
			if (Covers.bIsValid)
				Widest = FMath::Max(Widest, Covers.GetSize().GetMax());
		}
		if (Widest < 18)
			return; // too small to see
		Spots.Sort([](const FSpot& A, const FSpot& B) { return A.Off < B.Off; });
		// A dark strip with the ring's colour at one end and, in red, who dies inside it at the other.
		const FVector2D Words = Canvas.Measure(Text, Used), Said = Tag.IsEmpty() ? FVector2D::ZeroVector : Canvas.Measure(Tag, Loud) + FVector2D(12, 0);
		const FVector2D Size(4 + 7 + Words.X + 7 + Said.X, Words.Y + 6);
		for (const FSpot& Spot : Spots)
		{
			const FBox2D Box(Spot.At - Size / 2, Spot.At + Size / 2);
			if (!Screen.IsInside(Box) || !Canvas.IsFree(Box.ExpandBy(1)))
				continue;
			++Named;
			Canvas.Taken.Add(Box);
			Canvas.Box(Box, Dark.CopyWithNewOpacity(0.92f));
			Canvas.Box(FBox2D(Box.Min, FVector2D(Box.Min.X + 4, Box.Max.Y)), Colour, 1);
			Canvas.Write(Box.Min + FVector2D(11, 3), Text, Used, Ink, 1, false);
			if (!Tag.IsEmpty())
			{
				const FBox2D End(FVector2D(Box.Max.X - Said.X, Box.Min.Y), Box.Max);
				Canvas.Box(End, Hex(0xa8221c), 1);
				Canvas.Write(End.Min + FVector2D(6, 3 + (Words.Y - Said.Y) / 2), Tag, Loud, FLinearColor::White, 2, false);
			}
			break;
		}
	};
	// The furthest for many explosions of different sizes says little about any of them.
	const bool bFar = !S.IsNuclear() || !S.Attack().War();
	// While somebody still sets it up, the three that reach furthest are enough.
	double LeastM = 0;
	if (S.GetSetup() != AImpactScene::ESetup::None)
	{
		TArray<double> Far;
		for (const impact::Zone& Zone : S.Zones())
			if (S.IsRingOn(Zone))
				Far.Add(Zone.radiusM);
		Far.Sort(TGreater<>());
		LeastM = Far.Num() > 3 ? Far[2] : 0;
	}
	if (bRings)
		ForEachEdge(S, [&](const impact::Zone& Zone, TConstArrayView<TArray<FVector3f>> Lines) {
			if (Zone.radiusM < LeastM)
				return;
			const TOptional<FImpactShare> Killed = S.KilledIn(static_cast<int32>(&Zone - S.Zones().data()));
			const FString Share = Killed ? Killed->Text() : FString();
			// Nearly all of them can live near the middle, so it also says what happens where the ring is drawn.
			const TOptional<FImpactShare> Edge = Share.IsEmpty() ? TOptional<FImpactShare>() : S.KilledNearEdge(static_cast<int32>(&Zone - S.Zones().data()));
			const FString There = Edge ? Edge->Text() : Share;
			Name(Lines, List(Say(Zone.name), bFar ? S.ReachOf(Zone) : FString()), RingColour(Zone.kind), Share.IsEmpty() ? FString() : There == Share ? Say(TEXT("Inside: {0} die"), {Share}) : There.IsEmpty() ? Say(TEXT("Inside: {0} die, near the edge hardly anybody"), {Share}) : Say(TEXT("Inside: {0} die, near the edge {1}"), {Share, There}));
		});
	if (S.IsQuake() && S.GetSetup() == AImpactScene::ESetup::None && S.GetTime() > 0)
		for (const bool bStrong : {false, true})
			if (const TArray<FVector3f> Line = Front(S, bStrong); !Line.IsEmpty())
				Name(MakeArrayView(&Line, 1), bStrong ? Say(TEXT("The strong shaking is here now")) : Say(TEXT("The first tremors are here now")), Ink);
	if (Canvas.Rig.IsMap() && S.GetSetup() == AImpactScene::ESetup::None && S.GetTime() > 0)
	{
		const auto Moving = [&](double RadiusM, const FString& Text) {
			TArray<FVector3f> Circle;
			for (int32 k = 0; k < 72; ++k)
				Circle.Add(FVector3f(Around(RadiusM, UE_DOUBLE_TWO_PI * k / 72)));
			Name(MakeArrayView(&Circle, 1), Text, Ink);
		};
		if (S.bShowBlast && S.BlastNowM() > 0)
			Moving(S.BlastNowM(), Say(TEXT("The blast is here now")));
		if (S.HasShaking() && S.ShakingNowM() < 3.1 * R)
			Moving(S.ShakingNowM(), Say(TEXT("The shaking is here now")));
	}
	Canvas.Layer += 3;
}

// The numbers of a coloured map, where its lines cross the way up the screen from ground zero, and before those what its red lines mean.
void SPlaceMarkers::DrawStops(const FCanvas& Canvas) const
{
	const AImpactScene& S = Canvas.Scene;
	const UImpactOverlay& Over = *S.GetOverlay();
	const impact::Layer Of = *Over.Chosen;
	const impact::LayerScale& Scale = S.ScaleOf(Of);
	FVector2D From;
	if (Of == impact::Layer::People || !Over.IsReady() || !Canvas.OnGround(FVector::UpVector, From)) // it has no lines
		return;
	struct FLine
	{
		double Place;
		FString Text;
		bool bNamed = false; // once is enough where the same value comes back further out
	};
	TArray<FLine> Deadly, Stops;
	for (const impact::Danger& D : S.DangersOf(Of))
		for (const impact::Harm How : {impact::Harm::Most, impact::Harm::Some})
			if (const double Limit = How == impact::Harm::Most ? D.most : D.some; FMath::IsFinite(Limit) && !UImpactOverlay::IsAshore(Of))
				Deadly.Add({Scale.place(Limit), ImpactText::Deadly(How)});
	for (const double Stop : Scale.stops)
		Stops.Add({Scale.place(Stop), ImpactText::Stop(Of, Stop)});
	const FSlateFontInfo Used = Font(14, true);
	for (TArray<FLine>* Lines : {&Deadly, &Stops})
	{
		const bool bDeadly = Lines == &Deadly;
		// Straight up first. A little to either side if there is little to see that way, as over land for a tsunami.
		for (const double Turn : {0.0, 40.0, -40.0, 80.0, -80.0, 140.0, -140.0, 180.0})
		{
			const FVector2D Way = FVector2D(0, -1).GetRotated(Turn);
			TOptional<double> Last;
			int32 Written = 0;
			for (double Along = 10; Along < 3000 && !Lines->IsEmpty(); Along += 3)
			{
				const FVector2D At = From + Way * Along;
				double Latitude, Longitude;
				if (!Canvas.Area.IsInside(At) || !Canvas.Player.PlaceAt(At / Canvas.Scale, Latitude, Longitude))
					break;
				const double Place = Over.PlaceAt(S, Latitude, Longitude);
				if (Place < 0)
				{
					Last.Reset();
					continue;
				}
				if (Last)
					for (FLine& Line : *Lines)
						if (!Line.bNamed && (*Last < Line.Place) != (Place < Line.Place))
						{
							const FVector2D Size = Canvas.Measure(Line.Text, Used);
							const FBox2D Where(At - Size / 2 - 2, At + Size / 2 + 2);
							if (!Canvas.Area.IsInside(Where) || !Canvas.IsFree(Where))
								continue;
							Canvas.Taken.Add(Where);
							if (bDeadly) // the line runs right through it, in the same red
								Canvas.Box(Where.ExpandBy(FVector2D(3, 0)), Dark.CopyWithNewOpacity(0.85f));
							Canvas.Write(Where.Min + 2, Line.Text, Used, bDeadly ? Bad : Ink, 1, !bDeadly);
							Line.bNamed = true;
							++Written;
						}
				Last = Place;
			}
			if (bDeadly ? !Lines->ContainsByPredicate([](const FLine& Line) { return !Line.bNamed; }) : Written >= 2)
				break;
		}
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
	const double CraterM = S.IsQuake() || S.IsStar() || S.IsVolcano() || S.IsSolar() || S.IsEverywhere() ? 0 : S.IsNuclear() ? (S.SinceBurst() <= 0 ? 0 : S.Attack().Bomb().summary().craterRadiusM.best) : S.GetTime() <= 0 ? 0 : (S.IsFluid() ? S.GetFluid()->Progress().widestCavityM : S.Sim().summary().craterDiameterM.best) / 2;
	const double Crater = CraterM > 0 ? FMath::Cos(CraterM / R) : 2;
	// Nor in front of the asteroid.
	const FVector Rock = S.AsteroidAt(FMath::Min(S.GetTime(), 0.0)) - Centre;
	const bool bRock = S.IsRock() && S.GetTime() < 0;
	const FVector ToRock = Rock - Canvas.Eye;
	const double RockM = 0.55 * S.GetScenario().diameterM;
	const auto Behind = [&](const FVector& FromCentre) {
		const FVector Ray = (FromCentre - Canvas.Eye).GetSafeNormal();
		const double Along = FVector::DotProduct(ToRock, Ray);
		return bRock && Along > 0 && Along < FVector::Distance(FromCentre, Canvas.Eye) && (ToRock - Ray * Along).Size() < RockM;
	};
	if (FVector2D Middle, Rim; S.IsRock() && S.DazzleM > 0 && Canvas.Project(S.DazzleAt + FVector(0, 0, R), Middle) && Canvas.Project(S.DazzleAt + FVector(0, 0, R + 1.5 * S.DazzleM), Rim))
		Canvas.Taken.Add(FBox2D::BuildAABB(Middle, FVector2D((Rim - Middle).Size()))); // nobody could read them in that light
	const FSlateFontInfo Small = Font(13), Large = Font(15);
	const FBox2D Screen = Canvas.Area.ExpandBy(-4);
	// To measure a name takes long, and thousands are tried for each picture. So their sizes are kept, and nothing is measured where not
	// even three letters fit.
	if (TownScale != Canvas.Geometry.Scale || TownSizes.Num() != Places->All().Num() || TownsIn != ImpactText::Language().Code)
		TownScale = Canvas.Geometry.Scale, TownsIn = ImpactText::Language().Code, TownSizes.Init(FVector2f::ZeroVector, Places->All().Num());
	const FVector2D Least = Canvas.Measure(TEXT("Ili"), Small);
	// From far away only the largest cities have their names: those that a map of that scale would show, and not whichever town has room around it.
	constexpr double PeoplePerKm = 70000; // for each km that one point on the screen covers
	const double PerPoint = 2 * FMath::Tan(FMath::DegreesToRadians(Canvas.Player.PlayerCameraManager->GetFOVAngle() / 2)) / FMath::Max(1.0, Canvas.Area.GetSize().X);
	int32 Drawn = 0, Tried = 0, Index = -1;
	for (const FImpactPlaces::FPlace& P : Places->All())
	{
		++Index;
		if (FVector3f::DotProduct(P.Out, Below) < Horizon)
			continue;
		const FVector Out3 = X * P.Out.X + Y * P.Out.Y + Z * P.Out.Z, There = Out3 * (R + S.HillM(Out3));
		FVector2D At;
		if (P.People < PeoplePerKm / 1000 * PerPoint * FVector::Distance(There, Canvas.Eye))
			continue;
		if (Out3.Z > Crater || !Canvas.Project(There, At) || !Screen.IsInside(At) || Behind(There) || (S.IsVolcano() ? S.IsUnderAsh(Canvas.Eye, Out3 * R) : S.IsBehindCloud(Canvas.Eye + Centre, Out3 * R + Centre)))
			continue;
		if (++Tried > MostTried)
			break;
		if (!Canvas.IsFree(FBox2D(At - FVector2D(6, Least.Y / 2 + 3), At + FVector2D(12 + Least.X, Least.Y / 2 + 3))) || S.IsBehindHill(Canvas.Eye, There))
			continue;
		const FSlateFontInfo& Used = P.People > 3000000 ? Large : Small;
		if (TownSizes[Index].X <= 0)
			TownSizes[Index] = FVector2f(Canvas.Measure(Places->Shown(P), Used));
		const FVector2D Text(TownSizes[Index]), Corner = At + FVector2D(6, -Text.Y / 2);
		const FBox2D Box(FVector2D(At.X - 6, Corner.Y - 3), Corner + Text + FVector2D(6, 3));
		if (!Screen.IsInside(Box) || !Canvas.IsFree(Box))
			continue;
		Canvas.Taken.Add(Box);
		Canvas.Dot(At, 5, FLinearColor::White, &DotBrush);
		Canvas.Write(Corner, Places->Shown(P), Used, FLinearColor(1, 1, 1, 0.95f));
		if (++Drawn >= MostLabels)
			break;
	}
}

void SPlaceMarkers::DrawGroundZero(const FCanvas& Canvas) const
{
	const AImpactScene& S = Canvas.Scene;
	FVector2D At;
	if (!Canvas.OnGround(FVector::UpVector, At) || !Canvas.Area.IsInside(At))
		return;
	Canvas.Ring(At, 5.5, Ink);
	const FString Name = S.IsNuclear() ? UTF8_TO_TCHAR(S.Attack().Burst().place.c_str()) : FString();
	if (Name.IsEmpty() || !S.GetHome().Name.StartsWith(Name + TEXT(","))) // which has its own mark, with the same name
		Canvas.Label(At, !Name.IsEmpty() ? Name : S.PlaceWord());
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
	double Left = 0;
	TOptional<FVector2D> Last;
	TArray<FVector2D> Drawn;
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
				if (Canvas.Area.IsInside(Middle))
					Canvas.Dot(Middle, 4, Ink, &DotBrush), Drawn.Add(Middle);
			}
			Left -= Length;
		}
		Last = At;
	}
	double Speed = 0;
	const FVector Now = S.AsteroidAt(S.GetTime(), &Speed) - Centre;
	const auto Fast = [](double Mps) { return Num(Mps / 1000) + TEXT("\u00A0km/s"); };
	FVector2D At;
	if (S.GetSetup() != AImpactScene::ESetup::None)
	{
		if (Drawn.Num() > 8)
			Canvas.Label(Drawn[Drawn.Num() / 2], Say(TEXT("{0}, coming down at {1}°"), {Fast(S.GetScenario().speedMps), Num(S.GetScenario().angleDeg)}));
	}
	else if (Now.Size() - R > 2 * S.GetScenario().diameterM && InView(Now, At))
	{
		const double Across = S.GetScenario().diameterM * 1.1 / FVector::Distance(Now, Canvas.Eye) * Canvas.Area.GetSize().Y * 0.87; // about, for this lens
		Canvas.Ring(At, FMath::Max(8.0, Across), Ink);
		Canvas.Label(At, Say(TEXT("{0} up, {1}"), {Metres(Now.Size() - R), Fast(Speed)}), FMath::Max(16.0, Across + 8));
	}
	Canvas.Layer += 4;
}

// From space a new Moon is behind the eye, which then looks at the bright side of the Earth. Whoever has just brought it here would miss it.
void SPlaceMarkers::DrawMoon(const FCanvas& Canvas) const
{
	const AImpactScene& S = Canvas.Scene;
	if (FVector::DotProduct(S.ToMoon() * S.MoonAway() - Canvas.Eye, Canvas.Eye) < 0)
		return;
	const FString Words = Say(TEXT("The Moon is behind you"));
	Canvas.Write(FVector2D(Canvas.Area.GetCenter().X - Canvas.Measure(Words, Font(14)).X / 2, Canvas.Area.Min.Y + 20), Words, Font(14));
	Canvas.Layer += 2;
}

void SPlaceMarkers::DrawObserver(const FCanvas& Canvas) const
{
	const AImpactScene& S = Canvas.Scene;
	const FVector Up = S.ObserverOut();
	FVector2D At;
	if (!Canvas.Rig.IsAtHome())
	{
		FString Town = ImpactText::SayPlace(S.GetHome().Name), Rest;
		if (Town.Contains(TEXT("°")) || Town.IsEmpty())
			Town = Say(TEXT("You"));
		else
			Town.Split(TEXT(","), &Town, &Rest);
		// Somebody who has not said where they are is only shown where they are asked about it.
		if ((!S.GetHome().Name.IsEmpty() || S.GetSetup() == AImpactScene::ESetup::None) && Canvas.OnGround(Up, At) && Canvas.Area.IsInside(At))
		{
			Canvas.Dot(At, 16, You, &ImpactUi::FLook::Get().Pin);
			Canvas.Taken.Add(FBox2D(At - 9, At + 9));
			Canvas.Label(At, Town, 15);
		}
	}
	else
	{
		// From there, the way to look. A star is up in the sky, if it is to be seen at all.
		if (S.IsStar())
		{
			const double Fades = S.Shine().Scenario().seconds;
			if (FVector::DotProduct(FVector::UpVector, Up) > 0 && S.GetTime() >= 0 && S.GetTime() < 3 * Fades + 3 && Canvas.Project(Canvas.Eye + FVector::UpVector * 1e7, At) && Canvas.Area.IsInside(At))
				Canvas.Label(At, Say(TEXT("The star")), 22);
			Canvas.Layer += 4;
			return;
		}
		if (S.IsWarmth())
		{
			const TPair<impact::Orb, FString> Two[] = {{impact::Orb::Sun, Say(TEXT("Sun"))}, {impact::Orb::Visitor, Say(TEXT("The other star"))}};
			const AImpactScene::FLamps Now = S.Lamps();
			for (const TPair<impact::Orb, FString>& One : Two)
			{
				const FVector Lamp = S.ToLamp(One.Key);
				const double Share = One.Key == impact::Orb::Sun ? Now.Sun : Now.Star;
				if (S.Warm() && Share > 1e-9 && FVector::DotProduct(Lamp, Up) > 0 && Canvas.Project(Canvas.Eye + Lamp * 1e7, At) && Canvas.Area.IsInside(At))
					Canvas.Label(At, One.Value, 26);
			}
			Canvas.Layer += 4;
			return;
		}
		// The lights cannot be missed, and by day there is nothing to look for. Nor is there when the sea comes from all sides.
		if (S.IsSolar() || S.IsStill() || S.IsMoon())
			return;
		const FVector Way = FVector::VectorPlaneProject(FVector::UpVector - Up, Up).GetSafeNormal();
		if (!Way.IsZero() && Canvas.Project(Canvas.Eye + Way * 1000, At) && Canvas.Area.IsInside(At))
		{
			Canvas.Line({At + FVector2D(0, 34), At + FVector2D(0, 10)}, Ink);
			Canvas.Line({At + FVector2D(-6, 17), At + FVector2D(0, 10), At + FVector2D(6, 17)}, Ink);
			Canvas.Label(At + FVector2D(0, 24), S.IsNuclear() || (S.IsRock() && S.Sim().summary().outcome == impact::Outcome::Airburst) ? Say(TEXT("The explosion is {0} that way"), {Metres(S.ObserverM)}) : S.IsQuake() ? Say(TEXT("The earthquake starts {0} that way"), {Metres(S.ObserverM)}) : S.IsVolcano() ? Say(TEXT("The volcano is {0} that way"), {Metres(S.ObserverM)}) : Say(TEXT("The impact is {0} that way"), {Metres(S.ObserverM)}));
			// Or a black picture would look like a fault.
			const impact::VolcanoHere* Ash = S.IsVolcano() ? S.VolcanoAtHome() : nullptr;
			if (const bool bAsh = Ash && S.GetTime() > Ash->darkFrom && S.GetTime() < Ash->darkUntil; bAsh || S.IsDarkUnderPlume())
			{
				const FString Words = bAsh ? Say(TEXT("As dark as night under the ash")) : Say(TEXT("As dark as night under the cloud"));
				Canvas.Write(FVector2D(Canvas.Area.GetCenter().X - Canvas.Measure(Words, Font(15, true)).X / 2, At.Y - 90), Words, Font(15, true));
			}
		}
	}
	Canvas.Layer += 4;
}

// What the white dome is that stands around an explosion in damp air for a few seconds.
void SPlaceMarkers::DrawFog(const FCanvas& Canvas) const
{
	const impact::CloudFilm* Film = Canvas.Scene.GetCloud()->GetFilm();
	const impact::CloudFilm::Frame Frame = Film ? Film->between(Film->frameAt(Canvas.Scene.SinceCloud())) : impact::CloudFilm::Frame();
	FVector2D At;
	if (Frame.fogRadiusM <= 0 || (Canvas.Scene.bLookFromHome && Canvas.Scene.bShowClouds && Canvas.Scene.GetCover() == FImpactSky::ECover::Overcast)) // which hides it
		return;
	const FString Words = Say(TEXT("Fog, because the air cools behind the blast"));
	// Whoever stands in it sees nothing but white.
	if (Canvas.Scene.bLookFromHome && Canvas.Scene.ObserverM < Frame.fogRadiusM)
		Canvas.Label(FVector2D(Canvas.Area.GetCenter().X - Canvas.Measure(Words, Font(15, true)).X / 2, Canvas.Area.Min.Y + 0.45 * Canvas.Area.GetSize().Y), Words, 0);
	else if (Canvas.Project(FVector::UpVector * (R + 1.1 * FMath::Max(Frame.fogTopM, Frame.cloudTopM)), At) && Canvas.Area.IsInside(At))
		Canvas.Label(At, Words, 0);
}

// Which of the rings a place is in, the smallest first, up to three of them.
static FString RingsAround(const AImpactScene& Scene, const FVector& Place)
{
	TArray<TPair<double, FString>> In;
	const FVector Side = FVector::CrossProduct(Place, FMath::Abs(Place.Z) < 0.9 ? FVector::UpVector : FVector::ForwardVector).GetSafeNormal(), Ahead = FVector::CrossProduct(Side, Place);
	ForEachEdge(Scene, [&](const impact::Zone& Zone, TConstArrayView<TArray<FVector3f>> Lines) {
		// A line round it turns through a whole circle, seen from there.
		double Turned = 0;
		for (const TArray<FVector3f>& Line : Lines)
			for (int32 i = 0; i < Line.Num(); ++i)
			{
				const FVector A(Line[i]), B(Line[(i + 1) % Line.Num()]);
				Turned += FMath::FindDeltaAngleRadians(FMath::Atan2(FVector::DotProduct(A, Side), FVector::DotProduct(A, Ahead)), FMath::Atan2(FVector::DotProduct(B, Side), FVector::DotProduct(B, Ahead)));
			}
		// Seen from the far side of the Earth it does so as well.
		const bool bNear = Lines.Num() && Lines[0].Num() && (Zone.radiusM > UE_DOUBLE_HALF_PI * R || FVector::DotProduct(FVector(Lines[0][0]), Place) > 0);
		if (bNear && FMath::Abs(Turned) > UE_DOUBLE_PI)
			In.Add({Zone.radiusM, Say(Zone.name)});
	});
	In.Sort([](const TPair<double, FString>& A, const TPair<double, FString>& B) { return A.Key < B.Key; });
	FString Text;
	for (int32 i = 0; i < FMath::Min(In.Num(), 3); ++i)
		Text = i ? List(Text, In[i].Value) : In[i].Value;
	return Text;
}

// What is under the pointer: the value of a coloured map, the rings around it, or the place that a click would choose.
void SPlaceMarkers::DrawPointer(const FCanvas& Canvas) const
{
	const AImpactScene& S = Canvas.Scene;
	FVector2D Mouse;
	double Latitude, Longitude;
	const bool bChoosing = S.bPlacing || S.bPickingHome;
	const bool bRings = S.bShowRings && !S.IsOverlayOn() && !S.bNothingYet && S.GetSetup() == AImpactScene::ESetup::None && !S.Zones().empty();
	if (const TOptional<UImpactCloud::FReading> Found = Canvas.Player.IsDragging() ? TOptional<UImpactCloud::FReading>() : Canvas.Player.InsideUnderCursor(); Found && Canvas.Player.Pointer(Mouse))
	{
		const impact::Inside What = *S.GetCloud()->Chosen;
		DrawTag(Canvas, Mouse, ImpactText::Write(What, Found->Is.of(What)), TEXT("   ") + Say(TEXT("{0} up"), {ImpactText::Rough(Found->HeightM)}), FString());
		return;
	}
	if (!Canvas.Rig.IsMap() || !(bChoosing || S.IsOverlayOn() || bRings) || Canvas.Player.IsDragging() || !Canvas.Player.IsOverPicture() || !Canvas.Player.Pointer(Mouse) || !Canvas.Player.PlaceUnderCursor(Latitude, Longitude))
		return;
	FString Loud, Rest, Dead;
	if (bChoosing || bRings)
	{
		if (PointedAt != FVector2D(Latitude, Longitude))
			PointedName = ImpactText::SayPlace(AImpactScene::NameOf(Latitude, Longitude));
		PointedAt = FVector2D(Latitude, Longitude);
		Loud = PointedName;
		if (const FString Around = bChoosing ? FString() : RingsAround(S, S.FromEarth(FRotator(Latitude, Longitude, 0).Vector())); !Around.IsEmpty())
			Rest = TEXT("   ") + Around;
	}
	else
	{
		const UImpactOverlay& Over = *S.GetOverlay();
		if (const std::optional<impact::Reading> Found = Over.At(S, Latitude, Longitude))
		{
			Loud = ImpactText::Write(*Over.Chosen, Found->value);
			if (*Found->meaning)
				Rest = TEXT("   ") + Say(Found->meaning, {FMath::RoundToInt32(Found->amount)});
			// What has become of them by now.
			if (const TOptional<FImpactFolk::FHere> Them = Over.Chosen == impact::Layer::People ? Over.GetFolk().At(S, Latitude, Longitude, Over.bNow) : TOptional<FImpactFolk::FHere>())
				for (const bool bDead : {true, false})
					if (const int32 Share = FMath::RoundToInt32(100 * (bDead ? Them->Killed : Them->Hurt)))
						Rest += TEXT("   ") + (bDead ? Say(TEXT("{0}% killed"), {Share}) : Say(TEXT("{0}% hurt"), {Share}));
		}
		// The colours of a tsunami are for the open sea, but what is deadly is how high it comes on land.
		if (const double Shore = Over.ShoreAt(Latitude, Longitude); Shore >= 0.1)
		{
			const FString OnShore = Say(TEXT("{0} on shore"), {ImpactText::Write(*Over.Chosen, Shore)});
			(Loud.IsEmpty() ? Loud : Rest) = Loud.IsEmpty() ? OnShore : TEXT("   ") + OnShore;
		}
		Dead = ImpactText::Deadly(Over.HarmAt(S, Latitude, Longitude));
	}
	if (!Loud.IsEmpty())
		DrawTag(Canvas, Mouse, Loud, Rest, Dead);
}

// A white tag beside the pointer.
void SPlaceMarkers::DrawTag(const FCanvas& Canvas, const FVector2D& Mouse, const FString& Loud, const FString& Rest, const FString& Dead) const
{
	const FSlateFontInfo Bold = Font(15, true), Plain = Font(15);
	const FVector2D First = Canvas.Measure(Loud, Bold), Second = Rest.IsEmpty() ? FVector2D::ZeroVector : Canvas.Measure(Rest, Plain);
	const double Third = Dead.IsEmpty() ? 0 : Canvas.Measure(Dead, Bold).X + 20;
	const FVector2D Size(First.X + Second.X + 20 + Third, First.Y + 12), At = Canvas.Local(Mouse);
	FVector2D Corner = At + FVector2D(16, 14);
	const FBox2D Usual(Corner, Corner + Size);
	if (Usual.Max.X > Canvas.Area.Max.X - 4 || Cards(Canvas.Geometry).ContainsByPredicate([&Usual](const FBox2D& Card) { return Card.Intersect(Usual); }))
		Corner.X = FMath::Max(Canvas.Area.Min.X + 4, At.X - 12 - Size.X);
	if (Corner.Y + Size.Y > Canvas.Area.Max.Y - 4)
		Corner.Y = At.Y - 10 - Size.Y;
	Canvas.Layer += 4; // over everything else
	Canvas.Box(FBox2D(Corner, Corner + Size), Ink);
	Canvas.Write(Corner + FVector2D(10, 6), Loud, Bold, Hex(0x111111), 1, false);
	if (!Rest.IsEmpty())
		Canvas.Write(Corner + FVector2D(10 + First.X, 6), Rest, Plain, Hex(0x111111), 1, false);
	if (!Dead.IsEmpty()) // in the red of the other places where people die
	{
		Canvas.Box(FBox2D(Corner + FVector2D(Size.X - Third, 0), Corner + Size), Hex(0xb3261e), 1);
		Canvas.Write(Corner + FVector2D(Size.X - Third + 10, 6), Dead, Bold, FLinearColor::White, 2, false);
	}
	Canvas.Layer += 2;
}
