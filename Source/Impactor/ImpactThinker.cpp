#include "ImpactThinker.h"

#include "ImpactText.h"
#include "ImpactWidgets.h"

#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Rendering/DrawElements.h"

namespace
{
constexpr float SheetWide = 1600, SheetHigh = 1000;
const FVector2f Eye(744, 386), Hinge(700, 612), Neck(600, 650), Elbow(752, 950), Browline(752, 290);

// How it is seen, and what it makes of it, a few seconds at a time and with nothing in between.
struct FShot
{
	FVector2f Middle; // of the picture, on the sheet
	float Zoom, Turn; // degrees
	FVector2f Look;	  // -1 to 1
	float Squint, Brow, Mutter, Reach;
	float Clear; // how much room the formulas leave around the eye, in eyes
};
const FShot Shots[] = {
	{{800, 520}, 1.0f, 0, {0.7f, -0.5f}, 0.10f, 0.6f, 0.35f, 1.0f, 1.0f},
	{{800, 430}, 1.5f, 0, {-0.8f, -0.8f}, 0.0f, 1.0f, 0.0f, 0.0f, 1.1f},
	{{770, 385}, 2.3f, 0, {0.2f, 0.1f}, 0.62f, -0.5f, 0.0f, 0.0f, 1.0f},
	{{860, 470}, 1.35f, 7, {0.5f, 0.9f}, 0.25f, -0.2f, 1.0f, 0.0f, 1.0f},
};
constexpr double ShotLasts = 3.7, PageLasts = 9;

FSlateRenderTransform Move(FVector2f By) { return FSlateRenderTransform(By); }
FSlateRenderTransform Around(FVector2f Pivot, float Degrees, float Taller = 1)
{
	return Concatenate(FSlateRenderTransform(-Pivot), FSlateRenderTransform(FScale2D(1, Taller)), FSlateRenderTransform(FQuat2D(FMath::DegreesToRadians(Degrees))), FSlateRenderTransform(Pivot));
}
float Smooth(double T) { return static_cast<float>(FMath::SmoothStep(0.0, 1.0, T)); }

// Somewhere between -1 and 1, and somewhere else a moment later, as eyes do it: quickly, and then they stay.
FVector2f Glance(double T)
{
	const auto Spot = [](int32 i) { const FRandomStream R(971 * i + 13); return FVector2f(R.FRandRange(-1, 1), R.FRandRange(-1, 1)); };
	const double Beat = T / 0.85;
	const int32 i = FMath::FloorToInt32(Beat);
	return FMath::Lerp(Spot(i), Spot(i + 1), Smooth((Beat - i) / 0.12));
}
} // namespace

double SImpactThinker::Long() const { return bSomebody ? ShotLasts : PageLasts; }

void SImpactThinker::Begin(const AImpactScene& Scene, bool bWithSomebody)
{
	bSomebody = bWithSomebody;
	Sums = FImpactSums::About(Scene);
	Began = FPlatformTime::Seconds(), RestsAt = -1;
	Shot = -1;
	Deck.Reset();
	Notes.Reset();
	Dice.Initialize(FPlatformTime::Cycles());
	if (!bSomebody || !Layers.IsEmpty())
		return;
	const FString Folder = FPaths::ProjectContentDir() / TEXT("Interface");
	TArray<FString> Lines;
	FFileHelper::LoadFileToStringArray(Lines, *(Folder / TEXT("Thinker.tsv")));
	for (const FString& Line : Lines)
	{
		TArray<FString> Parts;
		if (Line.ParseIntoArray(Parts, TEXT("\t")) != 5)
			continue;
		UTexture2D* Picture = FImageUtils::ImportFileAsTexture2D(Folder / FString::Printf(TEXT("Thinker_%s.png"), *Parts[0]));
		if (!Picture)
			continue;
		FLayer& L = Layers.AddDefaulted_GetRef();
		L.Name = FName(Parts[0]);
		L.At = {FCString::Atof(*Parts[1]), FCString::Atof(*Parts[2])}, L.Size = {FCString::Atof(*Parts[3]), FCString::Atof(*Parts[4])};
		L.Picture = TStrongObjectPtr<UTexture2D>(Picture);
		L.Brush.SetResourceObject(Picture);
		L.Brush.ImageSize = FDeprecateSlateVector2D(L.Size);
		L.Brush.DrawAs = ESlateBrushDrawType::Image;
	}
	bSomebody = !Layers.IsEmpty(); // the formulas do without
}

void SImpactThinker::End()
{
	Layers.Reset();
	Notes.Reset();
	Sums = {};
}

// ---- The formulas --------------------------------------------------------------------------------------------

