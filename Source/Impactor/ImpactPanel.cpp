#include "ImpactPanel.h"

#include "ImpactMode.h"
#include "ImpactScene.h"

#include "Rendering/DrawElements.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Engine/World.h"

namespace
{
const FLinearColor Ink(0.88f, 0.90f, 0.93f);
const FLinearColor Muted(0.45f, 0.50f, 0.56f);
const FLinearColor Accent(1.0f, 0.42f, 0.12f);
const FLinearColor BlastBlue(0.35f, 0.65f, 1.0f);

FSlateFontInfo Font(int32 Size, bool bBold = false) { return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size); }

// Three significant figures, with separators for large values.
FString Num(double V)
{
	const double Size = FMath::Abs(V);
	if (Size == 0)
		return TEXT("0");
	const int32 Digits = FMath::Clamp(2 - FMath::FloorToInt32(FMath::LogX(10, Size)), 0, 4);
	FNumberFormattingOptions Options;
	Options.SetMaximumFractionalDigits(Digits);
	double Rounded = V;
	if (Size >= 1000)
	{
		const double Unit = FMath::Pow(10, FMath::FloorToDouble(FMath::LogX(10, Size)) - 2);
		Rounded = FMath::RoundToDouble(V / Unit) * Unit;
	}
	return FText::AsNumber(Rounded, &Options).ToString();
}

FString Metres(double V) { return V >= 1000 ? Num(V / 1000) + TEXT(" km") : V >= 1 ? Num(V) + TEXT(" m") : V >= 0.01 ? Num(V * 100) + TEXT(" cm") : Num(V * 1000) + TEXT(" mm"); }
FString Seconds(double V) { return V >= 5400 ? Num(V / 3600) + TEXT(" h") : V >= 120 ? Num(V / 60) + TEXT(" min") : Num(V) + TEXT(" s"); }
FString Energy(double Mt) { return Mt >= 1e6 ? Num(Mt / 1e6) + TEXT(" million Mt") : Mt >= 1 ? Num(Mt) + TEXT(" Mt") : Num(Mt * 1000) + TEXT(" kt"); }
FString Years(double V) { return V >= 1e6 ? Num(V / 1e6) + TEXT(" million years") : Num(V) + TEXT(" years"); }
FString Pressure(double Pa) { return Pa >= 1e5 ? Num(Pa / 1e5) + TEXT(" bar") : Num(Pa / 1000) + TEXT(" kPa"); }
FString Spread(const impact::Range& R, TFunctionRef<FString(double)> Format) { return FString::Printf(TEXT("%s  (%s to %s)"), *Format(R.best), *Format(R.low), *Format(R.high)); }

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

	const auto Card = [this](TSharedRef<SWidget> Content) {
		return SNew(SBorder).BorderImage(&CardBrush).Padding(14)[Content];
	};
	// Only the cards take the mouse, so the view behind can still be dragged.
	SetVisibility(EVisibility::SelfHitTestInvisible);
	ChildSlot
	[
		SNew(SOverlay).Visibility(EVisibility::SelfHitTestInvisible)
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(16)
		[ SNew(SBox).WidthOverride(300)[ Card(Inputs()) ] ]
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

TSharedRef<SWidget> SImpactPanel::Slider(const TCHAR* Label, double impact::Scenario::*Field, double Low, double High, bool bLog, TFunction<FString(double)> Format)
{
	return Slider(Label, [this, Field] { return Scene.IsValid() ? Scene->GetScenario().*Field : 0.0; }, [this, Field](double V) {
		impact::Scenario Next = Scene->GetScenario();
		Next.*Field = V;
		Scene->SetScenario(Next, false);
	}, Low, High, bLog, Format);
}

TSharedRef<SWidget> SImpactPanel::Slider(const TCHAR* Label, TFunction<double()> Read, TFunction<void(double)> Write, double Low, double High, bool bLog, TFunction<FString(double)> Format)
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()[ SNew(STextBlock).Text(FText::FromString(Label)).Font(Font(9)).ColorAndOpacity(Muted) ]
			+ SHorizontalBox::Slot().AutoWidth()
			[ SNew(STextBlock).Font(Font(9, true)).ColorAndOpacity(Ink).Text_Lambda([Read, Format] { return FText::FromString(Format(Read())); }) ]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 1, 0, 7)
		[
			SNew(SSlider).IsFocusable(false).SliderHandleColor(Accent).SliderBarColor(Muted)
			.Value_Lambda([Read, Low, High, bLog] {
				const double V = FMath::Clamp(Read(), Low, High);
				return static_cast<float>(bLog ? FMath::Loge(V / Low) / FMath::Loge(High / Low) : (V - Low) / (High - Low));
			})
			.OnValueChanged_Lambda([this, Write, Low, High, bLog](float Place) {
				if (Scene.IsValid())
					Write(FMath::Clamp(bLog ? Low * FMath::Pow(High / Low, static_cast<double>(Place)) : Low + (High - Low) * Place, Low, High));
			})
		];
}

