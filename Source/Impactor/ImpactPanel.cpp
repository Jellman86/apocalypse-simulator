#include "ImpactPanel.h"

#include "ImpactHand.h"
#include "ImpactMap.h"
#include "ImpactMarkers.h"
#include "ImpactMode.h"
#include "ImpactOcean.h"
#include "ImpactOrbits.h"
#include "ImpactOverlay.h"
#include "ImpactScene.h"
#include "ImpactTiles.h"
#include "ImpactViewport.h"

#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Internationalization/Culture.h"
#include "Internationalization/FastDecimalFormat.h"
#include "Internationalization/Internationalization.h"
#include "Internationalization/Regex.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SOverlay.h"

using namespace ImpactText;
using namespace ImpactUi;

namespace
{
// A line for the name of a place. As long as nothing has been typed over that name, a click selects all of it, also when the line already has the
// keyboard: nobody means to type into the middle of the name of a town.
class SPlaceLine : public SEditableText
{
public:
	TFunction<bool()> Untouched;

	virtual FReply OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override
	{
		const FReply Reply = SEditableText::OnMouseButtonUp(Geometry, Event);
		if (Untouched && Untouched())
			SelectAllText();
		return Reply;
	}
};

// Splits "1,250.5 km" into a number and a unit, in lower case without spaces or degree signs. Some languages write part of
// the unit in front ("東経13.4°"), and some have a full stop in it ("2,5 Mio. Tonnen").
bool ReadNumber(const FString& Text, double& Number, FString& Unit)
{
	const FDecimalNumberFormattingRules& Rules = FInternationalization::Get().GetCurrentLocale()->GetDecimalNumberFormattingRules();
	FString Plain;
	const auto IsDigit = [&Text](int32 At) { return Text.IsValidIndex(At) && FChar::IsDigit(Text[At]); };
	for (int32 i = 0; i < Text.Len(); ++i)
	{
		TCHAR C = Text[i];
		C = C == Rules.DecimalSeparatorCharacter && (IsDigit(i - 1) || IsDigit(i + 1)) ? TEXT('.') : C == Rules.GroupingSeparatorCharacter && IsDigit(i - 1) && IsDigit(i + 1) ? TEXT(',') : C == TEXT('³') ? TEXT('3') : FChar::ToLower(C);
		if (!FChar::IsWhitespace(C) && C != TEXT('°') && C != TEXT('\u00A0'))
			Plain += C;
	}
	static const FRegexPattern Pattern(TEXT("^([^\\d.,+-]*)([+-]?(?:\\d{1,3}(?:,\\d{3})+|\\d+)(?:\\.\\d*)?|[+-]?\\.\\d+)([^\\d.,].*)?$"));
	// "12,5" typed in English and "12.5" in German can only be decimals.
	static const FRegexPattern Other(TEXT("^[^\\d.,+-]*[+-]?\\d+,(?!\\d{3}(?:\\D|$))\\d+(?:[^\\d.,].*)?$"));
	if (FRegexMatcher(Other, Plain).FindNext())
		Plain.ReplaceInline(TEXT(","), TEXT("."));
	FRegexMatcher Matcher(Pattern, Plain);
	if (!Matcher.FindNext())
		return false;
	Number = FCString::Atod(*Matcher.GetCaptureGroup(2).Replace(TEXT(","), TEXT("")));
	Unit = Matcher.GetCaptureGroup(1) + Matcher.GetCaptureGroup(3);
	return true;
}

// "51.5, -0.12", "51.5 N 0.12 W", "N 51.5, W 0.12", "北緯35.7°, 東経139.7°" and the like.
bool ReadCoordinates(const FString& Text, double& Latitude, double& Longitude)
{
	static const FRegexPattern Behind(TEXT("^\\s*()([+-]?\\d+(?:[.,]\\d+)?)\\s*°?\\s*(\\p{L}*)(?:\\s*[;,、，]\\s*|\\s+)()([+-]?\\d+(?:[.,]\\d+)?)\\s*°?\\s*(\\p{L}*)\\s*$"));
	// "14.77° N, 125.10° W, Pacific Ocean", as places at sea are called
	static const FRegexPattern AtSea(TEXT("^(.*\\d.*?),\\s+[^\\d,]{3,}$"));
	if (FRegexMatcher Named(AtSea, Text); Named.FindNext())
		return ReadCoordinates(Named.GetCaptureGroup(1), Latitude, Longitude);
	static const FRegexPattern InFront(TEXT("^\\s*(\\p{L}+)\\s*([+-]?\\d+(?:[.,]\\d+)?)\\s*°?()(?:\\s*[;,、，]\\s*|\\s*)(\\p{L}+)\\s*([+-]?\\d+(?:[.,]\\d+)?)\\s*°?()\\s*$"));
	FRegexMatcher Matcher(FRegexMatcher(Behind, Text).FindNext() ? Behind : InFront, Text);
	if (!Matcher.FindNext())
		return false;
	// "51,5, -0,12" where decimals have a comma.
	const auto Read = [&Matcher](int32 Group) { return FCString::Atod(*Matcher.GetCaptureGroup(Group).Replace(TEXT(","), TEXT("."))); };
	const FString Up = Matcher.GetCaptureGroup(1) + Matcher.GetCaptureGroup(3), Across = Matcher.GetCaptureGroup(4) + Matcher.GetCaptureGroup(6);
	if ((!Up.IsEmpty() && !IsSide(Up, TEXT("N")) && !IsSide(Up, TEXT("S"))) || (!Across.IsEmpty() && !IsSide(Across, TEXT("E")) && !IsSide(Across, TEXT("W"))))
		return false;
	Latitude = Read(2) * (IsSide(Up, TEXT("S")) ? -1 : 1);
	Longitude = Read(5) * (IsSide(Across, TEXT("W")) ? -1 : 1);
	return FMath::Abs(Latitude) <= 90 && FMath::Abs(Longitude) <= 180;
}

void LeaveTheKeyboard() { FSlateApplication::Get().SetAllUserFocusToGameViewport(); } // so that the shortcuts work again
} // namespace