// Throws them on the air for one shot, large ones and small ones, and none across another or over the eye.
void SImpactThinker::Lay(const FVector2f& Room, int32 Which)
{
	Notes.Reset();
	LaidFor = Room;
	if (Sums.Formulas.IsEmpty() || Room.X < 200 || Room.Y < 150)
		return;
	TArray<FBox2f> Taken;
	if (bSomebody)
	{
		const FShot& S = Shots[Which % UE_ARRAY_COUNT(Shots)];
		const float Scale = S.Zoom * FMath::Max(Room.X / SheetWide, Room.Y / SheetHigh);
		const FVector2f Middle = Room / 2 + (Eye - S.Middle) * Scale, Half = FVector2f(78, 70) * Scale * S.Clear;
		Taken.Add(FBox2f(Middle - Half, Middle + Half));
	}
	const float Tall = FMath::Clamp(Room.Y / 640, 0.75f, 1.8f);
	static constexpr float Sizes[] = {56, 42, 34, 30, 26, 24, 38, 22, 28, 24, 20, 32, 22};
	const auto Put = [&](FImpactSum Sum, float Near) {
		const FVector2f Size = Sum.Size();
		for (int32 Try = 0; Try < 60; ++Try)
		{
			const FVector2f At(Dice.FRandRange(16.f, FMath::Max(17.f, Room.X - Size.X - 16)), Dice.FRandRange(14.f, FMath::Max(15.f, Room.Y - Size.Y - 14)));
			const FBox2f Box(At - FVector2f(16, 9), At + Size + FVector2f(16, 9));
			if (Taken.ContainsByPredicate([&](const FBox2f& T) { return T.Intersect(Box); }))
				continue;
			Taken.Add(Box);
			// Away from the middle, the nearer the faster, as when a camera moves in.
			const FVector2f Off = At + Size / 2 - Room / 2;
			Notes.Add({MoveTemp(Sum), At, Off * (bSomebody ? 0.008f + 0.022f * Near : 0.004f), bSomebody ? 0.5f + 0.5f * Near : 0.42f + 0.4f * Near, (bSomebody ? 0.09 : 0.35) * Notes.Num(), Dice.FRand() < 0.6f});
			return true;
		}
		return false;
	};
	for (int32 i = 0; i < FMath::Min(2, Sums.Drawings.Num()); ++i)
		Put(Sums.Drawings[(2 * Which + i) % Sums.Drawings.Num()], 0.45f);
	for (int32 i = 0; i < UE_ARRAY_COUNT(Sizes); ++i)
	{
		if (Deck.IsEmpty())
			for (int32 k = 0; k < Sums.Formulas.Num(); ++k)
				Deck.Insert(k, Dice.RandRange(0, Deck.Num()));
		if (i >= Sums.Formulas.Num())
			break;
		const FString& Written = Sums.Formulas[Deck.Last()];
		float Size = Sizes[i] * Tall;
		FImpactSum Sum(Written, Size);
		if (Sum.Size().X > 0.5f * Room.X)
			Size *= 0.5f * Room.X / Sum.Size().X, Sum = FImpactSum(Written, Size);
		if (Put(MoveTemp(Sum), FMath::Clamp((Size / Tall - 18) / 34, 0.f, 1.f)) || Put(FImpactSum(Written, 18 * Tall), 0))
			Deck.Pop();
	}
}

void SImpactThinker::Tick(const FGeometry& Geometry, double Now, float DeltaSeconds)
{
	SLeafWidget::Tick(Geometry, Now, DeltaSeconds);
	if (Began <= 0 || RestsAt > 0)
		return;
	const int32 Is = FMath::FloorToInt32(Clock() / Long());
	const FVector2f Room(Geometry.GetLocalSize());
	if (Is != Shot || !Room.Equals(LaidFor, 1))
		Lay(Room, Is);
	Shot = Is;
}

// ---- Somebody ------------------------------------------------------------------------------------------------

