// The right-hand side of the panel: what happens at the impact, to the whole planet, and at the observer's place.
#include "ImpactPanel.h"

#include "ImpactFluid.h"
#include "ImpactMap.h"
#include "ImpactOcean.h"
#include "ImpactMode.h"
#include "ImpactScene.h"
#include "ImpactText.h"

#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SGridPanel.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"

using namespace impact;
using namespace ImpactText;

namespace
{
// What both charts are drawn with. Positions are shares of the plot's width and height.
struct FPlot
{
	const FGeometry& Geometry;
	FSlateWindowElementList& Out;
	int32 Layer;
	double Left, Top, Width, Height;

	FPlot(const FGeometry& InGeometry, FSlateWindowElementList& InOut, int32 InLayer, double InLeft, double InTop)
		: Geometry(InGeometry), Out(InOut), Layer(InLayer), Left(InLeft), Top(InTop), Width(InGeometry.GetLocalSize().X - InLeft - 6), Height(InGeometry.GetLocalSize().Y - 18 - InTop) {}

	FVector2D At(double X, double Y) const { return FVector2D(Left + Width * X, Top + Height * (1 - Y)); }
	void Line(const TArray<FVector2D>& Points, const FLinearColor& Colour, float Thickness) const
	{
		FSlateDrawElement::MakeLines(Out, Layer, Geometry.ToPaintGeometry(), Points, ESlateDrawEffect::None, Colour, true, Thickness);
	}
	void Label(const FVector2D& Where, const FString& Text, const FLinearColor& Colour = Muted, int32 Size = 7) const
	{
		FSlateDrawElement::MakeText(Out, Layer + 1, Geometry.ToPaintGeometry(FVector2D(160, 14), FSlateLayoutTransform(Where)), Text, Font(Size), ESlateDrawEffect::None, Colour);
	}
	void Grid(bool bUpright, double Share, const FString& Text) const
	{
		const FLinearColor Faint(1, 1, 1, 0.09f);
		Line(bUpright ? TArray<FVector2D>{At(Share, 0), At(Share, 1)} : TArray<FVector2D>{At(0, Share), At(1, Share)}, Faint, 1);
		Label(bUpright ? FVector2D(At(Share, 0).X - 14, Top + Height + 3) : At(0, Share) + FVector2D(-Left, -6), Text);
	}
};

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
		const FPlot Plot(Geometry, Out, Layer, 48, 6);
		const double Near = 2, Far = 7.31; // log10 metres
		const double Low = 2, High = 9;   // log10 pascals
		const auto X = [&](double LogR) { return (LogR - Near) / (Far - Near); };
		const auto Y = [&](double LogP) { return (FMath::Clamp(LogP, Low, High) - Low) / (High - Low); };
		static const TCHAR* PressureNames[] = {TEXT("0.1 kPa"), TEXT("1 kPa"), TEXT("10 kPa"), TEXT("1 bar"), TEXT("10 bar"), TEXT("100 bar"), TEXT("1 kbar"), TEXT("10 kbar")};
		for (int32 i = 0; i <= 7; ++i)
			Plot.Grid(false, i / 7.0, PressureNames[i]);
		static const TCHAR* DistanceNames[] = {TEXT("100 m"), TEXT("1 km"), TEXT("10 km"), TEXT("100 km"), TEXT("1000 km"), TEXT("10,000")};
		for (int32 i = 0; i <= 5; ++i)
			Plot.Grid(true, X(Near + i), DistanceNames[i]);
		TArray<FVector2D> Curve;
		for (int32 i = 0; i <= 140; ++i)
		{
			const double LogR = Near + (Far - Near) * i / 140;
			const double LogP = FMath::LogX(10, FMath::Max(1.0, Source->OverpressureAt(FMath::Pow(10, LogR))));
			if (LogP > High)
				continue; // off the top of the chart
			Curve.Add(Plot.At(X(LogR), Y(LogP)));
			if (LogP < Low)
				break;
		}
		if (Curve.Num() > 1)
			Plot.Line(Curve, BlastBlue, 2);
		const double Observer = X(FMath::Clamp(FMath::LogX(10, Source->ObserverM), Near, Far));
		Plot.Line({Plot.At(Observer, 0), Plot.At(Observer, 1)}, Accent, 1.5f);
		return Layer + 2;
	}

private:
	TWeakObjectPtr<AImpactScene> Scene;
};

} // namespace

