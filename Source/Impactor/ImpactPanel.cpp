#include "ImpactPanel.h"

#include "ImpactFluid.h"
#include "ImpactMode.h"
#include "ImpactScene.h"

#include "Rendering/DrawElements.h"
#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/GameViewportClient.h"
#include "Fonts/FontMeasure.h"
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
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SViewport.h"
#include "Widgets/Text/STextBlock.h"
#include "Engine/World.h"

namespace
{
const FLinearColor Ink(0.88f, 0.90f, 0.93f);
const FLinearColor Muted(0.45f, 0.50f, 0.56f);
const FLinearColor Accent(1.0f, 0.42f, 0.12f);
const FLinearColor BlastBlue(0.35f, 0.65f, 1.0f);
const FLinearColor Warning(1.0f, 0.22f, 0.16f);

FSlateFontInfo Font(int32 Size, bool bBold = false) { return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size); }

double ThreeFigures(double V)
{
	const double Unit = V == 0 ? 1 : FMath::Pow(10, FMath::FloorToDouble(FMath::LogX(10, FMath::Abs(V))) - 2);
	return FMath::RoundToDouble(V / Unit) * Unit;
}

// Three significant figures, with separators for large values.
FString Num(double V)
{
	const double Size = FMath::Abs(V);
	if (Size == 0)
		return TEXT("0");
	const int32 Digits = FMath::Clamp(2 - FMath::FloorToInt32(FMath::LogX(10, Size)), 0, 4);
	FNumberFormattingOptions Options;
	Options.SetMaximumFractionalDigits(Digits);
	return FText::AsNumber(Size >= 1000 ? ThreeFigures(V) : V, &Options).ToString();
}

FString Metres(double V) { return V >= 1000 ? Num(V / 1000) + TEXT(" km") : V >= 1 ? Num(V) + TEXT(" m") : V >= 0.01 ? Num(V * 100) + TEXT(" cm") : Num(V * 1000) + TEXT(" mm"); }
FString Seconds(double V) { return V >= 5400 ? Num(V / 3600) + TEXT("\u00A0h") : V >= 120 ? Num(V / 60) + TEXT("\u00A0min") : Num(V) + TEXT("\u00A0s"); } // no-break spaces keep the unit on the same line
FString Energy(double Mt) { return Mt >= 1e6 ? Num(Mt / 1e6) + TEXT(" million Mt") : Mt >= 1 ? Num(Mt) + TEXT(" Mt") : Num(Mt * 1000) + TEXT(" kt"); }
FString Years(double V) { return V >= 1e6 ? Num(V / 1e6) + TEXT(" million years") : V >= 1 ? Num(V) + TEXT(" years") : Num(V * 365.25) + TEXT(" days"); }
FString Pressure(double Pa) { return Pa >= 1e5 ? Num(Pa / 1e5) + TEXT(" bar") : Pa >= 100 ? Num(Pa / 1000) + TEXT(" kPa") : Num(Pa) + TEXT(" Pa"); }
FString Spread(const impact::Range& R, TFunctionRef<FString(double)> Format) { return FString::Printf(TEXT("%s  (%s to %s)"), *Format(R.best), *Format(R.low), *Format(R.high)); }

// Inputs show what was typed, up to six significant figures.
FString Exact(double V, int32 MostDecimals = 6)
{
	FNumberFormattingOptions Options;
	Options.SetMaximumFractionalDigits(V == 0 ? 0 : FMath::Clamp(5 - FMath::FloorToInt32(FMath::LogX(10, FMath::Abs(V))), 0, MostDecimals));
	return FText::AsNumber(V, &Options).ToString();
}
FString Length(double V) { return V >= 1000 ? Exact(V / 1000) + TEXT(" km") : Exact(V) + TEXT(" m"); }
FString Strength(double Pa) { return Pa >= 1e6 ? Exact(Pa / 1e6) + TEXT(" MPa") : Pa >= 1000 ? Exact(Pa / 1000) + TEXT(" kPa") : Exact(Pa) + TEXT(" Pa"); }
FString Latitude(double V) { return Exact(FMath::Abs(V), 4) + (V < 0 ? TEXT("° S") : TEXT("° N")); }
FString Longitude(double V) { return Exact(FMath::Abs(V), 4) + (V < 0 ? TEXT("° W") : TEXT("° E")); }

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

TSharedRef<STextBlock> Heading(const TCHAR* Text)
{
	return SNew(STextBlock).Text(FText::FromString(Text)).Font(Font(10, true)).ColorAndOpacity(Accent);
}

