#include "ImpactWidgets.h"

#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateNoResource.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Internationalization/BreakIterator.h"
#include "Rendering/DrawElements.h"
#include "Widgets/Accessibility/SlateAccessibleWidgets.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBar.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SOverlay.h"

using namespace ImpactText;

namespace ImpactUi
{
const FLook& FLook::Get()
{
	static const FLook Look = [] {
		FLook L;
		const auto Flat = [](uint32 Rgb) { return FSlateColorBrush(Hex(Rgb)); };
		const auto Edged = [](uint32 Fill, uint32 Edge) { return FSlateRoundedBoxBrush(Hex(Fill), 0.0f, Hex(Edge), 1.0f); };
		const auto Style = [](const FSlateBrush& Normal, const FSlateBrush& Hovered, const FSlateBrush& Pressed) {
			return FButtonStyle().SetNormal(Normal).SetHovered(Hovered).SetPressed(Pressed).SetDisabled(Normal).SetNormalPadding(FMargin(0)).SetPressedPadding(FMargin(0));
		};
		L.Bare = Style(FSlateNoResource(), FSlateNoResource(), FSlateNoResource());
		L.Row = Style(FSlateNoResource(), Flat(0x262624), Flat(0x1e1e1c));
		L.First = Style(Flat(0x262624), Flat(0x30302d), Flat(0x1e1e1c));
		L.Main = Style(Flat(0xf4f4f2), Flat(0xffffff), Flat(0xd4d4d0));
		L.Quiet = Style(Edged(0x161615, 0x8a8a86), Edged(0x262624, 0xf4f4f2), Edged(0x1e1e1c, 0xb4b4b0));
		L.Small = Style(Flat(0x30302d), Flat(0x454541), Flat(0x252523));
		L.Body = FTextBlockStyle().SetFont(Font(15)).SetColorAndOpacity(Ink);
		L.Panel = Flat(0x161615);
		L.Box = Flat(0x262624);
		L.BoxEdge = Edged(0x262624, 0x8a8a86);
		L.Edge = Edged(0x161615, 0x3a3a38);
		L.White = FSlateColorBrush(FLinearColor::White);
		L.Round = FSlateRoundedBoxBrush(FLinearColor::White, STrack::Knob / 2);
		L.Disc = FSlateRoundedBoxBrush(FLinearColor::White, 18.0f);
		L.Circle = FSlateRoundedBoxBrush(FLinearColor::White); // as round as its size allows
		L.Pin = FSlateRoundedBoxBrush(FLinearColor::White, 8.0f, Hex(0x111111), 2.0f);
		return L;
	}();
	return Look;
}

FVector2D Measure(const FString& Text, const FSlateFontInfo& Font, float Scale)
{
	// At the size it is drawn, because small text does not scale evenly.
	return FVector2D(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, Font, Scale)) / Scale;
}

bool HasLength(TConstArrayView<FVector2D> Points)
{
	for (int32 i = 1; i < Points.Num(); ++i)
		if (FVector2f::DistSquared(FVector2f(Points[i - 1]), FVector2f(Points[i])) > 1e-4f)
			return true;
	return false;
}

namespace
{
// Where a line may end: as usual, but never after a slash, which would tear km/h apart, nor within a Japanese word of borrowed sounds, nor
// so that only a sign or two are left for the last line.
class FWholeUnits final : public IBreakIterator
{
public:
	virtual void SetString(FString&& InString) override
	{
		Own = MoveTemp(InString), View = Own;
		Usual->SetString(Own);
	}
	virtual void SetStringRef(FStringView InString) override
	{
		View = InString;
		Usual->SetStringRef(InString);
	}
	virtual int32 GetCurrentPosition() const override { return Usual->GetCurrentPosition(); }
	virtual int32 ResetToBeginning() override { return Usual->ResetToBeginning(); }
	virtual int32 ResetToEnd() override { return Usual->ResetToEnd(); }
	virtual int32 MoveToPrevious() override { return Skip(Usual->MoveToPrevious(), &IBreakIterator::MoveToPrevious); }
	virtual int32 MoveToNext() override { return Skip(Usual->MoveToNext(), &IBreakIterator::MoveToNext); }
	virtual int32 MoveToCandidateBefore(const int32 Index) override { return Skip(Usual->MoveToCandidateBefore(Index), &IBreakIterator::MoveToPrevious); }
	virtual int32 MoveToCandidateAfter(const int32 Index) override { return Skip(Usual->MoveToCandidateAfter(Index), &IBreakIterator::MoveToNext); }

private:
	int32 Skip(int32 At, int32 (IBreakIterator::*Further)())
	{
		while (At > 0 && At < View.Len() && IsWithin(At))
			At = ((*Usual).*Further)();
		return At;
	}
	bool IsWithin(int32 At) const
	{
		const auto Borrowed = [this](int32 i) { return View.IsValidIndex(i) && ((View[i] >= 0x30A1 && View[i] <= 0x30FA) || View[i] == 0x30FC); };
		if (View[At - 1] == TEXT('/') || (View.Len() - At <= 2 && View[At] >= 0x3000 && View.Len() > 8))
			return true;
		if (!Borrowed(At - 1) || !Borrowed(At))
			return false;
		int32 First = At, Last = At;
		while (Borrowed(First - 1))
			--First;
		while (Borrowed(Last + 1))
			++Last;
		return Last - First < 12; // longer ones may not fit on a line of their own
	}
	TSharedRef<IBreakIterator> Usual = FBreakIterator::CreateLineBreakIterator();
	FString Own;
	FStringView View;
};
} // namespace