// One quantity through the day after the impact, with the moment shown and, under the mouse, any other.
class SHistoryChart : public SLeafWidget
{
public:
	struct FSeries
	{
		uint32 Key = 0; // changes whenever the values would, apart from new air
		TFunction<double(const Air&, double)> Value; // NaN where there is none
		TFunction<FString(double)> Write;
	};
	SLATE_BEGIN_ARGS(SHistoryChart) {}
		SLATE_ARGUMENT(TWeakObjectPtr<AImpactScene>, Scene)
		SLATE_ARGUMENT(TFunction<FSeries()>, Series)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args)
	{
		Scene = Args._Scene;
		Series = Args._Series;
		SetCanTick(false);
	}
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(300, 130); }
	virtual bool ComputeVolatility() const override { return true; }

	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
	{
		const AImpactScene* Source = Scene.Get();
		const std::shared_ptr<const Air> Around = Source ? Source->GetFluid()->Air() : nullptr;
		if (!Around)
			return Layer;
		const FSeries S = Series();
		constexpr int32 Steps = 288; // every five minutes
		if (Around != Shown || S.Key != ShownKey)
		{
			Shown = Around;
			ShownKey = S.Key;
			Values.SetNum(Steps + 1);
			Low = TNumericLimits<double>::Max(), High = -Low;
			for (int32 i = 0; i <= Steps; ++i)
			{
				Values[i] = S.Value(*Around, FMath::Min(Around->until() * i / Steps, Around->until() - 1e-3));
				if (FMath::IsFinite(Values[i]))
					Low = FMath::Min(Low, Values[i]), High = FMath::Max(High, Values[i]);
			}
			if (Low > High)
				Low = 0, High = 1;
			// Round numbers for the lines across.
			const double Raw = FMath::Max((High - Low) / 3, 1e-9 + 1e-6 * FMath::Abs(High)), Unit = FMath::Pow(10, FMath::FloorToDouble(FMath::LogX(10, Raw)));
			Step = Unit * (Raw <= 1.001 * Unit ? 1 : Raw <= 2 * Unit ? 2 : Raw <= 5 * Unit ? 5 : 10);
			Low = FMath::FloorToDouble(Low / Step) * Step;
			High = FMath::CeilToDouble(High / Step + 1e-9) * Step;
		}
		const FPlot Plot(Geometry, Out, Layer, 62, 14);
		const auto Y = [&](double V) { return (V - Low) / (High - Low); };
		for (double V = Low; V <= High + 0.01 * Step; V += Step)
			Plot.Grid(false, Y(V), S.Write(FMath::Abs(V) < 0.01 * Step ? 0 : V));
		const double Hours = Around->until() / 3600;
		for (double Hour = 0; Hour <= Hours + 0.01; Hour += Hours > 12 ? 6 : 1)
			Plot.Grid(true, Hour / Hours, Hour == 0 ? FString(TEXT("impact")) : FString::Printf(TEXT("%.0f h"), Hour));
		TArray<FVector2D> Curve;
		for (int32 i = 0; i <= Steps + 1; ++i)
		{
			if (i <= Steps && FMath::IsFinite(Values[i]))
			{
				Curve.Add(Plot.At(static_cast<double>(i) / Steps, Y(Values[i])));
				continue;
			}
			if (Curve.Num() > 1)
				Plot.Line(Curve, BlastBlue, 2);
			Curve.Reset();
		}
		const auto Mark = [&](double Share, const FLinearColor& Colour) {
			Plot.Line({Plot.At(Share, 0), Plot.At(Share, 1)}, Colour, 1.5f);
			const double V = Values[FMath::RoundToInt32(Share * Steps)];
			const FString Text = Clock(FMath::Max(1.0, Share * Around->until())) + TEXT(": ") + (FMath::IsFinite(V) ? S.Write(V) : FString(TEXT("nothing left")));
			Plot.Label(FVector2D(FMath::Min(Plot.At(Share, 1).X, Plot.Left + Plot.Width - 110), 0), Text, Ink, 8);
		};
		const double Now = FMath::Clamp(Source->FluidSeconds() / Around->until(), 0.0, 1.0);
		const FVector2D Mouse = FVector2D(Geometry.AbsoluteToLocal(FSlateApplication::Get().GetCursorPos()));
		if (IsHovered())
		{
			Plot.Line({Plot.At(Now, 0), Plot.At(Now, 1)}, Accent.CopyWithNewOpacity(0.5f), 1.5f);
			Mark(FMath::Clamp((Mouse.X - Plot.Left) / Plot.Width, 0.0, 1.0), Ink);
		}
		else
			Mark(Now, Accent);
		return Layer + 2;
	}

private:
	TWeakObjectPtr<AImpactScene> Scene;
	TFunction<FSeries()> Series;
	mutable std::shared_ptr<const Air> Shown;
	mutable uint32 ShownKey = 0;
	mutable TArray<double> Values;
	mutable double Low = 0, High = 1, Step = 1;
};

// ---- Numbers worked out from the air, once for each new version of it ----------------------------------------

const SImpactPanel::FPlanetNumbers& SImpactPanel::Planet(const std::shared_ptr<const Air>& Around) const
{
	if (Numbers.Of == Around)
		return Numbers;
	Numbers = FPlanetNumbers();
	Numbers.Of = Around;
	const auto Raise = [](FMost& Most, double Value, double Seconds, double Where = 0) {
		if (Value > Most.Value)
			Most = {Value, Seconds, Where};
	};
	constexpr int32 Steps = 600; // closer together at the start
	for (int32 i = 0; i <= Steps; ++i)
	{
		const double Seconds = (Around->until() - 1e-3) * FMath::Square(static_cast<double>(i) / Steps);
		if (const std::optional<World> W = Around->worldAt(Seconds))
		{
			Raise(Numbers.AirK, W->airK, Seconds);
			Raise(Numbers.HottestK, W->hottestAirK, Seconds);
			Raise(Numbers.WindMps, W->windMps, Seconds, W->windDistanceM);
			Raise(Numbers.HeatWm2, W->groundFluxWm2, Seconds);
		}
	}
	for (int32 i = 0; i < UE_ARRAY_COUNT(TableM); ++i)
		Numbers.Far[i] = Around->outlookAt(TableM[i], UE_DOUBLE_PI / 2);
	return Numbers;
}

const Outlook& SImpactPanel::Here(const std::shared_ptr<const Air>& Around) const
{
	const double Bearing = Scene->ObserverBearing();
	if (HereOf != Around || HereM != Scene->ObserverM || HereRad != Bearing)
	{
		HereOf = Around;
		HereM = Scene->ObserverM;
		HereRad = Bearing;
		HereIs = Around->outlookAt(HereM, HereRad);
	}
	return HereIs;
}

