// What lies over the picture itself: the handles that fold the panels away, and the dial that turns the view.
#include "ImpactMode.h"
#include "ImpactOrbits.h"
#include "ImpactPanel.h"
#include "ImpactScene.h"
#include "ImpactText.h"
#include "ImpactWidgets.h"
#include "Misc/ConfigCacheIni.h"
#include "Rendering/DrawElements.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SOverlay.h"

using namespace ImpactText;
using namespace ImpactUi;

namespace
{
constexpr const TCHAR* Section = TEXT("CommonApocalypse.Look");

void Chevron(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FVector2D& Tip, const FVector2D& Way, double Size, const FLinearColor& Colour)
{
	const FVector2D Back = Tip - Way * Size, Across(-Way.Y * Size, Way.X * Size);
	FSlateDrawElement::MakeLines(Out, Layer, Geometry.ToPaintGeometry(), TArray<FVector2D>{Back + Across, Tip, Back - Across}, ESlateDrawEffect::None, Colour, true, 2.0f);
}

// Which way the panel would go.
class SChevron : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SChevron) {}
	SLATE_END_ARGS()
	void Construct(const FArguments&, TFunction<FVector2D()> InWay)
	{
		Way = MoveTemp(InWay);
		SetCanTick(false);
	}
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(14, 14); }
	virtual bool ComputeVolatility() const override { return true; }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
	{
		const FVector2D To = Way();
		Chevron(Out, Layer, Geometry, FVector2D(Geometry.GetLocalSize()) / 2 + To * 3, To, 6, Ink);
		return Layer;
	}

private:
	TFunction<FVector2D()> Way;
};

// Press it anywhere: the view turns to that side, and faster further from the middle. The letter says where north is.
class SDial : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SDial) {}
		SLATE_ARGUMENT(TFunction<void(double, double)>, Turn) // in degrees, to the right and up
		SLATE_ARGUMENT(TFunction<double()>, North)			  // clockwise from the top
		SLATE_ARGUMENT(TFunction<bool(FVector2D)>, CanTurn)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args)
	{
		TurnBy = Args._Turn, North = Args._North, CanTurn = Args._CanTurn;
		SetCanTick(true);
	}
	bool IsHeld() const { return bHeld && HasMouseCapture(); }
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(Wide(), Wide()); }
	virtual bool ComputeVolatility() const override { return true; }
	virtual FCursorReply OnCursorQuery(const FGeometry&, const FPointerEvent&) const override { return FCursorReply::Cursor(EMouseCursor::Hand); }

	virtual void Tick(const FGeometry& Geometry, double Now, float DeltaSeconds) override
	{
		SLeafWidget::Tick(Geometry, Now, DeltaSeconds);
		bHeld = IsHeld(); // the view may have changed in the meantime, and the dial with it
		if (bHeld)
			Go(70 * FMath::Min(DeltaSeconds, 0.1f));
	}
	virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override
	{
		if (Event.GetEffectingButton() != EKeys::LeftMouseButton)
			return FReply::Unhandled();
		bHeld = true;
		Aim(Geometry, Event);
		Go(6); // so that a short click does something as well
		return FReply::Handled().CaptureMouse(SharedThis(this));
	}
	virtual FReply OnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& Event) override { return OnMouseButtonDown(Geometry, Event); }
	virtual FReply OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override
	{
		if (!bHeld)
			return FReply::Unhandled();
		Aim(Geometry, Event);
		return FReply::Handled();
	}
	virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent& Event) override
	{
		if (!bHeld || Event.GetEffectingButton() != EKeys::LeftMouseButton)
			return FReply::Unhandled();
		bHeld = false;
		return FReply::Handled().ReleaseMouseCapture();
	}
	virtual void OnMouseCaptureLost(const FCaptureLostEvent&) override { bHeld = false; }

	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
	{
		const double Radius = Wide() / 2;
		const FVector2D Middle(Radius, Radius);
		const auto Disc = [&](const FVector2D& At, double R, const FLinearColor& Colour) {
			FSlateDrawElement::MakeBox(Out, Layer, Geometry.ToPaintGeometry(FVector2D(2 * R, 2 * R), FSlateLayoutTransform(At - FVector2D(R, R))), &FLook::Get().Circle, ESlateDrawEffect::None, Colour);
		};
		Disc(Middle, Radius, Hex(0x3a3a38));
		Disc(Middle, Radius - 1, Dark);
		++Layer;
		for (const FVector2D& Way : {FVector2D(1, 0), FVector2D(-1, 0), FVector2D(0, 1), FVector2D(0, -1)})
			Chevron(Out, Layer, Geometry, Middle + Way * (0.56 * Radius), Way, 0.13 * Radius, !CanTurn(FVector2D(Way.X, -Way.Y)) ? Hex(0x5a5a57) : bHeld && (Way | Aimed) > 0.35 ? Ink : Soft);
		if (bHeld)
			Disc(Middle + Aimed * (0.4 * Radius), 0.12 * Radius, Ink);
		// North runs round the edge.
		const double Angle = FMath::DegreesToRadians(North());
		const FVector2D Up(FMath::Sin(Angle), -FMath::Cos(Angle));
		const FString Letter = Say(TEXT("N"));
		const FSlateFontInfo Face = Font(12, true);
		const FVector2D Size = Measure(Letter, Face, Geometry.Scale);
		FSlateDrawElement::MakeText(Out, Layer + 1, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Middle + Up * (0.8 * Radius) - Size / 2)), Letter, Face, ESlateDrawEffect::None, Ink);
		return Layer + 1;
	}