TSharedRef<STextBlock> Words(FWords Text, float Size, bool bBold, const FLinearColor& Colour)
{
	return SNew(STextBlock).LineBreakPolicy(MakeShared<FWholeUnits>()).Font(Font(Size, bBold)).ColorAndOpacity(Colour).AutoWrapText(true).LineHeightPercentage(1.08f)
		.Text_Lambda([Text] { return FText::FromString(Text()); })
		.Visibility_Lambda([Text] { return Text().IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible; });
}

TSharedRef<STextBlock> RedIf(TFunction<bool()> Kills, TSharedRef<STextBlock> Text)
{
	Text->SetColorAndOpacity(TAttribute<FSlateColor>::CreateLambda([Kills] { return FSlateColor(Kills() ? Bad : Ink); }));
	return Text;
}

TSharedRef<STextBlock> RedMeans() { return Words(Say(TEXT("Red: people start to die.")), 14, false, Soft); }

TSharedRef<STextBlock> Words(const FString& Text, float Size, bool bBold, const FLinearColor& Colour)
{
	return SNew(STextBlock).LineBreakPolicy(MakeShared<FWholeUnits>()).Font(Font(Size, bBold)).ColorAndOpacity(Colour).AutoWrapText(true).LineHeightPercentage(1.08f).Text(FText::FromString(Text)).Visibility(EVisibility::HitTestInvisible);
}

TSharedRef<STextBlock> Aside(FWords Text, float Size)
{
	return SNew(STextBlock).Font(Font(Size)).ColorAndOpacity(Soft).Text_Lambda([Text] { return FText::FromString(Text ? Text() : FString()); }).Visibility(EVisibility::HitTestInvisible);
}

TSharedRef<SWidget> When(FTest Shown, TSharedRef<SWidget> Content)
{
	return SNew(SBox).Visibility_Lambda([Shown] { return Shown() ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })[ Content ];
}

void Put(const TSharedRef<SVerticalBox>& Into, TSharedRef<SWidget> Widget, float Above) { Into->AddSlot().AutoHeight().Padding(0, Above, 0, 0)[ Widget ]; }

TSharedRef<SWidget> Rule()
{
	return SNew(SBox).HeightOverride(1).Visibility(EVisibility::HitTestInvisible)[ SNew(SImage).Image(&FLook::Get().White).ColorAndOpacity(Faint) ];
}

// The bar lies beside the content instead of pushing it aside, which could make it wrap to more lines, need the bar no
// longer, and so on for ever.
static TArray<TWeakPtr<SScrollBox>>& Scrolls()
{
	static TArray<TWeakPtr<SScrollBox>> All;
	return All;
}

void ToTheTop()
{
	for (const TWeakPtr<SScrollBox>& One : Scrolls())
		if (const TSharedPtr<SScrollBox> Box = One.Pin())
			Box->ScrollToStart();
}

// The panel gets darker towards the bottom of a list that goes on, so that a line cut in half does not look like the last one.
class SMoreBelow : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SMoreBelow) {}
		SLATE_ARGUMENT(TWeakPtr<SScrollBox>, Of)
	SLATE_END_ARGS()
	void Construct(const FArguments& Args)
	{
		Whose = Args._Of;
		SetVisibility(EVisibility::HitTestInvisible);
		SetCanTick(false);
	}
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1, 44); }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
	{
		const TSharedPtr<SScrollBox> Box = Whose.Pin();
		const float Left = Box ? Box->GetScrollOffsetOfEnd() - Box->GetScrollOffset() : 0;
		if (Left < 2)
			return Layer;
		const FLinearColor Panel = Hex(0x161615);
		FSlateDrawElement::MakeGradient(Out, Layer, Geometry.ToPaintGeometry(), {FSlateGradientStop(FVector2D::ZeroVector, Panel.CopyWithNewOpacity(0)), FSlateGradientStop(FVector2D(Geometry.GetLocalSize()), Panel.CopyWithNewOpacity(0.94f * FMath::Min(Left / 30, 1.f)))}, Orient_Horizontal);
		return Layer + 1;
	}

private:
	TWeakPtr<SScrollBox> Whose;
};

TSharedRef<SWidget> Scrolling(TSharedRef<SWidget> Content)
{
	static const FScrollBoxStyle Plain = FScrollBoxStyle().SetTopShadowBrush(FSlateNoResource()).SetBottomShadowBrush(FSlateNoResource()).SetLeftShadowBrush(FSlateNoResource()).SetRightShadowBrush(FSlateNoResource());
	const TSharedRef<SScrollBar> Bar = SNew(SScrollBar).Thickness(FVector2D(6, 6)).Padding(0);
	const TSharedRef<SScrollBox> Box = SNew(SScrollBox).Style(&Plain).ExternalScrollbar(Bar) + SScrollBox::Slot()[ Content ];
	Scrolls().RemoveAll([](const TWeakPtr<SScrollBox>& One) { return !One.IsValid(); });
	Scrolls().Add(Box);
	return SNew(SOverlay)
		+ SOverlay::Slot()[ Box ]
		+ SOverlay::Slot().VAlign(VAlign_Bottom)[ SNew(SMoreBelow).Of(Box) ]
		+ SOverlay::Slot().HAlign(HAlign_Right).Padding(0, 0, -18, 0)[ Bar ];
}

