#include "ImpactChart.h"

#include "ImpactScene.h"
#include "ImpactWidgets.h"

#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"

using namespace ImpactText;

static constexpr int32 ChartSteps = 288; // every five minutes
static constexpr double ChartLeft = 58, ChartTop = 24, ChartBottom = 22, ChartRight = 4;

void SDayChart::Construct(const FArguments& Args)
{
	Scene = Args._Scene;
	Series = Args._Series;
	SetCanTick(false);
}

void SDayChart::Fill(const std::shared_ptr<const impact::Air>& Around, const FSeries& S) const
{
	Shown = Around;
	ShownKey = S.Key;
	Values.SetNum(ChartSteps + 1);
	Low = 0, High = 0; // nothing at all is always on the chart
	for (int32 i = 0; i <= ChartSteps; ++i)
	{
		// The most of its five minutes, or a short peak could fall between two steps.
		Values[i] = std::numeric_limits<double>::quiet_NaN();
		for (const double Part : {-0.4, -0.2, 0.0, 0.2, 0.4})
			if (const double V = S.Value(*Around, FMath::Clamp(Around->until() * (i + Part) / ChartSteps, 0.0, Around->until() - 1e-3)); FMath::IsFinite(V) && !(FMath::Abs(V) <= FMath::Abs(Values[i])))
				Values[i] = V;
		if (FMath::IsFinite(Values[i]))
			Low = FMath::Min(Low, Values[i]), High = FMath::Max(High, Values[i]);
	}
	// Round numbers for the lines across.
	const double Raw = FMath::Max((High - Low) / 2.5, S.Least), Unit = FMath::Pow(10, FMath::FloorToDouble(FMath::LogX(10, Raw)));
	Step = Unit * (Raw <= 1.001 * Unit ? 1 : Raw <= 2 * Unit ? 2 : Raw <= 5 * Unit ? 5 : 10);
	Low = FMath::FloorToDouble(Low / Step + 0.05) * Step;
	High = FMath::Max(Low + Step, FMath::CeilToDouble(High / Step - 0.05) * Step);
}

double SDayChart::ShareAt(const FGeometry& Geometry, const FVector2D& Screen) const
{
	return FMath::Clamp((Geometry.AbsoluteToLocal(Screen).X - ChartLeft) / (Geometry.GetLocalSize().X - ChartLeft - ChartRight), 0.0, 1.0);
}

FReply SDayChart::OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	AImpactScene* S = Scene.Get();
	if (Event.GetEffectingButton() != EKeys::LeftMouseButton || !S || !Shown)
		return FReply::Unhandled();
	S->SetTime(S->GetTime() + ShareAt(Geometry, Event.GetScreenSpacePosition()) * Shown->until() - S->AirSeconds());
	return FReply::Handled();
}

int32 SDayChart::OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const
{
	const AImpactScene* S = Scene.Get();
	const std::shared_ptr<const impact::Air> Around = S ? S->GetAir() : nullptr;
	if (!Around)
		return Layer;
	const FSeries Of = Series();
	if (Around != Shown || Of.Key != ShownKey)
		Fill(Around, Of);

	const FVector2D Whole = Geometry.GetLocalSize(), Plot(Whole.X - ChartLeft - ChartRight, Whole.Y - ChartTop - ChartBottom);
	const auto At = [&](double X, double V) { return FVector2D(ChartLeft + Plot.X * X, ChartTop + Plot.Y * (1 - (V - Low) / (High - Low))); };
	const auto Line = [&](const TArray<FVector2D>& Points, const FLinearColor& Colour, float Thickness, int32 Up) { FSlateDrawElement::MakeLines(Out, Layer + Up, Geometry.ToPaintGeometry(), Points, ESlateDrawEffect::None, Colour, true, Thickness); };
	const FSlateFontInfo Small = Font(13);
	// Lined up by its left end, its middle or its right end: 0, 0.5 or 1.
	const auto Text = [&](const FVector2D& Where, double Align, const FString& Said, const FSlateFontInfo& Used, const FLinearColor& Colour) {
		const FVector2D Size = ImpactUi::Measure(Said, Used, Geometry.Scale);
		const FVector2D Corner(FMath::Clamp(Where.X - Align * Size.X, 0.0, FMath::Max(0.0, Whole.X - Size.X)), Where.Y);
		FSlateDrawElement::MakeText(Out, Layer + 2, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Corner)), Said, Used, ESlateDrawEffect::None, Colour);
	};
	for (double V = Low; V <= High + 0.01 * Step; V += Step)
	{
		const double Round = FMath::Abs(V) < 0.01 * Step ? 0 : V;
		Line({At(0, V), At(1, V)}, Faint, 1, 0);
		Text(FVector2D(ChartLeft - 8, At(0, V).Y - 9), 1, Of.Write(Round), Small, Soft);
	}
	const double Hours = Around->until() / 3600;
	Text(FVector2D(ChartLeft, Whole.Y - 18), 0, Say(TEXT("impact")), Small, Soft);
	Text(FVector2D(ChartLeft + Plot.X / 2, Whole.Y - 18), 0.5, Some(Hours / 2, TEXT("1 hour"), TEXT("{0} hours")), Small, Soft);
	Text(FVector2D(Whole.X, Whole.Y - 18), 1, Some(Hours, TEXT("1 hour"), TEXT("{0} hours")), Small, Soft);

	TArray<FVector2D> Curve;
	for (int32 i = 0; i <= ChartSteps + 1; ++i)
	{
		if (i <= ChartSteps && FMath::IsFinite(Values[i]))
		{
			Curve.Add(At(static_cast<double>(i) / ChartSteps, Values[i]));
			continue;
		}
		if (Curve.Num() > 1)
			Line(Curve, Ink, 2, 1);
		Curve.Reset();
	}

	const bool bPoint = IsHovered();
	const double Share = bPoint ? ShareAt(Geometry, FVector2D(FSlateApplication::Get().GetCursorPos())) : FMath::Clamp(S->AirSeconds() / Around->until(), 0.0, 1.0);
	if (!bPoint && S->AirSeconds() <= 0)
		return Layer + 3;
	const double V = Values[FMath::RoundToInt32(Share * ChartSteps)];
	Line({FVector2D(At(Share, 0).X, ChartTop - 2), FVector2D(At(Share, 0).X, ChartTop + Plot.Y)}, Hex(0x8a8a86), 1, 1);
	if (FMath::IsFinite(V))
	{
		const FVector2D Dot(9, 9);
		FSlateDrawElement::MakeBox(Out, Layer + 2, Geometry.ToPaintGeometry(Dot, FSlateLayoutTransform(At(Share, V) - Dot / 2)), &ImpactUi::FLook::Get().Round, ESlateDrawEffect::None, Ink);
	}
	Text(FVector2D(At(Share, 0).X, 0), Share < 0.5 ? 0 : 1, Say(TEXT("{0} after {1}"), {FMath::IsFinite(V) ? Of.Write(V) : Say(TEXT("no air left")), Seconds(FMath::Max(1.0, Share * Around->until()))}), Font(14, true), Ink);
	return Layer + 3;
}
