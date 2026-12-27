#include "ImpactPanel.h"

#include "ImpactFluid.h"
#include "ImpactMap.h"
#include "ImpactOcean.h"
#include "ImpactMarkers.h"
#include "ImpactMode.h"
#include "ImpactScene.h"
#include "ImpactText.h"

#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Framework/Application/SlateApplication.h"
#include "Internationalization/Culture.h"
#include "Internationalization/FastDecimalFormat.h"
#include "Internationalization/Regex.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBar.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Engine/World.h"

using namespace ImpactText;

namespace
{
FString Length(double V) { return V >= 1000 ? Exact(V / 1000) + TEXT(" km") : Exact(V) + TEXT(" m"); }
FString Strength(double Pa) { return Pa >= 1e6 ? Exact(Pa / 1e6) + TEXT(" MPa") : Pa >= 1000 ? Exact(Pa / 1000) + TEXT(" kPa") : Exact(Pa) + TEXT(" Pa"); }

// Splits "1,250.5 km" into a number and a unit, in lower case without spaces or degree signs.
bool ReadNumber(const FString& Text, double& Number, FString& Unit)
{
	const FDecimalNumberFormattingRules& Rules = FInternationalization::Get().GetCurrentLocale()->GetDecimalNumberFormattingRules();
	FString Plain;
	for (TCHAR C : Text)
	{
		C = C == Rules.DecimalSeparatorCharacter ? TEXT('.') : C == Rules.GroupingSeparatorCharacter ? TEXT(',') : C == TEXT('³') ? TEXT('3') : FChar::ToLower(C);
		if (!FChar::IsWhitespace(C) && C != TEXT('°'))
			Plain += C;
	}
	static const FRegexPattern Pattern(TEXT("^([+-]?(?:\\d{1,3}(?:,\\d{3})+|\\d+)(?:\\.\\d*)?|[+-]?\\.\\d+)([^\\d.,].*)?$"));
	FRegexMatcher Matcher(Pattern, Plain);
	if (!Matcher.FindNext())
		return false;
	Number = FCString::Atod(*Matcher.GetCaptureGroup(1).Replace(TEXT(","), TEXT("")));
	Unit = Matcher.GetCaptureGroup(2);
	return true;
}

// Keeps clicks and the scroll wheel from reaching the view behind.
class SCard : public SBorder
{
public:
	virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }
	virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }
	virtual FReply OnMouseButtonDoubleClick(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }
	virtual FReply OnMouseWheel(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }
};
} // namespace