// What a screen reader such as VoiceOver gets to know. It reads the words on a button by itself, but not whether the button is the chosen one.
#if WITH_ACCESSIBILITY
namespace
{
class FHeardPress final : public FSlateAccessibleWidget, public IAccessibleActivatable, public IAccessibleProperty
{
public:
	FHeardPress(TWeakPtr<SWidget> Of, FTest InOn, FAct InAct) : FSlateAccessibleWidget(Of, EAccessibleWidgetType::CheckBox), On(MoveTemp(InOn)), Act(MoveTemp(InAct)) {}
	virtual IAccessibleActivatable* AsActivatable() override { return this; }
	virtual IAccessibleProperty* AsProperty() override { return this; }
	virtual void Activate() override
	{
		if (Widget.IsValid())
			Act();
	}
	virtual bool IsCheckable() const override { return true; }
	virtual bool GetCheckedState() const override { return Widget.IsValid() && On(); }
	virtual FString GetValue() const override { return GetCheckedState() ? TEXT("1") : TEXT("0"); }
	virtual FVariant GetValueAsVariant() const override { return FVariant(GetCheckedState()); }

private:
	FTest On;
	FAct Act;
};

class FHeardTrack final : public FSlateAccessibleWidget, public IAccessibleProperty
{
public:
	explicit FHeardTrack(TWeakPtr<SWidget> Of) : FSlateAccessibleWidget(Of, EAccessibleWidgetType::Slider) {}
	virtual IAccessibleProperty* AsProperty() override { return this; }
	virtual bool IsReadOnly() const override { return !Widget.IsValid(); }
	virtual float GetStepSize() const override { return 0.05f; }
	virtual float GetMinimum() const override { return 0; }
	virtual float GetMaximum() const override { return 1; }
	virtual FString GetValue() const override { return FString::SanitizeFloat(Widget.IsValid() ? One().Stands() : 0); }
	virtual FVariant GetValueAsVariant() const override { return FVariant(Widget.IsValid() ? One().Reads() : FString()); }
	virtual void SetValue(const FString& Text) override
	{
		if (Widget.IsValid())
			One().Put(FCString::Atod(*Text));
	}

private:
	STrack& One() const { return static_cast<STrack&>(*Widget.Pin()); }
};
} // namespace

TSharedRef<FSlateAccessibleWidget> STrack::CreateAccessibleWidget() { return MakeShared<FHeardTrack>(SharedThis(this)); }
#endif

void STrack::Put(double Where)
{
	if (Begin)
		Begin();
	Move(FMath::Clamp(Where, 0.0, 1.0));
	if (End)
		End();
}

class SPress : public SButton
{
public:
	FTest On; // for those that can be on or off
	FAct Act;
#if WITH_ACCESSIBILITY
	virtual TSharedRef<FSlateAccessibleWidget> CreateAccessibleWidget() override { return On ? StaticCastSharedRef<FSlateAccessibleWidget>(MakeShared<FHeardPress>(SharedThis(this), On, Act)) : SButton::CreateAccessibleWidget(); }
#endif
};

static TSharedRef<SWidget> Press(const FButtonStyle& Style, FAct Action, FName Tag, TSharedRef<SWidget> Content, const FMargin& Padding = FMargin(0), FTest On = nullptr)
{
	const TSharedRef<SPress> One = SNew(SPress).ButtonStyle(&Style).IsFocusable(false).ContentPadding(Padding).Cursor(EMouseCursor::Hand).Tag(Tag).HAlign(HAlign_Fill).VAlign(VAlign_Center)
		.OnClicked_Lambda([Action] { Action(); return FReply::Handled(); })[ Content ];
	One->On = MoveTemp(On), One->Act = Action;
	return One;
}

namespace
{
// A triangle, or two bars while time is running.
class SPlayMark : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SPlayMark) {}
	SLATE_END_ARGS()
	void Construct(const FArguments&, FTest InRunning)
	{
		Running = MoveTemp(InRunning);
		SetCanTick(false);
	}
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(16, 16); }
	virtual bool ComputeVolatility() const override { return true; }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
	{
		const FLinearColor Black = Hex(0x111111);
		const auto Bar = [&](double X, double Y, double Width, double Height) {
			FSlateDrawElement::MakeBox(Out, Layer, Geometry.ToPaintGeometry(FVector2D(Width, Height), FSlateLayoutTransform(FVector2D(X, Y))), &FLook::Get().White, ESlateDrawEffect::None, Black);
		};
		if (Running())
		{
			Bar(2, 1, 4, 14);
			Bar(10, 1, 4, 14);
			return Layer;
		}
		for (double X = 4; X < 13; X += 1) // the lines around it smooth the edges
			Bar(X, 8 - 6 * (13.5 - X) / 9.5, 1, 12 * (13.5 - X) / 9.5);
		FSlateDrawElement::MakeLines(Out, Layer, Geometry.ToPaintGeometry(), TArray<FVector2D>{{4, 1.5}, {14.5, 8}, {4, 14.5}, {4, 1.5}}, ESlateDrawEffect::None, Black, true, 1.5f);
		return Layer;
	}

