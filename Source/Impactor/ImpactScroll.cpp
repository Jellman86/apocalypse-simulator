#include "ImpactScroll.h"

#include "ImpactMap.h"
#include "ImpactOcean.h"
#include "ImpactScene.h"
#include "ImpactText.h"
#include "ImpactWidgets.h"

#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"

using namespace ImpactText;

namespace
{
struct FDepth
{
	float Small, Large; // letters, in a picture 640 high
	float Strength, Speed; // units in a second
	float Beside, Above; // room around each
	float Pen; // units written in a second, or 0 for being there at once
};
constexpr FDepth Of[] = {{13, 17, 0.13f, 9, 44, 26, 0}, {21, 29, 0.36f, 18, 90, 54, 420}, {38, 58, 0.95f, 32, 70, 54, 560}};

// They look the part. Words come from the translations.
TArray<FString> SomeJokes()
{
	const auto Word = [](const FString& Text) { return TEXT("\\text{") + Text + TEXT("}"); };
	return {
		TEXT("π ≈ 3"),
		TEXT("1 + 1 = 2.0000001"),
		TEXT("\\frac{0}{0} = ?"),
		TEXT("? = 42"),
		TEXT("x = x"),
		Word(Say(TEXT("cow"))) + TEXT(" ≈ ") + Word(Say(TEXT("sphere"))),
		TEXT("\\text{lim}_{t→0}") + Word(TEXT(" ") + Say(TEXT("panic"))) + TEXT(" = ∞"),
		Word(Say(TEXT("tea"))) + TEXT(" = \\int_{3}^{4}") + Word(Say(TEXT("kettle")) + TEXT(" ")) + TEXT("dt"),
		TEXT("P(") + Word(Say(TEXT("it will be fine"))) + TEXT(") ≈ 0"),
		TEXT("\\frac{d}{dt}") + Word(Say(TEXT("insurance premium"))) + TEXT(" → ∞"),
		TEXT("a^2 + b^2 = c^2") + Word(TEXT(" (") + Say(TEXT("allegedly")) + TEXT(")")),
		TEXT("∴ ") + Word(Say(TEXT("oops"))),
	};
}

float Smooth(double T) { return static_cast<float>(FMath::SmoothStep(0.0, 1.0, T)); }

FVector3f Towards(double LatitudeDeg, double LongitudeDeg) { return FVector3f(FRotator(LatitudeDeg, LongitudeDeg, 0).Vector()); }

// Evenly spread over all land.
TArray<FVector3f> Shores()
{
	constexpr int32 Many = 13000;
	TArray<FVector3f> Out;
	for (int32 i = 0; i < Many; ++i)
	{
		const double Up = 1 - (2 * i + 1.0) / Many, Latitude = FMath::RadiansToDegrees(FMath::Asin(Up)), Longitude = FMath::UnwindDegrees(i * 137.50776405);
		if (UImpactOcean::DepthAt(Latitude, Longitude) <= 0)
			Out.Add(Towards(Latitude, Longitude));
	}
	return Out;
}

// Many soft spots of light, drawn at once.
struct FSpots
{
	const FSlateRenderTransform& Transform;
	TArray<FSlateVertex> Corners;
	TArray<SlateIndex> Order;
	void Add(FVector2f At, float Radius, const FLinearColor& Colour)
	{
		const SlateIndex First = static_cast<SlateIndex>(Corners.Num());
		const FColor Packed = Colour.ToFColor(true);
		for (int32 i = 0; i < 4; ++i)
		{
			const FVector2f To(i == 1 || i == 2 ? 1.f : 0.f, i >= 2 ? 1.f : 0.f);
			Corners.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Transform, At + (2 * To - FVector2f(1, 1)) * Radius, To, Packed));
		}
		for (const int32 i : {0, 1, 2, 0, 2, 3})
			Order.Add(First + i);
	}
	void Draw(FSlateWindowElementList& Out, int32 Layer, const FSlateBrush& Spot)
	{
		if (!Corners.IsEmpty())
			FSlateDrawElement::MakeCustomVerts(Out, Layer, FSlateApplication::Get().GetRenderer()->GetResourceHandle(Spot), Corners, Order, nullptr, 0, 0);
		Corners.Reset(), Order.Reset();
	}
};
} // namespace

