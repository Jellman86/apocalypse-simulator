#pragma once

#include "CoreMinimal.h"
#include "ImpactText.h"
#include "Styling/SlateTypes.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/Text/STextBlock.h"

// The pieces that every screen of the interface is made of. Those that a click or a drag does something to have a tag,
// which is how the automated checks find them.
namespace ImpactUi
{
struct FLook
{
	FButtonStyle Bare, Row, First, Main, Quiet, Small; // First of a list of rows, which the Enter key picks
	FTextBlockStyle Body;
	FSlateBrush Panel, Box, BoxEdge, Edge, White, Round, Disc, Circle, Pin; // Round for a track's knob, Disc for the play button, Circle for any size
	static const FLook& Get();
};

using FWords = TFunction<FString()>;
using FTest = TFunction<bool()>;
using FAct = TFunction<void()>;

// Text that keeps up with what it is about, and takes no room while it is empty.
TSharedRef<STextBlock> Words(FWords Text, float Size = 15, bool bBold = false, const FLinearColor& Colour = ImpactText::Ink);
TSharedRef<STextBlock> Words(const FString& Text, float Size = 15, bool bBold = false, const FLinearColor& Colour = ImpactText::Ink);
TSharedRef<STextBlock> RedIf(TFunction<bool()> Kills, TSharedRef<STextBlock> Text); // a value in a table, in red where people die of it
TSharedRef<STextBlock> RedMeans(); // the note below such a table
TSharedRef<STextBlock> Aside(FWords Text, float Size = 14); // a few words beside something, on one line
TSharedRef<SWidget> When(FTest Shown, TSharedRef<SWidget> Content); // takes no room otherwise
void Put(const TSharedRef<SVerticalBox>& Into, TSharedRef<SWidget> Widget, float Above = 0);
TSharedRef<SWidget> Rule(); // a thin line across
TSharedRef<SWidget> Scrolling(TSharedRef<SWidget> Content);

bool ForFingers(); // whether everything one can press has to be as large as a fingertip
void ToTheTop();   // of everything that scrolls
TSharedRef<SWidget> Small(FWords Text, FAct Action, FName Tag, float Size = 14); // a button that is no larger than its words
TSharedRef<SWidget> Small(const FString& Text, FAct Action, FName Tag, float Size = 14);
TSharedRef<SWidget> SmallMain(FWords Text, FAct Action, FName Tag, FTest Main, float Size = 14); // which may be the one to press next
TSharedRef<SWidget> HeadOf(TSharedRef<SWidget> Left, TSharedRef<SWidget> Right); // a heading, and what belongs at the other end of its line
TSharedRef<SWidget> Link(const FString& Text, FAct Action, FName Tag, float Size = 15); // to a page on the internet
TSharedRef<SWidget> Button(const FString& Text, FAct Action, FName Tag, bool bMain = false);
TSharedRef<SWidget> Button(FWords Text, FAct Action, FName Tag, bool bMain = false, FTest Marked = nullptr); // Marked puts the triangle for "play" in front
TSharedRef<SWidget> PlayMark(FTest Running); // the triangle, or two bars while it is running
TSharedRef<SWidget> DoneMark(); // a small tick
TSharedRef<SWidget> Deadline(bool bMost); // the red line of a map where people start to die, which is dashed, or most do
void Dashed(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FVector2D& From, double Width, double Thick); // the same, from left to right
// One line of a list, with a thin line above it. What it Leads with, like a year, stands in a column of its own.
TSharedRef<SWidget> Listed(const FString& Lead, const FString& Name, const FString& About, FAct Action, FName Tag);
// Something to choose, with a line about it.
TSharedRef<SWidget> Choice(const FString& Name, const FString& About, FAct Action, FName Tag, FTest Chosen = nullptr);

// Two or more of which one is always chosen. Each gets its label as its tag.
struct FOption
{
	FString Name;
	FAct Pick;
	FTest Chosen;
	FTest Fits = nullptr; // left out otherwise
};
TSharedRef<SWidget> Switch(const TArray<FOption>& Options, bool bWide = true);
TSharedRef<SWidget> Tabs(const TArray<FOption>& Options);
TSharedRef<SWidget> Tick(FWords Name, FAct Flip, FTest On, FName Tag, TFunction<FLinearColor()> Colour = nullptr); // a box to tick
// A small square of colours, from dark to light.
TSharedRef<SWidget> Swatch(TFunction<FLinearColor(double)> Colour, FTest Lit = nullptr);

// Keeps clicks and the scroll wheel from reaching the picture behind.
class SPane : public SBorder
{
public:
	virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }
	virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }
	virtual FReply OnMouseButtonDoubleClick(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }
	virtual FReply OnMouseWheel(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }
};