private:
	FTest Running;
};
} // namespace

// Apple's Human Interface Guidelines ask for 44 points, which are 46 of the units here on the smallest iPad.
bool ForFingers()
{
	static const bool bFingers = PLATFORM_IOS || FParse::Param(FCommandLine::Get(), TEXT("Fingers"));
	return bFingers;
}

TSharedRef<SWidget> Small(FWords Text, FAct Action, FName Tag, float Size)
{
	return SNew(SHorizontalBox)
		.Visibility_Lambda([Text] { return Text().IsEmpty() ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible; })
		+ SHorizontalBox::Slot().AutoWidth()[ Press(FLook::Get().Small, MoveTemp(Action), Tag,
			SNew(STextBlock).Font(Font(Size, true)).ColorAndOpacity(Ink).Text_Lambda([Text] { return FText::FromString(Text()); }), ForFingers() ? FMargin(15, 14) : FMargin(11, 5)) ];
}
TSharedRef<SWidget> Small(const FString& Text, FAct Action, FName Tag, float Size) { return Small([Text] { return Text; }, MoveTemp(Action), Tag, Size); }
TSharedRef<SWidget> SmallMain(FWords Text, FAct Action, FName Tag, FTest Main, float Size)
{
	const auto Said = [Text] { return FText::FromString(Text()); };
	const FMargin Room = ForFingers() ? FMargin(15, 14) : FMargin(11, 5);
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[ When(Main, Press(FLook::Get().Main, Action, Tag, SNew(STextBlock).Font(Font(Size, true)).ColorAndOpacity(Dark).Text_Lambda(Said), Room)) ]
		+ SHorizontalBox::Slot().AutoWidth()[ When([Main] { return !Main(); }, Press(FLook::Get().Small, Action, Tag, SNew(STextBlock).Font(Font(Size, true)).ColorAndOpacity(Ink).Text_Lambda(Said), Room)) ];
}
TSharedRef<SWidget> HeadOf(TSharedRef<SWidget> Left, TSharedRef<SWidget> Right)
{
	return SNew(SHorizontalBox) + SHorizontalBox::Slot().VAlign(VAlign_Center)[ Left ] + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ Right ];
}

TSharedRef<SWidget> Link(const FString& Text, FAct Action, FName Tag, float Size)
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[ Press(FLook::Get().Bare, MoveTemp(Action), Tag, SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ SNew(STextBlock).Font(Font(Size)).ColorAndOpacity(Ink).Text(FText::FromString(Text)) ]
			+ SVerticalBox::Slot().AutoHeight()[ SNew(SBox).HeightOverride(1)[ SNew(SImage).Image(&FLook::Get().White).ColorAndOpacity(Soft) ] ], FMargin(0, ForFingers() ? 13 : 0)) ];
}

class SDoneMark : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SDoneMark) {}
	SLATE_END_ARGS()
	void Construct(const FArguments&, TFunction<FLinearColor()> InColour)
	{
		Colour = MoveTemp(InColour);
		SetCanTick(false);
	}
	virtual bool ComputeVolatility() const override { return true; }
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(11, 11); }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
	{
		const FVector2D Size = Geometry.GetLocalSize();
		FSlateDrawElement::MakeLines(Out, Layer, Geometry.ToPaintGeometry(), TArray<FVector2D>{Size * FVector2D(0.06, 0.56), Size * FVector2D(0.36, 0.86), Size * FVector2D(0.94, 0.16)}, ESlateDrawEffect::None, Colour(), true, 1.8f);
		return Layer;
	}

private:
	TFunction<FLinearColor()> Colour; // transparent for none
};
TSharedRef<SWidget> DoneMark() { return SNew(SDoneMark, [] { return Soft; }); }

void Dashed(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FVector2D& From, double Width, double Thick)
{
	constexpr double Dash = 6, Gap = 4;
	for (double X = 0; X < Width - 0.5; X += Dash + Gap)
		FSlateDrawElement::MakeBox(Out, Layer, Geometry.ToPaintGeometry(FVector2D(FMath::Min(Dash, Width - X), Thick), FSlateLayoutTransform(From + FVector2D(X, 0))), &FLook::Get().White, ESlateDrawEffect::None, Bad);
}

class SDeadline : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SDeadline) {}
	SLATE_END_ARGS()
	void Construct(const FArguments&, bool bInMost)
	{
		bMost = bInMost;
		SetCanTick(false);
	}
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(26, 4); }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
	{
		if (bMost)
			FSlateDrawElement::MakeBox(Out, Layer, Geometry.ToPaintGeometry(FVector2D(26, 4), FSlateLayoutTransform()), &FLook::Get().White, ESlateDrawEffect::None, Bad);
		else
			Dashed(Out, Layer, Geometry, FVector2D(0, 1), 26, 2);
		return Layer;
	}

