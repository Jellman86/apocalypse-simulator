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

TArray<SDayChart::FSeries::FMark> SDayChart::FSeries::MarksOf(const impact::Dangers& Dangers, double Times, double Plus)
{
	TArray<FMark> Out;
	for (const impact::Danger& D : Dangers)
		for (const bool bMost : {false, true})
			if (const double Limit = bMost ? D.most : D.some; FMath::IsFinite(Limit))
				Out.Add({Limit * Times + Plus, bMost, D.below});
	return Out;
}

void SDayChart::Fill(const FSeries& S) const
{
	ShownKey = S.Key;
	ShownUntil = S.Until;
	Values.SetNum(ChartSteps + 1);
	Usual.SetNum(S.Usual ? ChartSteps + 1 : 0);
	Low = 0, High = 0; // nothing at all is always on the chart
	for (int32 i = 0; i <= ChartSteps; ++i)
	{
		// The most of its five minutes, or a short peak could fall between two steps.
		Values[i] = std::numeric_limits<double>::quiet_NaN();
		for (const double Part : {-0.4, -0.2, 0.0, 0.2, 0.4})
			if (const double V = S.Value(FMath::Clamp(S.Until * (i + Part) / ChartSteps, 0.0, S.Until - 1e-3)); FMath::IsFinite(V) && !(FMath::Abs(V) <= FMath::Abs(Values[i])))
				Values[i] = V;
		if (FMath::IsFinite(Values[i]))
			Low = FMath::Min(Low, Values[i]), High = FMath::Max(High, Values[i]);
		if (S.Usual)
			Usual[i] = S.Usual(S.Until * i / ChartSteps), High = FMath::Max(High, Usual[i]);
	}
	// Where it comes at least half as far as to where people start to die, show how much is missing.
	for (const FSeries::FMark& M : S.Marks)
		if (!M.bMost && !M.bBelow && M.Value > 0 && High < M.Value && High >= 0.5 * M.Value)
			High = 1.06 * M.Value;
		else if (!M.bMost && M.bBelow && M.Value < 0 && Low > M.Value && Low <= 0.5 * M.Value)
			Low = 1.06 * M.Value;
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
	if (Event.GetEffectingButton() != EKeys::LeftMouseButton || !S || ShownUntil <= 0)
		return FReply::Unhandled();
	if (Series().bApart)
		return FReply::Handled();
	S->SetTime(S->GetTime() + ShareAt(Geometry, Event.GetScreenSpacePosition()) * ShownUntil - S->AirSeconds());
	return FReply::Handled();
}