// A line with a knob to drag, and marks along it with names underneath. A click on a name goes to its mark.
class STrack : public SLeafWidget
{
public:
	struct FMark
	{
		double Place = 0; // from 0 to 1
		FString Name;
		FAct Pick; // instead of moving the knob there
	};
	SLATE_BEGIN_ARGS(STrack) : _Filled(false) {}
		SLATE_ARGUMENT(TFunction<double()>, Place)
		SLATE_ARGUMENT(TFunction<void(double)>, Move)
		SLATE_ARGUMENT(FAct, Begin)
		SLATE_ARGUMENT(FAct, End)
		SLATE_ARGUMENT(TFunction<TArray<FMark>()>, Marks)
		SLATE_ARGUMENT(bool, Filled) // up to the knob
		SLATE_ARGUMENT(FWords, Name) // for a screen reader, as is the next
		SLATE_ARGUMENT(FWords, Value)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	double Stands() const { return FMath::Clamp(Place(), 0.0, 1.0); }
	FString Reads() const { return Value ? Value() : FString(); }
	void Put(double Where); // as a hand would
#if WITH_ACCESSIBILITY
	virtual TSharedRef<FSlateAccessibleWidget> CreateAccessibleWidget() override;
#endif
	static constexpr float Knob = 18, Inset = Knob / 2; // the ends of the line are this far in, so that the knob fits
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(200, Marks ? 40 : 20); }
	virtual bool ComputeVolatility() const override { return true; }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override;
	virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual void OnMouseCaptureLost(const FCaptureLostEvent&) override;
	virtual FCursorReply OnCursorQuery(const FGeometry&, const FPointerEvent&) const override { return FCursorReply::Cursor(EMouseCursor::Hand); }

private:
	struct FName_
	{
		FBox2D Box;
		int32 Mark;
	};
	TArray<FName_> Lay(const FGeometry& Geometry, const TArray<FMark>& All) const; // the names that fit
	double PlaceOf(const FGeometry& Geometry, const FPointerEvent& Event) const;
	TFunction<double()> Place;
	TFunction<void(double)> Move;
	FAct Begin, End;
	TFunction<TArray<FMark>()> Marks;
	FWords Value;
	bool bFilled = false, bHeld = false;
};

// How much of something is done.
class SDone : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SDone) {}
		SLATE_ARGUMENT(TFunction<double()>, Share)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args) { Share = Args._Share; }
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(100, 4); }
	virtual bool ComputeVolatility() const override { return true; }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override;

private:
	TFunction<double()> Share;
};

// The colours of a map from left to right, with the numbers they stand for.
class SKey : public SLeafWidget
{
public:
	using FNumber = TPair<double, FString>; // and where it stands, from 0 to 1
	struct FBand
	{
		double From = 0, To = 1;
		bool bMost = false; // most people die there
	};
	SLATE_BEGIN_ARGS(SKey) {}
		SLATE_ARGUMENT(TFunction<FLinearColor(double)>, Colour)
		SLATE_ARGUMENT(TFunction<TArray<FNumber>()>, Numbers)
		SLATE_ARGUMENT(TFunction<TOptional<double>()>, Pointer)				 // a small arrow
		SLATE_ARGUMENT(TFunction<TArray<FBand>()>, Bands)					 // where it kills, as red lines above the colours
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(200, 45); }
	virtual bool ComputeVolatility() const override { return true; }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override;

private:
	TFunction<FLinearColor(double)> Colour;
	TFunction<TArray<FNumber>()> Numbers;
	TFunction<TOptional<double>()> Pointer;
	TFunction<TArray<FBand>()> Bands;
};

FVector2D Measure(const FString& Text, const FSlateFontInfo& Font, float Scale);
bool HasLength(TConstArrayView<FVector2D> Points); // Unreal stops with an error when it is given a line without any
} // namespace ImpactUi
