#include "ImpactFigures.h"

#include "Rendering/DrawElements.h"
#include "Widgets/Layout/SBox.h"

using namespace ImpactText;

namespace ImpactUi
{
namespace
{
const FLinearColor Known = Hex(0x6e6e6a); // what something is compared with

// Shapes made of thin bars, with a smooth line around them.
struct FPen
{
	FSlateWindowElementList& Out;
	const FGeometry& Geometry;
	int32 Layer;

	void Box(double X, double Y, double Width, double Height, const FLinearColor& Colour) const
	{
		if (Width > 0 && Height > 0)
			FSlateDrawElement::MakeBox(Out, Layer, Geometry.ToPaintGeometry(FVector2D(Width, Height), FSlateLayoutTransform(FVector2D(X, Y))), &FLook::Get().White, ESlateDrawEffect::None, Colour);
	}
	void Disc(double X, double Y, double Width, double Height, const FLinearColor& Colour) const
	{
		FSlateDrawElement::MakeBox(Out, Layer, Geometry.ToPaintGeometry(FVector2D(Width, Height), FSlateLayoutTransform(FVector2D(X - Width / 2, Y - Height / 2))), &FLook::Get().Circle, ESlateDrawEffect::None, Colour);
	}
	// From the ground up: how far it goes to the left and right of the middle, at a height from 0 to 1.
	void Tall(double Middle, double Ground, double Height, TFunctionRef<FVector2D(double)> Half, const FLinearColor& Colour) const
	{
		const int32 Rows = FMath::Clamp(FMath::CeilToInt32(Height), 2, 300);
		TArray<FVector2D> Left, Right;
		for (int32 i = 0; i < Rows; ++i)
		{
			const double Up = (i + 0.5) / Rows;
			const FVector2D H = Half(Up);
			Box(Middle - H.X, Ground - Height * (i + 1) / Rows, H.X + H.Y, Height / Rows + 0.4, Colour);
			Left.Emplace(Middle - H.X, Ground - Height * Up), Right.Emplace(Middle + H.Y, Ground - Height * Up);
		}
		for (const TArray<FVector2D>& Side : {Left, Right})
			if (HasLength(Side))
				FSlateDrawElement::MakeLines(Out, Layer, Geometry.ToPaintGeometry(), Side, ESlateDrawEffect::None, Colour, true, 1);
	}
	void Word(const FString& Text, double Middle, double Top, const FSlateFontInfo& With, const FLinearColor& Colour) const
	{
		const FVector2D Size = Measure(Text, With, Geometry.Scale);
		const double X = FMath::Clamp(Middle - Size.X / 2, 0.0, FMath::Max(0.0, Geometry.GetLocalSize().X - Size.X));
		FSlateDrawElement::MakeText(Out, Layer, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(FVector2D(X, Top))), Text, With, ESlateDrawEffect::None, Colour);
	}
};

// Splits a name over two lines where that makes it narrowest: at a space, after a hyphen, or between the characters of Chinese
// and Japanese, where a line may not begin with a particle or the mark for a long vowel.
TArray<FString> TwoLines(const FString& Text, const FSlateFontInfo& With, float Scale)
{
	const auto IsEastern = [](TCHAR C) { return C >= 0x3040 && C < 0xA000; };
	TArray<FString> Best = {Text};
	double Width = 1e9;
	for (int32 i = 1; i < Text.Len() - 1; ++i)
	{
		const bool bSpace = Text[i] == TEXT(' '), bHyphen = Text[i - 1] == TEXT('-');
		if (!bSpace && !bHyphen && !(IsEastern(Text[i - 1]) && IsEastern(Text[i]) && !FString(TEXT("のをにはがへとーっゃゅょ的")).Contains(Text.Mid(i, 1), ESearchCase::CaseSensitive)))
			continue;
		const FString First = Text.Left(i), Second = Text.Mid(bSpace ? i + 1 : i);
		if (const double Wide = FMath::Max(Measure(First, With, Scale).X, Measure(Second, With, Scale).X); Wide < Width)
			Best = {First, Second}, Width = Wide;
	}
	return Best;
}

class SHundred : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SHundred) {}
	SLATE_END_ARGS()
	void Construct(const FArguments&, TFunction<int32()> InDead)
	{
		Dead = MoveTemp(InDead);
		SetCanTick(false);
	}
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(300, 2 * RowHigh - 3); }
	virtual bool ComputeVolatility() const override { return true; }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
	{
		const int32 Red = Dead();
		const FPen Pen{Out, Geometry, Layer};
		const double Pitch = FMath::Min(Geometry.GetLocalSize().X / 50, 9.0);
		for (int32 i = 0; i < 100; ++i)
		{
			// Column by column, so that the red ones stand together at the left.
			const double X = (i / 2 + 0.5) * Pitch, Y = (i % 2) * RowHigh;
			const FLinearColor& Colour = i < Red ? Bad : Known;
			const double Wide = 0.62 * Pitch;
			Pen.Disc(X, Y + 2.2, 4, 4, Colour);
			Pen.Box(X - Wide / 2, Y + 5, Wide, 6.4, Colour);
			Pen.Box(X - 0.32 * Wide, Y + 11, 0.64 * Wide, 5, Colour);
		}
		return Layer;
	}