// Everything that reaches the observer, in the order that it does.
const TArray<SImpactPanel::FEvent>& SImpactPanel::Story() const
{
	if (StoryFrame == GFrameCounter)
		return Events;
	StoryFrame = GFrameCounter;
	Events.Reset();
	if (IsNuclear())
	{
		TellAttack([this](double Seconds, const TCHAR* Title, const FString& Detail) { Events.Add({Seconds, Title, Detail}); });
		Events.Sort([](const FEvent& A, const FEvent& B) { return A.Seconds < B.Seconds; });
		return Events;
	}
	const Summary& S = Scene->Sim().summary();
	const Effects E = Scene->Sim().effectsAt(Scene->ObserverM, Scene->ObserverBearing());
	const std::shared_ptr<const Air> Around = Scene->IsFluid() ? Scene->GetFluid()->Air() : nullptr;
	const auto Add = [this](double Seconds, const TCHAR* Title, const FString& Detail) { Events.Add({Seconds, Title, Detail}); };

	if (S.hasSeismic && E.effectiveMagnitude > 0 && !E.insideCrater)
		Add(E.seismicArrivalSeconds, TEXT("Earthquake"), FString::Printf(TEXT("Intensity %.1f of 12: %s g, %s/s\n%hs"), E.shakingIntensity, *Num(E.groundAccelerationMps2 / kGravity), *Metres(E.groundSpeedMps), E.shaking));

	if (Scene->IsFluid())
	{
		if (Around)
		{
			const Outlook& O = Here(Around);
			if (O.blastSeconds > 0)
				Add(O.blastSeconds, TEXT("Air blast"), FString::Printf(TEXT("Up to %s above normal and %s of wind after %s\n%hs"), *Pressure(O.overpressurePa.value), *Wind(O.windMps.value), *Seconds(O.windMps.seconds), blastDamage(O.overpressurePa.value)));
			if (O.groundFluxWm2.value > 100)
			{
				const std::optional<double> Burn = secondsToBurn(O.groundFluxWm2.value);
				Add(O.groundFluxWm2.seconds, TEXT("Heat from the sky"), FString::Printf(TEXT("Up to %s, and %s MJ/m² in all\n%s"), *Heat(O.groundFluxWm2.value), *Num(O.groundHeatJm2 / 1e6),
					Burn ? *FString::Printf(TEXT("Bare skin blisters in %s%s"), O.groundFluxWm2.value > 12000 ? TEXT("less than ") : TEXT(""), *Seconds(*Burn)) : TEXT("Less than midday sunshine")));
			}
			if (O.airK.value > kCalmAirK + 2)
				Add(O.airK.seconds, TEXT("Hottest air"), Celsius(GroundC(O.airK.value)));
			if (O.buriedSeconds > 0)
				Add(O.buriedSeconds, TEXT("Flying rock"), TEXT("The wall of rock thrown out by the impact gets here"));
			else if (O.rockKgM2 > 0.01)
				Add(Around->until(), TEXT("A day later"), Metres(O.rockKgM2 / 2700) + TEXT(" of fallen rock on the ground"));
		}
	}
	else
	{
		if (E.insideCrater)
			Add(0, TEXT("Impact"), TEXT("You are inside the crater"));
		if (S.fireballRadiusM > 0 && E.thermalExposureJm2.best > 0)
			Add(S.fireballPeakSeconds, TEXT("Flash of heat"), FString::Printf(TEXT("%s MJ/m² over %s\n%hs"), *Num(E.thermalExposureJm2.best / 1e6), *Seconds(S.irradiationSeconds), E.thermalDamage));
		if (E.overpressurePa > 1)
			Add(E.blastArrivalSeconds, TEXT("Air blast"), FString::Printf(TEXT("%s above normal, %s of wind\n%hs"), *Pressure(E.overpressurePa), *Wind(E.windMps), E.blastDamage));
		if (!E.insideCrater && E.ejectaThicknessM > 0.0001)
			Add(E.ejectaArrivalSeconds, TEXT("Falling debris"), Metres(E.ejectaThicknessM) + TEXT(" deep"));
	}
	TellSea(Add);
	Events.Sort([](const FEvent& A, const FEvent& B) { return A.Seconds < B.Seconds; });
	return Events;
}

// The wave at the coast nearest to the observer, if they are near enough to care.
void SImpactPanel::TellSea(TFunctionRef<void(double Seconds, const TCHAR* Title, const FString& Detail)> Add) const
{
	const SeaAt* At = Scene->GetOcean()->Home();
	if (!At || At->arrivalSeconds < 0 || At->peakM.best < 0.05 || At->coastKm > FMath::Max(50.0, 1.5 * At->inlandKm))
		return;
	const bool bAtSea = At->coastKm <= 0;
	const auto Between = [](const Range& R) { return R.high > 1.05 * R.low ? Spread(R, Metres) : Metres(R.best); };
	Add(At->arrivalSeconds, TEXT("Tsunami arrives"), bAtSea ? FString(TEXT("The first wave gets here")) : FString::Printf(TEXT("The first wave reaches the nearest coast, %s from you"), *Metres(1000 * At->coastKm)));
	FString Detail = Between(At->peakM) + TEXT(" above normal in the sea ") + (bAtSea ? TEXT("here") : TEXT("there"));
	if (!bAtSea)
	{
		Detail += FString::Printf(TEXT(", about %s as it runs up an open beach\nCould run %s inland over flat ground. "), *Metres(At->shoreM.best), *Metres(1000 * At->inlandKm));
		Detail += At->floodM > 0.1 ? TEXT("Water ") + Metres(At->floodM) + TEXT(" deep covers the land here") :
			FString(At->place.heightM > At->shoreM.best ? TEXT("You are higher up than that wave") : At->coastKm > At->inlandKm ? TEXT("You are further inland than that") : TEXT("It could reach you"));
	}
	Add(FMath::Max(At->peakSeconds, At->arrivalSeconds + 1), TEXT("Highest wave"), Detail);
}

// Every ring with its distance and the people inside it. A click takes it off the map or puts it on.
TSharedRef<SWidget> SImpactPanel::RingList()
{
	constexpr int32 Most = 20;
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	for (int32 i = 0; i < Most; ++i)
	{
		const auto Ring = [this, i]() -> const Zone* {
			if (!Scene.IsValid())
				return nullptr;
			const std::vector<Zone>& All = Scene->Zones();
			return i < static_cast<int32>(All.size()) ? &All[i] : nullptr;
		};
		const auto On = [this, Ring] { return Ring() && Scene->bShowRings && Scene->IsRingOn(*Ring()); };
		const TSharedRef<STextBlock> Far = SNew(STextBlock).Font(Font(9, true)).ColorAndOpacity(Ink).Text_Lambda([this, Ring] { return Ring() ? FText::FromString(Scene->ReachOf(*Ring())) : FText(); });
		Box->AddSlot().AutoHeight()
		[
			SNew(SButton).ButtonStyle(&RowStyle).IsFocusable(false).ContentPadding(FMargin(4, 3))
			.Visibility_Lambda([Ring] { return Ring() ? EVisibility::Visible : EVisibility::Collapsed; })
			.OnClicked_Lambda([this, Ring] {
				if (Ring() && Scene->bShowRings)
					Scene->SwitchRing(*Ring());
				Scene->bShowRings = true;
				return FReply::Handled();
			})
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0, 3, 8, 0)
				[ SNew(SBox).WidthOverride(10).HeightOverride(10)[ SNew(SImage).Image_Lambda([this, On] { return On() ? &SwatchBrush : &SwatchOffBrush; })
					.ColorAndOpacity_Lambda([Ring] { return Ring() ? FSlateColor(RingColour(Ring()->kind)) : FSlateColor(Ink); }) ] ]
				+ SHorizontalBox::Slot()
				[ SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[ SNew(STextBlock).Font(Font(9)).AutoWrapText(true).ColorAndOpacity_Lambda([On] { return FSlateColor(On() ? Ink : Muted); })
						.Text_Lambda([Ring] { return Ring() ? FText::FromString(UTF8_TO_TCHAR(Ring()->name)) : FText(); }) ]
					+ SVerticalBox::Slot().AutoHeight()[ SNew(STextBlock).Font(Font(8)).ColorAndOpacity(Muted).AutoWrapText(true).Text_Lambda([this, Ring, i] {
						const TOptional<double> People = Ring() ? Scene->PeopleIn(i) : TOptional<double>();
						if (!People)
							return FText();
						const bool bFallout = Ring()->kind == ZoneKind::Fallout;
						const bool bYou = !Scene->GetHome().Name.IsEmpty() && (IsNuclear() ? IsHit(*Ring()) : Scene->ObserverM <= Scene->EdgeOf(*Ring(), Scene->ObserverBearing()));
						const TOptional<FImpactShare> Killed = Scene->KilledIn(i);
						const FString Die = !Killed || *People < 1 ? FString() : Killed->Text().IsEmpty() ? FString(TEXT(", nobody dies")) : TEXT(", ") + Killed->Text() + TEXT(" die");
						return FText::FromString((*People < 1 ? FString(TEXT("nobody lives there")) : Many(*People < 1000 ? *People : ThreeFigures(*People)) + TEXT(" people")) + (bYou ? TEXT(" and you") : TEXT("")) + Die + (bFallout ? FString::Printf(TEXT(". Over %hs"), Ring()->limit) : FString()));
					}) ] ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0, 0, 0)
				[ SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[ Far ]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[ SNew(STextBlock).Font(Font(8)).ColorAndOpacity(Muted).Text_Lambda([Ring] {
						return Ring() && Ring()->seconds >= 1 ? FText::FromString(TEXT("after ") + Seconds(Ring()->seconds)) : FText();
					}) ] ]
			]
		];
	}
	return Box;
}