private:
	static double Wide() { return ForFingers() ? 120 : 96; }
	void Aim(const FGeometry& Geometry, const FPointerEvent& Event)
	{
		Aimed = (FVector2D(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition())) / Wide() - FVector2D(0.5, 0.5)) * 2;
		if (Aimed.Size() < 0.12)
			Aimed = FVector2D::ZeroVector;
		Aimed = Aimed.GetClampedToMaxSize(1);
	}
	void Go(double Degrees) { TurnBy(Aimed.X * Degrees, -Aimed.Y * Degrees); }
	TFunction<void(double, double)> TurnBy;
	TFunction<double()> North;
	TFunction<bool(FVector2D)> CanTurn;
	FVector2D Aimed = FVector2D::ZeroVector; // from the middle, down is more
	bool bHeld = false;
};
} // namespace

// ---- Folding the panels away ---------------------------------------------------------------------------------

float SImpactPanel::SideShown() const { return bSide ? SideWidth : 0; }
float SImpactPanel::BarShown() const { return Screen == EScreen::Results && bBar ? BarTall() : 0; }
bool SImpactPanel::HasColumn() const { return Screen == EScreen::Results && Rig() && !Rig()->IsOrbits() && (bShowOpen || (bInsideOpen && HasInside()) || Rig()->IsMap() || HasSky()); }

void SImpactPanel::FoldAll()
{
	if (Screen == EScreen::Start)
		return; // there is nothing else to see there
	if (Screen == EScreen::Setup)
		bSide = !bSide;
	else
		bSide = bBar = bColumn = !(bSide || bBar || (bColumn && Rig() && !Rig()->IsOrbits()));
}

// On the edge of a panel, or on that of the window while the panel is folded away.
TSharedRef<SWidget> SImpactPanel::Handle(bool SImpactPanel::*Open, const FVector2D& Away, FName Tag, FTest Fits)
{
	const float Thick = ForFingers() ? 32 : 20, Long = ForFingers() ? 88 : 60;
	const bool bUpright = Away.X != 0;
	return When(MoveTemp(Fits), SNew(SBox).WidthOverride(bUpright ? Thick : Long).HeightOverride(bUpright ? Long : Thick)
		[ SNew(SButton).ButtonStyle(&FLook::Get().Small).IsFocusable(false).ContentPadding(0).HAlign(HAlign_Center).VAlign(VAlign_Center).Cursor(EMouseCursor::Hand).Tag(Tag)
			.AccessibleText_Lambda([this, Open] { return FText::FromString(this->*Open ? Say(TEXT("Hide the panel")) : Say(TEXT("Show the panel"))); })
			.OnClicked_Lambda([this, Open] { this->*Open = !(this->*Open); return FReply::Handled(); })
			[ SNew(SChevron, [this, Open, Away] { return this->*Open ? Away : -Away; }) ] ]);
}