private:
	bool bMost = false;
};
TSharedRef<SWidget> Deadline(bool bMost) { return SNew(SDeadline, bMost); }

TSharedRef<SWidget> PlayMark(FTest Running) { return SNew(SPlayMark, MoveTemp(Running)); }

TSharedRef<SWidget> Button(FWords Text, FAct Action, FName Tag, bool bMain, FTest Marked)
{
	const TSharedRef<SWidget> Name = SNew(STextBlock).Font(Font(bMain ? 17 : 15, true)).ColorAndOpacity(bMain ? Hex(0x111111) : Ink).Justification(ETextJustify::Center).Text_Lambda([Text] { return FText::FromString(Text()); });
	return Press(bMain ? FLook::Get().Main : FLook::Get().Quiet, MoveTemp(Action), Tag, !Marked ? Name : StaticCastSharedRef<SWidget>(SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 9, 0)[ When(MoveTemp(Marked), PlayMark([] { return false; })) ]
		+ SHorizontalBox::Slot().AutoWidth()[ Name ]
		+ SHorizontalBox::Slot().FillWidth(1)), bMain ? FMargin(18, 13) : FMargin(16, 10));
}
TSharedRef<SWidget> Button(const FString& Text, FAct Action, FName Tag, bool bMain) { return Button([Text] { return Text; }, MoveTemp(Action), Tag, bMain); }

TSharedRef<SWidget> Choice(const FString& Name, const FString& About, FAct Action, FName Tag, FTest Chosen)
{
	const TSharedRef<SVerticalBox> Lines = SNew(SVerticalBox);
	const auto Colour = [Chosen](const FLinearColor& Normal) { return [Chosen, Normal] { return FSlateColor(Chosen && Chosen() ? Hex(0x111111) : Normal); }; };
	Lines->AddSlot().AutoHeight()[ SNew(STextBlock).Font(Font(17, true)).AutoWrapText(true).ColorAndOpacity_Lambda(Colour(Ink)).Text(FText::FromString(Name)) ];
	if (!About.IsEmpty())
		Lines->AddSlot().AutoHeight().Padding(0, 3, 0, 0)[ SNew(STextBlock).Font(Font(14)).AutoWrapText(true).ColorAndOpacity_Lambda(Colour(Soft)).Text(FText::FromString(About)) ];
	return Press(FLook::Get().Quiet, MoveTemp(Action), Tag, SNew(SBorder).Padding(FMargin(16, 12)).BorderImage_Lambda([Chosen] { return Chosen && Chosen() ? &FLook::Get().White : FStyleDefaults::GetNoBrush(); })
		.BorderBackgroundColor(Ink)[ Lines ], FMargin(0), Chosen);
}

TSharedRef<SWidget> Listed(const FString& Lead, const FString& Name, const FString& About, FAct Action, FName Tag)
{
	const TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox);
	if (!Lead.IsEmpty())
		Line->AddSlot().AutoWidth()[ SNew(SBox).WidthOverride(104).Padding(FMargin(0, 0, 10, 0))[ Words(Lead, 15, false, Soft) ] ];
	Line->AddSlot().VAlign(VAlign_Center)
		[ SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ Words(Name, 15, true) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 1, 0, 0)[ Words(About, 14, false, Soft) ] ];
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Rule() ]
		+ SVerticalBox::Slot().AutoHeight()[ Press(FLook::Get().Row, MoveTemp(Action), Tag, Line, FMargin(0, Lead.IsEmpty() && !ForFingers() ? 5 : 9)) ];
}