private:
	static constexpr double RowHigh = 21;
	TFunction<int32()> Dead;
};

class SToScale : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SToScale) {}
	SLATE_END_ARGS()
	void Construct(const FArguments&, TFunction<TArray<FThing>()> InThings, float InHeight)
	{
		Things = MoveTemp(InThings), Height = InHeight;
		SetCanTick(false);
		SetClipping(EWidgetClipping::ClipToBounds);
	}
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(300, Height + 24); }
	virtual bool ComputeVolatility() const override { return true; }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
	{
		const TArray<FThing> All = Things();
		if (All.IsEmpty())
			return Layer;
		const FVector2D Size = Geometry.GetLocalSize();
		const FSlateFontInfo Small_ = Font(13);
		// As large as fits: in height, and with all of them side by side. Of the Moon only the edge has to.
		constexpr double Gap = 26;
		double Highest = 0, Wide = 0;
		for (const FThing& T : All)
			if (T.Shape != FThing::EShape::Moon)
				Highest = FMath::Max(Highest, T.HeightM), Wide += T.WidthM;
		double Scale = FMath::Min((Height - 4) / Highest, (Size.X - Gap * (All.Num() + 1)) / Wide);
		const FThing* Moon = All.FindByPredicate([](const FThing& T) { return T.Shape == FThing::EShape::Moon; });
		if (Moon)
			Scale = FMath::Min(Scale, 0.55 * (Height - 4) / Highest);
		const double Ground = Height;
		const FPen Pen{Out, Geometry, Layer};
		double Total = Gap * (All.Num() - 1);
		TArray<double> Widths;
		for (const FThing& T : All)
		{
			const double Drawn = T.Shape == FThing::EShape::Moon ? 0.5 * Size.X : T.WidthM * Scale;
			Widths.Add(FMath::Max(Drawn, FMath::Min(Measure(T.Name, Small_, Geometry.Scale).X, 0.62 * Size.X)));
			Total += Widths.Last();
		}
		double X = Moon ? Gap / 2 : FMath::Max(0.0, (Size.X - Total) / 2);
		for (int32 i = 0; i < All.Num(); ++i)
		{
			const FThing& T = All[i];
			const FLinearColor Colour = T.bThis ? Ink : Known;
			const double Middle = X + Widths[i] / 2, High = FMath::Max(T.HeightM * Scale, 1.5), Broad = FMath::Max(T.WidthM * Scale, 1.5);
			switch (T.Shape)
			{
			case FThing::EShape::Rock: Pen.Disc(Middle, Ground - High / 2, Broad, High, Colour); break;
			case FThing::EShape::Cube: Pen.Box(Middle - Broad / 2, Ground - High, Broad, High, Colour); break;
			case FThing::EShape::Person:
				Pen.Disc(Middle, Ground - 0.93 * High, 0.14 * High, 0.14 * High, Colour);
				Pen.Tall(Middle, Ground, 0.84 * High, [High](double Up) { const double W = High * (Up < 0.52 ? 0.075 : Up < 0.94 ? 0.12 : 0.12 * FMath::Sqrt(FMath::Max(0.0, 1 - FMath::Square((Up - 0.94) / 0.06)))); return FVector2D(W, W); }, Colour);
				break;
			case FThing::EShape::Bus:
				Pen.Box(Middle - Broad / 2, Ground - High, Broad, 0.9 * High, Colour);
				for (const double Wheel : {-0.3, 0.3})
					Pen.Disc(Middle + Wheel * Broad, Ground - 0.12 * High, 0.24 * High, 0.24 * High, Colour);
				if (High > 14) // the windows of its two decks
					for (const double Deck : {0.9, 0.5})
						for (int32 Pane = 0; Pane < 6; ++Pane)
							Pen.Box(Middle - Broad / 2 + Broad * (0.05 + 0.155 * Pane), Ground - Deck * High, 0.125 * Broad, 0.2 * High, Dark);
				break;
			case FThing::EShape::Tower:
				// 125 m wide at the foot of 330 m, and it narrows as a curve does that bears its own weight.
				Pen.Tall(Middle, Ground, High, [Broad](double Up) { const double W = Broad / 2 * FMath::Max(FMath::Exp(-4.1 * Up) * (1 - 0.1 * Up), 0.012); return FVector2D(W, W); }, Colour);
				Pen.Tall(Middle, Ground, 0.13 * High, [Broad](double Up) { const double W = 0.29 * Broad * FMath::Sqrt(FMath::Max(0.0, 1 - Up * Up)); return FVector2D(W, W); }, Dark);
				break;
			case FThing::EShape::Mountain:
				Pen.Tall(Middle, Ground, High, [Broad](double Up) {
					const double Down = 1 - Up, Rough_ = 0.03 * FMath::Sin(17 * Up) + 0.02 * FMath::Sin(41 * Up + 1);
					return FVector2D(Broad * FMath::Max(0.0, (0.5 + Rough_) * FMath::Pow(Down, 1.25)), Broad * FMath::Max(0.0, (0.5 - 0.7 * Rough_) * FMath::Pow(Down, 1.05)));
				}, Colour);
				break;
			case FThing::EShape::Moon:
			{
				// It stands on the same ground, and most of it lies beyond the right edge.
				const double Whole = T.HeightM * Scale;
				Pen.Disc(FMath::Max(Middle, X + Whole / 2), Ground - Whole / 2, Whole, Whole, Colour);
				break;
			}
			case FThing::EShape::Cloud:
				Pen.Tall(Middle, Ground, 0.72 * High, [Broad](double Up) { const double W = Broad * (0.09 + 0.05 * FMath::Square(2 * Up - 1)); return FVector2D(W, W); }, Colour);
				Pen.Tall(Middle, Ground - 0.55 * High, 0.45 * High, [Broad](double Up) {
					const double W = Broad / 2 * FMath::Sqrt(FMath::Max(0.0, 1 - FMath::Square(FMath::Max(0.0, (Up - 0.42) / 0.58)))) * FMath::Sqrt(FMath::Clamp(0.25 + 2.6 * Up, 0.0, 1.0));
					return FVector2D(W, W);
				}, Colour);
				break;
			}
			Pen.Word(T.Name, T.Shape == FThing::EShape::Moon ? Size.X - 0.25 * Size.X : Middle, Ground + 5, Small_, T.bThis ? Ink : Soft);
			X += Widths[i] + Gap;
		}
		Pen.Box(0, Ground, Size.X, 1, Faint);
		return Layer;
	}