void SImpactPanel::Construct(const FArguments& Args)
{
	Scene = Args._Scene;
	CardBrush = FSlateRoundedBoxBrush(FLinearColor(0.012f, 0.016f, 0.024f, 0.86f), 8.0f);
	ButtonStyle = FButtonStyle()
		.SetNormal(FSlateRoundedBoxBrush(FLinearColor(0.07f, 0.085f, 0.11f), 4.0f))
		.SetHovered(FSlateRoundedBoxBrush(FLinearColor(0.12f, 0.145f, 0.18f), 4.0f))
		.SetPressed(FSlateRoundedBoxBrush(FLinearColor(0.05f, 0.06f, 0.08f), 4.0f))
		.SetNormalPadding(FMargin(8, 4))
		.SetPressedPadding(FMargin(8, 5, 8, 3));
	MainStyle = FButtonStyle(ButtonStyle)
		.SetNormal(FSlateRoundedBoxBrush(Accent, 4.0f))
		.SetHovered(FSlateRoundedBoxBrush(FLinearColor(1.0f, 0.55f, 0.25f), 4.0f))
		.SetPressed(FSlateRoundedBoxBrush(FLinearColor(0.8f, 0.32f, 0.08f), 4.0f))
		.SetNormalPadding(FMargin(16, 6))
		.SetPressedPadding(FMargin(16, 7, 16, 5));
	RowStyle = FButtonStyle(ButtonStyle)
		.SetNormal(FSlateNoResource())
		.SetHovered(FSlateRoundedBoxBrush(FLinearColor(1, 1, 1, 0.06f), 4.0f))
		.SetPressed(FSlateRoundedBoxBrush(FLinearColor(1, 1, 1, 0.03f), 4.0f))
		.SetNormalPadding(FMargin(0))
		.SetPressedPadding(FMargin(0));
	SwatchBrush = FSlateRoundedBoxBrush(FLinearColor::White, 5.0f);
	SwatchOffBrush = FSlateRoundedBoxBrush(FLinearColor::Transparent, 5.0f, FLinearColor(1, 1, 1, 0.35f), 1.0f);
	const FSlateRoundedBoxBrush Handle(FLinearColor::White, 6.0f, FVector2D(12, 12));
	SliderStyle = FSliderStyle()
		.SetNormalBarImage(FSlateColorBrush(FLinearColor::White))
		.SetHoveredBarImage(FSlateColorBrush(FLinearColor::White))
		.SetNormalThumbImage(Handle)
		.SetHoveredThumbImage(Handle)
		.SetBarThickness(2);
	ValueBrush = FSlateRoundedBoxBrush(FLinearColor(0.05f, 0.06f, 0.08f), 3.0f);
	ValueHoverBrush = FSlateRoundedBoxBrush(FLinearColor(0.05f, 0.06f, 0.08f), 3.0f, Muted, 1.0f);

	const auto Card = [this](TSharedRef<SWidget> Content) {
		return SNew(SCard).BorderImage(&CardBrush).Padding(14)[Content];
	};
	// Only the cards take the mouse, so the view behind can still be dragged.
	SetVisibility(EVisibility::SelfHitTestInvisible);
	const auto Setting = [this] { return IsSettingUp() ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; };
	const auto Running = [this] { return IsSettingUp() ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible; };
	// The scroll bar lies beside the content instead of pushing it aside, which could make it wrap to more lines, need
	// the bar no longer, and so on for ever.
	const auto Scrolling = [](TSharedRef<SWidget> Content) -> TSharedRef<SWidget> {
		const TSharedRef<SScrollBar> Bar = SNew(SScrollBar).Thickness(FVector2D(5, 5)).Padding(0);
		return SNew(SOverlay)
			+ SOverlay::Slot()[ SNew(SScrollBox).ExternalScrollbar(Bar) + SScrollBox::Slot()[ Content ] ]
			+ SOverlay::Slot().HAlign(HAlign_Right).Padding(0, 0, -11, 0)[ Bar ];
	};
	const TSharedRef<SWidget> Left = SNew(SBox).WidthOverride(300).Visibility_Lambda(Running)[ Card(Scrolling(Inputs())) ];
	const TSharedRef<SWidget> Right = SNew(SBox).WidthOverride(350).Visibility_Lambda(Running)[ Card(Scrolling(Results())) ];
	const TSharedRef<SWidget> Bottom = SNew(SBox).WidthOverride(910).Visibility_Lambda(Running)[ Card(Timeline()) ];
	const TSharedRef<SWidget> First = SNew(SBox).WidthOverride(400).Visibility_Lambda(Setting)[ Card(SNew(SVerticalBox)
		+ SVerticalBox::Slot().FillHeight(1)[ Scrolling(Wizard()) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 0)[ WizardButtons() ]) ];
	ChildSlot
	[
		SNew(SOverlay).Visibility(EVisibility::SelfHitTestInvisible)
		+ SOverlay::Slot()
		[
			SNew(SPlaceMarkers).Scene(Scene).Above({Left, Right, Bottom, First})
			.ShowGroundZero_Lambda([this] {
				const double Now = FSlateApplication::Get().GetCurrentTime();
				if (IsPicking())
					PlaceShownUntil = Now + 5;
				return Rig() && (Rig()->IsMap() || (Rig()->IsPlanet() && (Now < PlaceShownUntil || IsSettingUp())));
			})
			.ShowObserver_Lambda([this] { return Page == 2 || (Scene.IsValid() && !Scene->GetHome().Name.IsEmpty()); })
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(16)
		[
			SNew(SBox).Visibility_Lambda([this] { return IsPicking() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
			[ Card(SNew(STextBlock).Font(Font(10)).ColorAndOpacity(Ink).Text_Lambda([this] {
				return FText::FromString(FString(Scene.IsValid() && Scene->bPickingHome ? TEXT("Click where you are.") : IsWar() ? TEXT("Click near the explosion to look at.") : IsNuclear() ? TEXT("Click where it should explode.") : TEXT("Click where it should hit.")) + TEXT("  Drag to turn, scroll to zoom, Esc to cancel."));
			})) ]
		]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(16, 16, 16, 100)
		[ Left ]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(24)
		[ First ]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(16, 16, 16, 100)
		[ Right ]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(16)
		[ Bottom ]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(16)
		[ When([this] { return Scene.IsValid() && !IsSettingUp() && Scene->GetOcean()->IsShown() && !(Rig() && Rig()->IsAtHome()); }, Card(SeaKey())) ]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(16, 0, 16, 6)
		[
			// The licence asks for this wherever the pictures are shown.
			SNew(SBox).WidthOverride(320).Visibility_Lambda([this] { return Scene.IsValid() && Scene->GetImagery() && Scene->GetImagery()->IsShown() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
			[ SNew(STextBlock).Font(Font(7)).ColorAndOpacity(Muted).AutoWrapText(true).Justification(ETextJustify::Right).ShadowOffset(FVector2D(1, 1)).ShadowColorAndOpacity(FLinearColor(0, 0, 0, 0.8f))
				.Text(FText::FromString(TEXT("EOxCloudless https://cloudless.eox.at by EOX IT Services GmbH (Contains modified Copernicus Sentinel data 2016)"))) ]
		]
	];
}

TSharedRef<SWidget> SImpactPanel::Button(TAttribute<FText> Label, TFunction<void()> Action, TFunction<bool()> Active)
{
	return SNew(SButton)
		.ButtonStyle(&ButtonStyle)
		.IsFocusable(false)
		.OnClicked_Lambda([Action] { Action(); return FReply::Handled(); })
		[
			SNew(SBox).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text(Label).Font(Font(9))
					.ColorAndOpacity_Lambda([Active] { return FSlateColor(Active && Active() ? Accent : Ink); })
			]
		];
}

TSharedRef<SWidget> SImpactPanel::When(TFunction<bool()> Shown, TSharedRef<SWidget> Content)
{
	return SNew(SBox).Visibility_Lambda([Shown] { return Shown() ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })[ Content ];
}

TSharedRef<SWidget> SImpactPanel::Paragraph(const TCHAR* Text)
{
	return SNew(STextBlock).Font(Font(9)).ColorAndOpacity(Muted).AutoWrapText(true).Text(FText::FromString(Text));
}

AImpactController* SImpactPanel::Controller() const
{
	return Scene.IsValid() ? Scene->GetWorld()->GetFirstPlayerController<AImpactController>() : nullptr;
}

AImpactPawn* SImpactPanel::Rig() const { return Controller() ? Cast<AImpactPawn>(Controller()->GetPawn()) : nullptr; }

bool SImpactPanel::IsPicking() const { return Scene.IsValid() && Scene->bPicking; }

double SImpactPanel::FControl::Place() const
{
	const double V = Read();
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
		const TPair<const TCHAR*, double>* Found = Units.FindByPredicate([&Unit](const TPair<const TCHAR*, double>& U) { return Unit == U.Key; });
		return Found ? Found->Value : 0;
	};
	double Number = 0, ShownNumber = 0, By = 0;
	FString Unit;
	if (ReadNumber(Text, Number, Unit))
	{
		By = Scale(Unit);
		// A bare number is in the unit on show.
		if (By == 0 && Unit.IsEmpty() && ReadNumber(Shown, ShownNumber, Unit))
			By = Scale(Unit);
	}
	if (By == 0 || (By < 0 && Number < 0))
		return TEXT("Type a value like ") + Shown;
	const FString Wrong = Problem(Number * By);
	if (Wrong.IsEmpty())
		Write(Number * By);
	return Wrong;
}

TSharedRef<SWidget> SImpactPanel::Control(FControl Settings, double impact::Scenario::*Field)
{
	Settings.Read = [this, Field] { return Scene.IsValid() ? Scene->GetScenario().*Field : 0.0; };
	Settings.Write = [this, Field](double V) {
		impact::Scenario Next = Scene->GetScenario();
		if (Next.*Field == V)
			return;
		Next.*Field = V;
		Scene->SetScenario(Next, false);
	};
	Settings.Problem = [this, Field](double V) {
		impact::Scenario Next = Scene->GetScenario();
		Next.*Field = V;
		return FString(UTF8_TO_TCHAR(impact::validate(Next).c_str()));
	};
	return Control(MoveTemp(Settings));
}

TSharedRef<SWidget> SImpactPanel::Control(FControl Settings, double AImpactScene::*Field, const TCHAR* Problem)
{
	const double Low = Settings.Low, High = Settings.High;
	Settings.Read = [this, Field] { return Scene.IsValid() ? Scene.Get()->*Field : 0.0; };
	Settings.Write = [this, Field](double V) {
		Scene.Get()->*Field = V;
		PlaceShownUntil = FSlateApplication::Get().GetCurrentTime() + 5;
	};
	Settings.Problem = [Low, High, Problem](double V) { return V >= Low && V <= High ? FString() : FString(Problem); };
	return Control(MoveTemp(Settings));
}

TSharedRef<SWidget> SImpactPanel::Control(FControl Settings)
{
	const TSharedRef<FControl> C = MakeShared<FControl>(MoveTemp(Settings));
	const TSharedRef<SEditableText> Value = SNew(SEditableText)
		.Tag(FName(FString(C->Label) + TEXT(" value")))
		.Font(Font(9, true)).ColorAndOpacity(Ink).MinDesiredWidth(24)
		.Text_Lambda([C] { return FText::FromString(C->Format(C->Read())); })
		.SelectAllTextWhenFocused(true)
		.OnKeyDownHandler_Lambda([](const FGeometry&, const FKeyEvent& Key) {
			if (Key.GetKey() != EKeys::Escape)
				return FReply::Unhandled();
			FSlateApplication::Get().SetAllUserFocusToGameViewport(); // drops the text without applying it
			return FReply::Handled();
		})
		.OnTextCommitted_Lambda([this, C](const FText& Text, ETextCommit::Type How) {
			if (!Scene.IsValid() || (How != ETextCommit::OnEnter && How != ETextCommit::OnUserMovedFocus))
				return;
			Mistake = C->Type(Text.ToString());
			MistakeLabel = C->Label;
			if (How == ETextCommit::OnEnter)
				FSlateApplication::Get().SetAllUserFocusToGameViewport(); // so that the keyboard shortcuts work again
		});
	const TWeakPtr<SEditableText> Weak = Value;
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().VAlign(VAlign_Center)
			[ SNew(STextBlock).Font(Font(9)).ColorAndOpacity(Muted).Text_Lambda([C] {
				const FString Note = C->Note ? C->Note() : FString();
				return FText::FromString(Note.IsEmpty() ? FString(C->Label) : FString::Printf(TEXT("%s (%s)"), C->Label, *Note));
			}) ]
			+ SHorizontalBox::Slot().AutoWidth()
			[ SNew(SBorder).Padding(FMargin(6, 1)).BorderImage_Lambda([this, Weak] {
				const TSharedPtr<SEditableText> Text = Weak.Pin();
				return Text && (Text->IsHovered() || Text->HasKeyboardFocus()) ? &ValueHoverBrush : &ValueBrush;
			})[ Value ] ]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SBox).HeightOverride(17)
			[
				SNew(SSlider).Tag(FName(C->Label)).Style(&SliderStyle).IsFocusable(false).SliderHandleColor(Accent).SliderBarColor(Muted)
				.Value_Lambda([C] { return static_cast<float>(C->Place()); })
				.OnMouseCaptureBegin_Lambda([this] { if (Scene.IsValid()) Scene->BeginEdit(); })
				.OnMouseCaptureEnd_Lambda([this] { if (Scene.IsValid()) Scene->EndEdit(); })
				.OnValueChanged_Lambda([this, C](float Place) {
					Mistake.Empty();
					if (Scene.IsValid())
						C->Write(C->ValueAt(Place));
				})
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 5)
		[
			SNew(STextBlock).Tag(FName(FString(C->Label) + TEXT(" error"))).Font(Font(8)).ColorAndOpacity(Warning).AutoWrapText(true)
			.Text_Lambda([this] { return FText::FromString(Mistake); })
			.Visibility_Lambda([this, C] { return Mistake.IsEmpty() || MistakeLabel != C->Label ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })
		];
}

// "51.5, -0.12", "51.5 N 0.12 W" and the like.
static bool ReadCoordinates(const FString& Text, double& Latitude, double& Longitude)
{
	static const FRegexPattern Pattern(TEXT("^\\s*([+-]?\\d+(?:\\.\\d+)?)\\s*°?\\s*([NnSs]?)[\\s,]+([+-]?\\d+(?:\\.\\d+)?)\\s*°?\\s*([EeWw]?)\\s*$"));
	FRegexMatcher Matcher(Pattern, Text);
	if (!Matcher.FindNext())
		return false;
	Latitude = FCString::Atod(*Matcher.GetCaptureGroup(1)) * (Matcher.GetCaptureGroup(2).ToUpper() == TEXT("S") ? -1 : 1);
	Longitude = FCString::Atod(*Matcher.GetCaptureGroup(3)) * (Matcher.GetCaptureGroup(4).ToUpper() == TEXT("W") ? -1 : 1);
	return FMath::Abs(Latitude) <= 90 && FMath::Abs(Longitude) <= 180;
}

// A box to type a place into, with the best matches to choose from below it.
TSharedRef<SWidget> SImpactPanel::Search(const TCHAR* Label, const TCHAR* Hint, TFunction<void(const FString&, double, double)> Chosen)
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
		if (const TSharedPtr<SEditableText> Box = State->Box.Pin())
			Box->SetText(FText());
		State->Found.Reset();
		FSlateApplication::Get().SetAllUserFocusToGameViewport(); // so that the keyboard shortcuts work again
		if (Scene.IsValid())
			Chosen(Place.Name, Place.Latitude, Place.Longitude);
	};
	const TSharedRef<SEditableText> Text = SNew(SEditableText)
		.Tag(FName(FString(Label) + TEXT(" value")))
		.Font(Font(9)).ColorAndOpacity(Ink).HintText(FText::FromString(Hint)).SelectAllTextWhenFocused(true)
		.OnKeyDownHandler_Lambda([State](const FGeometry&, const FKeyEvent& Key) {
			if (Key.GetKey() != EKeys::Escape)
				return FReply::Unhandled();
			State->Found.Reset();
			FSlateApplication::Get().SetAllUserFocusToGameViewport();
			return FReply::Handled();
		})
		.OnTextChanged_Lambda([Look](const FText& Typed) { Look(Typed.ToString()); })
		.OnTextCommitted_Lambda([State, Choose](const FText& Typed, ETextCommit::Type How) {
			if (How != ETextCommit::OnEnter || Typed.IsEmpty())
				return;
			if (State->Found.IsEmpty())
				State->Problem = TEXT("No town of that name. Try another spelling, or coordinates like 51.5, -0.12");
			else
				Choose(0);
		});
	State->Box = Text;
	const TWeakPtr<SEditableText> Weak = Text;
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[ SNew(SBorder).Padding(FMargin(8, 4)).BorderImage_Lambda([this, Weak] {
			const TSharedPtr<SEditableText> Field = Weak.Pin();
			return Field && (Field->IsHovered() || Field->HasKeyboardFocus()) ? &ValueHoverBrush : &ValueBrush;
		})[ Text ] ]
		+ SVerticalBox::Slot().AutoHeight()
		[ SNew(STextBlock).Tag(FName(FString(Label) + TEXT(" error"))).Font(Font(8)).ColorAndOpacity(Warning).AutoWrapText(true)
			.Text_Lambda([State] { return FText::FromString(State->Problem); })
			.Visibility_Lambda([State] { return State->Problem.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible; }) ];
	for (int32 i = 0; i < Most; ++i)
		Box->AddSlot().AutoHeight().Padding(0, 3, 0, 0)
			[ SNew(SBox).Visibility_Lambda([State, i] { return State->Found.IsValidIndex(i) ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
				[ Button(TAttribute<FText>::CreateLambda([State, i] { return State->Found.IsValidIndex(i) ? FText::FromString(State->Found[i].Name) : FText(); }), [State, Choose, i] { if (State->Found.IsValidIndex(i)) Choose(i); }) ] ];
	return Box;
}

FString SImpactPanel::ImpactPlaceName() const
{
	const FVector2D At(Scene->LatitudeDeg, Scene->LongitudeDeg);
	if (At != NamedAt || !FImpactPlaces::Get())
		Named = AImpactScene::NameOf(At.X, At.Y);
	NamedAt = FImpactPlaces::Get() ? At : FVector2D(1e9);
	return Named;
}

// ---- Controls ------------------------------------------------------------------------------------------------

static const TArray<TPair<const TCHAR*, double>> DensityUnit = {{TEXT("kg/m3"), 1}, {TEXT("g/cm3"), 1000}}, Degree = {{TEXT(""), 1}};
static FString Density(double V) { return Exact(V) + TEXT(" kg/m³"); }
static FString Degrees(double V) { return Exact(V, 2) + TEXT("°"); }

TSharedRef<SWidget> SImpactPanel::DiameterControl()
{
	return Control({.Label = TEXT("Diameter"), .Low = 1, .High = 500000, .Units = {{TEXT("m"), 1}, {TEXT("km"), 1000}}, .Format = Length}, &impact::Scenario::diameterM);
}

TSharedRef<SWidget> SImpactPanel::DensityControl()
{
	return Control({.Label = TEXT("Density"), .Low = 500, .High = 10000, .Step = 10, .Units = DensityUnit, .Format = Density}, &impact::Scenario::densityKgM3);
}

TSharedRef<SWidget> SImpactPanel::SpeedControl()
{
	return Control({.Label = TEXT("Speed"), .Low = 5000, .High = 72000, .Step = 100, .Units = {{TEXT("km/s"), 1000}, {TEXT("m/s"), 1}},
		.Format = [](double V) { return Exact(V / 1000) + TEXT(" km/s"); }}, &impact::Scenario::speedMps);
}

TSharedRef<SWidget> SImpactPanel::AngleControl()
{
	return Control({.Label = TEXT("Angle"), .Low = 5, .High = 90, .Step = 0.5, .Units = Degree, .Format = Degrees,
		.Note = [] { return FString(TEXT("above the horizon")); }}, &impact::Scenario::angleDeg);
}

TSharedRef<SWidget> SImpactPanel::HeadingControl()
{
	return Control({.Label = TEXT("Heading"), .Low = 0, .High = 360, .Step = 1, .Units = Degree, .Format = Degrees,
		.Note = [this] { return TEXT("travels ") + Compass(Scene.IsValid() ? Scene->HeadingDeg : 0); }}, &AImpactScene::HeadingDeg, TEXT("Heading must be between 0 and 360 degrees."));
}

TSharedRef<SWidget> SImpactPanel::PickButton(bool bHome, const TCHAR* Label)
{
	const auto Picking = [this, bHome] { return IsPicking() && Scene->bPickingHome == bHome; };
	return Button(TAttribute<FText>::CreateLambda([Picking, Label = FString(Label)] { return FText::FromString(Picking() ? FString(TEXT("Cancel picking")) : Label); }),
		[this, Picking, bHome] { if (Controller()) Controller()->SetPicking(!Picking(), bHome); }, Picking);
}

void SImpactPanel::SetImpactPlace(double Latitude, double Longitude)
{
	Scene->SetGroundZero(Latitude, Longitude);
	PlaceShownUntil = FSlateApplication::Get().GetCurrentTime() + 5;
}

TSharedRef<SWidget> SImpactPanel::FluidButtons()
{
	// Off, or how finely the rock is divided.
	const TSharedRef<SWrapBox> Fluids = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(5, 5));
	const auto Fluid = [&](const TCHAR* Label, bool bOn, double Detail) {
		Fluids->AddSlot()[ Button(FText::FromString(Label), [this, bOn, Detail] { if (Scene.IsValid()) Scene->SetFluid(bOn, bOn ? Detail : Scene->FluidDetail()); },
			[this, bOn, Detail] { return Scene.IsValid() && Scene->WantsFluid() == bOn && (!bOn || Scene->FluidDetail() == Detail); }) ];
	};
	Fluid(TEXT("Off"), false, 0);
	Fluid(TEXT("Draft"), true, 5);
	Fluid(TEXT("Normal"), true, 7);
	Fluid(TEXT("Fine"), true, 10);
	return Fluids;
}

TSharedRef<SWidget> SImpactPanel::Inputs()
{
	using impact::Scenario;
	const auto Asteroid = [this] { return !IsNuclear(); };
	const TSharedRef<SWrapBox> Presets = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(5, 5));
	for (const impact::Preset& Preset : impact::presets())
		Presets->AddSlot()[ Button(FText::FromString(UTF8_TO_TCHAR(Preset.name)), [this, &Preset] {
			Mistake.Empty();
			if (Scene.IsValid())
				Scene->LoadPreset(Preset);
		}) ];

	const TArray<TPair<const TCHAR*, double>> Metre = {{TEXT("m"), 1}, {TEXT("km"), 1000}};
	const TSharedRef<SWrapBox> Layers = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(5, 5));
	const auto Layer = [&](const TCHAR* Label, bool AImpactScene::*Flag, bool bBoth = true) {
		Layers->AddSlot()[ When([Asteroid, bBoth] { return bBoth || Asteroid(); }, Button(FText::FromString(Label), [this, Flag] { if (Scene.IsValid()) Scene.Get()->*Flag = !(Scene.Get()->*Flag); },
			[this, Flag] { return Scene.IsValid() && Scene.Get()->*Flag; })) ];
	};
	Layer(TEXT("Fireball"), &AImpactScene::bShowFireball);
	Layer(TEXT("Debris"), &AImpactScene::bShowDebris, false);
	Layer(TEXT("Blast"), &AImpactScene::bShowBlast);
	Layer(TEXT("Damage"), &AImpactScene::bShowDamage);
	Layer(TEXT("Clouds"), &AImpactScene::bShowClouds);
	Layer(TEXT("Waves"), &AImpactScene::bShowWaves, false);
	Layer(TEXT("Cutaway"), &AImpactScene::bCutaway, false);
	Layer(TEXT("Glowing sky"), &AImpactScene::bShowSky, false);
	Layer(TEXT("Rings"), &AImpactScene::bShowRings);
	Layer(TEXT("Places"), &AImpactScene::bShowPlaces);
	Layer(TEXT("Satellite"), &AImpactScene::bSatellite);

	const TSharedRef<SWidget> Rock = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 6)[ Heading(TEXT("Start from")) ]
		+ SVerticalBox::Slot().AutoHeight()[ Presets ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 6)[ Heading(TEXT("Asteroid")) ]
		+ SVerticalBox::Slot().AutoHeight()[ DiameterControl() ]
		+ SVerticalBox::Slot().AutoHeight()[ DensityControl() ]
		+ SVerticalBox::Slot().AutoHeight()[ SpeedControl() ]
		+ SVerticalBox::Slot().AutoHeight()[ AngleControl() ]
		+ SVerticalBox::Slot().AutoHeight()[ Control({.Label = TEXT("Strength"), .Low = 1000, .High = 1e9, .bZero = true, .Units = {{TEXT("pa"), 1}, {TEXT("kpa"), 1000}, {TEXT("mpa"), 1e6}},
			.Format = [this](double V) { return Strength(V > 0 || !Scene.IsValid() ? V : ThreeFigures(Scene->Sim().summary().strengthPa)); },
			.Note = [this] { return Scene.IsValid() && Scene->GetScenario().strengthPa > 0 ? FString() : FString(TEXT("from density")); }}, &Scenario::strengthPa) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 6)[ Heading(TEXT("Ground")) ]
		+ SVerticalBox::Slot().AutoHeight()[ Control({.Label = TEXT("Rock density"), .Low = 1000, .High = 4000, .Step = 10, .Units = DensityUnit, .Format = Density}, &Scenario::targetDensityKgM3) ]
		+ SVerticalBox::Slot().AutoHeight()[ Control({.Label = TEXT("Water depth"), .Low = 0, .High = 11000, .Step = 10, .Units = Metre, .Format = Length,
			.Note = [this] { return FString(Scene.IsValid() && Scene->GetScenario().waterDepthM > 0 ? TEXT("follows the place") : TEXT("land")); }}, &Scenario::waterDepthM) ];
	const TSharedRef<SWidget> Coordinates = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Control({.Label = TEXT("Latitude"), .Low = -90, .High = 90, .Step = 0.1, .Units = {{TEXT(""), 1}, {TEXT("n"), 1}, {TEXT("s"), -1}}, .Format = Latitude},
			&AImpactScene::LatitudeDeg, TEXT("Latitude must be between 90° S and 90° N.")) ]
		+ SVerticalBox::Slot().AutoHeight()[ Control({.Label = TEXT("Longitude"), .Low = -180, .High = 180, .Step = 0.1, .Units = {{TEXT(""), 1}, {TEXT("e"), 1}, {TEXT("w"), -1}}, .Format = Longitude},
			&AImpactScene::LongitudeDeg, TEXT("Longitude must be between 180° W and 180° E.")) ];
	const TSharedRef<SWidget> Rest = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ HeadingControl() ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 6)[ Heading(TEXT("Fluid simulation")) ]
		+ SVerticalBox::Slot().AutoHeight()[ FluidButtons() ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 5, 0, 4)[ SNew(STextBlock).AutoWrapText(true).Font(Font(9)).ColorAndOpacity(Muted).Text_Lambda([this] {
			if (!Scene.IsValid() || !Scene->WantsFluid())
				return FText::GetEmpty();
			if (!Scene->IsFluid())
				return FText::FromString(Scene->IsEditing() ? TEXT("Starts when you let go") : TEXT("For asteroids of 30 km or more"));
			const impact::FluidProgress P = Scene->GetFluid()->Progress();
			const FString Size = Num(static_cast<double>(P.particles)) + TEXT(" particles, ") + Metres(P.spacingM) + TEXT(" apart");
			return FText::FromString(P.finished ? Size : FString::Printf(TEXT("Working: %.0f%%. "), 100 * P.seconds / P.until) + Size);
		}) ];
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ SNew(STextBlock).Text(FText::FromString(TEXT("Apocalypse Simulator"))).Font(Font(18, true)).ColorAndOpacity(Ink) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)
		[ SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[ Button(FText::FromString(TEXT("New simulation")), [this] { GoTo(0); }) ]
			+ SHorizontalBox::Slot().AutoWidth().Padding(6, 0, 0, 0)[ Button(FText::FromString(TEXT("Export data")), [this] {
				if (!Scene.IsValid())
					return;
				const FString Folder = Scene->Export();
				ExportStatus = Folder.IsEmpty() ? TEXT("Could not write the files") : TEXT("Saved to ") + Folder;
				ExportShownUntil = FSlateApplication::Get().GetCurrentTime() + 20;
			}) ] ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[ Note([this] { return FSlateApplication::Get().GetCurrentTime() < ExportShownUntil ? ExportStatus : FString(); }) ]
		+ SVerticalBox::Slot().AutoHeight()[ When(Asteroid, Rock) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 0)[ When([this] { return IsNuclear(); }, AttackInputs()) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 6)
		[ SNew(STextBlock).Font(Font(10, true)).ColorAndOpacity(Accent).Text_Lambda([this] { return FText::FromString(IsWar() ? TEXT("Look at") : IsNuclear() ? TEXT("Ground zero") : TEXT("Impact point")); }) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
		[ Search(TEXT("Impact place"), TEXT("Town or coordinates"), [this](const FString&, double Latitude, double Longitude) { SetImpactPlace(Latitude, Longitude); }) ]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0, 0, 0, 6)[ PickButton(false, TEXT("Pick on globe")) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 7)
		[ SNew(STextBlock).Font(Font(9)).ColorAndOpacity(Ink).AutoWrapText(true).Text_Lambda([this] { return Scene.IsValid() ? FText::FromString(ImpactPlaceName()) : FText(); }) ]
		+ SVerticalBox::Slot().AutoHeight()[ When([this] { return !IsWar(); }, Coordinates) ]
		+ SVerticalBox::Slot().AutoHeight()[ When(Asteroid, Rest) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 6)[ Heading(TEXT("Show")) ]
		+ SVerticalBox::Slot().AutoHeight()[ Layers ];
}