// ---- Layout --------------------------------------------------------------------------------------------------

// The line at the bottom of an iPad that one swipes to leave an app lies over what is drawn there.
static float BelowTheBar(const SWidget& Panel);

float SImpactPanel::Inset() const { return BarShown() > 0 ? 0 : BelowTheBar(*this); }

static float BelowTheBar(const SWidget& Panel)
{
#if PLATFORM_IOS
	FDisplayMetrics Metrics;
	FSlateApplication::Get().GetCachedDisplayMetrics(Metrics);
	return static_cast<float>(Metrics.TitleSafePaddingSize.W) / FMath::Max(Panel.GetTickSpaceGeometry().Scale, 1.f);
#else
	return FParse::Param(FCommandLine::Get(), TEXT("Fingers")) ? 20 : 0; // as much as there, to see what it looks like
#endif
}

void SImpactPanel::Construct(const FArguments& Args)
{
	Scene = Args._Scene;
	Build();
}

void SImpactPanel::Build()
{
	const FLook& Look = FLook::Get();
	Firsts.Reset();
	// Only the panels take the mouse, so the picture behind can still be dragged.
	SetVisibility(EVisibility::SelfHitTestInvisible);
	const auto On = [this](EScreen Which) { return [this, Which] { return Screen == Which; }; };

	const TSharedRef<SWidget> Side = SNew(SBox).WidthOverride(SideWidth).Visibility_Lambda([this] { return bSide ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
		[ SNew(SPane).BorderImage(&Look.Panel).Padding_Lambda([this] { return FMargin(24, 20, 24, BelowTheBar(*this)); })
			[ SNew(SOverlay)
				+ SOverlay::Slot()[ When([this] { return Screen == EScreen::Start && Part == EPart::Whole; }, StartScreen()) ]
				+ SOverlay::Slot()[ When([this] { return Screen == EScreen::Start && Part == EPart::Languages; }, LanguageScreen()) ]
				+ SOverlay::Slot()[ When([this] { return Screen == EScreen::Start && Part == EPart::Picture; }, PictureScreen()) ]
				+ SOverlay::Slot()[ When([this] { return Screen == EScreen::Start && Part == EPart::About; }, AboutScreen()) ]
				+ SOverlay::Slot()[ When(On(EScreen::Setup), SetupScreen()) ]
				+ SOverlay::Slot()[ When(On(EScreen::Results), ResultsScreen()) ] ] ];
	const TSharedRef<SWidget> Bottom = SNew(SBox).HeightOverride_Lambda([this] { return FOptionalSize(BarTall() + BelowTheBar(*this)); }).Visibility_Lambda([this] { return BarShown() > 0 ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
		[ SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[ SNew(SBox).WidthOverride(1)[ SNew(SImage).Image(&Look.White).ColorAndOpacity(Faint) ] ]
			+ SHorizontalBox::Slot()[ SNew(SPane).BorderImage(&Look.Panel).Padding(FMargin(22, 13, 22, 0))[ Bar() ] ] ];
	const TSharedRef<SWidget> Right = SNew(SHorizontalBox).Visibility(EVisibility::SelfHitTestInvisible)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0, 20, 0, 0)[ Handle(&SImpactPanel::bColumn, FVector2D(1, 0), "Fold column", [this] { return HasColumn() || (!bColumn && Screen == EScreen::Results && Rig() && !Rig()->IsOrbits()); }) ]
		+ SHorizontalBox::Slot().AutoWidth()[ SNew(SBox).Visibility_Lambda([this] { return bColumn || Screen != EScreen::Results ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })[ Column() ] ];
	const TSharedRef<SWidget> OnMap = SNew(SVerticalBox).Visibility(EVisibility::SelfHitTestInvisible)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0, 0, 0, 10)[ LookAround() ]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)[ MapButtons() ];
	const TSharedRef<SWidget> SideHandle = Handle(&SImpactPanel::bSide, FVector2D(-1, 0), "Fold side", [this] { return Screen != EScreen::Start; });
	const TSharedRef<SWidget> BarHandle = SNew(SVerticalBox).Visibility(EVisibility::SelfHitTestInvisible)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[ Handle(&SImpactPanel::bBar, FVector2D(0, 1), "Fold bar", [this] { return Screen == EScreen::Results; }) ]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[ SmallBar() ];
	const TSharedRef<SWidget> After = Aftermath();
	const TSharedRef<SWidget> Help = SNew(SVerticalBox)
		.Visibility_Lambda([this] { return Scene.IsValid() && Scene->bPickingHome ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
		+ SVerticalBox::Slot().AutoHeight()
		[ SNew(SBorder).BorderImage(&Look.White).BorderBackgroundColor(Ink).Padding(FMargin(14, 8)).HAlign(HAlign_Center).Visibility(EVisibility::HitTestInvisible)
			[ SNew(STextBlock).Font(Font(15, true)).ColorAndOpacity(Hex(0x111111)).Text_Lambda([this] {
				return FText::FromString(ForFingers() ? Say(TEXT("Tap where you are.")) : Say(TEXT("Click where you are. Press Esc to cancel.")));
			}) ] ];

	// The licence asks for this wherever the pictures are shown.
	const TSharedRef<SWidget> Credit = SNew(SBorder).BorderImage(&Look.White).BorderBackgroundColor(Dark.CopyWithNewOpacity(0.55f)).Padding(FMargin(8, 3))
		.Visibility_Lambda([this] { return Scene.IsValid() && Scene->GetImagery() && !(Rig() && Rig()->IsOrbits()) && (Scene->GetImagery()->IsShown() || Scene->HillsShown() || Scene->GetHouses()->IsReal() || Scene->GetCity()->IsReal()) ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
		[ SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Hex(0xd8d8d4)).Justification(ETextJustify::Right)
			.WrapTextAt_Lambda([this, OnMap, BarHandle] {
				// In a small window it takes two lines rather than run into the buttons.
				const float Free = PictureArea.IsValid() ? PictureArea->GetTickSpaceGeometry().GetLocalSize().X - OnMap->GetDesiredSize().X - BarHandle->GetDesiredSize().X - 48 : 0;
				return Free > 0 && Free < 560 ? FMath::Max(Free, 160.f) : 0.f;
			})
			.Text_Lambda([this] {
			const FString Ground = Scene.IsValid() && (Scene->GetImagery()->IsShown() || Scene->HillsShown()) ? FImpactTiles::Credit : TEXT("");
			const FString Streets = Scene.IsValid() && (Scene->GetHouses()->IsReal() || Scene->GetCity()->IsReal()) ? FImpactStreets::Credit : TEXT("");
			return FText::FromString(Ground + (Ground.IsEmpty() || Streets.IsEmpty() ? TEXT("") : TEXT("\n")) + Streets);
		}) ];

	ChildSlot
	[
		SNew(SOverlay).Visibility(EVisibility::SelfHitTestInvisible)
		+ SOverlay::Slot()
		[
		SNew(SOverlay).Visibility_Lambda([this] { return Scene.IsValid() && Scene->Readying().IsWorking() ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible; })
		+ SOverlay::Slot()[ SAssignNew(Hand, SImpactHand).Controller([this] { return Controller(); }) ]
		+ SOverlay::Slot()
		[ SAssignNew(Orbits, SImpactOrbits).Tag("Orbits")
			.Pass([this] { return IsPass() ? &Scene->Passing() : nullptr; })
			// While the settings change, the moment that matters.
			.Days([this] { return !IsPass() || !Scene->Passing().Way() ? 0.0 : Screen == EScreen::Results ? Scene->PassDays() : Scene->Passing().Way()->Closest; })
			.Ahead_Lambda([this] { return Screen == EScreen::Results ? 0.8 : 2.8; })
			.Room_Lambda([this] { return Screen == EScreen::Results ? FMargin(SideShown(), 0, bColumn ? HasSky() ? SkyWidth : ColumnWidth : 0, bBar ? BarTall() : 64) : FMargin(SideShown(), 0, 0, 0); })
			.Visibility_Lambda([this] { return IsPass() && Screen != EScreen::Start && Rig() && Rig()->IsOrbits() ? EVisibility::Visible : EVisibility::Collapsed; }) ]
		+ SOverlay::Slot()
		[ SNew(SPlaceMarkers).Scene(Scene).Above({Side, Right, Bottom, Help, OnMap, After, Credit, SideHandle, BarHandle}).Alone([this] { return Posing != 0; }).AlwaysAbove(Credit) ]
		+ SOverlay::Slot()
		[ SNew(SHorizontalBox).Visibility(EVisibility::SelfHitTestInvisible)
			+ SHorizontalBox::Slot().AutoWidth()[ Side ]
			+ SHorizontalBox::Slot()
			[ SNew(SVerticalBox).Visibility(EVisibility::SelfHitTestInvisible)
				+ SVerticalBox::Slot().FillHeight(1)
				[ SAssignNew(PictureArea, SOverlay).Visibility(EVisibility::SelfHitTestInvisible)
					+ SOverlay::Slot()
					[ SNew(SOverlay).Visibility_Lambda([this] { return Posing ? EVisibility::Hidden : EVisibility::SelfHitTestInvisible; })
						+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(16)[ Help ]
						+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top)[ Right ]
						+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Center)[ SideHandle ]
						+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(TAttribute<FMargin>::CreateLambda([this] { return FMargin(16, 16, 16, 16 + Inset()); }))[ OnMap ]
						+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom)
							// In the middle, or as far to the right as the dial and its button need. In a low window it would cover the list of colours there, so it goes to the top beside the list.
							.Padding(TAttribute<FMargin>::CreateLambda([this, After, Right] {
								const FVector2D Whole = PictureArea.IsValid() ? FVector2D(PictureArea->GetTickSpaceGeometry().GetLocalSize()) : FVector2D::ZeroVector, Card(After->GetDesiredSize());
								const float Spare = Whole.X - Card.X, Dialled = ForFingers() ? 330 : 306, Listed = Right->GetDesiredSize().X;
								if (IsLow())
									return FMargin(16, 16, Listed + FMath::Max(12.f, (Spare - Listed) / 2), FMath::Max(16.f, static_cast<float>(Whole.Y - Card.Y) - 16));
								return FMargin(16, 16, FMath::Max(16, FMath::Min(Spare / 2, Spare - Dialled)), (ForFingers() ? 72 : 62) + Inset());
							}))[ After ] ]
					+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(16)[ PictureCaption() ]
					+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(TAttribute<FMargin>::CreateLambda([this] { return FMargin(0, 0, 0, Inset()); }))
					[ SNew(SHorizontalBox).Visibility(EVisibility::SelfHitTestInvisible)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[ Credit ]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[ SNew(SBox).Visibility_Lambda([this] { return Posing ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible; })[ BarHandle ] ] ] ]
				+ SVerticalBox::Slot().AutoHeight()[ Bottom ] ] ]
		]
		+ SOverlay::Slot()[ WaitingScreen() ]
	];
}

void SImpactPanel::Tick(const FGeometry& Geometry, double Now, float DeltaSeconds)
{
	SCompoundWidget::Tick(Geometry, Now, DeltaSeconds);
	if (!bBegun && Rig())
	{
		bBegun = true;
		GoTo(Screen);
		Rig()->Snap();
	}
	if (Controller())
		Controller()->Hand = Hand;
	if (Awaited && HasHome())
	{
		const FAct Go = MoveTemp(Awaited);
		Awaited = nullptr;
		Go();
	}
	else if (Awaited && !Scene->bPickingHome)
		Awaited = nullptr;
	TickWaiting();
	TickPicture();
	TickQuestions();
	TickEnding();
	bNarrow = Geometry.GetLocalSize().X - SideShown() < 1060;
	if (UImpactViewport* View = Scene.IsValid() ? Cast<UImpactViewport>(Scene->GetWorld()->GetGameViewport()) : nullptr)
		View->Covered = FMargin(SideShown(), 0, 0, BarShown());
	if (Rig() && (Rig()->HasLeaned() || (Rig()->IsHome() && Rig()->IsTurned())))
		Learn();
}

AImpactController* SImpactPanel::Controller() const { return Scene.IsValid() ? Scene->GetWorld()->GetFirstPlayerController<AImpactController>() : nullptr; }
AImpactPawn* SImpactPanel::Rig() const { return Controller() ? Cast<AImpactPawn>(Controller()->GetPawn()) : nullptr; }
bool SImpactPanel::IsRock() const { return Scene.IsValid() && Scene->IsRock(); }
bool SImpactPanel::IsNuclear() const { return Scene.IsValid() && Scene->IsNuclear(); }
bool SImpactPanel::IsWar() const { return IsNuclear() && Scene->Attack().War(); }
bool SImpactPanel::IsQuake() const { return Scene.IsValid() && Scene->IsQuake(); }
bool SImpactPanel::IsStar() const { return Scene.IsValid() && Scene->IsStar(); }
bool SImpactPanel::IsVolcano() const { return Scene.IsValid() && Scene->IsVolcano(); }
bool SImpactPanel::IsSolar() const { return Scene.IsValid() && Scene->IsSolar(); }
bool SImpactPanel::IsPass() const { return Scene.IsValid() && Scene->IsPass(); }
bool SImpactPanel::IsStill() const { return Scene.IsValid() && Scene->IsStill(); }
bool SImpactPanel::IsSunlight() const { return Scene.IsValid() && Scene->IsSunlight(); }
bool SImpactPanel::IsMoon() const { return Scene.IsValid() && Scene->IsMoon(); }
bool SImpactPanel::IsDark() const { return Screen == EScreen::Results && Scene.IsValid() && Scene->GetsDark(); }
bool SImpactPanel::HasWorld() const { return IsRock() || (IsNuclear() && Scene->YearsAfter() && Scene->YearsAfter()->Matters()) || (IsQuake() && Scene->Tremor().MovesSea()) || (IsVolcano() && Scene->Vent().Known() && Scene->Vent().Known()->Volcano->eruption.coldestWorld().best >= 0.05); }
SImpactPanel::EKind SImpactPanel::Kind() const { return IsQuake() ? EKind::Quake : IsStar() ? EKind::Star : IsVolcano() ? EKind::Volcano : IsSolar() ? EKind::Solar : IsPass() ? EKind::Pass : IsStill() ? EKind::Still : IsSunlight() ? EKind::Sunlight : IsMoon() ? EKind::Moon : IsWar() ? EKind::War : IsNuclear() ? EKind::Weapon : IsComet() ? EKind::Comet : EKind::Asteroid; }

void SImpactPanel::Tell(const FString& Code)
{
	Speak(Code);
	Part = EPart::Whole;
	// Everything on the screen is made again, but not from within the button that asked for it.
	RegisterActiveTimer(0, FWidgetActiveTimerDelegate::CreateLambda([this](double, float) {
		Build();
		return EActiveTimerReturnType::Stop;
	}));
}

// ---- From one screen to another ------------------------------------------------------------------------------

void SImpactPanel::GoTo(EScreen Which)
{
	if (Which != EScreen::Results || Screen != EScreen::Results)
		bSide = true; // what is new is there
	Screen = Which;
	Part = EPart::Whole;
	Tallest = 0;
	Awaited = nullptr;
	Mistake.Empty();
	Saved.Empty();
	ToTheTop();
	if (!Scene.IsValid())
		return;
	if (Controller())
		Controller()->PickHome(false);
	OpenQuestion = FName();
	if (Which != EScreen::Results)
		Scene->GoHome();
	Scene->bPlacing = Which == EScreen::Setup && HasPlace();
	Scene->PlacingFrom = FPlatformTime::Seconds() + 0.5; // the second click of two on a button is not meant for the map behind it
	Scene->bNothingYet = Which == EScreen::Start;
	Scene->GetOverlay()->Chosen.Reset();
	Scene->GetCloud()->Chosen.Reset();
	Scene->bShowRings = true;
	if (Which == EScreen::Results)
	{
		Scene->Begin();
		Page = IsReal() && !IsForecast() && IsSolemn() ? EPage::Real : EPage::Place; // where people died, what happened comes before what it would have done to somebody else
		if (IsQuake())
		{
			// There is little to see of it from close by, so it is told by the map.
			Scene->GetOverlay()->Chosen = impact::Layer::Shaking;
			Scene->GetOverlay()->bNow = true;
			if (Rig())
				Rig()->ShowMap();
		}
		else if (IsStar())
		{
			// Most of them do nothing that a map could show. What the others do takes years.
			if (Scene->Shine().Harms())
				Scene->GetOverlay()->Chosen = impact::Layer::Sunburn;
			Scene->GetOverlay()->bNow = true;
			if (Rig())
				Rig()->ShowMap();
		}
		else if (IsSolar())
		{
			// The lights from space first, and how high they stand once somebody turns to the map.
			Scene->GetOverlay()->Chosen = impact::Layer::Lights;
			Scene->GetOverlay()->bNow = true;
			if (Rig())
				Rig()->ShowPlanet();
		}
		else if (IsPass())
		{
			// First where everything goes, and how warm it gets once somebody turns to the map.
			Scene->GetOverlay()->Chosen = impact::Layer::Celsius;
			if (Rig())
				Rig()->ShowOrbits();
		}
		else if (IsStill())
		{
			// The sea on its way first, and how high the ground stands above it once somebody turns to the map.
			Scene->GetOverlay()->Chosen = impact::Layer::Height;
			if (Rig())
				Rig()->ShowPlanet();
		}
		else if (IsMoon())
		{
			// The Moon and what the sea does below it first, and the tides once somebody turns to the map.
			Scene->GetOverlay()->Chosen = impact::Layer::Level;
			if (Rig())
				Rig()->ShowPlanet();
		}
		else if (IsSunlight())
		{
			// How it gets dark or white first, and how warm it is once somebody turns to the map.
			Scene->GetOverlay()->Chosen = impact::Layer::Celsius;
			if (Rig())
				Rig()->ShowPlanet();
		}
		else if (IsVolcano())
		{
			// The cloud first, and the ash once somebody turns to the map.
			Scene->GetOverlay()->Chosen = impact::Layer::Ash;
			Scene->GetOverlay()->bNow = true;
			if (Rig())
				Rig()->Follow();
		}
		else if (Rig())
			Rig()->Follow();
		return;
	}
	Scene->SetPiece(0); // whose settings they are
	Scene->SetSetup(IsRock() ? AImpactScene::ESetup::Path : AImpactScene::ESetup::Map);
	if (Rig())
		IsPass() && Which == EScreen::Setup ? Rig()->ShowOrbits() : Rig()->ShowMap();
}

void SImpactPanel::Take(EKind Which)
{
	if (!Scene.IsValid())
		return;
	using EEvent = AImpactScene::EEvent;
	// The next bomb is not the real one that was looked at last. Its height would go unnoticed and make another bomb much weaker.
	// Even if a volcano was watched in between.
	if (bRealBomb)
		ChangePlan([](FImpactAttack::FPlan& P) { P = FImpactAttack::FPlan(); });
	bRealBomb = false;
	Scene->SetEvent(Which == EKind::Asteroid || Which == EKind::Comet ? EEvent::Asteroid : Which == EKind::Quake ? EEvent::Quake : Which == EKind::Star ? EEvent::Star : Which == EKind::Volcano ? EEvent::Volcano : Which == EKind::Solar ? EEvent::Solar : Which == EKind::Pass ? EEvent::Pass : Which == EKind::Still ? EEvent::Still : Which == EKind::Sunlight ? EEvent::Sunlight : Which == EKind::Moon ? EEvent::Moon : EEvent::Weapon);
	if (IsRock())
		Scene->SetComet(Which == EKind::Comet);
	if (IsRock())
		Scene->SetNearby(); // and not where a real one fell
	if (Which == EKind::Weapon)
	{
		// Leave the places of published plans and of real bombs to them, and the sea that the dinosaurs' asteroid fell into to that.
		if (Scene->Attack().War())
			ChangePlan([](FImpactAttack::FPlan& P) { P.War = -1; });
		Scene->SetNearby();
	}
	else if (Which == EKind::War)
		ChangePlan([](FImpactAttack::FPlan& P) { P.War = FMath::Max(P.War, 0); });
	RealAgain = nullptr;
	GoTo(EScreen::Setup);
}

void SImpactPanel::Watch(const impact::Preset& Event)
{
	Scene->SetSetup(AImpactScene::ESetup::Path);
	Scene->LoadPreset(Event);
	Real(IsReal() ? TFunction<void()>([this, Event] { Scene->LoadPreset(Event); }) : nullptr);
	Begin(true);
}

void SImpactPanel::Watch(const impact::NuclearPreset& Event)
{
	Scene->SetEvent(AImpactScene::EEvent::Weapon);
	Scene->SetSetup(AImpactScene::ESetup::Map);
	Scene->LoadExplosion(Event);
	Real(IsReal() ? TFunction<void()>([this, Event] { Scene->LoadExplosion(Event); }) : nullptr);
	bRealBomb = true;
	Begin(true);
}

void SImpactPanel::Watch(const impact::FamousQuake& Event)
{
	Scene->SetSetup(AImpactScene::ESetup::Map);
	Scene->LoadQuake(Event);
	Real(IsReal() ? TFunction<void()>([this, Event] { Scene->LoadQuake(Event); }) : nullptr);
	Begin(true);
}

void SImpactPanel::Watch(const impact::FamousStar& Event)
{
	Scene->SetSetup(AImpactScene::ESetup::Map);
	Scene->LoadStar(Event);
	Real(IsReal() ? TFunction<void()>([this, Event] { Scene->LoadStar(Event); }) : nullptr);
	Begin(true);
}

void SImpactPanel::Watch(const impact::FamousEruption& Event)
{
	Scene->SetSetup(AImpactScene::ESetup::Map);
	Scene->LoadVolcano(Event);
	Real(IsReal() ? TFunction<void()>([this, Event] { Scene->LoadVolcano(Event); }) : nullptr);
	Begin(true);
}

void SImpactPanel::Watch(const impact::FamousSolarStorm& Event)
{
	Scene->SetSetup(AImpactScene::ESetup::Map);
	Scene->LoadSolar(Event);
	Real(IsReal() ? TFunction<void()>([this, Event] { Scene->LoadSolar(Event); }) : nullptr);
	Begin(true);
}

void SImpactPanel::Watch(const impact::ImaginedPass& Event)
{
	Scene->SetSetup(AImpactScene::ESetup::Map);
	Scene->LoadPass(Event);
	Real(nullptr);
	Begin(true);
}

void SImpactPanel::Watch(const impact::ImaginedStop& Event)
{
	Scene->SetSetup(AImpactScene::ESetup::Map);
	Scene->LoadStill(Event);
	Real(nullptr);
	Begin(true);
}

void SImpactPanel::Watch(const impact::ImaginedMoon& Event)
{
	Scene->SetSetup(AImpactScene::ESetup::Map);
	Scene->LoadMoon(Event);
	Real(nullptr);
	Begin(true);
}

void SImpactPanel::Watch(const impact::ImaginedComet& Event)
{
	Scene->SetSetup(AImpactScene::ESetup::Path);
	Scene->LoadComet(Event);
	Real(nullptr);
	Begin(true);
}

void SImpactPanel::Watch(const impact::ImaginedSun& Event)
{
	Scene->SetSetup(AImpactScene::ESetup::Map);
	Scene->LoadSunlight(Event);
	Real(nullptr);
	Begin(true);
}

// How to get a real event back once its settings have been changed.
void SImpactPanel::Real(TFunction<void()> Load)
{
	RealAgain = MoveTemp(Load);
	RealKind = Kind();
}

void SImpactPanel::Simulate() { Begin(false); }

void SImpactPanel::Begin(bool bList)
{
	bFromList = bList;
	GoTo(EScreen::Results);
}

// ---- Controls ------------------------------------------------------------------------------------------------

double SImpactPanel::FControl::PlaceOf(double V) const
{
	if (Step > 0)
		return FMath::Clamp((V - Low) / (High - Low), 0.0, 1.0);
	return V <= Low ? 0 : FMath::Min(1.0, FMath::Loge(V / Low) / FMath::Loge(High / Low));
}

double SImpactPanel::FControl::ValueAt(double Place) const
{
	if (bZero && Place <= 0)
		return 0;
	const double V = Step > 0 ? FMath::Lerp(Low, High, Place) : Low * FMath::Pow(High / Low, Place);
	return FMath::Clamp(Step > 0 ? FMath::RoundToDouble(V / Step) * Step : ThreeFigures(V), Low, High);
}

FString SImpactPanel::FControl::Type(const FString& Text) const
{
	const FString Shown = Format(Read());
	if (Text == Shown)
		return FString(); // left as it was, so do not round the value to what is shown
	const auto Scale = [this](const FString& Unit) {
		const TPair<FString, double>* Found = Units.FindByPredicate([&Unit](const TPair<FString, double>& U) { return Unit == U.Key; });
		return Found ? Found->Value : 0;
	};
	// Some stand in front of the number, like the X of a flare.
	const auto Turned = [this](const FString& Whole) {
		const TPair<FString, double>* Found = Units.FindByPredicate([&Whole](const TPair<FString, double>& U) { return !U.Key.IsEmpty() && Whole.StartsWith(U.Key); });
		return Found ? Whole.RightChop(Found->Key.Len()) + Found->Key : Whole;
	};
	double Number = 0, ShownNumber = 0, By = 0;
	FString Unit;
	if (Reads)
	{
		if (const TOptional<double> Meant = Reads(Text))
			Number = *Meant, By = 1;
	}
	else if (ReadNumber(Turned(Text), Number, Unit))
	{
		By = Scale(Unit);
		// A bare number is in the unit on show.
		if (By == 0 && Unit.IsEmpty() && ReadNumber(Turned(Shown), ShownNumber, Unit))
			By = Scale(Unit);
	}
	if (By == 0 || (By < 0 && Number < 0))
		return Say(TEXT("Type something like {0}"), {Shown});
	const FString Wrong = Problem(Number * By);
	if (Wrong.IsEmpty())
		Write(Number * By);
	return Wrong;
}

void SImpactPanel::ChangeRock(TFunctionRef<void(impact::Scenario&)> Change)
{
	if (!Scene.IsValid())
		return;
	impact::Scenario Next = Scene->GetScenario();
	Change(Next);
	Mistake.Empty();
	Scene->SetScenario(Next, false);
}

TSharedRef<SWidget> SImpactPanel::Control(FControl Settings, double impact::Scenario::*Field)
{
	Settings.Read = [this, Field] { return Scene.IsValid() ? Scene->GetScenario().*Field : 0.0; };
	Settings.Write = [this, Field](double V) {
		if (Scene->GetScenario().*Field != V)
			ChangeRock([Field, V](impact::Scenario& S) { S.*Field = V; });
	};
	Settings.Problem = [this, Field](double V) {
		impact::Scenario Next = Scene->GetScenario();
		Next.*Field = V;
		const FString Wrong = Say(impact::validate(Next).c_str());
		return Wrong.IsEmpty() && Scene->IsComet() ? Scene->Comet().Problem(Next, Scene->LatitudeDeg, Scene->LongitudeDeg, Scene->HeadingDeg) : Wrong;
	};
	return Control(MoveTemp(Settings));
}

TSharedRef<SWidget> SImpactPanel::Control(FControl Settings)
{
	const TSharedRef<FControl> C = MakeShared<FControl>(MoveTemp(Settings));
	const FString Tag = C->Tag.ToString();
	const TSharedRef<SEditableText> Value = SNew(SEditableText)
		.Tag(FName(Tag + TEXT(" value"))).AccessibleText(FText::FromString(C->Label))
		.Font(Font(15, true)).ColorAndOpacity(Ink).MinDesiredWidth(20)
		.Text_Lambda([C] { return FText::FromString(C->Format(C->Read())); })
		.SelectAllTextWhenFocused(true)
		.OnKeyDownHandler_Lambda([](const FGeometry&, const FKeyEvent& Key) {
			if (Key.GetKey() != EKeys::Escape)
				return FReply::Unhandled();
			LeaveTheKeyboard(); // drops the text without applying it
			return FReply::Handled();
		})
		.OnTextCommitted_Lambda([this, C](const FText& Text, ETextCommit::Type How) {
			if (!Scene.IsValid() || (How != ETextCommit::OnEnter && How != ETextCommit::OnUserMovedFocus))
				return;
			Mistake = C->Type(Text.ToString());
			MistakeAt = C->Tag;
			if (How == ETextCommit::OnEnter)
				LeaveTheKeyboard();
		});
	const TWeakPtr<SEditableText> Weak = Value;
	TFunction<TArray<STrack::FMark>()> Marks;
	if (!C->Marks.IsEmpty())
	{
		TArray<STrack::FMark> All;
		for (const TPair<FString, double>& M : C->Marks)
			All.Add({C->PlaceOf(M.Value), M.Key, [C, V = M.Value] { C->Write(V); }});
		Marks = [All] { return All; };
	}
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[ SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().VAlign(VAlign_Center)[ Words(C->Label, 15, true) ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[ Aside(C->Note) ]
			+ SHorizontalBox::Slot().AutoWidth()
			[ SNew(SBorder).Padding(1).BorderImage(&FLook::Get().White).BorderBackgroundColor_Lambda([Weak] { // a box to type in
					const TSharedPtr<SEditableText> Text = Weak.Pin();
					return FSlateColor(Text && (Text->IsHovered() || Text->HasKeyboardFocus()) ? Hex(0x8a8a86) : Faint);
				})
				[ SNew(SBorder).Padding(FMargin(8, 3)).BorderImage(&FLook::Get().Box)[ Value ] ] ] ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 7, 0, 0)
		[ SNew(STrack).Tag(C->Tag).Marks(Marks).Name([C] { return C->Label; }).Value([C] { return C->Format(C->Read()); })
			.Place([C] { return C->PlaceOf(C->Read()); })
			.Begin([this] { if (Scene.IsValid()) Scene->BeginEdit(); })
			.End([this] { if (Scene.IsValid()) Scene->EndEdit(); })
			.Move([this, C](double Place) {
				Mistake.Empty();
				if (Scene.IsValid())
					C->Write(C->ValueAt(Place));
			}) ]
		+ SVerticalBox::Slot().AutoHeight()
		[ SNew(STextBlock).Tag(FName(Tag + TEXT(" error"))).Font(Font(14, true)).ColorAndOpacity(Ink).AutoWrapText(true)
			.Text_Lambda([this] { return FText::FromString(Mistake); })
			.Visibility_Lambda([this, C] { return Mistake.IsEmpty() || MistakeAt != C->Tag ? EVisibility::Collapsed : EVisibility::HitTestInvisible; }) ];
}

TSharedRef<SWidget> SImpactPanel::Search(FName Tag, FWords Now, const FString& Hint, TFunction<void(const FString&, double, double)> Chosen, FWords Side)
{
	struct FFound
	{
		FString Name;
		double Latitude, Longitude;
	};
	struct FState
	{
		TArray<FFound> Found;
		FString Problem;
		TWeakPtr<SEditableText> Box;
	};
	constexpr int32 Most = 6;
	const TSharedRef<FState> State = MakeShared<FState>();
	const auto Look = [State](const FString& Text) {
		State->Found.Reset();
		State->Problem.Empty();
		double Latitude, Longitude;
		const FImpactPlaces* Places = FImpactPlaces::Get();
		if (ReadCoordinates(Text, Latitude, Longitude))
			State->Found.Add({AImpactScene::NameOf(Latitude, Longitude), Latitude, Longitude});
		else if (Places && Text.TrimStartAndEnd().Len() > 1)
			for (const FImpactPlaces::FPlace* P : Places->Find(Text, Most))
				State->Found.Add({Places->FullName(*P), P->LatitudeDeg, P->LongitudeDeg});
	};
	const auto Choose = [this, State, Chosen](int32 i) {
		const FFound Place = State->Found[i];
		State->Found.Reset();
		LeaveTheKeyboard();
		State->Found.Reset();
		if (Scene.IsValid())
			Chosen(Place.Name, Place.Latitude, Place.Longitude);
	};
	const TSharedRef<SPlaceLine> Text = SNew(SPlaceLine)
		.Tag(FName(Tag.ToString() + TEXT(" value"))).AccessibleText(FText::FromString(Hint))
		.Font(Font(15)).ColorAndOpacity(Ink).HintText(FText::FromString(Hint)).OverflowPolicy(ETextOverflowPolicy::Ellipsis).SelectAllTextWhenFocused(true).ClearKeyboardFocusOnCommit(false) // what was not found can be put right
		.Text_Lambda([Now] { return FText::FromString(Now()); })
		.OnKeyDownHandler_Lambda([State](const FGeometry&, const FKeyEvent& Key) {
			if (Key.GetKey() != EKeys::Escape)
				return FReply::Unhandled();
			LeaveTheKeyboard();
			State->Found.Reset();
			State->Problem.Empty();
			return FReply::Handled();
		})
		.OnTextChanged_Lambda([Look, State, Now](const FText& Typed) {
			const TSharedPtr<SEditableText> Box = State->Box.Pin();
			// It also changes when what was typed gives way to the place that is still chosen.
			if (Box && Box->HasKeyboardFocus() && Typed.ToString() != Now())
				Look(Typed.ToString());
		})
		.OnTextCommitted_Lambda([State, Choose, Now](const FText& Typed, ETextCommit::Type How) {
			if (How != ETextCommit::OnEnter)
				return;
			if (Typed.IsEmpty() || Typed.ToString() == Now())
			{
				LeaveTheKeyboard();
				return;
			}
			if (State->Found.IsEmpty())
				State->Problem = Say(TEXT("No town called “{0}”. Try another spelling, or coordinates like 51.5, -0.12"), {Typed.ToString()});
			else
				Choose(0);
		});
	State->Box = Text;
	Text->Untouched = [State, Now] {
		const TSharedPtr<SEditableText> Box = State->Box.Pin();
		return Box && Box->GetText().ToString() == Now();
	};
	const TWeakPtr<SEditableText> Weak = Text;
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[ SNew(SBorder).Padding(FMargin(12, 9)).BorderImage_Lambda([Weak] {
			const TSharedPtr<SEditableText> Field = Weak.Pin();
			return Field && (Field->IsHovered() || Field->HasKeyboardFocus()) ? &FLook::Get().BoxEdge : &FLook::Get().Box;
		})
			[ SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().VAlign(VAlign_Center)[ Text ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)[ Aside(Side) ] ] ]
		+ SVerticalBox::Slot().AutoHeight()
		[ SNew(STextBlock).Tag(FName(Tag.ToString() + TEXT(" error"))).Font(Font(14, true)).ColorAndOpacity(Ink).AutoWrapText(true)
			.Text_Lambda([State] { return FText::FromString(State->Problem); })
			.Visibility_Lambda([State] { return State->Problem.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible; }) ];
	const TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	Box->AddSlot().AutoHeight()[ When([State] { return !State->Found.IsEmpty(); }, SNew(SBorder).Padding(1).BorderImage(&FLook::Get().Edge)[ List ]) ];
	for (int32 i = 0; i < Most; ++i)
		List->AddSlot().AutoHeight()
			[ SNew(SButton).ButtonStyle(i ? &FLook::Get().Row : &FLook::Get().First).IsFocusable(false).ContentPadding(FMargin(12, 8)).HAlign(HAlign_Fill).Cursor(EMouseCursor::Hand)
				.Tag(FName(FString::Printf(TEXT("%s %d"), *Tag.ToString(), i + 1)))
				.Visibility_Lambda([State, i] { return State->Found.IsValidIndex(i) ? EVisibility::Visible : EVisibility::Collapsed; })
				.OnClicked_Lambda([State, Choose, i] {
					if (State->Found.IsValidIndex(i))
						Choose(i);
					return FReply::Handled();
				})
				[ SNew(STextBlock).Font(Font(15)).ColorAndOpacity(Ink).AutoWrapText(true).Text_Lambda([State, i] { return State->Found.IsValidIndex(i) ? FText::FromString(SayPlace(State->Found[i].Name)) : FText(); }) ] ];
	return Box;
}

TSharedRef<SWidget> SImpactPanel::HomeSearch(const FString& Hint, FName Tag)
{
	return Search(Tag, [this] { return Scene.IsValid() ? SayPlace(Scene->GetHome().Name) : FString(); }, Hint, [this](const FString& Name, double Latitude, double Longitude) {
		Scene->SetHome({Name, Latitude, Longitude});
		if (Scene->bPickingHome && Controller())
			Controller()->PickHome(false);
		if (IsWar())
			Scene->SetGroundZero(Latitude, Longitude); // the explosion nearest to it becomes the main one
		// Both of them, if they are anywhere near each other, or else what has just been chosen. One bomb would be too small to see.
		if (Rig() && Rig()->IsMap())
			Scene->ObserverM < 3 * Around() && Scene->GetSetup() != AImpactScene::ESetup::Path ? Rig()->ShowMap() : ShowYou(!IsNuclear() && HasPlace() && Scene->ObserverM < 5e6 ? 1.25 * Scene->ObserverM : 0);
	});
}

void SImpactPanel::SetImpactPlace(double Latitude, double Longitude)
{
	Scene->SetGroundZero(Latitude, Longitude);
	if (Rig() && Rig()->IsMap())
		Rig()->ShowMap(); // go there
}

FString SImpactPanel::ImpactPlace() const
{
	const FVector2D At(Scene->LatitudeDeg, Scene->LongitudeDeg);
	if (At != NamedAt || !FImpactPlaces::Get())
	{
		TownName = SayPlace(AImpactScene::NameOf(At.X, At.Y, &bPlaceNear));
		PlaceName = SayPlace(AImpactScene::NameOf(At.X, At.Y));
	}
	NamedAt = FImpactPlaces::Get() ? At : FVector2D(1e9);
	return PlaceName;
}

SImpactPanel::EPlaceIs SImpactPanel::PlaceIs(FString& Name) const
{
	Name = RealPlace();
	if (!Name.IsEmpty())
		return EPlaceIs::In;
	const FString Whole = ImpactPlace();
	// The town and the country are enough for a headline: "Springfield, Illinois, United States" is not.
	TArray<FString> Parts;
	TownName.ParseIntoArray(Parts, TEXT(", "));
	Name = Whole.Contains(TEXT("°")) || Parts.Num() < 3 ? TownName : Parts[0] + TEXT(", ") + Parts.Last();
	return bPlaceNear ? EPlaceIs::Near : !Whole.Contains(TEXT("°")) ? EPlaceIs::In : (IsQuake() || IsVolcano() ? UImpactOcean::DepthAt(Scene->LatitudeDeg, Scene->LongitudeDeg) : IsRock() ? Scene->GetScenario().waterDepthM : 0) > 0 ? EPlaceIs::Sea : EPlaceIs::Land;
}