// Peak overpressure against distance, both on log scales.
class SBlastChart : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SBlastChart) {}
		SLATE_ARGUMENT(TWeakObjectPtr<AImpactScene>, Scene)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args)
	{
		Scene = Args._Scene;
		SetCanTick(false);
	}
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(300, 130); }
	virtual bool ComputeVolatility() const override { return true; }

	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
	{
		const AImpactScene* Source = Scene.Get();
		if (!Source)
			return Layer;
		const double Left = 48, Bottom = 18;
		const FVector2D Size = Geometry.GetLocalSize();
		const double Width = Size.X - Left - 6, Height = Size.Y - Bottom - 6;
		const double Near = 2, Far = 7.31; // log10 metres
		const double Low = 2, High = 9;   // log10 pascals
		const auto At = [&](double LogR, double LogP) {
			return FVector2D(Left + Width * (LogR - Near) / (Far - Near), 6 + Height * (1 - (FMath::Clamp(LogP, Low, High) - Low) / (High - Low)));
		};
		const auto Line = [&](const TArray<FVector2D>& Points, const FLinearColor& Colour, float Thickness) {
			FSlateDrawElement::MakeLines(Out, Layer, Geometry.ToPaintGeometry(), Points, ESlateDrawEffect::None, Colour, true, Thickness);
		};
		const auto Label = [&](const FVector2D& Where, const TCHAR* Text) {
			FSlateDrawElement::MakeText(Out, Layer, Geometry.ToPaintGeometry(FVector2D(60, 14), FSlateLayoutTransform(Where)), Text, Font(7), ESlateDrawEffect::None, Muted);
		};
		const FLinearColor Grid(1, 1, 1, 0.09f);
		static const TCHAR* PressureNames[] = {TEXT("0.1 kPa"), TEXT("1 kPa"), TEXT("10 kPa"), TEXT("1 bar"), TEXT("10 bar"), TEXT("100 bar"), TEXT("1 kbar"), TEXT("10 kbar")};
		for (int32 i = 0; i <= 7; ++i)
		{
			Line({At(Near, Low + i), At(Far, Low + i)}, Grid, 1);
			Label(At(Near, Low + i) + FVector2D(-Left, -6), PressureNames[i]);
		}
		static const TCHAR* DistanceNames[] = {TEXT("100 m"), TEXT("1 km"), TEXT("10 km"), TEXT("100 km"), TEXT("1000 km"), TEXT("10,000")};
		for (int32 i = 0; i <= 5; ++i)
		{
			Line({At(Near + i, Low), At(Near + i, High)}, Grid, 1);
			Label(FVector2D(At(Near + i, Low).X - 14, Size.Y - Bottom + 3), DistanceNames[i]);
		}
		TArray<FVector2D> Curve;
		for (int32 i = 0; i <= 140; ++i)
		{
			const double LogR = Near + (Far - Near) * i / 140;
			const double LogP = FMath::LogX(10, FMath::Max(1.0, Source->Sim().overpressureAt(FMath::Pow(10, LogR))));
			if (LogP > High)
				continue; // off the top of the chart
			Curve.Add(At(LogR, LogP));
			if (LogP < Low)
				break;
		}
		if (Curve.Num() > 1)
			Line(Curve, BlastBlue, 2);
		const double Observer = FMath::Clamp(FMath::LogX(10, Source->ObserverM), Near, Far);
		Line({At(Observer, Low), At(Observer, High)}, Accent, 1.5f);
		return Layer + 1;
	}

private:
	TWeakObjectPtr<AImpactScene> Scene;
};

// Keeps clicks and the scroll wheel from reaching the view behind.
class SCard : public SBorder
{
public:
	virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }
	virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }
	virtual FReply OnMouseButtonDoubleClick(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }
	virtual FReply OnMouseWheel(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }
};