TSharedRef<SWidget> Switch(const TArray<FOption>& Options, bool bWide)
{
	const TSharedRef<SHorizontalBox> Box = SNew(SHorizontalBox);
	bool bFirst = true;
	for (const FOption& O : Options)
	{
		const auto Lit = [Chosen = O.Chosen] { return Chosen(); };
		const TSharedRef<SWidget> One = SNew(SBox).Visibility_Lambda([Fits = O.Fits] { return !Fits || Fits() ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
			[ SNew(SBorder).Padding(1).BorderImage(&FLook::Get().White).BorderBackgroundColor(Faint)
				[ Press(FLook::Get().Row, O.Pick, FName(O.Name), SNew(SBorder).Padding(FMargin(bWide ? 4 : 13, ForFingers() ? 15 : 8)).HAlign(HAlign_Center).BorderImage(&FLook::Get().White)
					.BorderBackgroundColor_Lambda([Lit] { return FSlateColor(Lit() ? Ink : Dark); })
					[ SNew(STextBlock).Text(FText::FromString(O.Name)).Font_Lambda([Lit] { return Font(14, Lit()); }).ColorAndOpacity_Lambda([Lit] { return FSlateColor(Lit() ? Hex(0x111111) : Ink); }) ], FMargin(0), Lit) ] ];
		const FMargin Overlap(bFirst ? 0 : -1, 0, 0, 0); // one line between them, not two
		bFirst = false;
		if (bWide)
			Box->AddSlot().FillWidth(static_cast<float>(60 + Measure(O.Name, Font(14, true), 1).X)).Padding(Overlap)[ One ]; // wider for longer words
		else
			Box->AddSlot().AutoWidth().Padding(Overlap)[ One ];
	}
	return Box;
}

TSharedRef<SWidget> Tabs(const TArray<FOption>& Options)
{
	const TSharedRef<SHorizontalBox> Box = SNew(SHorizontalBox);
	for (const FOption& O : Options)
	{
		const auto Lit = [Chosen = O.Chosen] { return Chosen(); };
		Box->AddSlot().AutoWidth()
			[ SNew(SBox).Padding(FMargin(0, 0, 16, 0)).Visibility_Lambda([Fits = O.Fits] { return !Fits || Fits() ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
				[ Press(FLook::Get().Bare, O.Pick, FName(O.Name), SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0, ForFingers() ? 16 : 0, 0, 8)[ SNew(STextBlock).Text(FText::FromString(O.Name)).Font(Font(15, true)).ColorAndOpacity_Lambda([Lit] { return FSlateColor(Lit() ? Ink : Soft); }) ]
					+ SVerticalBox::Slot().AutoHeight()[ SNew(SBox).HeightOverride(3)[ SNew(SImage).Image(&FLook::Get().White).ColorAndOpacity_Lambda([Lit] { return FSlateColor(Lit() ? Ink : FLinearColor::Transparent); }) ] ], FMargin(0), Lit) ] ];
	}
	return SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[ Box ] + SVerticalBox::Slot().AutoHeight()[ Rule() ];
}

TSharedRef<SWidget> Tick(FWords Name, FAct Flip, FTest On, FName Tag, TFunction<FLinearColor()> Colour)
{
	return Press(FLook::Get().Row, MoveTemp(Flip), Tag, SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)
		[ SNew(SBorder).Padding(1.5f).BorderImage(&FLook::Get().White).BorderBackgroundColor_Lambda([On, Colour] { return FSlateColor(On() && Colour ? Colour() : Soft); })
			[ SNew(SBorder).Padding(1.5f).BorderImage(&FLook::Get().White).BorderBackgroundColor(Dark)
				[ SNew(SBox).WidthOverride(11).HeightOverride(11)[ SNew(SDoneMark, [On, Colour] { return !On() ? FLinearColor::Transparent : Colour ? Colour() : Ink; }) ] ] ] ]
		+ SHorizontalBox::Slot().VAlign(VAlign_Center)[ SNew(STextBlock).Font(Font(15)).AutoWrapText(true).ColorAndOpacity_Lambda([On] { return FSlateColor(On() ? Ink : Soft); }).Text_Lambda([Name] { return FText::FromString(Name()); }) ], FMargin(0, 5), On);
}

// ---- Swatch --------------------------------------------------------------------------------------------------

static void Shade(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FVector2D& Corner, const FVector2D& Size, TFunctionRef<FLinearColor(double)> Colour, float Opacity = 1)
{
	constexpr int32 Steps = 24;
	TArray<FSlateGradientStop> Stops;
	for (int32 i = 0; i <= Steps; ++i)
		Stops.Emplace(FVector2D(Size.X * i / Steps, 0), Colour(static_cast<double>(i) / Steps).CopyWithNewOpacity(Opacity));
	FSlateDrawElement::MakeGradient(Out, Layer, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Corner)), MoveTemp(Stops), Orient_Vertical);
}

class SSwatch : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SSwatch) {}
	SLATE_END_ARGS()
	void Construct(const FArguments&, TFunction<FLinearColor(double)> InColour, FTest InLit)
	{
		Colour = MoveTemp(InColour);
		Lit = MoveTemp(InLit);
		SetCanTick(false);
	}
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(18, 18); }
	virtual bool ComputeVolatility() const override { return true; }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
	{
		Shade(Out, Layer, Geometry, FVector2D::ZeroVector, Geometry.GetLocalSize(), Colour, !Lit || Lit() ? 1 : 0.25f);
		return Layer;
	}

private:
	TFunction<FLinearColor(double)> Colour;
	FTest Lit;
};

TSharedRef<SWidget> Swatch(TFunction<FLinearColor(double)> Colour, FTest Lit) { return SNew(SSwatch, MoveTemp(Colour), MoveTemp(Lit)); }

// ---- Track ---------------------------------------------------------------------------------------------------

static constexpr float NamesTop = 23;

void STrack::Construct(const FArguments& Args)
{
	Place = Args._Place;
	Move = Args._Move;
	Begin = Args._Begin;
	End = Args._End;
	Marks = Args._Marks;
	bFilled = Args._Filled;
	Value = Args._Value;
	SetCanTick(false);
#if WITH_ACCESSIBILITY
	if (Args._Name)
		SetAccessibleBehavior(EAccessibleBehavior::Custom, TAttribute<FText>::CreateLambda([Said = Args._Name] { return FText::FromString(Said()); }));
#endif
}