int32 SImpactThinker::PaintSomebody(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer, float Opacity) const
{
	const FVector2f Room(Geometry.GetLocalSize());
	const bool bRests = RestsAt > 0;
	const double T = Clock(), Into = bRests ? 0 : T - Shot * ShotLasts;
	FShot S = Shots[bRests || Shot < 0 ? 0 : Shot % UE_ARRAY_COUNT(Shots)];
	if (bRests) // it has seen the button
		S.Look = {0.9f, 0.95f}, S.Squint = 0, S.Brow = 1, S.Mutter = 0, S.Reach = 0;
	const float Fit = FMath::Max(Room.X / SheetWide, Room.Y / SheetHigh), Closer = static_cast<float>(1 + 0.012 * Into);
	const auto Camera = [&](float Zoom, FVector2f Middle, float Turn) {
		return Concatenate(FSlateRenderTransform(-Middle), FSlateRenderTransform(FScale2D(Fit * Zoom)), FSlateRenderTransform(FQuat2D(FMath::DegreesToRadians(Turn))), FSlateRenderTransform(Room / 2));
	};
	const FSlateRenderTransform Near = Camera(S.Zoom * Closer, S.Middle, S.Turn);
	const FVector2f Centre(SheetWide / 2, SheetHigh / 2);
	const FSlateRenderTransform Far = Camera(1.12f + 0.25f * (S.Zoom - 1) + 0.09f * FMath::Abs(S.Turn) / 7 + 0.004f * static_cast<float>(Into), Centre + 0.1f * (S.Middle - Centre), S.Turn * 0.6f);
	const auto Draw = [&](const TCHAR* Name, const FSlateRenderTransform& On, float Light = 0.86f) {
		if (const FLayer* L = Layers.FindByPredicate([Name](const FLayer& One) { return One.Name == Name; }))
			FSlateDrawElement::MakeBox(Out, Layer++, Geometry.ToPaintGeometry(L->Size, FSlateLayoutTransform(), Concatenate(Move(L->At), On), FVector2f(0, 0)), &L->Brush, ESlateDrawEffect::NoPixelSnapping, FLinearColor(Light, Light, Light, Opacity));
	};

	// It breathes, sways a little, and tilts its head when nothing else helps.
	const float Breath = static_cast<float>(FMath::Sin(T * 1.7));
	const FSlateRenderTransform Head = Concatenate(Around(Neck, static_cast<float>(1.1 * FMath::Sin(T * 0.9) + 0.6 * FMath::Sin(T * 2.3))), Move({0, 2.5f * Breath}), Near);
	const FSlateRenderTransform Body = Concatenate(Around({640, 1000}, 0, 1 + 0.004f * Breath), Near);
	const float Talks = S.Mutter * static_cast<float>(FMath::Max(0.0, FMath::Sin(T * 9.7) * FMath::Sin(T * 2.9) + 0.25 * FMath::Sin(T * 17)));
	const float Gapes = bRests ? 3.f : 0.8f * (1 + Breath) / 2;
	const FVector2f Looks = 0.72f * S.Look + 0.28f * Glance(T);
	const bool bShut = FMath::Fmod(T + 1.1, 4.3) < 0.13 || FMath::Fmod(T, 11.0) < 0.12;

	Draw(TEXT("Room"), Far, 0.62f);
	Draw(TEXT("Back"), Head);
	Draw(TEXT("Body"), Body);
	Draw(TEXT("Jaw"), Concatenate(Around(Hinge, Gapes + 6 * Talks), Head));
	Draw(TEXT("Head"), Head);
	if (bShut)
		Draw(TEXT("Shut"), Head);
	else
	{
		Draw(TEXT("Ball"), Head);
		Draw(TEXT("Pupil"), Concatenate(Move(Looks * FVector2f(33, 24)), Head));
		Draw(TEXT("Lid"), Concatenate(Around({744, 262}, 0, 1 + 1.1f * S.Squint), Head));
	}
	Draw(TEXT("Bag"), Concatenate(Move({0, -26 * S.Squint}), Head));
	Draw(TEXT("Brow"), Concatenate(Around(Browline, -7 * S.Brow), Move({0, -20 * S.Brow + 5 * static_cast<float>(FMath::Sin(T * 1.3))}), Head));
	Draw(TEXT("Fringe"), Head);
	// The arm reaches for the chin, as one does when one thinks, and does not get there.
	const double Tries = FMath::Fmod(Into, 1.9) / 1.9;
	const float Up = S.Reach * (Tries < 0.55 ? Smooth(Tries / 0.35) : 1 - Smooth((Tries - 0.55) / 0.25));
	Draw(TEXT("Arm"), Concatenate(Around(Elbow, -9 * Up + 1.2f * Up * static_cast<float>(FMath::Sin(T * 31))), Move({0, 34 - 40 * Up + 3 * Breath}), Near));
	return Layer;
}

int32 SImpactThinker::OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool) const
{
	const float Opacity = Style.GetColorAndOpacityTint().A;
	if (Began <= 0 || Opacity <= 0)
		return Layer;
	if (bSomebody)
		Layer = PaintSomebody(Geometry, Out, Layer, Opacity);
	// At rest they fade to where they no longer matter.
	const double At = (RestsAt > 0 ? RestsAt - Began : Clock()) - Shot * Long();
	const float Quieter = RestsAt > 0 ? FMath::Lerp(1.f, 0.22f, Smooth((FPlatformTime::Seconds() - RestsAt) / 0.8)) : 1.f;
	const float Ends = bSomebody ? 1.f : Smooth((Long() - At) / 1.2); // the next shot comes at once, and the next page slowly
	for (const FNote& N : Notes)
	{
		const double Since = At - N.From;
		if (Since <= 0)
			continue;
		const float Share = N.bWritten ? static_cast<float>(Since / (bSomebody ? 0.9 : 2.2)) : 1.f, Shown = N.bWritten ? 1.f : Smooth(Since / (bSomebody ? 0.25 : 1.2));
		N.Sum.Paint(Out, Layer, Geometry, N.At + N.Drift * static_cast<float>(At), ImpactText::Ink.CopyWithNewOpacity(Opacity * N.Strength * Shown * Quieter * Ends), Share);
	}
	return Layer + 1;
}
