#include "ImpactOrbits.h"

#include "ImpactText.h"
#include "ImpactWidgets.h"

#include "Rendering/DrawElements.h"

using namespace ImpactText;
using impact::Orb;

namespace
{
struct FLookOf
{
	Orb Which;
	const TCHAR* Name;
	uint32 Rgb;
	double Size, Years; // on the screen, and of the way behind it that is shown
};
const FLookOf Looks[] = {{Orb::Mercury, TEXT("Mercury"), 0x9c9690, 5, 0.24}, {Orb::Venus, TEXT("Venus"), 0xd8c9a0, 8, 0.6}, {Orb::Mars, TEXT("Mars"), 0xc8744e, 6, 1.8}, {Orb::Jupiter, TEXT("Jupiter"), 0xc9a784, 13, 11.5},
	{Orb::Saturn, TEXT("Saturn"), 0xcdb98a, 11, 28}, {Orb::Uranus, TEXT("Uranus"), 0x9cc6cc, 9, 60}, {Orb::Neptune, TEXT("Neptune"), 0x7f9ce0, 9, 60}, {Orb::Earth, TEXT("Earth"), 0x6fb2ff, 10, 1.0}};
constexpr double kYearDays = 365.25;
} // namespace

void SImpactOrbits::Construct(const FArguments& Args)
{
	Pass = Args._Pass;
	Days = Args._Days;
	Room = Args._Room;
	Ahead = Args._Ahead;
	SetClipping(EWidgetClipping::ClipToBounds);
}

FReply SImpactOrbits::OnMouseButtonDown(const FGeometry&, const FPointerEvent&) { return FReply::Handled().CaptureMouse(SharedThis(this)); }
FReply SImpactOrbits::OnMouseButtonUp(const FGeometry&, const FPointerEvent&) { return HasMouseCapture() ? FReply::Handled().ReleaseMouseCapture() : FReply::Unhandled(); }

FReply SImpactOrbits::OnMouseMove(const FGeometry&, const FPointerEvent& Event)
{
	if (!HasMouseCapture())
		return FReply::Unhandled();
	Turn(0.35 * Event.GetCursorDelta().X, 0.35 * Event.GetCursorDelta().Y, 0);
	return FReply::Handled();
}

void SImpactOrbits::Turn(double Yaw, double Pitch, double Closer)
{
	Turned = FMath::UnwindDegrees(Turned + Yaw);
	Raised = FMath::Clamp(Raised + Pitch, 3.0, 90.0);
	Zoom = FMath::Clamp(Zoom * FMath::Pow(1.18, -Closer), 0.05, 60.0);
}

FReply SImpactOrbits::OnMouseWheel(const FGeometry&, const FPointerEvent& Event)
{
	Turn(0, 0, Event.GetWheelDelta());
	return FReply::Handled();
}

FReply SImpactOrbits::OnMouseButtonDoubleClick(const FGeometry&, const FPointerEvent&)
{
	Reset();
	return FReply::Handled();
}

// Wide enough for the Earth and whatever it goes around, and for the star once it is near.
void SImpactOrbits::Tick(const FGeometry&, const double, const float Passed)
{
	const FImpactPass* P = Pass();
	const FImpactPass::FWay* Known = P ? P->Way() : nullptr;
	if (!Known)
		return;
	const double Now = Days(), StarAu = Known->Apart(Orb::Visitor, Orb::Earth, Now);
	const double Holder = FMath::Min(Known->Apart(Orb::Sun, Orb::Earth, Now), StarAu), Star = StarAu < 14 && P->Star().closestAu < 14 ? StarAu : 0;
	const double Wish = FMath::Clamp(1.35 * FMath::Max3(1.25, FMath::Min(Holder, 30.0), Star), 1.7, 45.0);
	Wide = Wide <= 0 ? Wish : Wide * FMath::Pow(Wish / Wide, 1 - FMath::Exp(-2.5 * Passed));
}