// What is left of the bar at the bottom: enough to pause, and to see when it is.
TSharedRef<SWidget> SImpactPanel::SmallBar()
{
	return When([this] { return Screen == EScreen::Results && !bBar; }, SNew(SPane).BorderImage(&FLook::Get().Panel).Padding(FMargin(10, 6, 16, 6))
		[ SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ PlayButton("Play small", ForFingers() ? 44 : 28) ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0, 0, 0)[ Aside([this] { return Scene.IsValid() && Scene->IsWaiting() ? Say(TEXT("waiting for the simulation")) : ClockSays() + TEXT(" ") + ClockSince(); }, 15) ] ]);
}

void SImpactPanel::TurnOrbits(double Yaw, double Pitch, double Closer)
{
	if (Orbits)
		Orbits->Turn(Yaw, Pitch, Closer);
}

// ---- Turning the view ----------------------------------------------------------------------------------------

bool SImpactPanel::IsTurning() const { return Dial.IsValid() && static_cast<const SDial&>(*Dial).IsHeld(); }

TSharedRef<SWidget> SImpactPanel::LookAround()
{
	GConfig->GetBool(Section, TEXT("Known"), bTurnedOnce, GGameUserSettingsIni);
	const auto Fits = [this] { return Rig() && !Rig()->IsOrbits(); };
	Dial = SNew(SDial).Tag("Dial")
		.Turn([this](double Right, double Up) {
			if (Rig())
				Rig()->Round(-Right, Up);
			Learn();
		})
		.North([this] { return Rig() ? -Rig()->FacesDeg() : 0.0; })
		.CanTurn([this](FVector2D Way) { return Way.Y == 0 || !Rig() || !Rig()->IsTiltedMost(Way.Y); });
	return When(Fits, SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[ Dial.ToSharedRef() ]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0, 0, 0)
		[ SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)[ When([this] { return Rig() && Rig()->IsTurned(); }, SNew(SBorder).Padding(1).BorderImage(&FLook::Get().White).BorderBackgroundColor(Hex(0x111111))
				[ Small(FWords([] { return Say(TEXT("Reset the view")); }), [this] { if (Rig()) Rig()->Straighten(); }, "Reset view", 15) ]) ]
			// Until somebody has turned it for the first time.
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)[ When([this] { return Screen == EScreen::Results && !IsPlayedOut() && !bTurnedOnce && Rig() && !Rig()->IsTurned() && Scene.IsValid() && !Scene->bPickingHome; },
				SNew(SBorder).BorderImage(&FLook::Get().White).BorderBackgroundColor(Dark.CopyWithNewOpacity(0.7f)).Padding(FMargin(10, 6)).Visibility(EVisibility::HitTestInvisible)
				[ SNew(SBox).MaxDesiredWidth(230)[ Words([this] {
					if (!Rig())
						return FString();
					if (ForFingers())
						return Rig()->IsMap() ? Say(TEXT("Drag to move the map. The dial tilts it.")) : Say(TEXT("Drag to look around, or use the dial."));
					return Rig()->IsMap() ? Say(TEXT("Drag to move the map. Hold Shift and drag to tilt it.")) : Rig()->IsHome() ? Say(TEXT("Drag to look around, or use the arrow keys.")) : Rig()->IsFarOff() ? Say(TEXT("Drag to turn the Earth. Hold Shift and drag to look past it.")) : Say(TEXT("Drag to look around. Hold Shift and drag to move sideways."));
				}, 14) ] ]) ] ]);
}

void SImpactPanel::Learn()
{
	if (bTurnedOnce)
		return;
	bTurnedOnce = true;
	if (!FParse::Param(FCommandLine::Get(), TEXT("ImpactControls")))
		GConfig->SetBool(Section, TEXT("Known"), true, GGameUserSettingsIni); // written when the app closes
}