TArray<STrack::FName_> STrack::Lay(const FGeometry& Geometry, const TArray<FMark>& All) const
{
	const double Width = Geometry.GetLocalSize().X;
	TArray<FName_> Out;
	for (int32 i = 0; i < All.Num(); ++i)
	{
		if (All[i].Name.IsEmpty())
			continue;
		const FVector2D Size = Measure(All[i].Name, Font(13), Geometry.Scale);
		const double Left = FMath::Clamp(FMath::Lerp(static_cast<double>(Inset), Width - Inset, All[i].Place) - Size.X / 2, 0.0, FMath::Max(0.0, Width - Size.X));
		const FBox2D Box(FVector2D(Left, NamesTop), FVector2D(Left + Size.X, NamesTop + Size.Y));
		if (!Out.ContainsByPredicate([&Box](const FName_& Other) { return Box.Min.X < Other.Box.Max.X + 8 && Other.Box.Min.X < Box.Max.X + 8; }))
			Out.Add({Box, i});
	}
	return Out;
}

int32 STrack::OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const
{
	const double Width = Geometry.GetLocalSize().X, Middle = Knob / 2 + 1, From = Inset, To = Width - Inset;
	const double At = FMath::Lerp(From, To, FMath::Clamp(Place(), 0.0, 1.0));
	const auto Fill = [&](int32 Up, double X, double Y, double W, double H, const FLinearColor& Colour, const FSlateBrush* Brush) {
		FSlateDrawElement::MakeBox(Out, Layer + Up, Geometry.ToPaintGeometry(FVector2D(W, H), FSlateLayoutTransform(FVector2D(X, Y))), Brush, ESlateDrawEffect::None, Colour);
	};
	const FLook& Look = FLook::Get();
	Fill(0, From, Middle - 2, To - From, 4, Faint, &Look.White);
	if (bFilled)
		Fill(1, From, Middle - 2, At - From, 4, Ink, &Look.White);
	if (Marks)
	{
		const TArray<FMark> All = Marks();
		for (const FMark& M : All)
			Fill(2, FMath::Lerp(From, To, M.Place) - 1, Middle - 5, 2, 10, Soft, &Look.White);
		const TArray<FName_> Named = Lay(Geometry, All);
		// Under the pointer the one that it points at, in place of whatever else is there.
		int32 Pointed = INDEX_NONE;
		if (IsHovered() && !bHeld && bFilled)
		{
			const FVector2D Where = FVector2D(Geometry.AbsoluteToLocal(FSlateApplication::Get().GetCursorPos()));
			double Closest = 7;
			for (int32 i = 0; i < All.Num(); ++i)
				if (const double Off = FMath::Abs(FMath::Lerp(From, To, All[i].Place) - Where.X); Where.Y < NamesTop - 2 && !All[i].Name.IsEmpty() && Off < Closest)
					Closest = Off, Pointed = i;
			if (Named.ContainsByPredicate([Pointed](const FName_& N) { return N.Mark == Pointed; }))
				Pointed = INDEX_NONE;
		}
		const FVector2D Size = Pointed == INDEX_NONE ? FVector2D::ZeroVector : Measure(All[Pointed].Name, Font(13), Geometry.Scale);
		const double Left = Pointed == INDEX_NONE ? 0 : FMath::Clamp(FMath::Lerp(From, To, All[Pointed].Place) - Size.X / 2, 0.0, FMath::Max(0.0, Width - Size.X));
		if (Pointed != INDEX_NONE)
			FSlateDrawElement::MakeText(Out, Layer + 2, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(FVector2D(Left, NamesTop))), All[Pointed].Name, Font(13), ESlateDrawEffect::None, Ink);
		for (const FName_& N : Named)
			if (Pointed == INDEX_NONE || N.Box.Max.X + 8 < Left || N.Box.Min.X - 8 > Left + Size.X)
				FSlateDrawElement::MakeText(Out, Layer + 2, Geometry.ToPaintGeometry(N.Box.GetSize(), FSlateLayoutTransform(N.Box.Min)), All[N.Mark].Name, Font(13), ESlateDrawEffect::None, Soft);
	}
	Fill(3, At - Knob / 2 - 3, Middle - Knob / 2 - 3, Knob + 6, Knob + 6, Dark, &Look.Round);
	Fill(4, At - Knob / 2, Middle - Knob / 2, Knob, Knob, bHeld || IsHovered() ? FLinearColor::White : Ink, &Look.Round);
	return Layer + 5;
}

int32 SDone::OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const
{
	const FVector2D Size = FVector2D(Geometry.GetLocalSize());
	const auto Fill = [&](int32 Up, double Width, const FLinearColor& Colour) {
		FSlateDrawElement::MakeBox(Out, Layer + Up, Geometry.ToPaintGeometry(FVector2D(Width, Size.Y), FSlateLayoutTransform()), &FLook::Get().White, ESlateDrawEffect::None, Colour);
	};
	Fill(0, Size.X, Faint);
	Fill(1, Size.X * FMath::Clamp(Share(), 0.0, 1.0), Ink);
	return Layer + 2;
}

double STrack::PlaceOf(const FGeometry& Geometry, const FPointerEvent& Event) const
{
	const double X = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()).X, Width = Geometry.GetLocalSize().X;
	const double Line = FMath::Max(1.0, Width - 2 * Inset), Here = FMath::Clamp((X - Inset) / Line, 0.0, 1.0);
	// Marks hold on to the knob a little, or a hand would never hit due west or 45 degrees.
	if (Marks && !bFilled)
		for (const FMark& M : Marks())
			if (FMath::Abs(M.Place - Here) * Line < 2.5)
				return M.Place;
	return Here;
}