private:
	TFunction<TArray<FThing>()> Things;
	float Height = 104;
};

class STwoMoons : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(STwoMoons) {}
	SLATE_END_ARGS()
	void Construct(const FArguments&, TFunction<double()> InTimes)
	{
		Times = MoveTemp(InTimes);
		SetCanTick(false);
	}
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(300, High + 24); }
	virtual bool ComputeVolatility() const override { return true; }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
	{
		const double T = FMath::Max(Times(), 0.01), Largest = FMath::Max(T, 1.0), Unit = FMath::Min(High / Largest, 60.0), Then_ = FMath::Max(Unit * T, 1.5), Now = FMath::Max(Unit, 1.5);
		const FPen Pen{Out, Geometry, Layer};
		const double Wide = Geometry.GetLocalSize().X, Left = 0.24 * Wide, Right = 0.68 * Wide;
		Pen.Disc(Left, High / 2, Now, Now, Known);
		Pen.Disc(Right, High / 2, Then_, Then_, Ink);
		Pen.Word(Say(TEXT("today")), Left, High + 5, Font(13), Soft);
		Pen.Word(T < 1.05 && T > 0.95 ? Say(TEXT("as wide as today")) : Say(TEXT("{0} times as wide"), {Num(TwoFigures(T))}), Right, High + 5, Font(13), Ink);
		return Layer;
	}