void SImpactScroll::Begin(const AImpactScene& Scene, bool bSolemn)
{
	End();
	Sums = FImpactSums::About(Scene);
	bQuiet = bSolemn;
	if (!bSolemn)
		Jokes = SomeJokes();
	Dice.Initialize(static_cast<int32>(FPlatformTime::Cycles()));
	Began = FPlatformTime::Seconds();
	What = Scene.IsSolar() ? EWhat::Storm : Scene.IsStill() ? EWhat::Stops : Scene.IsPass() || Scene.IsSunlight() || Scene.IsMoon() ? EWhat::Everywhere : Scene.IsRock() ? EWhat::FromSpace : EWhat::Place;
	Where = {Scene.LatitudeDeg, Scene.LongitudeDeg}, Heading = Scene.HeadingDeg;
	Accent = Hex(bSolemn ? 0xb9c6cf : Scene.IsRock() ? 0xff9d52 : Scene.IsNuclear() ? 0xffbf5e : Scene.IsQuake() ? 0x6fd6bd : Scene.IsVolcano() ? 0xff7d4d : Scene.IsSolar() ? 0x74f0a4 : Scene.IsStar() ? 0x8fb6ff : Scene.IsPass() || Scene.IsSunlight() ? 0xffd48a : 0x74c0ff);

	static const TArray<FVector3f> Everywhere = Shores();
	Land = Everywhere;
	if (const FImpactPlaces* Places = FImpactPlaces::Get())
		for (const FImpactPlaces::FPlace& P : Places->All())
			if (P.People > 700000)
				Towns.Add(Towards(P.LatitudeDeg, P.LongitudeDeg));
	if (!Light)
	{
		constexpr int32 Size = 128;
		UTexture2D* Texture = UTexture2D::CreateTransient(Size, Size, PF_B8G8R8A8);
		FByteBulkData& Bulk = Texture->GetPlatformData()->Mips[0].BulkData;
		FColor* To = static_cast<FColor*>(Bulk.Lock(LOCK_READ_WRITE));
		for (int32 i = 0; i < Size * Size; ++i)
		{
			const float Out = FVector2f((i % Size + 0.5f) / Size - 0.5f, (i / Size + 0.5f) / Size - 0.5f).Size() * 2;
			To[i] = FColor(255, 255, 255, static_cast<uint8>(255 * FMath::Square(FMath::Clamp(1 - Out, 0.f, 1.f)) + 0.5f));
		}
		Bulk.Unlock();
		Texture->Filter = TF_Bilinear;
		Texture->NeverStream = true;
		Texture->UpdateResource();
		Light = TStrongObjectPtr<UTexture2D>(Texture);
		Spot.SetResourceObject(Texture);
		Spot.ImageSize = FDeprecateSlateVector2D(Size, Size);
		Spot.DrawAs = ESlateBrushDrawType::Image;
	}
}

void SImpactScroll::End()
{
	Sums = {};
	Jokes.Reset(), Land.Reset(), Towns.Reset();
	for (int32 i = 0; i < Depths; ++i)
		Notes[i].Reset(), Decks[i].Reset(), Waiting[i].Reset();
	Room = FVector2f::ZeroVector;
	Began = 0, RestsAt = -1, Share = 0;
}

// The formulas count from 0, then the drawings, then the jokes.
FImpactSum SImpactScroll::Next(int32 Depth, int32& Which)
{
	TArray<int32>& Deck = Decks[Depth];
	const int32 Real = Sums.Formulas.Num(), Drawn = Depth == 0 ? 0 : Sums.Drawings.Num();
	if (Deck.IsEmpty())
	{
		const auto Shuffle = [&](int32 From, int32 Many) { for (int32 i = 0; i < Many; ++i) Deck.Insert(From + i, Dice.RandRange(0, Deck.Num())); };
		Shuffle(0, Real);
		Shuffle(Real, Drawn);
		// One in seven at most, or nobody would believe any of it.
		TArray<int32> Silly;
		for (int32 i = 0; i < Jokes.Num(); ++i)
			Silly.Insert(Real + Drawn + i, Dice.RandRange(0, Silly.Num()));
		for (int32 i = 0, At = 3; i < Silly.Num() && At <= Deck.Num(); ++i, At += Dice.RandRange(6, 8))
			Deck.Insert(Silly[i], At);
	}
	if (Deck.IsEmpty())
		return {};
	// Not what is still to be seen at another depth, if there is anything else.
	int32 At = Deck.Num() - 1;
	const auto IsShown = [&](int32 One) {
		for (int32 i = 1; i < Depths; ++i)
			if (Notes[i].ContainsByPredicate([One](const FNote& N) { return N.Which == One; }))
				return true;
		return false;
	};
	while (Depth > 0 && At > 0 && IsShown(Deck[At]))
		--At;
	At = IsShown(Deck[At]) ? Deck.Num() - 1 : At;
	Which = Deck[At];
	Deck.RemoveAt(At);
	if (Which >= Real && Which < Real + Drawn)
		return Sums.Drawings[Which - Real];
	const FString& Written = Which < Real ? Sums.Formulas[Which] : Jokes[Which - Real - Drawn];
	const float Size = Dice.FRandRange(Of[Depth].Small, Of[Depth].Large) * FMath::Clamp(Room.Y / 640, 0.75f, 1.8f);
	const FImpactSum Out(Written, Size);
	const float Widest = 0.46f * Room.X;
	return Out.Size().X > Widest ? FImpactSum(Written, Size * Widest / Out.Size().X) : Out;
}