// Marks ground zero on the planet with an arrow along the asteroid's path, and the place under the cursor
// while one is being picked.
class SPlaceMarkers : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SPlaceMarkers) {}
		SLATE_ARGUMENT(TWeakObjectPtr<AImpactScene>, Scene)
		SLATE_ATTRIBUTE(bool, ShowGroundZero)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args)
	{
		Scene = Args._Scene;
		ShowGroundZero = Args._ShowGroundZero;
		LabelBrush = FSlateRoundedBoxBrush(FLinearColor(0.012f, 0.016f, 0.024f, 0.86f), 4.0f);
		SetCanTick(false);
		SetVisibility(EVisibility::HitTestInvisible);
	}
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
	virtual bool ComputeVolatility() const override { return true; }

	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
	{
		const AImpactScene* Source = Scene.Get();
		const AImpactController* Player = Source ? Source->GetWorld()->GetFirstPlayerController<AImpactController>() : nullptr;
		int32 Width = 0, Height = 0;
		if (Player)
			Player->GetViewportSize(Width, Height);
		if (Width <= 0 || Height <= 0)
			return Layer;
		const FVector2D Size = Geometry.GetLocalSize();
		const auto Local = [&](const FVector2D& Pixel) { return Pixel * Size / FVector2D(Width, Height); };
		const auto Line = [&](const TArray<FVector2D>& Points, const FLinearColor& Colour) {
			// A dark edge keeps the lines visible over desert, cloud and ice.
			FSlateDrawElement::MakeLines(Out, Layer, Geometry.ToPaintGeometry(), Points, ESlateDrawEffect::None, FLinearColor(0, 0, 0, 0.6f), true, 4);
			FSlateDrawElement::MakeLines(Out, Layer + 1, Geometry.ToPaintGeometry(), Points, ESlateDrawEffect::None, Colour, true, 2);
		};
		const auto Ring = [&](const FVector2D& At, double Radius, const FLinearColor& Colour) {
			TArray<FVector2D> Points;
			for (int32 i = 0; i <= 32; ++i)
				Points.Add(At + FVector2D(Radius, 0).GetRotated(i * 360.0 / 32));
			Line(Points, Colour);
		};
		const auto Label = [&](const FVector2D& At, const FString& Text, bool bBelow) {
			// Measured at the size it is drawn, because small text does not scale evenly.
			const FVector2D Drawn(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, Font(10, true), Geometry.Scale));
			const FVector2D Box = Drawn / Geometry.Scale + FVector2D(14, 8);
			FVector2D Corner = At + (bBelow ? FVector2D(-Box.X / 2, 16) : FVector2D(22, -Box.Y / 2));
			if (Corner.X + Box.X > Size.X)
				Corner.X = At.X - 22 - Box.X;
			Corner.Y = FMath::Clamp(Corner.Y, 0.0, Size.Y - Box.Y);
			FSlateDrawElement::MakeBox(Out, Layer + 2, Geometry.ToPaintGeometry(Box, FSlateLayoutTransform(Corner)), &LabelBrush, ESlateDrawEffect::None, LabelBrush.GetTint(FWidgetStyle()));
			FSlateDrawElement::MakeText(Out, Layer + 3, Geometry.ToPaintGeometry(Box, FSlateLayoutTransform(Corner + FVector2D(7, 4))), Text, Font(10, true), ESlateDrawEffect::None, Ink);
		};

		if (ShowGroundZero.Get(false))
		{
			// The last 2000 km of the asteroid's path over the ground.
			constexpr double R = impact::kEarthRadiusM;
			const FVector Centre(0, 0, -R);
			FVector Eye;
			FRotator Look;
			Player->GetPlayerViewPoint(Eye, Look);
			TArray<FVector2D> Path;
			for (int32 i = 0; i <= 24; ++i)
			{
				const double Angle = 2.0e6 / R * (1 - i / 24.0);
				const FVector Out3(-FMath::Sin(Angle), 0, FMath::Cos(Angle));
				FVector2D Pixel;
				if (FVector::DotProduct(Eye / 100 - Centre, Out3) > R && Player->ProjectWorldLocationToScreen((Centre + Out3 * R) * 100, Pixel))
					Path.Add(Local(Pixel));
				else
					Path.Reset(); // over the horizon
			}
			if (Path.Num() > 1)
			{
				const FVector2D Tip = Path.Last(), Back = (Path[Path.Num() - 2] - Tip).GetSafeNormal() * 13;
				Line(Path, Accent);
				Line({Tip + Back.GetRotated(28), Tip, Tip + Back.GetRotated(-28)}, Accent);
			}
			if (Path.Num() > 0)
			{
				Ring(Path.Last(), 9, Accent);
				Label(Path.Last(), TEXT("Ground zero  ") + Latitude(Source->LatitudeDeg) + TEXT("  ") + Longitude(Source->LongitudeDeg), true);
			}
			Layer += 4;
		}

		const TSharedPtr<SViewport> View = Source->GetWorld()->GetGameViewport()->GetGameViewportWidget();
		FVector2D Mouse;
		if (Source->bPicking && View && View->IsDirectlyHovered() && Player->GetMousePosition(Mouse.X, Mouse.Y))
		{
			const FVector2D At = Local(Mouse);
			double Lat, Lon;
			if (Player->PlaceUnderCursor(Lat, Lon))
			{
				Ring(At, 11, Ink);
				for (const FVector2D Way : {FVector2D(1, 0), FVector2D(0, 1), FVector2D(-1, 0), FVector2D(0, -1)})
					Line({At + Way * 6, At + Way * 18}, Ink);
				Label(At, Latitude(Lat) + TEXT("  ") + Longitude(Lon), false);
			}
			else
				Label(At, TEXT("Point at the Earth"), false);
			Layer += 4;
		}
		return Layer;
	}