private:
	static constexpr double High = 96;
	TFunction<double()> Times;
};

class SReach : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SReach) {}
	SLATE_END_ARGS()
	void Construct(const FArguments&, TFunction<double()> InShare, TFunction<FLinearColor()> InColour, TFunction<double()> InYou)
	{
		Share = MoveTemp(InShare), Colour = MoveTemp(InColour), Where = MoveTemp(InYou);
		SetCanTick(false);
	}
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(100, 9); }
	virtual bool ComputeVolatility() const override { return true; }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
	{
		const FPen Pen{Out, Geometry, Layer};
		const double Wide = Geometry.GetLocalSize().X, Mine = Where();
		Pen.Box(0, 3, Wide, 3, Well);
		Pen.Box(0, 3, FMath::Max(1.0, Wide * FMath::Clamp(Share(), 0.0, 1.0)), 3, Colour());
		if (Mine >= 0)
			Pen.Box(FMath::Clamp(Wide * Mine - 1, 0.0, Wide - 2), 0, 2, 9, You);
		return Layer;
	}

private:
	TFunction<double()> Share, Where;
	TFunction<FLinearColor()> Colour;
};

class SLadder : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SLadder) {}
	SLATE_END_ARGS()
	void Construct(const FArguments&, TFunction<double()> InMt, TArray<FRung> InRungs)
	{
		Mt = MoveTemp(InMt), Rungs = MoveTemp(InRungs);
		SetCanTick(false);
	}
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(300, 78); }
	virtual bool ComputeVolatility() const override { return true; }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
	{
		const double Own = Mt();
		if (Own <= 0 || Rungs.IsEmpty())
			return Layer;
		// From well below the smallest to well above the largest of them.
		double Low = FMath::LogX(10, Own), High = Low;
		for (const FRung& R : Rungs)
			Low = FMath::Min(Low, FMath::LogX(10, R.Mt)), High = FMath::Max(High, FMath::LogX(10, R.Mt));
		Low = FMath::FloorToDouble(Low - 0.7), High = FMath::CeilToDouble(High + 0.7);
		const FPen Pen{Out, Geometry, Layer};
		const double Wide = Geometry.GetLocalSize().X;
		constexpr double Line = 32;
		const auto XOf = [&](double Of) { return Wide * (FMath::LogX(10, Of) - Low) / (High - Low); };
		Pen.Box(0, Line - 1, Wide, 2, Faint);
		for (int32 Step = FMath::RoundToInt32(Low); Step <= FMath::RoundToInt32(High); ++Step)
			Pen.Box(FMath::Min(Wide * (Step - Low) / (High - Low), Wide - 1), Line - 3, 1, 6, Faint);
		const FSlateFontInfo With = Font(13);
		double Until = -1e9;
		for (const FRung& R : Rungs)
		{
			const double X = XOf(R.Mt);
			const TArray<FString> Lines = TwoLines(R.Name, With, Geometry.Scale);
			double Half = 0;
			for (const FString& One : Lines)
				Half = FMath::Max(Half, Measure(One, With, Geometry.Scale).X / 2);
			// Beside the one before, as long as it is still under its own dot.
			const double Middle = FMath::Max(FMath::Clamp(X, Half, Wide - Half), Until + 6 + Half);
			if (Middle - Half > X || Middle + Half > Wide + 1)
				continue;
			Until = Middle + Half;
			Pen.Disc(X, Line, 8, 8, Known);
			for (int32 i = 0; i < Lines.Num(); ++i)
				Pen.Word(Lines[i], Middle, Line + 9 + 16 * i, With, Soft);
		}
		const double X = XOf(Own);
		Pen.Disc(X, Line, 15, 15, Ink);
		Pen.Word(Energy(Own), X, 0, Font(13, true), Ink);
		return Layer;
	}