void SImpactScroll::Refill(int32 Depth, bool bEverywhere)
{
	const FDepth& D = Of[Depth];
	const FVector2f Free(D.Beside, D.Above);
	for (int32 Try = 0; Try < (bEverywhere ? 260 : 6); ++Try)
	{
		if (!Waiting[Depth])
			Waiting[Depth] = Next(Depth, WaitingIs[Depth]);
		const FVector2f Size = Waiting[Depth]->Size();
		if (Size.X <= 0)
			return;
		const FVector2f At(Dice.FRandRange(24.f, FMath::Max(25.f, Room.X - Size.X - 24)), bEverywhere ? Dice.FRandRange(0.f, Room.Y) : Room.Y + Dice.FRandRange(2.f, 60.f));
		const FBox2f Box(At - Free, At + Size + Free);
		if (Notes[Depth].ContainsByPredicate([&](const FNote& N) { return FBox2f(N.At, N.At + N.Sum.Size()).Intersect(Box); }))
			continue;
		Notes[Depth].Add({MoveTemp(*Waiting[Depth]), WaitingIs[Depth], At, bEverywhere ? 0.1 + 1.6 * Dice.FRand() : Clock() + 0.6 * Size.Y / D.Speed});
		Waiting[Depth].Reset();
	}
}

void SImpactScroll::Tick(const FGeometry& Geometry, double Now, float DeltaSeconds)
{
	SLeafWidget::Tick(Geometry, Now, DeltaSeconds);
	const FVector2f Is(Geometry.GetLocalSize());
	if (Began <= 0 || Is.X < 200 || Is.Y < 120)
		return;
	const bool bNew = !Is.Equals(Room, 1);
	Room = Is;
	const float By = FMath::Min(DeltaSeconds, 0.2f) * (RestsAt > 0 ? FMath::Lerp(1.f, 0.3f, Smooth((FPlatformTime::Seconds() - RestsAt) / 1.5)) : 1.f);
	for (int32 i = 0; i < Depths; ++i)
	{
		if (bNew)
			Notes[i].Reset(), Waiting[i].Reset();
		for (FNote& N : Notes[i])
			N.At.Y -= Of[i].Speed * By;
		Notes[i].RemoveAll([](const FNote& N) { return N.At.Y + N.Sum.Size().Y < 0; });
		Refill(i, bNew);
	}
}

// ---- The Earth -----------------------------------------------------------------------------------------------