private:
	TWeakObjectPtr<AImpactScene> Scene;
	TAttribute<bool> ShowGroundZero;
	FSlateBrush LabelBrush;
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
	ChildSlot
	[
		SNew(SOverlay).Visibility(EVisibility::SelfHitTestInvisible)
		+ SOverlay::Slot()
		[
			SNew(SPlaceMarkers).Scene(Scene).ShowGroundZero_Lambda([this] {
				const double Now = FSlateApplication::Get().GetCurrentTime();
				if (IsPicking())
					PlaceShownUntil = Now + 5;
				const AImpactController* Player = Controller();
				const AImpactPawn* Rig = Player ? Cast<AImpactPawn>(Player->GetPawn()) : nullptr;
				return Rig && Rig->IsPlanet() && Now < PlaceShownUntil;
			})
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(16)
		[
			SNew(SBox).Visibility_Lambda([this] { return IsPicking() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
			[ Card(SNew(STextBlock).Font(Font(10)).ColorAndOpacity(Ink).Text(FText::FromString(TEXT("Click where it should hit.  Drag to turn, scroll to zoom, Esc to cancel.")))) ]
		]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(16, 16, 16, 100)
		[ SNew(SBox).WidthOverride(300)[ Card(SNew(SScrollBox) + SScrollBox::Slot()[ Inputs() ]) ] ]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(16, 16, 16, 100)
		[ SNew(SBox).WidthOverride(350)[ Card(SNew(SScrollBox) + SScrollBox::Slot()[ Results() ]) ] ]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(16)
		[ SNew(SBox).WidthOverride(740)[ Card(Timeline()) ] ]
	];
}

TSharedRef<SWidget> SImpactPanel::Button(TAttribute<FText> Label, TFunction<void()> Action, TFunction<bool()> Active)
{
	return SNew(SButton)
		.ButtonStyle(&ButtonStyle)
		.IsFocusable(false)
		.OnClicked_Lambda([Action] { Action(); return FReply::Handled(); })
		[
			SNew(STextBlock).Text(Label).Font(Font(9))
				.ColorAndOpacity_Lambda([Active] { return FSlateColor(Active && Active() ? Accent : Ink); })
		];
}

AImpactController* SImpactPanel::Controller() const
{
	return Scene.IsValid() ? Scene->GetWorld()->GetFirstPlayerController<AImpactController>() : nullptr;
}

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

TSharedRef<SWidget> SImpactPanel::Inputs()
{
	using impact::Scenario;
	const TSharedRef<SWrapBox> Presets = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(5, 5));
	for (const impact::Preset& Preset : impact::presets())
		Presets->AddSlot()[ Button(FText::FromString(UTF8_TO_TCHAR(Preset.name)), [this, &Preset] {
			Mistake.Empty();
			if (Scene.IsValid())
				Scene->LoadPreset(Preset);
		}) ];

	const auto Density = [](double V) { return Exact(V) + TEXT(" kg/m³"); };
	const auto Degrees = [](double V) { return Exact(V, 2) + TEXT("°"); };
	const TArray<TPair<const TCHAR*, double>> Metre = {{TEXT("m"), 1}, {TEXT("km"), 1000}}, DensityUnit = {{TEXT("kg/m3"), 1}, {TEXT("g/cm3"), 1000}}, Degree = {{TEXT(""), 1}};
	const TSharedRef<SWrapBox> Layers = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(5, 5));
	const auto Layer = [&](const TCHAR* Label, bool AImpactScene::*Flag) {
		Layers->AddSlot()[ Button(FText::FromString(Label), [this, Flag] { if (Scene.IsValid()) Scene.Get()->*Flag = !(Scene.Get()->*Flag); },
			[this, Flag] { return Scene.IsValid() && Scene.Get()->*Flag; }) ];
	};
	Layer(TEXT("Fireball"), &AImpactScene::bShowFireball);
	Layer(TEXT("Debris"), &AImpactScene::bShowDebris);
	Layer(TEXT("Blast"), &AImpactScene::bShowBlast);
	Layer(TEXT("Damage"), &AImpactScene::bShowDamage);
	Layer(TEXT("Clouds"), &AImpactScene::bShowClouds);
	Layer(TEXT("Cutaway"), &AImpactScene::bCutaway);
	Layer(TEXT("Glowing sky"), &AImpactScene::bShowSky);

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

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ SNew(STextBlock).Text(FText::FromString(TEXT("Impactor"))).Font(Font(18, true)).ColorAndOpacity(Ink) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 6)[ Heading(TEXT("Start from")) ]
		+ SVerticalBox::Slot().AutoHeight()[ Presets ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 6)[ Heading(TEXT("Asteroid")) ]
		+ SVerticalBox::Slot().AutoHeight()[ Control({.Label = TEXT("Diameter"), .Low = 1, .High = 500000, .Units = Metre, .Format = Length}, &Scenario::diameterM) ]
		+ SVerticalBox::Slot().AutoHeight()[ Control({.Label = TEXT("Density"), .Low = 500, .High = 10000, .Step = 10, .Units = DensityUnit, .Format = Density}, &Scenario::densityKgM3) ]
		+ SVerticalBox::Slot().AutoHeight()[ Control({.Label = TEXT("Speed"), .Low = 5000, .High = 72000, .Step = 100, .Units = {{TEXT("km/s"), 1000}, {TEXT("m/s"), 1}},
			.Format = [](double V) { return Exact(V / 1000) + TEXT(" km/s"); }}, &Scenario::speedMps) ]
		+ SVerticalBox::Slot().AutoHeight()[ Control({.Label = TEXT("Angle"), .Low = 5, .High = 90, .Step = 0.5, .Units = Degree, .Format = Degrees,
			.Note = [] { return FString(TEXT("above the horizon")); }}, &Scenario::angleDeg) ]
		+ SVerticalBox::Slot().AutoHeight()[ Control({.Label = TEXT("Strength"), .Low = 1000, .High = 1e9, .bZero = true, .Units = {{TEXT("pa"), 1}, {TEXT("kpa"), 1000}, {TEXT("mpa"), 1e6}},
			.Format = [this](double V) { return Strength(V > 0 || !Scene.IsValid() ? V : ThreeFigures(Scene->Sim().summary().strengthPa)); },
			.Note = [this] { return Scene.IsValid() && Scene->GetScenario().strengthPa > 0 ? FString() : FString(TEXT("from density")); }}, &Scenario::strengthPa) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 6)[ Heading(TEXT("Ground")) ]
		+ SVerticalBox::Slot().AutoHeight()[ Control({.Label = TEXT("Rock density"), .Low = 1000, .High = 4000, .Step = 10, .Units = DensityUnit, .Format = Density}, &Scenario::targetDensityKgM3) ]
		+ SVerticalBox::Slot().AutoHeight()[ Control({.Label = TEXT("Water depth"), .Low = 0, .High = 11000, .Step = 10, .Units = Metre, .Format = Length,
			.Note = [this] { return FString(Scene.IsValid() && Scene->GetScenario().waterDepthM > 0 ? TEXT("showing the seafloor") : TEXT("land")); }}, &Scenario::waterDepthM) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 6)[ Heading(TEXT("Impact point")) ]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0, 0, 0, 7)
		[ Button(TAttribute<FText>::CreateLambda([this] { return FText::FromString(IsPicking() ? TEXT("Cancel picking") : TEXT("Pick on globe")); }),
			[this] { if (Controller()) Controller()->SetPicking(!IsPicking()); }, [this] { return IsPicking(); }) ]
		+ SVerticalBox::Slot().AutoHeight()[ Control({.Label = TEXT("Latitude"), .Low = -90, .High = 90, .Step = 0.1, .Units = {{TEXT(""), 1}, {TEXT("n"), 1}, {TEXT("s"), -1}}, .Format = Latitude},
			&AImpactScene::LatitudeDeg, TEXT("Latitude must be between 90° S and 90° N.")) ]
		+ SVerticalBox::Slot().AutoHeight()[ Control({.Label = TEXT("Longitude"), .Low = -180, .High = 180, .Step = 0.1, .Units = {{TEXT(""), 1}, {TEXT("e"), 1}, {TEXT("w"), -1}}, .Format = Longitude},
			&AImpactScene::LongitudeDeg, TEXT("Longitude must be between 180° W and 180° E.")) ]
		+ SVerticalBox::Slot().AutoHeight()[ Control({.Label = TEXT("Heading"), .Low = 0, .High = 360, .Step = 1, .Units = Degree, .Format = Degrees, .Note = [this] {
			static const TCHAR* Names[] = {TEXT("north"), TEXT("northeast"), TEXT("east"), TEXT("southeast"), TEXT("south"), TEXT("southwest"), TEXT("west"), TEXT("northwest")};
			return TEXT("travels ") + FString(Names[Scene.IsValid() ? FMath::RoundToInt32(Scene->HeadingDeg / 45) % 8 : 0]);
		}}, &AImpactScene::HeadingDeg, TEXT("Heading must be between 0 and 360 degrees.")) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 6)[ Heading(TEXT("Fluid simulation")) ]
		+ SVerticalBox::Slot().AutoHeight()[ Fluids ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 5, 0, 4)[ SNew(STextBlock).AutoWrapText(true).Font(Font(9)).ColorAndOpacity(Muted).Text_Lambda([this] {
			if (!Scene.IsValid() || !Scene->WantsFluid())
				return FText::GetEmpty();
			if (!Scene->IsFluid())
				return FText::FromString(Scene->IsEditing() ? TEXT("Starts when you let go") : TEXT("For asteroids of 30 km or more"));
			const impact::FluidProgress P = Scene->GetFluid()->Progress();
			const FString Size = Num(static_cast<double>(P.particles)) + TEXT(" particles, ") + Metres(P.spacingM) + TEXT(" apart");
			return FText::FromString(P.finished ? Size : FString::Printf(TEXT("Working: %.0f%%. "), 100 * P.seconds / P.until) + Size);
		}) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 6)[ Heading(TEXT("Show")) ]
		+ SVerticalBox::Slot().AutoHeight()[ Layers ];
}