// ---- Layout --------------------------------------------------------------------------------------------------

TSharedRef<SWidget> SImpactPanel::Row(const TCHAR* Label, TFunction<FString()> Value)
{
	// Rows without a value hide themselves instead of showing a misleading zero.
	const auto Text = [this, Value] { return Scene.IsValid() ? Value() : FString(); };
	return SNew(SHorizontalBox)
		.Visibility_Lambda([Text] { return Text().IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })
		+ SHorizontalBox::Slot().AutoWidth()[ SNew(SBox).WidthOverride(96).Padding(0, 0, 0, 5)[ SNew(STextBlock).Text(FText::FromString(Label)).Font(Font(9)).ColorAndOpacity(Muted) ] ]
		+ SHorizontalBox::Slot().Padding(0, 0, 0, 5)[ SNew(STextBlock).AutoWrapText(true).Font(Font(9)).ColorAndOpacity(Ink).Text_Lambda([Text] { return FText::FromString(Text()); }) ];
}

TSharedRef<SWidget> SImpactPanel::Title(TFunction<FString()> Value)
{
	return SNew(STextBlock).Font(Font(14, true)).ColorAndOpacity(Ink).AutoWrapText(true).Text_Lambda([this, Value] { return Scene.IsValid() ? FText::FromString(Value()) : FText(); });
}

TSharedRef<SWidget> SImpactPanel::Note(TFunction<FString()> Value)
{
	const auto Text = [this, Value] { return Scene.IsValid() ? Value() : FString(); };
	return SNew(STextBlock).Font(Font(8)).ColorAndOpacity(Muted).AutoWrapText(true)
		.Visibility_Lambda([Text] { return Text().IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })
		.Text_Lambda([Text] { return FText::FromString(Text()); });
}

TSharedRef<SWidget> SImpactPanel::Results()
{
	const TSharedRef<SWrapBox> Tabs = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(5, 5));
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)[ Tabs ];
	// The whole world has little to say about a few explosions.
	struct FPage
	{
		const TCHAR* Name;
		int32 Index;
		TSharedRef<SWidget> Content;
		TFunction<bool()> Fits;
	};
	const auto Asteroid = [this] { return !IsNuclear(); };
	const auto Nuclear = [this] { return IsNuclear(); };
	const FPage Pages[] = {{TEXT("Impact"), 0, ImpactPage(), Asteroid}, {TEXT("Attack"), 0, AttackPage(), Nuclear}, {TEXT("Whole world"), 1, WorldPage(), Asteroid}, {TEXT("Your location"), 2, HomePage(), [] { return true; }}};
	const auto Shown = [this] { return IsNuclear() && Page == 1 ? 0 : Page; };
	for (const FPage& P : Pages)
	{
		Tabs->AddSlot()[ When(P.Fits, Button(FText::FromString(P.Name), [this, i = P.Index] { Page = i; }, [Shown, i = P.Index] { return Shown() == i; })) ];
		Box->AddSlot().AutoHeight()[ When([Fits = P.Fits, Shown, i = P.Index] { return Fits() && Shown() == i; }, P.Content) ];
	}
	Box->AddSlot().AutoHeight()[ When([this, Shown] { return Shown() == 0 && Scene.IsValid() && !Scene->IsFluid() && !IsWar(); }, SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 4)[ Heading(TEXT("Blast pressure by distance")) ]
		+ SVerticalBox::Slot().AutoHeight()[ SNew(SBlastChart).Scene(Scene) ]) ];
	return Box;
}