TSharedRef<SWidget> SImpactPanel::Timeline()
{
	// The fall takes the first fifth of the bar. After impact, early moments get more room, above all in a whole day.
	const auto Fall = [this] { return IsNuclear() ? 0.04 : 0.2; };
	const auto Bend = [this] { return Scene->EndTime() > 5 * 3600 ? 4.0 : 2.5; };
	const TSharedRef<SHorizontalBox> Buttons = SNew(SHorizontalBox);
	const auto Add = [&](TSharedRef<SWidget> Widget) { Buttons->AddSlot().AutoWidth().Padding(0, 0, 6, 0)[ Widget ]; };
	Add(Button(TAttribute<FText>::CreateLambda([this] { return FText::FromString(Scene.IsValid() && Scene->bPlaying ? TEXT("Pause") : TEXT("Play")); }), [this] { if (Controller()) Controller()->TogglePlay(); }));
	Add(Button(FText::FromString(TEXT("Restart")), [this] { if (Scene.IsValid()) Scene->Restart(); }));
	// The speed of time: whatever suits the moment, or one chosen by hand.
	const auto Change = [this](int32 By) {
		if (!Scene.IsValid())
			return;
		static const double Rates[] = {0.1, 0.2, 0.5, 1, 2, 5, 10, 20, 50, 100, 200, 500, 1000, 2000, 5000};
		int32 Nearest = 0;
		while (Nearest + 1 < UE_ARRAY_COUNT(Rates) && Rates[Nearest + 1] <= Scene->Rate * 1.001)
			++Nearest;
		if (By < 0 && Rates[Nearest] < Scene->Rate * 0.999)
			++Nearest; // so that the first press goes to the next lower one
		Scene->bAutoRate = false;
		Scene->Rate = Rates[FMath::Clamp(Nearest + By, 0, UE_ARRAY_COUNT(Rates) - 1)];
	};
	Add(Button(FText::FromString(TEXT("Slower")), [Change] { Change(-1); }));
	Buttons->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)[ SNew(SBox).WidthOverride(64).HAlign(HAlign_Center)[ SNew(STextBlock).Font(Font(9, true)).ColorAndOpacity(Ink).Text_Lambda([this] {
		return !Scene.IsValid() ? FText() : FText::FromString(Scene->Rate == 1 ? FString(TEXT("Real time")) : Num(Scene->Rate) + TEXT("×"));
	}) ] ];
	Add(Button(FText::FromString(TEXT("Faster")), [Change] { Change(1); }));
	Add(Button(FText::FromString(TEXT("Auto speed")), [this] { if (Scene.IsValid()) Scene->bAutoRate = !Scene->bAutoRate; }, [this] { return Scene.IsValid() && Scene->bAutoRate; }));
	Add(Button(FText::FromString(TEXT("Close-up")), [this] { if (Rig()) Rig()->Follow(); }, [this] { return Rig() && Rig()->GetView() == AImpactPawn::EView::CloseUp; }));
	Add(Button(FText::FromString(TEXT("Planet")), [this] { if (Rig()) Rig()->ShowPlanet(); }, [this] { return Rig() && Rig()->IsPlanet(); }));
	Add(Button(FText::FromString(TEXT("Map")), [this] { if (Rig()) Rig()->ShowMap(); }, [this] { return Rig() && Rig()->IsMap(); }));
	Add(Button(FText::FromString(TEXT("From you")), [this] { if (Rig()) Rig()->LookFromHome(); }, [this] { return Rig() && Rig()->IsAtHome(); }));
	Buttons->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Center)
		[ SNew(STextBlock).Font(Font(10, true)).ColorAndOpacity(Ink).Text_Lambda([this] {
			if (!Scene.IsValid())
				return FText();
			const double T = Scene->GetTime();
			const TCHAR* What = IsNuclear() ? Scene->Attack().Strike().lastSeconds() > 0 ? TEXT("the first") : TEXT("explosion") : Scene->Sim().summary().outcome == impact::Outcome::Airburst ? TEXT("burst") : TEXT("impact");
			return FText::FromString(FString::Printf(TEXT("%s %s %s"), *Clock(FMath::Abs(T)), T < 0 ? TEXT("before") : TEXT("after"), What));
		}) ];
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Buttons ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)
		[
			SNew(SBox).HeightOverride(17)[ SNew(SSlider).Tag("Timeline").Style(&SliderStyle).IsFocusable(false).SliderHandleColor(Accent).SliderBarColor(Muted)
			.Value_Lambda([this, Bend, Fall] {
				if (!Scene.IsValid())
					return 0.f;
				const double T = Scene->GetTime();
				return static_cast<float>(T < 0 ? Fall() * (1 - FMath::Pow(T / Scene->StartTime(), 1 / 3.0)) : Fall() + (1 - Fall()) * FMath::Pow(T / Scene->EndTime(), 1 / Bend()));
			})
			.OnValueChanged_Lambda([this, Bend, Fall](float V) {
				if (!Scene.IsValid())
					return;
				Scene->bPlaying = false;
				Scene->SetTime(V < Fall() ? Scene->StartTime() * FMath::Cube(1 - V / Fall()) : Scene->EndTime() * FMath::Pow((V - Fall()) / (1 - Fall()), Bend()));
			}) ]
		];
}