TSharedRef<SWidget> SImpactPanel::Row(const TCHAR* Label, TFunction<FString()> Value)
{
	// Rows without a value hide themselves instead of showing a misleading zero.
	const auto Text = [this, Value] { return Scene.IsValid() ? Value() : FString(); };
	return SNew(SHorizontalBox)
		.Visibility_Lambda([Text] { return Text().IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })
		+ SHorizontalBox::Slot().AutoWidth()[ SNew(SBox).WidthOverride(92).Padding(0, 0, 0, 5)[ SNew(STextBlock).Text(FText::FromString(Label)).Font(Font(9)).ColorAndOpacity(Muted) ] ]
		+ SHorizontalBox::Slot().Padding(0, 0, 0, 5)[ SNew(STextBlock).AutoWrapText(true).Font(Font(9)).ColorAndOpacity(Ink).Text_Lambda([Text] { return FText::FromString(Text()); }) ];
}

TSharedRef<SWidget> SImpactPanel::Results()
{
	using namespace impact;
	const auto S = [this]() -> const Summary& { return Scene->Sim().summary(); };
	const auto E = [this] { return Scene->Sim().effectsAt(Scene->ObserverM); };
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	const auto Add = [&](TSharedRef<SWidget> Widget, float Top = 0) { Box->AddSlot().AutoHeight().Padding(0, Top, 0, 0)[ Widget ]; };

	Add(SNew(STextBlock).Font(Font(14, true)).ColorAndOpacity(Ink).AutoWrapText(true).Text_Lambda([this, S] {
		if (!Scene.IsValid())
			return FText();
		if (Scene->IsFluid())
		{
			const FluidProgress P = Scene->GetFluid()->Progress();
			return FText::FromString(P.widestCavityM > 0 ? TEXT("Crater opens to ") + Metres(P.widestCavityM) : FString(TEXT("Simulating…")));
		}
		return FText::FromString(S().outcome == Outcome::Airburst ? TEXT("Airburst at ") + Metres(S().burstAltitudeM)
																  : Metres(S().craterDiameterM.best) + TEXT(" wide crater"));
	}));
	// The formulas give way to the fluid simulation when it is running.
	const auto Quick = [this](TFunction<FString()> Text) { return [this, Text] { return Scene->IsFluid() ? FString() : Text(); }; };
	Add(Row(TEXT("Energy"), [S] { return Energy(S().entryEnergyMt) + TEXT(" of TNT"); }), 8);
	Add(Row(TEXT("Happens"), [S] { return S().recurrenceYears > 4.5e9 ? FString(TEXT("less than once in Earth's lifetime")) : TEXT("about every ") + Years(S().recurrenceYears); }));
	Add(Row(TEXT("Breaks up"), [S] { return S().breaksUp ? TEXT("at ") + Metres(S().breakupAltitudeM) : FString(); }));
	Add(Row(TEXT("Hits at"), [S] { return S().outcome == Outcome::Crater ? Num(S().finalSpeedMps / 1000) + TEXT(" km/s") : FString(); }));
	Add(Row(TEXT("Crater"), Quick([S] { return S().craterDiameterM.best > 0 ? Spread(S().craterDiameterM, Metres) : FString(); })));
	Add(Row(TEXT("Depth"), Quick([S] { return S().craterDepthM > 0 ? Metres(S().craterDepthM) + (S().complexCrater ? TEXT(", complex") : TEXT(", simple bowl")) : FString(); })));
	Add(Row(TEXT("Rock melted"), Quick([S] { return S().meltVolumeM3 > 0 ? Num(S().meltVolumeM3 / 1e9) + TEXT(" km³") : FString(); })));
	// Measured in the fluid simulation, not predicted by a formula.
	const auto Fluid = [this](TFunction<FString(const FluidProgress&)> Text) {
		return [this, Text] {
			if (!Scene->IsFluid())
				return FString();
			const FluidProgress P = Scene->GetFluid()->Progress();
			return P.seconds > 0 ? Text(P) : FString();
		};
	};
	const auto Masses = [this](double Kg) {
		const Scenario& C = Scene->GetScenario();
		return Num(Kg / (C.densityKgM3 * UE_DOUBLE_PI / 6 * FMath::Cube(C.diameterM))) + TEXT("× the asteroid");
	};
	Add(Row(TEXT("Thrown out"), Fluid([Masses](const FluidProgress& P) { return Masses(P.fallingKg); })));
	Add(Row(TEXT("Lost to space"), Fluid([Masses](const FluidProgress& P) { return Masses(P.escapedKg); })));
	Add(Row(TEXT("Rock melted"), Fluid([Masses](const FluidProgress& P) { return Masses(P.meltedKg); })));
	Add(Row(TEXT("Vaporised"), Fluid([Masses](const FluidProgress& P) { return Masses(P.vaporisedKg); })));
	Add(Row(TEXT("Shock"), Fluid([](const FluidProgress& P) { return TEXT("up to ") + Num(P.peakPressurePa / 1e9) + TEXT(" GPa"); })));
	Add(Row(TEXT("Energy error"), Fluid([](const FluidProgress& P) { return FString::Printf(TEXT("%.2f%%"), 100 * FMath::Abs(P.energyDrift)); })));
	Add(Row(TEXT("Fireball"), Quick([S] { return S().fireballRadiusM > 0 ? Metres(S().fireballRadiusM) + TEXT(" radius") : FString(); })));
	Add(Row(TEXT("Magnitude"), [S] { return S().hasSeismic ? Spread(S().seismicMagnitude, [](double V) { return FString::Printf(TEXT("%.1f"), V); }) : FString(); }));
	Add(Row(TEXT("Windows break"), Quick([this] {
		const double Reach = Scene->Sim().radiusOfOverpressure(kWindowBreakPa);
		return Reach > 1.9e7 ? FString(TEXT("worldwide")) : Reach > 0 ? TEXT("out to ") + Metres(Reach) : FString(TEXT("nowhere"));
	})));

	Add(SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()[ Heading(TEXT("If you were")) ]
		+ SHorizontalBox::Slot().AutoWidth()[ SNew(STextBlock).Font(Font(10, true)).ColorAndOpacity(Ink).Text_Lambda([this] {
			return FText::FromString(Scene.IsValid() ? Metres(Scene->ObserverM) + TEXT(" away") : FString());
		}) ], 12);
	Add(SNew(SBox).HeightOverride(17)[ SNew(SSlider).Tag("Observer").Style(&SliderStyle).IsFocusable(false).SliderHandleColor(Accent).SliderBarColor(Muted)
		.Value_Lambda([this] { return Scene.IsValid() ? static_cast<float>(FMath::LogX(10, Scene->ObserverM / 100) / 4.7) : 0.f; })
		.OnValueChanged_Lambda([this](float V) { if (Scene.IsValid()) Scene->SetObserver(100 * FMath::Pow(10, 4.7 * V)); }) ]);
	Add(Row(TEXT("Blast"), Quick([E] { const Effects V = E(); return FString::Printf(TEXT("%s, %s m/s wind after %s\n%hs"), *Pressure(V.overpressurePa), *Num(V.windMps), *Seconds(V.blastArrivalSeconds), V.blastDamage); })), 6);
	// What the simulated air and sky are doing overhead at the moment shown, to the side of the asteroid's path.
	const auto Overhead = [this](TFunction<FString(const Sky&)> Text) {
		return [this, Text] {
			const std::shared_ptr<const Air> Around = Scene->IsFluid() ? Scene->GetFluid()->Air() : nullptr;
			const std::optional<Sky> Now = Around ? Around->skyAt(Scene->ObserverM, UE_DOUBLE_PI / 2, Scene->FluidSeconds()) : std::nullopt;
			return Now && Now->rockKgM2 > 0.001 ? Text(*Now) : FString();
		};
	};
	Add(Row(TEXT("Air now"), [this] {
		if (!Scene->IsFluid())
			return FString();
		const std::shared_ptr<const Air> Around = Scene->GetFluid()->Air();
		const std::optional<AirRing> Now = Around ? Around->airAt(Scene->ObserverM, Scene->FluidSeconds()) : std::nullopt;
		if (!Now)
			return FString(TEXT("Swept away by the splash"));
		if (FMath::Abs(Now->overpressurePa) < 100 && Now->temperatureK < 280)
			return FString(TEXT("Calm"));
		return FString::Printf(TEXT("%s%s pressure, %s m/s wind\n%s °C"), Now->overpressurePa < 0 ? TEXT("-") : TEXT("+"), *Pressure(FMath::Abs(Now->overpressurePa)), *Num(FMath::Abs(Now->windMps)), *Num(FMath::RoundToDouble(Now->temperatureK - 273)));
	}), 6);
	Add(Row(TEXT("Sky now"), Overhead([](const Sky& Now) { return Num(Now.temperatureK - 273) + TEXT(" °C, ") + Num(Now.groundFluxWm2 / 1000) + TEXT(" kW/m² of heat"); })));
	Add(Row(TEXT("Heat so far"), Overhead([](const Sky& Now) { return Num(Now.groundHeatJm2 / 1e6) + TEXT(" MJ/m²"); })));
	Add(Row(TEXT("Rock fallen"), Overhead([](const Sky& Now) { return Metres(Now.rockKgM2 / 2700) + TEXT(" deep"); })));
	Add(Row(TEXT("Heat"), Quick([E, S] {
		const Effects V = E();
		return S().fireballRadiusM > 0 ? FString::Printf(TEXT("%s MJ/m²\n%hs"), *Num(V.thermalExposureJm2.best / 1e6), V.thermalDamage) : FString(UTF8_TO_TCHAR(V.thermalDamage));
	})));
	Add(Row(TEXT("Shaking"), [E, S] {
		const Effects V = E();
		return S().hasSeismic ? FString::Printf(TEXT("%hs\nafter %s"), V.shaking, *Seconds(V.seismicArrivalSeconds)) : FString(UTF8_TO_TCHAR(V.shaking));
	}));
	Add(Row(TEXT("Debris"), Quick([E] {
		const Effects V = E();
		return V.insideCrater ? FString(TEXT("You are inside the crater")) : V.ejectaThicknessM > 0.0001 ? FString::Printf(TEXT("%s deep after %s"), *Metres(V.ejectaThicknessM), *Seconds(V.ejectaArrivalSeconds)) : FString(TEXT("None"));
	})));

	Add(SNew(SVerticalBox).Visibility_Lambda([this] { return Scene.IsValid() && Scene->IsFluid() ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible; })
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 4)[ Heading(TEXT("Blast pressure by distance")) ]
		+ SVerticalBox::Slot().AutoHeight()[ SNew(SBlastChart).Scene(Scene) ]);

	Add(SNew(STextBlock).Font(Font(8)).ColorAndOpacity(Muted).AutoWrapText(true).Text_Lambda([this, S] {
		FString Text;
		if (Scene.IsValid() && Scene->IsFluid())
			return FText::FromString(TEXT("The rock is simulated as a fluid without strength, so the crater's final shape is not a prediction. Details smaller than ") + Metres(2 * Scene->GetFluid()->Progress().spacingM) + TEXT(" are not meaningful."));
		if (Scene.IsValid())
			for (const std::string& Note : S().notes)
				Text += (Text.IsEmpty() ? TEXT("") : TEXT("\n")) + FString(UTF8_TO_TCHAR(Note.c_str()));
		return FText::FromString(Text);
	}), 8);
	Add(SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[ Button(FText::FromString(TEXT("Export data")), [this] {
			if (!Scene.IsValid())
				return;
			const FString Folder = Scene->Export();
			ExportStatus = Folder.IsEmpty() ? TEXT("Could not write the files") : TEXT("Saved to ") + Folder;
		}) ], 10);
	Add(SNew(STextBlock).Font(Font(8)).ColorAndOpacity(Muted).AutoWrapText(true)
		.Visibility_Lambda([this] { return ExportStatus.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })
		.Text_Lambda([this] { return FText::FromString(ExportStatus); }), 4);
	return Box;
}