private:
	TFunction<double()> Mt;
	TArray<FRung> Rungs;
};
} // namespace

int32 OfHundred(double Share) { return Share >= 0.99 && Share < 1 - 1e-6 ? 99 : FMath::Clamp(FMath::RoundToInt32(100 * Share), 0, 100); }

TSharedRef<SWidget> Hundred(TFunction<TOptional<double>()> Share, FName Tag)
{
	const auto Dead = [Share] { return OfHundred(Share().Get(0)); };
	return When([Dead] { return Dead() > 0; }, SNew(SVerticalBox).Tag(Tag)
		+ SVerticalBox::Slot().AutoHeight()[ SNew(SHundred, Dead) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 5, 0, 0)[ Words([Dead] { return Dead() == 1 ? Say(TEXT("Of 100 people here, 1 dies.")) : Say(TEXT("Of 100 people here, {0} die."), {Dead()}); }, 14, false, Soft) ]);
}

TSharedRef<SWidget> ToScale(TFunction<TArray<FThing>()> Things, FName Tag, float Height)
{
	return When([Things] { return !Things().IsEmpty(); }, SNew(SBox).Tag(Tag)[ SNew(SToScale, Things, Height) ]);
}

FThing BesideFor(double HeightM)
{
	using E = FThing::EShape;
	if (HeightM < 4)
		return {E::Person, 1.7, 0.45, Say(TEXT("a person"))};
	if (HeightM < 40) // a double-decker
		return {E::Bus, 4.4, 11, Say(TEXT("a bus"))};
	if (HeightM < 2500)
		return {E::Tower, 330, 125, Say(TEXT("Eiffel Tower, {0}"), {Metres(330)})};
	if (HeightM < 175000) // where Everest and the Moon would differ from it by the same factor
		return {E::Mountain, 8849, 17000, Say(TEXT("Mount Everest"))};
	return {E::Moon, 3474800, 3474800, Say(TEXT("the Moon"))};
}

TSharedRef<SWidget> Reach(TFunction<double()> Share, TFunction<FLinearColor()> Colour, TFunction<double()> Mine) { return SNew(SReach, MoveTemp(Share), MoveTemp(Colour), MoveTemp(Mine)); }
TSharedRef<SWidget> TwoMoons(TFunction<double()> Times, FName Tag) { return SNew(SBox).Tag(Tag)[ SNew(STwoMoons, Times) ]; }
TSharedRef<SWidget> Ladder(TFunction<double()> Mt, TArray<FRung> Rungs, FName Tag)
{
	return When([Mt] { return Mt() > 0; }, SNew(SVerticalBox).Tag(Tag)
		+ SVerticalBox::Slot().AutoHeight()[ SNew(SLadder, Mt, MoveTemp(Rungs)) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[ Words(Say(TEXT("Each step along the line is ten times as much energy.")), 13, false, Soft) ]);
}
} // namespace ImpactUi