TSharedRef<SWidget> SImpactPanel::Inputs()
{
	using impact::Scenario;
	const TSharedRef<SWrapBox> Presets = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(5, 5));
	for (const impact::Preset& Preset : impact::presets())
		Presets->AddSlot()[ Button(FText::FromString(UTF8_TO_TCHAR(Preset.name)), [this, &Preset] {
			if (Scene.IsValid())
				Scene->LoadPreset(Preset);
		}) ];

	const auto Density = [](double V) { return Num(V) + TEXT(" kg/m³"); };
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

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ SNew(STextBlock).Text(FText::FromString(TEXT("Impactor"))).Font(Font(18, true)).ColorAndOpacity(Ink) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 6)[ Heading(TEXT("Start from")) ]
		+ SVerticalBox::Slot().AutoHeight()[ Presets ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 6)[ Heading(TEXT("Asteroid")) ]
		+ SVerticalBox::Slot().AutoHeight()[ Slider(TEXT("Diameter"), &Scenario::diameterM, 5, 500000, true, Metres) ]
		+ SVerticalBox::Slot().AutoHeight()[ Slider(TEXT("Density"), &Scenario::densityKgM3, 500, 8000, false, Density) ]
		+ SVerticalBox::Slot().AutoHeight()[ Slider(TEXT("Speed"), &Scenario::speedMps, 11200, 72000, false, [](double V) { return Num(V / 1000) + TEXT(" km/s"); }) ]
		+ SVerticalBox::Slot().AutoHeight()[ Slider(TEXT("Angle"), &Scenario::angleDeg, 5, 90, false, [](double V) { return Num(V) + TEXT("°"); }) ]
		+ SVerticalBox::Slot().AutoHeight()[ Slider(TEXT("Strength"), &Scenario::strengthPa, 0, 1e8, false, [this](double V) {
			return V > 0 || !Scene.IsValid() ? Num(V / 1e6) + TEXT(" MPa") : FString::Printf(TEXT("from density: %s MPa"), *Num(Scene->Sim().summary().strengthPa / 1e6));
		}) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 6)[ Heading(TEXT("Ground")) ]
		+ SVerticalBox::Slot().AutoHeight()[ Slider(TEXT("Rock density"), &Scenario::targetDensityKgM3, 1500, 3500, false, Density) ]
		+ SVerticalBox::Slot().AutoHeight()[ Slider(TEXT("Water depth"), &Scenario::waterDepthM, 0, 6000, false, [](double V) { return V > 0 ? Metres(V) + TEXT(" (showing the seafloor)") : FString(TEXT("Land")); }) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 6)[ Heading(TEXT("Place on the map")) ]
		+ SVerticalBox::Slot().AutoHeight()[ Slider(TEXT("Latitude"), [this] { return Scene.IsValid() ? Scene->LatitudeDeg : 0.0; }, [this](double V) { Scene->LatitudeDeg = V; }, -90, 90, false,
			[](double V) { return FString::Printf(TEXT("%.1f° %s"), FMath::Abs(V), V < 0 ? TEXT("S") : TEXT("N")); }) ]
		+ SVerticalBox::Slot().AutoHeight()[ Slider(TEXT("Longitude"), [this] { return Scene.IsValid() ? Scene->LongitudeDeg : 0.0; }, [this](double V) { Scene->LongitudeDeg = V; }, -180, 180, false,
			[](double V) { return FString::Printf(TEXT("%.1f° %s"), FMath::Abs(V), V < 0 ? TEXT("W") : TEXT("E")); }) ]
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
		return FText::FromString(S().outcome == Outcome::Airburst ? TEXT("Airburst at ") + Metres(S().burstAltitudeM)
																  : Metres(S().craterDiameterM.best) + TEXT(" wide crater"));
	}));
	Add(Row(TEXT("Energy"), [S] { return Energy(S().entryEnergyMt) + TEXT(" of TNT"); }), 8);
	Add(Row(TEXT("Happens"), [S] { return S().recurrenceYears > 4.5e9 ? FString(TEXT("less than once in Earth's lifetime")) : TEXT("about every ") + Years(S().recurrenceYears); }));
	Add(Row(TEXT("Breaks up"), [S] { return S().breaksUp ? TEXT("at ") + Metres(S().breakupAltitudeM) : FString(); }));
	Add(Row(TEXT("Hits at"), [S] { return S().outcome == Outcome::Crater ? Num(S().finalSpeedMps / 1000) + TEXT(" km/s") : FString(); }));
	Add(Row(TEXT("Crater"), [S] { return S().craterDiameterM.best > 0 ? Spread(S().craterDiameterM, Metres) : FString(); }));
	Add(Row(TEXT("Depth"), [S] { return S().craterDepthM > 0 ? Metres(S().craterDepthM) + (S().complexCrater ? TEXT(", complex") : TEXT(", simple bowl")) : FString(); }));
	Add(Row(TEXT("Rock melted"), [S] { return S().meltVolumeM3 > 0 ? Num(S().meltVolumeM3 / 1e9) + TEXT(" km³") : FString(); }));
	Add(Row(TEXT("Fireball"), [S] { return S().fireballRadiusM > 0 ? Metres(S().fireballRadiusM) + TEXT(" radius") : FString(); }));
	Add(Row(TEXT("Magnitude"), [S] { return S().hasSeismic ? Spread(S().seismicMagnitude, [](double V) { return FString::Printf(TEXT("%.1f"), V); }) : FString(); }));
	Add(Row(TEXT("Windows break"), [this] { 
		const double Reach = Scene->Sim().radiusOfOverpressure(kWindowBreakPa);
		return Reach > 1.9e7 ? FString(TEXT("worldwide")) : Reach > 0 ? TEXT("out to ") + Metres(Reach) : FString(TEXT("nowhere"));
	}));

	Add(SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()[ Heading(TEXT("If you were")) ]
		+ SHorizontalBox::Slot().AutoWidth()[ SNew(STextBlock).Font(Font(10, true)).ColorAndOpacity(Ink).Text_Lambda([this] {
			return FText::FromString(Scene.IsValid() ? Metres(Scene->ObserverM) + TEXT(" away") : FString());
		}) ], 12);
	Add(SNew(SSlider).IsFocusable(false).SliderHandleColor(Accent).SliderBarColor(Muted)
		.Value_Lambda([this] { return Scene.IsValid() ? static_cast<float>(FMath::LogX(10, Scene->ObserverM / 100) / 4.7) : 0.f; })
		.OnValueChanged_Lambda([this](float V) { if (Scene.IsValid()) Scene->ObserverM = 100 * FMath::Pow(10, 4.7 * V); }), 2);
	Add(Row(TEXT("Blast"), [E] { const Effects V = E(); return FString::Printf(TEXT("%s, %s m/s wind after %s\n%hs"), *Pressure(V.overpressurePa), *Num(V.windMps), *Seconds(V.blastArrivalSeconds), V.blastDamage); }), 6);
	Add(Row(TEXT("Heat"), [E, S] {
		const Effects V = E();
		return S().fireballRadiusM > 0 ? FString::Printf(TEXT("%s MJ/m²\n%hs"), *Num(V.thermalExposureJm2.best / 1e6), V.thermalDamage) : FString(UTF8_TO_TCHAR(V.thermalDamage));
	}));
	Add(Row(TEXT("Shaking"), [E, S] {
		const Effects V = E();
		return S().hasSeismic ? FString::Printf(TEXT("%hs\nafter %s"), V.shaking, *Seconds(V.seismicArrivalSeconds)) : FString(UTF8_TO_TCHAR(V.shaking));
	}));
	Add(Row(TEXT("Debris"), [E] {
		const Effects V = E();
		return V.insideCrater ? FString(TEXT("You are inside the crater")) : V.ejectaThicknessM > 0.0001 ? FString::Printf(TEXT("%s deep after %s"), *Metres(V.ejectaThicknessM), *Seconds(V.ejectaArrivalSeconds)) : FString(TEXT("None"));
	}));

	Add(Heading(TEXT("Blast pressure by distance")), 8);
	Add(SNew(SBlastChart).Scene(Scene), 4);

	Add(SNew(STextBlock).Font(Font(8)).ColorAndOpacity(Muted).AutoWrapText(true).Text_Lambda([this, S] {
		FString Text;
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
	Add(Button(TAttribute<FText>::CreateLambda([this] { return FText::FromString(Scene.IsValid() && Scene->bPlaying ? TEXT("Pause") : TEXT("Play")); }), [this] {
		if (!Scene.IsValid())
			return;
		if (!Scene->bPlaying && Scene->GetTime() >= Scene->EndTime())
			Scene->Restart();
		else
			Scene->bPlaying = !Scene->bPlaying;
	}));
	Add(Button(FText::FromString(TEXT("Restart")), [this] { if (Scene.IsValid()) Scene->Restart(); }));
	for (const double Rate : {0.2, 1.0, 5.0, 10.0, 60.0})
		Add(Button(FText::FromString(Rate == 1 ? FString(TEXT("Real time")) : Num(Rate) + TEXT("×")),
			[this, Rate] { if (Scene.IsValid()) Scene->Rate = Rate; }, [this, Rate] { return Scene.IsValid() && Scene->Rate == Rate; }));
	const auto Pawn = [this]() -> AImpactPawn* {
		const APlayerController* Player = Scene.IsValid() ? Scene->GetWorld()->GetFirstPlayerController() : nullptr;
		return Player ? Cast<AImpactPawn>(Player->GetPawn()) : nullptr;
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
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)
		[
			SNew(SSlider).IsFocusable(false).SliderHandleColor(Accent).SliderBarColor(Muted)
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
			})
		];
}