int32 SImpactScroll::PaintEarth(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer, float Opacity) const
{
	const FVector2f Middle(Room.X * 0.5f, Room.Y * 0.5f);
	const float R = 0.335f * FMath::Min(Room.Y, Room.X);
	const double T = Clock();
	// It swings about the place that matters, or turns all the way round, or, for once, stops.
	const double Beat = FMath::Fmod(T, 9.0);
	const double Turned = What == EWhat::Stops ? 360 * (FMath::Floor(T / 9) + FMath::Min(Beat, 6.0) / 6 * (2 - FMath::Min(Beat, 6.0) / 6)) : What == EWhat::Place || What == EWhat::FromSpace ? -16 + 34 * FMath::Sin(0.14 * T) : 7 * T;
	const double Up = FMath::DegreesToRadians(FMath::Clamp(0.75 * Where.X, -48.0, 48.0)), Across = FMath::DegreesToRadians(Where.Y + Turned);
	const float SinUp = static_cast<float>(FMath::Sin(Up)), CosUp = static_cast<float>(FMath::Cos(Up)), SinAcross = static_cast<float>(FMath::Sin(Across)), CosAcross = static_cast<float>(FMath::Cos(Across));
	const FVector3f Near(CosUp * CosAcross, CosUp * SinAcross, SinUp), East(-SinAcross, CosAcross, 0), North(-SinUp * CosAcross, -SinUp * SinAcross, CosUp);
	const auto At = [&](const FVector3f& P) { return Middle + FVector2f(P | East, -(P | North)) * R; };
	const auto Fade = [&](const FLinearColor& Colour, float Strength) { return Colour.CopyWithNewOpacity(FMath::Clamp(Strength * Opacity, 0.f, 1.f)); };
	const auto Line = [&](TArray<FVector2f> Points, const FLinearColor& Colour, float Thick) {
		if (Points.Num() > 2)
			FSlateDrawElement::MakeLines(Out, Layer, Geometry.ToPaintGeometry(), MoveTemp(Points), ESlateDrawEffect::NoPixelSnapping, Colour, true, Thick);
	};
	// A line on the ground, as far as it is on this side.
	const auto OnGround = [&](TFunctionRef<FVector3f(float)> Point, int32 Steps, const FLinearColor& Colour, float Strength, float Thick) {
		TArray<FVector2f> Now;
		for (int32 i = 0; i <= Steps; ++i)
		{
			const FVector3f P = Point(static_cast<float>(i) / Steps);
			if ((P | Near) > 0.02f)
				Now.Add(At(P));
			if ((P | Near) <= 0.02f || i == Steps)
				Line(MoveTemp(Now), Fade(Colour, Strength), Thick), Now.Reset();
		}
	};
	const auto Around = [&](const FVector3f& Pole, float Degrees, const FLinearColor& Colour, float Strength, float Thick) {
		const FVector3f X = FVector3f::CrossProduct(Pole, FMath::Abs(Pole.Z) < 0.9f ? FVector3f(0, 0, 1) : FVector3f(1, 0, 0)).GetSafeNormal(), Y = FVector3f::CrossProduct(Pole, X);
		const float A = FMath::DegreesToRadians(Degrees), Wide = FMath::Sin(A), Far = FMath::Cos(A);
		OnGround([&](float Share_) { return Pole * Far + (X * FMath::Cos(2 * PI * Share_) + Y * FMath::Sin(2 * PI * Share_)) * Wide; }, 72, Colour, Strength, Thick);
	};
	const auto Circle = [&](float Radius, float From, float To, const FLinearColor& Colour, float Thick) {
		TArray<FVector2f> Points;
		const int32 Steps = FMath::Max(2, FMath::CeilToInt32(150 * (To - From)));
		for (int32 i = 0; i <= Steps; ++i)
		{
			const float A = 2 * PI * FMath::Lerp(From, To, static_cast<float>(i) / Steps);
			Points.Add(Middle + FVector2f(FMath::Sin(A), -FMath::Cos(A)) * Radius);
		}
		Line(MoveTemp(Points), Colour, Thick);
	};
	const FLinearColor Cold = Hex(0x86b4d6), Gold = Hex(0xffdca6);
	const FVector3f Sun = (0.75f * Near - 0.7f * East + 0.55f * North).GetSafeNormal();
	const auto Lit = [&](const FVector3f& P) { return FMath::Clamp(0.35f + 0.75f * (P | Sun), 0.2f, 1.f); };
	FSpots Spots{Geometry.GetAccumulatedRenderTransform()};

	// The light around it, and its lines.
	Spots.Add(Middle, 2.3f * R, Fade(Accent, bQuiet ? 0.05f : 0.10f));
	Spots.Add(Middle + FVector2f(-0.12f, -0.1f) * R, 1.6f * R, Fade(Hex(0x3d7fb8), 0.30f));
	Spots.Draw(Out, Layer++, Spot);
	Circle(R, 0, 1, Fade(Cold, 0.55f), 1.4f);
	Circle(R + 2.5f, 0, 1, Fade(Cold, 0.14f), 4);
	for (int32 i = 0; i < 12; ++i)
		OnGround([&](float Along) { return Towards(-80 + 160 * Along, 30 * i); }, 40, Cold, 0.10f, 1);
	for (const float Latitude : {-60.f, -30.f, 0.f, 30.f, 60.f})
		Around(FVector3f(0, 0, 1), 90 - Latitude, Cold, 0.10f, 1);
	++Layer;

	// The land as points, faintly through the ball where they are on the far side, and the large towns as lights.
	const float Dot = FMath::Max(1.6f, R / 125);
	for (const FVector3f& P : Land)
		if (const float Facing = P | Near; Facing > 0 || Facing < -0.25f)
			Spots.Add(At(P), Dot, Fade(Cold, Facing > 0 ? Lit(P) : 0.10f));
	for (const FVector3f& P : Towns)
		if (const float Facing = P | Near; Facing > 0)
			Spots.Add(At(P), 1.9f * Dot, Fade(Gold, 0.45f + 0.5f * Facing));
	Spots.Draw(Out, Layer++, Spot);

	const FVector3f Place = Towards(Where.X, Where.Y);
	const bool bPlace = What == EWhat::Place || What == EWhat::FromSpace;
	constexpr double Period = 3.6;
	const double Phase = FMath::Fmod(T, Period) / Period, Falls = What == EWhat::FromSpace ? 0.4 : 0; // of each period
	if (bPlace && (Place | Near) > 0)
	{
		if (What == EWhat::FromSpace) // the way in, and somebody on it
		{
			const FVector3f N = Towards(Where.X + 90, Where.Y), E = FVector3f::CrossProduct(N, Place);
			const double A = FMath::DegreesToRadians(Heading);
			const FVector3f Back = -(N * static_cast<float>(FMath::Cos(A)) - E * static_cast<float>(FMath::Sin(A)));
			const auto Along = [&](float Far) { const float Angle = 0.75f * Far; return At((Place * FMath::Cos(Angle) + Back * FMath::Sin(Angle)) * (1 + 0.75f * Far)); };
			for (int32 i = 1; i < 26; ++i)
				Spots.Add(Along(i / 25.f), 1.7f * Dot, Fade(Accent, 0.55f * (1 - i / 28.f)));
			if (Phase < Falls)
			{
				const float Is = static_cast<float>(1 - Phase / Falls);
				for (int32 i = 0; i < 9; ++i)
					Spots.Add(Along(FMath::Min(1.f, Is + 0.016f * i)), (i ? 5.f - 0.4f * i : 9.f) * Dot / 1.5f, Fade(i ? Accent : Ink, i ? 0.6f - 0.06f * i : 1.f));
			}
		}
		if (!bQuiet)
			for (const double Behind : {0.0, 0.14, 0.28})
				if (const double Is = (Phase - Falls - Behind) / (1 - Falls - 0.28); Is > 0 && Is < 1)
					Around(Place, static_cast<float>(2 + 34 * FMath::Sqrt(Is)), Accent, static_cast<float>((1 - Is) * (1 - Behind)), 2.6f);
		Spots.Add(At(Place), 15 * Dot, Fade(Accent, 0.65f + 0.2f * static_cast<float>(FMath::Sin(4 * T))));
		Spots.Add(At(Place), 3.6f * Dot, Fade(Ink, 1));
		Spots.Draw(Out, Layer++, Spot);
	}
	else if (What == EWhat::Storm)
		for (const double Pole : {1.0, -1.0})
			for (int32 i = 0; i < 4; ++i) // rings of lights around the poles of the magnet
				Around(Towards(80.7 * Pole, Pole > 0 ? -72.7 : 107.3), static_cast<float>(19 + 5 * i + 3 * FMath::Sin(0.9 * T + i)), Accent, static_cast<float>(0.55 - 0.1 * i + 0.15 * FMath::Sin(1.7 * T + 2 * i)), 2.5f - 0.4f * i);
	++Layer;

	// How far the work has got.
	const float Ring = 1.17f * R, Done = static_cast<float>(FMath::Clamp(Share, 0.0, 1.0));
	Circle(Ring, 0, 1, Fade(Ink, 0.13f), 1.5f);
	if (Done > 0.004f)
		Circle(Ring, 0, Done, Fade(Ink, 0.95f), 3);
	for (int32 i = 0; i < 100; ++i)
	{
		const float A = 2 * PI * i / 100, Long = i % 25 == 0 ? 13.f : i % 5 == 0 ? 9.f : 5.f;
		const FVector2f Out_(FMath::Sin(A), -FMath::Cos(A));
		FSlateDrawElement::MakeLines(Out, Layer, Geometry.ToPaintGeometry(), TArray<FVector2f>{Middle + Out_ * (Ring + 8), Middle + Out_ * (Ring + 8 + Long)}, ESlateDrawEffect::NoPixelSnapping, i < 100 * Done ? Fade(Accent, 0.95f) : Fade(Ink, 0.16f), true, 1.2f);
	}
	if (Done > 0.004f && Done < 1)
	{
		Spots.Add(Middle + FVector2f(FMath::Sin(2 * PI * Done), -FMath::Cos(2 * PI * Done)) * Ring, 13, Fade(Accent, 0.9f));
		Spots.Draw(Out, ++Layer, Spot);
	}
	return Layer + 1;
}