int32 SDayChart::OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const
{
	const AImpactScene* S = Scene.Get();
	const FSeries Of = S ? Series() : FSeries();
	if (Of.Until <= 0)
		return Layer;
	if (Of.Key != ShownKey || Of.Until != ShownUntil)
		Fill(Of);

	const FVector2D Whole = Geometry.GetLocalSize(), Plot(Whole.X - ChartLeft - ChartRight, Whole.Y - ChartTop - ChartBottom);
	const auto At = [&](double X, double V) { return FVector2D(ChartLeft + Plot.X * X, ChartTop + Plot.Y * (1 - (V - Low) / (High - Low))); };
	const auto Line = [&](const TArray<FVector2D>& Points, const FLinearColor& Colour, float Thickness, int32 Up) { if (ImpactUi::HasLength(Points)) FSlateDrawElement::MakeLines(Out, Layer + Up, Geometry.ToPaintGeometry(), Points, ESlateDrawEffect::None, Colour, true, Thickness); };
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
	// Where people die: a red veil over that part of the chart, with a line at its edge that says so.
	for (const FSeries::FMark& Mark : Of.Marks)
	{
		if (Mark.bBelow ? Mark.Value <= Low : Mark.Value >= High)
			continue;
		const double Edge = FMath::Clamp(Mark.Value, Low, High), Y = At(0, Edge).Y, Top = Mark.bBelow ? Y : At(0, High).Y, Bottom = Mark.bBelow ? At(0, Low).Y : Y;
		FSlateDrawElement::MakeBox(Out, Layer, Geometry.ToPaintGeometry(FVector2D(Plot.X, Bottom - Top), FSlateLayoutTransform(FVector2D(ChartLeft, Top))), &ImpactUi::FLook::Get().White, ESlateDrawEffect::None, Bad.CopyWithNewOpacity(Mark.bMost ? 0.16f : 0.12f));
		if (Edge != Mark.Value)
			continue;
		if (Mark.bMost)
			Line({At(0, Edge), At(1, Edge)}, Bad, 2.5f, 1);
		else
			ImpactUi::Dashed(Out, Layer + 1, Geometry, At(0, Edge) - FVector2D(0, 0.75), Plot.X, 1.5);
		// On the deadly side, unless the next line is too close to it for that.
		const FSlateFontInfo Used = Font(13);
		const double Tall = ImpactUi::Measure(TEXT("X"), Used, Geometry.Scale).Y;
		const FSeries::FMark* Next = Mark.bMost ? nullptr : Of.Marks.FindByPredicate([&Mark](const FSeries::FMark& M) { return M.bMost && M.bBelow == Mark.bBelow; });
		const double Room = Mark.bBelow ? (Next ? FMath::Min(Bottom, At(0, Next->Value).Y) : Bottom) - Y : Y - (Next ? FMath::Max(Top, At(0, Next->Value).Y) : Top);
		const bool bAbove = Mark.bBelow ? Room < Tall + 1 : Room >= Tall + 1;
		// Where both lines lie at the edge of the chart, the other one says it all.
		if (const double Where = bAbove ? Y - Tall - 1 : Y + 1; Where >= ChartTop - 2 && Where + Tall <= ChartTop + Plot.Y + 2)
			Text(FVector2D(Whole.X - ChartRight, Where), 1, Deadly(Mark.bMost ? impact::Harm::Most : impact::Harm::Some), Used, Bad);
	}
	const auto Span = [&Of](double Share) { return Of.Until > 5 * 86400 ? Seconds(Share * Of.Until) : Some(Share * Of.Until / 3600, TEXT("1 hour"), TEXT("{0} hours")); };
	Text(FVector2D(ChartLeft, Whole.Y - 18), 0, S->IsStar() ? Say(TEXT("rays")) : S->IsVolcano() ? Say(TEXT("eruption")) : S->IsSolar() ? Say(TEXT("flare")) : S->IsPass() ? Say(TEXT("star is closest")) : S->IsStill() ? (S->Slowed().Slowing().sudden ? Say(TEXT("stop")) : Say(TEXT("today"))) : S->IsSunlight() || S->IsMoon() ? Say(TEXT("today")) : S->IsNuclear() ? Say(TEXT("war")) : Say(TEXT("impact")), Small, Soft);
	Text(FVector2D(ChartLeft + Plot.X / 2, Whole.Y - 18), 0.5, Span(0.5), Small, Soft);
	Text(FVector2D(Whole.X, Whole.Y - 18), 1, Span(1), Small, Soft);
	TArray<FVector2D> Before;
	for (int32 i = 0; i < Usual.Num(); ++i)
		Before.Add(At(static_cast<double>(i) / ChartSteps, Usual[i]));
	Line(Before, Hex(0x7c7c78), 1.5f, 1);

	TArray<FVector2D> Curve;
	for (int32 i = 0; i <= ChartSteps + 1; ++i)
	{
		if (i <= ChartSteps && FMath::IsFinite(Values[i]))
		{
			Curve.Add(At(static_cast<double>(i) / ChartSteps, Values[i]));
			continue;
		}
		Line(Curve, Ink, 2, 1);
		Curve.Reset();
	}

	const bool bPoint = IsHovered();
	const double Share = bPoint ? ShareAt(Geometry, FVector2D(FSlateApplication::Get().GetCursorPos())) : FMath::Clamp(S->AirSeconds() / Of.Until, 0.0, 1.0);
	if (!bPoint && (S->AirSeconds() <= 0 || S->AirSeconds() > 1.02 * Of.Until || Of.bApart)) // before it begins, or long after
		return Layer + 3;
	const double V = bPoint ? Values[FMath::RoundToInt32(Share * ChartSteps)] : Of.Value(FMath::Clamp(S->AirSeconds(), 0.0, Of.Until - 1e-3)); // the curve has the most of some minutes
	Line({FVector2D(At(Share, 0).X, ChartTop - 2), FVector2D(At(Share, 0).X, ChartTop + Plot.Y)}, Hex(0x8a8a86), 1, 1);
	if (FMath::IsFinite(V))
	{
		const FVector2D Dot(9, 9);
		FSlateDrawElement::MakeBox(Out, Layer + 2, Geometry.ToPaintGeometry(Dot, FSlateLayoutTransform(At(Share, V) - Dot / 2)), &ImpactUi::FLook::Get().Round, ESlateDrawEffect::None, Ink);
	}
	Text(FVector2D(At(Share, 0).X, 0), Share < 0.5 ? 0 : 1, Say(TEXT("{0} after {1}"), {FMath::IsFinite(V) ? (Of.Tell ? Of.Tell(V) : Of.Write(V)) : S->IsSolar() ? Say(TEXT("too light to see them")) : S->IsMoon() ? Say(TEXT("not worked out yet")) : Say(TEXT("no air left")), Seconds(FMath::Max(1.0, Share * Of.Until))}), Font(14, true), Ink);
	return Layer + 3;
}