FReply STrack::OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (Event.GetEffectingButton() != EKeys::LeftMouseButton)
		return FReply::Handled();
	const FVector2D At = FVector2D(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()));
	if (Marks && At.Y > NamesTop - 2)
	{
		const TArray<FMark> All = Marks();
		for (const FName_& N : Lay(Geometry, All))
			if (At.X > N.Box.Min.X - 4 && At.X < N.Box.Max.X + 4)
			{
				const FMark& M = All[N.Mark];
				M.Pick ? M.Pick() : Move(M.Place);
				break;
			}
		return FReply::Handled();
	}
	bHeld = true;
	if (Begin)
		Begin();
	Move(PlaceOf(Geometry, Event));
	return FReply::Handled().CaptureMouse(SharedThis(this));
}

FReply STrack::OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (!bHeld || !HasMouseCapture())
		return FReply::Unhandled();
	Move(PlaceOf(Geometry, Event));
	return FReply::Handled();
}

FReply STrack::OnMouseButtonUp(const FGeometry&, const FPointerEvent& Event)
{
	if (Event.GetEffectingButton() != EKeys::LeftMouseButton || !bHeld)
		return FReply::Handled();
	bHeld = false;
	if (End)
		End();
	return FReply::Handled().ReleaseMouseCapture();
}

void STrack::OnMouseCaptureLost(const FCaptureLostEvent&)
{
	if (bHeld && End)
		End();
	bHeld = false;
}

// ---- Key -----------------------------------------------------------------------------------------------------

void SKey::Construct(const FArguments& Args)
{
	Colour = Args._Colour;
	Numbers = Args._Numbers;
	Pointer = Args._Pointer;
	Bands = Args._Bands;
	SetCanTick(false);
}

int32 SKey::OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const
{
	const double Width = Geometry.GetLocalSize().X;
	constexpr double Top = 10, Height = 12;
	Shade(Out, Layer, Geometry, FVector2D(0, Top), FVector2D(Width, Height), Colour);
	if (Bands)
		for (const FBand& Band : Bands())
			if (const double From = FMath::Clamp(Band.From, 0.0, 1.0) * Width, To = FMath::Clamp(Band.To, 0.0, 1.0) * Width; To > From)
			{
				// Above the colours, where no numbers are, with a notch into them at the very value.
				const auto Box = [&](double X, double Y, double W, double H, const FLinearColor& Of) { FSlateDrawElement::MakeBox(Out, Layer + 1, Geometry.ToPaintGeometry(FVector2D(W, H), FSlateLayoutTransform(FVector2D(X, Y))), &FLook::Get().White, ESlateDrawEffect::None, Of); };
				if (Band.bMost)
					Box(From, Top - 6, To - From, 4, Bad);
				else
					Dashed(Out, Layer + 1, Geometry, FVector2D(From, Top - 5), To - From, 2);
				const double Edge = Band.From > 0 ? From : To - 2;
				if (Edge > 1 && Edge < Width - 3)
					Box(Edge - 1, Top - 6, 4, 11, Dark), Box(Edge, Top - 6, 2, 10, Bad);
			}
	double Free = -1e9; // where there is room for the next number
	const TArray<TPair<double, FString>> All = Numbers();
	for (int32 i = 0; i < All.Num(); ++i)
	{
		const FVector2D Size = Measure(All[i].Value, Font(13), Geometry.Scale);
		const double X = All[i].Key * Width, Left = FMath::Clamp(X - Size.X / 2, 0.0, Width - Size.X);
		if (Left < Free)
			continue;
		Free = Left + Size.X + 9;
		FSlateDrawElement::MakeBox(Out, Layer + 1, Geometry.ToPaintGeometry(FVector2D(1, 5), FSlateLayoutTransform(FVector2D(FMath::Clamp(X, 0.0, Width - 1), Top + Height + 3))), &FLook::Get().White, ESlateDrawEffect::None, Soft);
		FSlateDrawElement::MakeText(Out, Layer + 1, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(FVector2D(Left, Top + Height + 8))), All[i].Value, Font(13), ESlateDrawEffect::None, Ink);
	}
	if (const TOptional<double> At = Pointer ? Pointer() : TOptional<double>())
	{
		const double X = FMath::Clamp(*At, 0.0, 1.0) * Width;
		FSlateDrawElement::MakeBox(Out, Layer + 2, Geometry.ToPaintGeometry(FVector2D(5, Height + 6), FSlateLayoutTransform(FVector2D(X - 2.5, Top - 3))), &FLook::Get().White, ESlateDrawEffect::None, Dark);
		FSlateDrawElement::MakeBox(Out, Layer + 3, Geometry.ToPaintGeometry(FVector2D(3, Height + 4), FSlateLayoutTransform(FVector2D(X - 1.5, Top - 2))), &FLook::Get().White, ESlateDrawEffect::None, FLinearColor::White);
	}
	return Layer + 4;
}
} // namespace ImpactUi