TSharedRef<SWidget> SImpactPanel::ImpactPage()
{
	const auto S = [this]() -> const Summary& { return Scene->Sim().summary(); };
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	const auto Add = [&](TSharedRef<SWidget> Widget, float Top = 0) { Box->AddSlot().AutoHeight().Padding(0, Top, 0, 0)[ Widget ]; };

	Add(Title([this, S] {
		if (Scene->IsFluid())
		{
			const FluidProgress P = Scene->GetFluid()->Progress();
			return P.widestCavityM > 0 ? TEXT("Crater opens to ") + Metres(P.widestCavityM) : FString(TEXT("Simulating…"));
		}
		return S().outcome == Outcome::Airburst ? TEXT("Airburst at ") + Metres(S().burstAltitudeM) : Metres(S().craterDiameterM.best) + TEXT(" wide crater");
	}));
	// The formulas give way to the fluid simulation when it is running.
	const auto Quick = [this](TFunction<FString()> Text) { return [this, Text] { return Scene->IsFluid() ? FString() : Text(); }; };
	Add(Row(TEXT("Energy"), [S] { return Energy(S().entryEnergyMt) + TEXT(" of TNT"); }), 8);
	Add(Row(TEXT("Happens"), [S] { return S().recurrenceYears > 4.5e9 ? FString(TEXT("less than once in Earth's lifetime")) : TEXT("one this big or bigger about every ") + Years(S().recurrenceYears) + TEXT(", somewhere on Earth"); }));
	Add(Row(TEXT("Breaks up"), [S] { return S().breaksUp ? TEXT("at ") + Metres(S().breakupAltitudeM) : FString(); }));
	Add(Row(TEXT("Blast"), Quick([S] { return S().blastAltitudeM > 500 ? TEXT("as if from ") + Metres(S().blastAltitudeM) + TEXT(" up") : FString(); })));
	Add(Row(TEXT("Hits at"), [S] { return S().outcome == Outcome::Crater ? Num(S().finalSpeedMps / 1000) + TEXT(" km/s") : FString(); }));
	Add(Row(TEXT("Sea there"), [this, S] {
		const double Depth = Scene->GetScenario().waterDepthM;
		return Depth <= 0 ? FString() : Metres(Depth) + TEXT(" deep") + (S().waterCraterDiameterM > 0 ? TEXT(". Opens a hole in it ") + Metres(S().waterCraterDiameterM) + TEXT(" wide") : FString());
	}));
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
	Add(Row(TEXT("Earthquake"), [S] { return S().hasSeismic ? TEXT("magnitude ") + Spread(S().seismicMagnitude, [](double V) { return FString::Printf(TEXT("%.1f"), V); }) : FString(); }));

	Add(Row(TEXT("Killed"), [this] {
		const TOptional<FImpactShare> All = Scene->KilledInAll();
		return !All ? FString() : All->Killed < 1 ? FString(TEXT("nobody")) : TEXT("about ") + Many(ThreeFigures(All->Killed)) + TEXT(" on the first day");
	}));
	Add(Note([this] {
		const TOptional<FImpactShare> All = Scene->KilledInAll();
		if (!All || All->Killed < 1)
			return FString();
		const bool bSky = !Scene->IsFluid() && Scene->Sim().summary().outcome == Outcome::Crater;
		return FString(Scene->GetScenario().waterDepthM > 0 ? TEXT("Tsunamis, fires, hunger and cold") : TEXT("Fires, hunger and cold")) + TEXT(" come on top") + (bSky ? TEXT(". So does the heat of debris falling back from space, after the largest impacts.") : TEXT("."));
	}));

	Add(History(), 8);
	Add(SNew(SVerticalBox).Visibility_Lambda([this] { return Scene.IsValid() && !Scene->Zones().empty() ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
		+ SVerticalBox::Slot().AutoHeight()[ Heading(TEXT("How far it reaches")) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 4)[ Note([this] { return FString(TEXT("Click one to put it on the map or take it off.")); }) ]
		+ SVerticalBox::Slot().AutoHeight()[ RingList() ], 8);

	Add(Note([this, S] {
		if (Scene->IsFluid())
			return TEXT("The rock is simulated as a fluid without strength, so the crater's final shape is not a prediction. Details smaller than ") + Metres(2 * Scene->GetFluid()->Progress().spacingM) + TEXT(" are not meaningful.");
		FString Text;
		for (const std::string& Line : S().notes)
			Text += (Text.IsEmpty() ? TEXT("") : TEXT("\n")) + FString(UTF8_TO_TCHAR(Line.c_str()));
		return Text;
	}), 8);
	return Box;
}

TSharedRef<SWidget> SImpactPanel::WorldPage()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	const auto Add = [&](TSharedRef<SWidget> Widget, float Top = 0) { Box->AddSlot().AutoHeight().Padding(0, Top, 0, 0)[ Widget ]; };
	const auto Around = [this] { return Scene.IsValid() && Scene->IsFluid() ? Scene->GetFluid()->Air() : nullptr; };
	const auto Simulated = [Around] { return Around() ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; };

	Add(Title([this, Around] {
		if (const std::shared_ptr<const Air> Air = Around())
			return TEXT("Air averages ") + Celsius(GroundC(Planet(Air).AirK.Value)) + TEXT(" at its hottest");
		if (Scene->IsFluid())
			return FString(TEXT("Simulating…"));
		const double Warming = Scene->Sim().summary().mostAirWarmingK;
		return Warming < 0.001 ? FString(TEXT("Too small to warm the world's air")) : TEXT("Warms the world's air by ") + Num(Warming) + TEXT(" °C at most");
	}));
	Add(Note([this] { return Scene->IsFluid() ? FString() : FString(TEXT("If all of its energy went into the air, spread evenly. Dust and soot blocking the sun, not modelled here, can cool the world for years afterwards.")); }), 4);

	// Now, and at its worst.
	const auto Pair = [this, Around](TFunction<FString(const World&)> Now, TFunction<FString(const FPlanetNumbers&)> Most) {
		return [this, Around, Now, Most] {
			const std::shared_ptr<const Air> Air = Around();
			if (!Air)
				return FString();
			const std::optional<World> W = Air->worldAt(FMath::Clamp(Scene->FluidSeconds(), 0.0, Air->until() - 1e-3));
			return (W ? Now(*W) + TEXT(" now\n") : FString()) + Most(Planet(Air));
		};
	};
	const auto After = [](const FMost& Most) { return TEXT(" after ") + Seconds(Most.Seconds); };
	Add(Row(TEXT("Average air"), Pair([](const World& W) { return Celsius(GroundC(W.airK)); }, [After](const FPlanetNumbers& N) { return Celsius(GroundC(N.AirK.Value)) + After(N.AirK) + TEXT(" (15 °C before)"); })), 8);
	Add(Row(TEXT("Hottest air"), Pair([](const World& W) { return Celsius(GroundC(W.hottestAirK)); }, [After](const FPlanetNumbers& N) { return Celsius(GroundC(N.HottestK.Value)) + After(N.HottestK); })));
	Add(Row(TEXT("Strongest wind"), Pair([](const World& W) { return Wind(W.windMps) + TEXT(", ") + Kilometres(W.windDistanceM) + TEXT(" away,"); },
		[After](const FPlanetNumbers& N) { return Wind(N.WindMps.Value) + After(N.WindMps) + TEXT(", ") + Kilometres(N.WindMps.Where) + TEXT(" away"); })));
	Add(Row(TEXT("Heat at ground"), Pair([](const World& W) { return Heat(W.groundFluxWm2); }, [After](const FPlanetNumbers& N) { return Heat(N.HeatWm2.Value) + After(N.HeatWm2) + TEXT(" (sunshine averages 0.2)"); })));
	Add(Row(TEXT("Rock fallen"), [Around, this] {
		const std::shared_ptr<const Air> Air = Around();
		const std::optional<World> W = Air ? Air->worldAt(FMath::Clamp(Scene->FluidSeconds(), 0.0, Air->until() - 1e-3)) : std::nullopt;
		return W ? Metres(W->rockKgM2 / 2700) + TEXT(" deep on average now") : FString();
	}));

	// The same impact felt from further and further away.
	Add(Heading(TEXT("At its worst, by distance")), 8);
	const TSharedRef<SGridPanel> Grid = SNew(SGridPanel).FillColumn(0, 1).FillColumn(1, 1).FillColumn(2, 1).FillColumn(3, 1).FillColumn(4, 1);
	const auto Cell = [&](int32 Column, int32 Line, bool bHead, TFunction<FString()> Text) {
		Grid->AddSlot(Column, Line).Padding(0, 0, 4, 4)
			[ SNew(STextBlock).Font(Font(8)).ColorAndOpacity(bHead || Column == 0 ? Muted : Ink).Text_Lambda([this, Text] { return Scene.IsValid() ? FText::FromString(Text()) : FText(); }) ];
	};
	const TCHAR* Heads[] = {TEXT("Distance"), TEXT("Pressure"), TEXT("Wind"), TEXT(""), TEXT("Shaking")};
	for (int32 i = 0; i < UE_ARRAY_COUNT(Heads); ++i)
		Cell(i, 0, true, [this, i, Text = FString(Heads[i])] { return i == 3 ? FString(Scene->IsFluid() ? TEXT("Air") : TEXT("Blast after")) : Text; });
	for (int32 i = 0; i < UE_ARRAY_COUNT(TableM); ++i)
	{
		const double Far = TableM[i];
		// From the simulated air when there is some, otherwise from the formulas.
		const auto Either = [this, Around, i, Far](TFunction<FString(const Outlook&)> Simulated, TFunction<FString(const Effects&)> Quick) {
			return [this, Around, i, Far, Simulated, Quick] {
				if (!Scene->IsFluid())
					return Quick(Scene->Sim().effectsAt(Far));
				const std::shared_ptr<const Air> Air = Around();
				return !Air ? FString(TEXT("…")) : Planet(Air).Far[i].overpressurePa.seconds == 0 && Planet(Air).Far[i].airK.value == 0 ? FString(TEXT("rock")) : Simulated(Planet(Air).Far[i]);
			};
		};
		Cell(0, i + 1, false, [Far] { return Kilometres(Far); });
		Cell(1, i + 1, false, Either([](const Outlook& O) { return Pressure(O.overpressurePa.value); }, [](const Effects& E) { return Pressure(E.overpressurePa); }));
		Cell(2, i + 1, false, Either([](const Outlook& O) { return Num(O.windMps.value) + TEXT(" m/s"); }, [](const Effects& E) { return Num(E.windMps) + TEXT(" m/s"); }));
		Cell(3, i + 1, false, Either([](const Outlook& O) { return Celsius(GroundC(O.airK.value)); }, [](const Effects& E) { return Seconds(E.blastArrivalSeconds); }));
		Cell(4, i + 1, false, [this, Far] {
			const Effects E = Scene->Sim().effectsAt(Far);
			return !Scene->Sim().summary().hasSeismic ? FString(TEXT("–")) : FString::Printf(TEXT("%.1f of 12"), E.shakingIntensity);
		});
	}
	Add(Grid, 6);

	// Tsunamis at the ports of the world, in the order they get there.
	const auto Sorted = [this] {
		TArray<const UImpactOcean::FPlace*> Out;
		if (Scene.IsValid())
			for (const UImpactOcean::FPlace& P : Scene->GetOcean()->Places())
				if (!P.Name.IsEmpty() && P.Sea.arrivalSeconds >= 0 && P.Sea.peakM.best >= 0.05)
					Out.Add(&P);
		Out.Sort([](const UImpactOcean::FPlace& A, const UImpactOcean::FPlace& B) { return A.Sea.arrivalSeconds < B.Sea.arrivalSeconds; });
		return Out;
	};
	const TSharedRef<SGridPanel> Coasts = SNew(SGridPanel).FillColumn(0, 1.3f).FillColumn(1, 1).FillColumn(2, 1).FillColumn(3, 1.2f);
	for (int32 Line = 0; Line <= 15; ++Line)
		for (int32 Column = 0; Column < 4; ++Column)
			Coasts->AddSlot(Column, Line)
				[ SNew(STextBlock).Font(Font(8)).Margin(FMargin(0, 0, 4, 4)).ColorAndOpacity(Line == 0 || Column == 0 ? Muted : Ink)
					.Visibility_Lambda([Sorted, Line] { return Line <= Sorted().Num() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
					.Text_Lambda([Sorted, Line, Column] {
						static const TCHAR* Titles[] = {TEXT("Port"), TEXT("First wave"), TEXT("At sea"), TEXT("On the shore")};
						if (Line == 0)
							return FText::FromString(Titles[Column]);
						const TArray<const UImpactOcean::FPlace*> All = Sorted();
						if (Line > All.Num())
							return FText();
						const UImpactOcean::FPlace& P = *All[Line - 1];
						return FText::FromString(Column == 0 ? P.Name : Column == 1 ? Seconds(P.Sea.arrivalSeconds) : Metres(Column == 2 ? P.Sea.peakM.best : P.Sea.shoreM.best));
					}) ];
	const auto Waves = [this] { return Scene.IsValid() && Scene->GetOcean()->IsRunning(); };
	Add(When(Waves, SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Heading(TEXT("Tsunamis")) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[ When([Sorted] { return !Sorted().IsEmpty(); }, Coasts) ]
		+ SVerticalBox::Slot().AutoHeight()[ Note([this, Waves, Sorted] {
			if (!Waves())
				return FString();
			const SeaProgress P = Scene->GetOcean()->Progress();
			const FString How = P.craterWave == CraterWave::Estimated ? TEXT(" Such a small crater is too narrow to simulate, so these come from a published estimate, which could be several times too high or too low.") : TEXT(" Tested on the tsunami of 2011, heights at sea were good to about 40% and on open coasts to about 60%. In harbours it was less than half as high as this. How large a wave an impact makes is less certain.");
			return P.finished ? (Sorted().IsEmpty() ? FString(TEXT("No wave higher than 5 cm reaches the ports.")) : TEXT("The highest wave of the first day, above the normal level of the sea.") + How)
							  : FString::Printf(TEXT("Working out the waves: %.0f of %.0f hours"), P.seconds / 3600, FMath::Max(P.until, 1.0) / 3600);
		}) ]), 8);

	const TSharedRef<SWrapBox> Choices = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(5, 5));
	const TCHAR* Names[] = {TEXT("Average air"), TEXT("Strongest wind"), TEXT("Heat at ground")};
	for (int32 i = 0; i < UE_ARRAY_COUNT(Names); ++i)
		Choices->AddSlot()[ Button(FText::FromString(Names[i]), [this, i] { WorldChart = i; }, [this, i] { return WorldChart == i; }) ];
	Add(SNew(SVerticalBox).Visibility_Lambda(Simulated)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 6)[ Heading(TEXT("Through the first day")) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[ Choices ]
		+ SVerticalBox::Slot().AutoHeight()[ SNew(SHistoryChart).Scene(Scene).Series([this]() -> SHistoryChart::FSeries {
			const int32 Which = WorldChart;
			return {static_cast<uint32>(Which), [Which](const Air& Air, double Seconds) {
				const std::optional<World> W = Air.worldAt(Seconds);
				return !W ? std::numeric_limits<double>::quiet_NaN() : Which == 0 ? GroundC(W->airK) : Which == 1 ? W->windMps : W->groundFluxWm2;
			}, [Which](double V) { return Which == 0 ? Num(V) + TEXT(" °C") : Which == 1 ? Num(V) + TEXT(" m/s") : Heat(V); }};
		}) ]);
	Add(Note([this] { return Scene->IsFluid() ? FString(TEXT("The air is averaged from the ground up and around each circle at the same distance. Its change is added to today's 15 °C at the ground.")) : FString(); }), 6);
	return Box;
}

TSharedRef<SWidget> SImpactPanel::HomePage()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	const auto Add = [&](TSharedRef<SWidget> Widget, float Top = 0) { Box->AddSlot().AutoHeight().Padding(0, Top, 0, 0)[ Widget ]; };

	Add(Search(TEXT("Your place"), TEXT("Your town, or coordinates"), [this](const FString& Name, double Latitude, double Longitude) { Scene->SetHome({Name, Latitude, Longitude}); }));
	const TSharedRef<SWrapBox> Buttons = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(5, 5));
	Buttons->AddSlot()[ PickButton(true, TEXT("Point to it on the globe")) ];
	Buttons->AddSlot()[ Button(FText::FromString(TEXT("Look from here")), [this] { if (Rig()) Rig()->LookFromHome(); }, [this] { return Rig() && Rig()->IsAtHome(); }) ];
	Add(Buttons, 6);

	Add(Title([this] { return Scene->GetHome().Name.IsEmpty() ? Metres(Scene->ObserverM) + TEXT(" away") : Scene->GetHome().Name; }), 12);
	Add(Row(TEXT("Distance"), [this] {
		return Scene->GetHome().Name.IsEmpty() ? FString() : Metres(Scene->ObserverM) + TEXT(" away. You are ") + Compass(Scene->HeadingDeg + FMath::RadiansToDegrees(Scene->ObserverBearing())) + (IsWar() ? TEXT(" of the nearest explosion") : TEXT(" of it"));
	}), 4);
	Add(SNew(SBox).HeightOverride(17)[ SNew(SSlider).Tag("Observer").Style(&SliderStyle).IsFocusable(false).SliderHandleColor(Accent).SliderBarColor(Muted)
		.Value_Lambda([this] { return Scene.IsValid() ? static_cast<float>(FMath::Clamp(FMath::LogX(10, FMath::Max(Scene->ObserverM, 1.0) / 100) / FarthestLog, 0.0, 1.0)) : 0.f; })
		.OnValueChanged_Lambda([this](float V) { if (Scene.IsValid()) Scene->SetObserver(100 * FMath::Pow(10, FarthestLog * V)); }) ], 2);

	Add(Row(TEXT("Killed"), [this] {
		TOptional<FImpactShare> Here;
		if (!IsNuclear())
			Here = Scene->KilledHere();
		else
			Here = FImpactShare{HereAttacked().risk().all(), HereAttacked().risk(BombRisk::kOutdoors).all()};
		return !Here ? FString() : Here->Text().IsEmpty() ? FString(TEXT("nobody here on the first day")) : Here->Text() + TEXT(" of the people here");
	}));

	Add(Heading(TEXT("What happens, in order")), 8);
	for (int32 i = 0; i < 10; ++i)
	{
		const auto Event = [this, i]() -> const FEvent* { return Scene.IsValid() && Story().IsValidIndex(i) ? &Story()[i] : nullptr; };
		// Dimmed until it happens.
		const auto Reached = [this, Event] {
			const double Now = Scene.IsValid() ? Scene->IsFluid() ? Scene->FluidSeconds() : Scene->GetTime() : 0;
			return Event() && Now >= Event()->Seconds;
		};
		Add(SNew(SHorizontalBox)
			.Visibility_Lambda([Event] { return Event() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
			+ SHorizontalBox::Slot().AutoWidth()[ SNew(SBox).WidthOverride(66)[ SNew(STextBlock).Font(Font(9)).ColorAndOpacity_Lambda([Reached] { return FSlateColor(Reached() ? Accent : Muted); })
				.Text_Lambda([Event] { return Event() ? FText::FromString(Seconds(Event()->Seconds)) : FText(); }) ] ]
			+ SHorizontalBox::Slot()[ SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[ SNew(STextBlock).Font(Font(9, true)).ColorAndOpacity(Ink).Text_Lambda([Event] { return Event() ? FText::FromString(Event()->Title) : FText(); }) ]
				+ SVerticalBox::Slot().AutoHeight()[ SNew(STextBlock).Font(Font(9)).ColorAndOpacity(Ink).AutoWrapText(true).Text_Lambda([Event] { return Event() ? FText::FromString(Event()->Detail) : FText(); }) ] ], 6);
	}
	Add(Note([this] { return Story().IsEmpty() ? FString(Scene->IsFluid() ? TEXT("Working it out…") : TEXT("Nothing you would notice")) : FString(); }), 6);
	Add(DoseTable(), 10);

	// What the simulated air and sky are doing overhead at the moment shown.
	const auto Around = [this] { return Scene.IsValid() && Scene->IsFluid() ? Scene->GetFluid()->Air() : nullptr; };
	const auto Simulated = [Around] { return Around() ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; };
	Add(SNew(SBox).Visibility_Lambda(Simulated)[ Heading(TEXT("Right now")) ], 10);
	const auto Ring = [this, Around](TFunction<FString(const AirRing&)> Text) {
		return [this, Around, Text] {
			const std::shared_ptr<const Air> Air = Around();
			const std::optional<AirRing> Now = Air ? Air->airAt(Scene->ObserverM, FMath::Clamp(Scene->FluidSeconds(), 0.0, Air->until() - 1e-3)) : std::nullopt;
			return Now ? Text(*Now) : FString();
		};
	};
	const auto Overhead = [this, Around](TFunction<FString(const Sky&, double)> Text) {
		return [this, Around, Text] {
			const std::shared_ptr<const Air> Air = Around();
			const double At = Air ? FMath::Clamp(Scene->FluidSeconds(), 0.0, Air->until() - 1e-3) : 0;
			const std::optional<Sky> Now = Air ? Air->skyAt(Scene->ObserverM, Scene->ObserverBearing(), At) : std::nullopt;
			const std::optional<AirRing> Beneath = Air ? Air->airAt(Scene->ObserverM, At) : std::nullopt;
			return Now && Now->rockKgM2 > 0.001 ? Text(*Now, Beneath ? Beneath->groundFluxWm2 : 0) : FString();
		};
	};
	Add(Row(TEXT("Air"), [this, Around] {
		const std::shared_ptr<const Air> Air = Around();
		return Air && !Air->airAt(Scene->ObserverM, FMath::Clamp(Scene->FluidSeconds(), 0.0, Air->until() - 1e-3)) ? FString(TEXT("Swept away by the flying rock")) : FString();
	}), 6);
	Add(Row(TEXT("Air"), Ring([](const AirRing& A) { return Celsius(GroundC(A.temperatureK)) + TEXT(", ") + (A.overpressurePa < 0 ? TEXT("-") : TEXT("+")) + Pressure(FMath::Abs(A.overpressurePa)); })));
	Add(Row(TEXT("Wind"), Ring([](const AirRing& A) { return Wind(FMath::Abs(A.windMps)) + (FMath::Abs(A.windMps) < 1 ? TEXT("") : A.windMps > 0 ? TEXT(", away from the impact") : TEXT(", towards the impact")); })));
	Add(Row(TEXT("Sky"), Overhead([](const Sky& Now, double) { return TEXT("glows at ") + Celsius(Now.temperatureK - 273); })));
	Add(Row(TEXT("Heat"), Overhead([](const Sky& Now, double FromAir) { return Heat(Now.groundFluxWm2 + FromAir); })));
	Add(Row(TEXT("Rock fallen"), Overhead([](const Sky& Now, double) { return Metres(Now.rockKgM2 / 2700) + TEXT(" deep"); })));

	const TSharedRef<SWrapBox> Choices = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(5, 5));
	const TCHAR* Names[] = {TEXT("Air"), TEXT("Wind"), TEXT("Pressure"), TEXT("Heat")};
	for (int32 i = 0; i < UE_ARRAY_COUNT(Names); ++i)
		Choices->AddSlot()[ Button(FText::FromString(Names[i]), [this, i] { HomeChart = i; }, [this, i] { return HomeChart == i; }) ];
	Add(SNew(SVerticalBox).Visibility_Lambda(Simulated)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 6)[ Heading(TEXT("Through the first day")) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[ Choices ]
		+ SVerticalBox::Slot().AutoHeight()[ SNew(SHistoryChart).Scene(Scene).Series([this]() -> SHistoryChart::FSeries {
			const int32 Which = HomeChart;
			const double Away = Scene->ObserverM, Bearing = Scene->ObserverBearing();
			return {HashCombine(GetTypeHash(Which), HashCombine(GetTypeHash(Away), GetTypeHash(Bearing))), [Which, Away, Bearing](const Air& Air, double Seconds) {
				const std::optional<AirRing> A = Air.airAt(Away, Seconds);
				if (!A)
					return std::numeric_limits<double>::quiet_NaN();
				const std::optional<Sky> Above = Which == 3 ? Air.skyAt(Away, Bearing, Seconds) : std::nullopt;
				return Which == 0 ? GroundC(A->temperatureK) : Which == 1 ? FMath::Abs(static_cast<double>(A->windMps)) : Which == 2 ? A->overpressurePa : A->groundFluxWm2 + (Above ? Above->groundFluxWm2 : 0);
			}, [Which](double V) { return Which == 0 ? Num(V) + TEXT(" °C") : Which == 1 ? Num(V) + TEXT(" m/s") : Which == 2 ? (V < 0 ? TEXT("-") : TEXT("")) + Pressure(FMath::Abs(V)) : Heat(V); }};
		}) ]);
	return Box;
}

// What the colours of the sea mean.
TSharedRef<SWidget> SImpactPanel::SeaKey()
{
	const TSharedRef<SHorizontalBox> Box = SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[ SNew(STextBlock).Font(Font(9)).ColorAndOpacity(Ink).Text(FText::FromString(TEXT("Sea level"))) ];
	for (const double Height : {-100.0, -10.0, -1.0, 1.0, 10.0, 100.0})
		Box->AddSlot().AutoWidth().Padding(0, 0, 3, 0)
			[ SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[ SNew(SBox).WidthOverride(36).HeightOverride(8)[ SNew(SImage).Image(FCoreStyle::Get().GetBrush("GenericWhiteBox")).ColorAndOpacity(SeaColour(Height)) ] ]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[ SNew(STextBlock).Font(Font(7)).ColorAndOpacity(Muted).Text(FText::FromString((Height > 0 ? TEXT("+") : TEXT("−")) + Num(FMath::Abs(Height)) + TEXT(" m"))) ] ];
	return Box;
}