TSharedRef<SWidget> SImpactPanel::Timeline()
{
	// The fall takes the first fifth of the bar. After impact, early moments get more room.
	constexpr double Fall = 0.2;
	const TSharedRef<SHorizontalBox> Buttons = SNew(SHorizontalBox);
	const auto Add = [&](TSharedRef<SWidget> Widget) { Buttons->AddSlot().AutoWidth().Padding(0, 0, 6, 0)[ Widget ]; };
	Add(Button(TAttribute<FText>::CreateLambda([this] { return FText::FromString(Scene.IsValid() && Scene->bPlaying ? TEXT("Pause") : TEXT("Play")); }), [this] { if (Controller()) Controller()->TogglePlay(); }));
	Add(Button(FText::FromString(TEXT("Restart")), [this] { if (Scene.IsValid()) Scene->Restart(); }));
	for (const double Rate : {0.2, 1.0, 5.0, 10.0, 60.0})
		Add(Button(FText::FromString(Rate == 1 ? FString(TEXT("Real time")) : Num(Rate) + TEXT("×")),
			[this, Rate] { if (Scene.IsValid()) Scene->Rate = Rate; }, [this, Rate] { return Scene.IsValid() && Scene->Rate == Rate; }));
	const auto Pawn = [this]() -> AImpactPawn* {
		return Controller() ? Cast<AImpactPawn>(Controller()->GetPawn()) : nullptr;
	};
	Add(Button(FText::FromString(TEXT("Close-up")), [Pawn] { if (Pawn()) Pawn()->Follow(); }, [Pawn] { return Pawn() && !Pawn()->IsPlanet(); }));
	Add(Button(FText::FromString(TEXT("Planet")), [Pawn] { if (Pawn()) Pawn()->ShowPlanet(); }, [Pawn] { return Pawn() && Pawn()->IsPlanet(); }));
	Buttons->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Center)
		[ SNew(STextBlock).Font(Font(10, true)).ColorAndOpacity(Ink).Text_Lambda([this] {
			if (!Scene.IsValid())
				return FText();
			const double T = Scene->GetTime();
			const bool bBurst = Scene->Sim().summary().outcome == impact::Outcome::Airburst;
			return FText::FromString(FString::Printf(TEXT("%.1f s %s %s"), FMath::Abs(T), T < 0 ? TEXT("before") : TEXT("after"), bBurst ? TEXT("burst") : TEXT("impact")));
		}) ];
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Buttons ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)
		[
			SNew(SBox).HeightOverride(17)[ SNew(SSlider).Tag("Timeline").Style(&SliderStyle).IsFocusable(false).SliderHandleColor(Accent).SliderBarColor(Muted)
			.Value_Lambda([this] {
				if (!Scene.IsValid())
					return 0.f;
				const double T = Scene->GetTime();
				return static_cast<float>(T < 0 ? Fall * (1 - T / Scene->StartTime()) : Fall + (1 - Fall) * FMath::Pow(T / Scene->EndTime(), 1.0 / 2.5));
			})
			.OnValueChanged_Lambda([this](float V) {
				if (!Scene.IsValid())
					return;
				Scene->bPlaying = false;
				Scene->SetTime(V < Fall ? Scene->StartTime() * (1 - V / Fall) : Scene->EndTime() * FMath::Pow((V - Fall) / (1 - Fall), 2.5));
			}) ]
		];
}