// ---- All of it -----------------------------------------------------------------------------------------------

float SImpactScroll::Clear(int32 Depth, const FNote& Note) const
{
	float Least = 1;
	const FVector2f End = Note.At + Note.Sum.Size();
	for (int32 i = Depth + 1; i < Depths; ++i)
		for (const FNote& N : Notes[i])
		{
			const FVector2f Its = N.At + N.Sum.Size();
			const float Apart = FMath::Max(FMath::Max(N.At.X - End.X, Note.At.X - Its.X), FMath::Max(N.At.Y - End.Y, Note.At.Y - Its.Y));
			Least = FMath::Min(Least, FMath::Lerp(1.f, 0.14f + 0.86f * FMath::SmoothStep(-8.f, 26.f, Apart), Smooth((Clock() - N.From) / 0.7)));
		}
	return Least;
}

int32 SImpactScroll::PaintNotes(int32 Depth, const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer, float Opacity) const
{
	const FDepth& D = Of[Depth];
	FSpots Pen{Geometry.GetAccumulatedRenderTransform()};
	for (const FNote& N : Notes[Depth])
	{
		const FVector2f Size = N.Sum.Size();
		const double Since = Clock() - N.From;
		if (Since <= 0 || N.At.Y > Room.Y)
			continue;
		const float Leaves = FMath::Clamp((N.At.Y + 0.7f * Size.Y) / 60, 0.f, 1.f) * Clear(Depth, N);
		if (D.Pen <= 0)
		{
			N.Sum.Paint(Out, Layer, Geometry, N.At, Hex(0xa9c4da).CopyWithNewOpacity(Opacity * D.Strength * Smooth(Since / 0.6) * Leaves));
			continue;
		}
		// Written with light, which cools down.
		const float Written = static_cast<float>(Since * D.Pen / Size.X), Cools = Smooth((Since - 0.6 * Size.X / D.Pen) / 1.8);
		const float Strength = Opacity * FMath::Lerp(FMath::Min(1.f, 1.5f * D.Strength), D.Strength, Cools) * Leaves;
		const FLinearColor Found = FMath::Lerp(Accent, Ink, 0.15f).CopyWithNewOpacity(Strength);
		N.Sum.Paint(Out, Layer, Geometry, N.At, FMath::Lerp(Accent, Ink, Cools).CopyWithNewOpacity(Strength), Written, &Found);
		if (Written < 1.04f)
			for (const float Wide : {0.9f, 0.28f})
				Pen.Add(N.At + FVector2f(Written * Size.X, (0.5f + 0.16f * static_cast<float>(FMath::Sin(23 * Since))) * Size.Y), Wide * FMath::Min(Size.Y, 60.f), (Wide > 0.5f ? Accent : Ink).CopyWithNewOpacity(Opacity * D.Strength * (Wide > 0.5f ? 0.55f : 1.f)));
	}
	Pen.Draw(Out, Layer + 1, Spot);
	return Layer + 2;
}

int32 SImpactScroll::OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool) const
{
	const float Opacity = Style.GetColorAndOpacityTint().A, Rests = RestsAt > 0 ? Smooth((FPlatformTime::Seconds() - RestsAt) / 1.5) : 0.f;
	if (Began <= 0 || Opacity <= 0 || Room.X <= 0)
		return Layer;
	FSlateDrawElement::MakeGradient(Out, Layer++, Geometry.ToPaintGeometry(), {FSlateGradientStop(FVector2D::ZeroVector, Hex(0x0a0d12).CopyWithNewOpacity(Opacity)), FSlateGradientStop(FVector2D(Room), Hex(0x161615).CopyWithNewOpacity(Opacity))}, Orient_Horizontal);
	const float Quieter = FMath::Lerp(1.f, 0.4f, Rests);
	Layer = PaintNotes(0, Geometry, Out, Layer, Opacity * Quieter);
	Layer = PaintEarth(Geometry, Out, Layer, Opacity * Smooth(Clock() / 0.8));
	Layer = PaintNotes(1, Geometry, Out, Layer, Opacity * Quieter);
	return PaintNotes(2, Geometry, Out, Layer, Opacity * Quieter);
}