int32 SImpactOrbits::OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const
{
	const FVector2D Whole = Geometry.GetLocalSize();
	const ImpactUi::FLook& Brushes = ImpactUi::FLook::Get();
	FSlateDrawElement::MakeBox(Out, Layer, Geometry.ToPaintGeometry(), &Brushes.White, ESlateDrawEffect::None, FLinearColor(0.0012f, 0.0014f, 0.0022f));
	const FImpactPass* P = Pass();
	const FImpactPass::FWay* Known = P ? P->Way() : nullptr;
	const FMargin Covered = Room.Get();
	const FVector2D Middle(Covered.Left + (Whole.X - Covered.Left - Covered.Right) / 2, Covered.Top + (Whole.Y - Covered.Top - Covered.Bottom) / 2);
	const double Half = 0.5 * FMath::Max(100.0, FMath::Min(Whole.X - Covered.Left - Covered.Right, Whole.Y - Covered.Top - Covered.Bottom)), Sees = FMath::Max(Wide, 1.0) * Zoom;

	// Seen from far away. x of the ecliptic to the right and y upwards before it is turned, as on maps of the solar system: the planets
	// go round anticlockwise.
	double SinT, CosT, SinR, CosR;
	FMath::SinCos(&SinT, &CosT, FMath::DegreesToRadians(Turned));
	FMath::SinCos(&SinR, &CosR, FMath::DegreesToRadians(Raised));
	const auto Turn = [&](const FVector& V) { return FVector(V.X * CosT - V.Y * SinT, V.X * SinT + V.Y * CosT, V.Z); };
	const auto Show = [&](const FVector& V) { // true if it is in front of the eye
		const FVector T = Turn(V) / Sees;
		const double Up = T.Y * SinR + T.Z * CosR, Near = -T.Y * CosR + T.Z * SinR, Scale = Half * 5 / FMath::Max(5 - Near, 0.15);
		return TPair<FVector2D, bool>(Middle + FVector2D(T.X, -Up) * Scale, Near < 4.6);
	};
	// The stars behind are drawn. They only turn.
	FRandomStream Dice(77);
	for (int32 i = 0; i < 420; ++i)
	{
		const FVector T = Turn(Dice.GetUnitVector());
		const double Depth = T.Y * CosR - T.Z * SinR, Bright = FMath::Pow(Dice.FRand(), 4.0), Size = 1 + 1.4 * Bright;
		if (Depth < 0.2)
			continue;
		const FVector2D At = Whole / 2 + FVector2D(T.X, -(T.Y * SinR + T.Z * CosR)) / Depth * Whole.X * 0.55;
		FSlateDrawElement::MakeBox(Out, Layer + 1, Geometry.ToPaintGeometry(FVector2D(Size), FSlateLayoutTransform(At)), &Brushes.Round, ESlateDrawEffect::None, FLinearColor(1, 0.97f, 0.92f, static_cast<float>(0.12 + 0.6 * Bright)));
	}
	if (!Known)
		return Layer + 2;

	const double Now = Days(), Last = Known->Last, Holder = FMath::Min(Known->Apart(Orb::Sun, Orb::Earth, Now), Known->Apart(Orb::Visitor, Orb::Earth, Now));
	// Everything is shown as seen from the Sun, or from the other star once the Earth goes with that. The change takes a few weeks.
	const bool bLeaves = Known->Fate == impact::Fate::WithTheStar;
	const double Left = Known->Left, With = bLeaves ? FMath::SmoothStep(Left - 20, Left + 60, Now) : 0;
	const auto Centre = [&](double At) { return FMath::Lerp(Known->Place(Orb::Sun, At), Known->Place(Orb::Visitor, At), With); };
	const FVector Home = Centre(Now);
	// Alone in the dark the Earth itself is the middle.
	const double Alone = Known->Fate == impact::Fate::Alone ? FMath::SmoothStep(8.0, 30.0, Holder) : 0;
	const FVector Shift = Alone * (Known->Place(Orb::Earth, Now) - Home);
	const auto Seen = [&](Orb Which, double At) { return Known->Place(Which, At) - Centre(At) - Shift; };

	const auto Glow = [&](const FVector2D& At, double Size, const FLinearColor& Colour, int32 Up) {
		FSlateDrawElement::MakeBox(Out, Layer + Up, Geometry.ToPaintGeometry(FVector2D(Size), FSlateLayoutTransform(At - FVector2D(Size / 2))), &Brushes.Circle, ESlateDrawEffect::None, Colour);
	};
	const auto Write = [&](const FVector2D& At, const FString& Said, const FLinearColor& Colour, bool bBold = false) {
		const FSlateFontInfo Used = Font(13, bBold);
		FSlateDrawElement::MakeText(Out, Layer + 6, Geometry.ToPaintGeometry(ImpactUi::Measure(Said, Used, Geometry.Scale), FSlateLayoutTransform(At)), Said, Used, ESlateDrawEffect::None, Colour);
	};
	// A name goes to the right of its dot, or wherever else there is room for it. Those that matter come first.
	TArray<FBox2D> Written;
	const auto Label = [&](const FVector2D& At, double Size, const FString& Said, const FLinearColor& Colour, bool bBold, bool bAlways) {
		const FVector2D Room = ImpactUi::Measure(Said, Font(13, bBold), Geometry.Scale);
		const double Off = Size / 2 + 6;
		for (const FVector2D& Corner : {FVector2D(Off, -Room.Y / 2), FVector2D(-Off - Room.X, -Room.Y / 2), FVector2D(-Room.X / 2, Off), FVector2D(-Room.X / 2, -Off - Room.Y)})
		{
			const FBox2D Box(At + Corner, At + Corner + Room);
			if (Written.ContainsByPredicate([&Box](const FBox2D& Other) { return Other.Intersect(Box); }))
				continue;
			Written.Add(Box);
			Write(At + Corner, Said, Colour, bBold);
			return;
		}
		if (bAlways)
			Write(At + FVector2D(Off, -Room.Y / 2), Said, Colour, bBold);
	};
	// A way from one moment to another. It fades towards its beginning, or stands in dashes for what is still to come.
	const auto Way = [&](Orb Which, double From, double To, const FLinearColor& Colour, float Thick, bool bAhead) {
		TOptional<FVector2D> Skip; // where a gap between two dashes began
		From = FMath::Clamp(From, 0.0, Last), To = FMath::Clamp(To, 0.0, Last);
		if (To - From < 0.5)
			return;
		const int32 Steps = FMath::Clamp(FMath::CeilToInt32((To - From) / 2.5), 24, 240) * (bAhead ? 4 : 1);
		constexpr double Dash = 8, Gap = 6;
		double Gone = 0;
		TArray<FVector2D> Points;
		TArray<FLinearColor> Colours;
		const auto End = [&] {
			if (ImpactUi::HasLength(Points))
				FSlateDrawElement::MakeLines(Out, Layer + 2, Geometry.ToPaintGeometry(), Points, Colours, ESlateDrawEffect::None, FLinearColor::White, true, Thick);
			Points.Reset(), Colours.Reset();
		};
		for (int32 i = 0; i <= Steps; ++i)
		{
			const double Part = static_cast<double>(i) / Steps;
			const auto [At, bFront] = Show(Seen(Which, FMath::Lerp(From, To, Part)));
			if (!bFront)
			{
				End();
				continue;
			}
			if (bAhead)
			{
				Gone += Points.IsEmpty() ? 0 : (At - Points.Last()).Size();
				if (Gone > Dash + Gap || (Points.Num() > 1 && Gone > Dash))
				{
					End();
					Skip = At, Gone = 0;
				}
				if (Skip && (At - *Skip).Size() < Gap)
					continue;
				Skip.Reset();
			}
			Points.Add(At);
			Colours.Add(Colour.CopyWithNewOpacity(Colour.A * static_cast<float>(bAhead ? 0.55 * (1 - Part) : 0.06 + 0.94 * Part * Part)));
		}
		End();
	};

	struct FDot
	{
		FVector2D At;
		const FLookOf* Of;
	};
	TArray<FDot> Dots;
	for (const FLookOf& L : Looks)
	{
		const FLinearColor Colour = Hex(L.Rgb);
		const bool bEarth = L.Which == Orb::Earth;
		Way(L.Which, Now - L.Years * kYearDays, Now, Colour.CopyWithNewOpacity(bEarth ? 1 : 0.6f), bEarth ? 2.4f : 1.4f, false);
		if (bEarth)
			Way(L.Which, Now, Now + Ahead.Get() * kYearDays, Colour, 1.6f, true);
		const auto [At, bFront] = Show(Seen(L.Which, Now));
		if (!bFront)
			continue;
		if (bEarth)
			Glow(At, 26, Colour.CopyWithNewOpacity(0.16f), 3);
		Glow(At, L.Size, Colour, 4);
		Written.Add(FBox2D(At - FVector2D(L.Size / 2), At + FVector2D(L.Size / 2)));
		if (bEarth)
			Dots.Insert({At, &L}, 0);
		else
			Dots.Add({At, &L});
	}
	// The two stars, each in its own colour, with a halo that is drawn.
	const impact::StarFacts Facts = impact::starOf(P->Star());
	const auto Tint = [](double Kelvin) {
		const impact::Colour C = impact::glowColour(Kelvin);
		const double Top = FMath::Max3(static_cast<double>(C.r), static_cast<double>(C.g), static_cast<double>(C.b));
		return Top > 0 ? FMath::Lerp(FLinearColor(static_cast<float>(C.r / Top), static_cast<float>(C.g / Top), static_cast<float>(C.b / Top)), FLinearColor::White, 0.25f) : FLinearColor::White;
	};
	Way(Orb::Visitor, Now - 20 * kYearDays, Now, Facts.light > 0 ? Tint(Facts.kelvin) : Soft, 2, false);
	Way(Orb::Visitor, Now, Now + 3 * kYearDays, Facts.light > 0 ? Tint(Facts.kelvin) : Soft, 1.6f, true);
	struct FNamed
	{
		FVector2D At;
		double Size;
		FString Name;
	};
	TArray<FNamed> Named;
	const auto Sun = [&](Orb Which, const FLinearColor& Colour, double Light, const FString& Name) {
		const auto [At, bFront] = Show(Seen(Which, Now));
		if (!bFront)
			return;
		const double Size = Light > 0 ? 15 * FMath::Clamp(FMath::Pow(Light, 0.12), 0.55, 1.7) : 12;
		if (Light > 0)
			for (int32 Ring = 1; Ring <= 28; ++Ring) // many circles, each a little larger and fainter than the last
				Glow(At, Size * (1 + 0.012 * Ring * Ring), Colour.CopyWithNewOpacity(static_cast<float>(0.10 * FMath::Square(1 - Ring / 29.0))), 3);
		else
			Glow(At, Size + 4, Hex(0x8a8a86), 4);
		Glow(At, Size, Light > 0 ? FMath::Lerp(Colour, FLinearColor::White, 0.6f) : FLinearColor(0.004f, 0.004f, 0.005f), 5);
		Written.Add(FBox2D(At - FVector2D(Size / 2), At + FVector2D(Size / 2)));
		Named.Add({At, Size + 4, Name});
	};
	Sun(Orb::Sun, Tint(5772), 1, Say(TEXT("Sun")));
	Sun(Orb::Visitor, Tint(FMath::Max(Facts.kelvin, 1000.0)), Facts.light, Facts.light > 0 ? Say(TEXT("The other star")) : Say(TEXT("The dark visitor")));
	for (const FNamed& N : Named)
		Label(N.At, N.Size, N.Name, Ink, true, true);
	for (const FDot& D : Dots)
		Label(D.At, D.Of->Size, Say(D.Of->Name), D.Of->Which == Orb::Earth ? Ink : Soft, D.Of->Which == Orb::Earth, D.Of->Which == Orb::Earth);

	// How large all this is.
	const double PerKm = Half / Sees / 149597870.7;
	double Km = FMath::Pow(10, FMath::FloorToDouble(FMath::LogX(10, 200 / PerKm)));
	Km *= 200 / PerKm / Km >= 5 ? 5 : 200 / PerKm / Km >= 2 ? 2 : 1;
	const FVector2D Foot(Whole.X - Covered.Right - 24 - Km * PerKm, Whole.Y - Covered.Bottom - 26);
	FSlateDrawElement::MakeLines(Out, Layer + 6, Geometry.ToPaintGeometry(), TArray<FVector2D>{Foot, Foot + FVector2D(Km * PerKm, 0)}, ESlateDrawEffect::None, Soft, true, 1.5f);
	Write(Foot + FVector2D(0, -22), Metres(Km * 1000), Soft);
	return Layer + 7;
}
