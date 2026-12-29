// What the years are like after the light that reaches the Earth has changed, whether a star passes or the Sun is no longer what it was.
#include "ImpactPanel.h"

#include "ImpactChart.h"
#include "ImpactMap.h"
#include "ImpactScene.h"

#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SGridPanel.h"

using namespace impact;
using namespace ImpactText;
using namespace ImpactUi;

namespace
{
constexpr double DayS = 86400, YearDays = 365.25;
} // namespace

const SImpactPanel::FWarmHere* SImpactPanel::WarmHere() const
{
	const std::shared_ptr<const WarmYears> Years = Scene.IsValid() ? Scene->Warm() : nullptr;
	if (!Years)
		return nullptr;
	FWarmHere& H = Warmed;
	const uint32 Of = 2 * Scene->WarmVersion() + IsPass();
	const FVector2D At = Scene->ObserverPlace();
	if (H.Of == Of && H.At == At)
		return &H;
	H = FWarmHere();
	H.Of = Of, H.At = At;
	const StarPass* P = IsPass() ? Scene->Passing().Known()->Pass.get() : nullptr;
	H.Zero = P ? P->passage().closestDays() : 0;
	// The same limits as on the map and the chart.
	const Dangers Limits = dangers(Layer::Celsius);
	const double TooHot = Limits[0].most, TooCold = Limits[1].most;
	H.Last = FMath::Min(Years->lastDays(), Years->goneDays());
	for (double Days = 0; Days < YearDays; Days += WarmYears::kStepDays)
	{
		const double C = Years->usual(At.X, At.Y, Days);
		H.UsualHot = FMath::Max(H.UsualHot, C), H.UsualCold = FMath::Min(H.UsualCold, C);
	}
	H.WorldNow = Years->usualWorld(), H.WorldUsualHot = Years->usualWarmest(), H.WorldUsualCold = Years->usualColdest();
	for (double Days = 0; Days <= H.Last; Days += WarmYears::kStepDays)
	{
		const double C = Years->celsius(At.X, At.Y, Days), World = Years->world(Days), Frozen = Years->frozenSea(Days);
		if (C > H.Hot.C)
			H.Hot = {C, Days};
		if (C < H.Cold.C)
			H.Cold = {C, Days};
		if (World > H.WorldHot.C)
			H.WorldHot = {World, Days};
		if (World < H.WorldCold.C)
			H.WorldCold = {World, Days};
		if (P)
		{
			const StarPass::Moment Now = P->at(Days);
			if (H.Near.C <= 0 || Now.starAu < H.Near.C)
				H.Near = {Now.starAu, Days};
			H.Brightest = FMath::Max(H.Brightest, Now.star.share);
			H.Tide = FMath::Max(H.Tide, Now.tide);
		}
		H.Frozen = FMath::Max(H.Frozen, Frozen);
		if (H.Colder < 0 && C < H.UsualCold - 5)
			H.Colder = Days;
		if (H.Hotter < 0 && C > H.UsualHot + 5)
			H.Hotter = Days;
		if (H.Deep < 0 && C < TooCold && H.UsualCold > TooCold + 6)
			H.Deep = Days;
		if (H.Scorched < 0 && C > TooHot)
			H.Scorched = Days;
		if (H.Dead < 0 && (C < (H.UsualCold > TooCold ? TooCold : -80) || World < -60)) // on the ice of Antarctica it is that cold today
			H.Dead = Days;
		if (H.DryIce < 0 && C < kDryIceC)
			H.DryIce = Days;
		if (H.Sealed < 0 && Frozen > 0.99)
			H.Sealed = Days;
		// The most that it is ever off, in either direction.
		H.Most = FMath::Max(H.Most, FMath::Abs(C - Years->usual(At.X, At.Y, Days)));
	}
	return &H;
}

FString SImpactPanel::WarmthVerdict(const FWarmHere& H) const
{
	const auto Red = [](const FString& Text) { return TEXT("<red>") + Text + TEXT("</>"); };
	if (H.Scorched >= 0 && (H.Dead < 0 || H.Scorched < H.Dead))
		return Red(Say(TEXT("It gets too hot here for anybody to live.")));
	if (H.Dead >= 0)
		return Red(Say(TEXT("Nobody lives through the cold here without a shelter that makes its own heat.")));
	if (H.Most < 1.5)
		return Say(TEXT("You would hardly notice it in the weather."));
	return Say(TEXT("It gets as hot as {0} here, and as cold as {1}."), {Celsius(H.Hot.C), Celsius(H.Cold.C)});
}

FString SImpactPanel::WarmthKilled(const FWarmHere& H) const
{
	return H.WorldHot.C > 50 ? Say(TEXT("everybody")) : H.WorldCold.C < -60 ? Say(TEXT("everybody without a shelter that makes its own heat"))
		: H.WorldCold.C < H.WorldNow - 3 || H.WorldHot.C > H.WorldNow + 3 ? Say(TEXT("not known. Harvests would fail, and hunger would follow")) : Say(TEXT("hardly anybody"));
}

void SImpactPanel::TellWarmth(TFunctionRef<void(FEvent)> Add, const FWarmHere& H) const
{
	const std::shared_ptr<const WarmYears> Years = Scene->Warm();
	const auto When = [&H](double Days) { return (Days - H.Zero) * DayS; };
	if (H.Hotter >= 0)
		Add({When(H.Hotter), Say(TEXT("too hot")), Say(TEXT("Hotter than any usual summer")), Say(TEXT("Above {0} here, on average over day and night"), {Celsius(H.UsualHot + 5)})});
	if (H.Colder >= 0)
		Add({When(H.Colder), Say(TEXT("too cold")), Say(TEXT("Colder than any usual winter")), Say(TEXT("Below {0} here, on average over day and night"), {Celsius(H.UsualCold - 5)})});
	if (H.Deep >= 0)
		Add({When(H.Deep), Celsius(dangers(Layer::Celsius)[1].most), Say(TEXT("Below {0}"), {Celsius(dangers(Layer::Celsius)[1].most)}), Say(TEXT("As cold as the coldest towns on Earth in winter"))});
	if (H.Sealed >= 0)
		Add({When(H.Sealed), Say(TEXT("frozen sea")), Say(TEXT("The last open sea freezes over")), Say(TEXT("Under the ice it stays liquid for thousands of years"))});
	if (H.Hotter >= 0 && H.Hot.Days > H.Hotter + 60)
		Add({When(H.Hot.Days), Say(TEXT("hottest")), Say(TEXT("The hottest time here")), H.Hot.C > 60 ? Say(TEXT("Above {0} on average over day and night"), {Celsius(60)}) : Say(TEXT("{0} on average over day and night"), {Celsius(H.Hot.C)})});
	if (H.Colder >= 0 && H.Cold.Days > H.Colder + 60 && H.Cold.Days < H.Last - YearDays)
		Add({When(H.Cold.Days), Say(TEXT("coldest")), Say(TEXT("The coldest time here")), Say(TEXT("{0} on average over day and night"), {Celsius(H.Cold.C)})});
	if (H.DryIce >= 0)
		Add({When(H.DryIce), Say(TEXT("dry ice")), Say(TEXT("The air begins to snow out")), Say(TEXT("Below {0} the carbon dioxide in it turns to snow"), {Celsius(kDryIceC)})});
	if (Years->goneDays() > H.Last)
		Add({When(H.Last), Say(TEXT("{0} later"), {Seconds((H.Last - H.Zero) * DayS)}), Say(TEXT("{0} later"), {Seconds((H.Last - H.Zero) * DayS)}), Say(TEXT("It is {0} here, and {1} on average all over the world"), {Warmth(Years->celsius(H.At.X, H.At.Y, H.Last)), Warmth(Years->world(H.Last))})});
}

// The first years here, or a lifetime all over the world.
TSharedRef<SWidget> SImpactPanel::WarmthChart()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Put(Box, Words([this] { return WarmthLine == 0 ? Say(TEXT("Temperature here in the first years")) : Say(TEXT("Temperature of the whole world")); }, 15, true));
	Put(Box, Switch({{Say(TEXT("Here")), [this] { WarmthLine = 0; }, [this] { return WarmthLine == 0; }}, {Say(TEXT("Whole world")), [this] { WarmthLine = 1; }, [this] { return WarmthLine == 1; }}}, false), 10);
	Put(Box, SNew(SDayChart).Tag("Warmth here").Scene(Scene).Series([this]() -> SDayChart::FSeries {
		const FWarmHere* H = Screen == EScreen::Results ? WarmHere() : nullptr;
		if (!H)
			return {};
		const std::shared_ptr<const WarmYears> P = Scene->Warm();
		const double Zero = H->Zero, Most = (H->Last - Zero) * DayS, Now = H->WorldNow;
		const FVector2D At = H->At;
		const auto Written = [](double V) { return Celsius(V); };
		const auto Told = [](double V) { return V >= 60 ? Say(TEXT("above {0}"), {Celsius(60)}) : Celsius(V); };
		if (WarmthLine == 1)
			return {HashCombine(GetTypeHash(1), H->Of), Most, [P, Zero](double T) { return FMath::Min(60.0, P->world(Zero + T / DayS)); }, Written, 1, [Now](double) { return Now; }, false, Told, SDayChart::FSeries::MarksOf(Scene->DangersOf(Layer::Celsius))};
		const TArray<SDayChart::FSeries::FMark> Kills = SDayChart::FSeries::MarksOf(Scene->DangersOf(Layer::Celsius));
		return {HashCombine(HashCombine(GetTypeHash(0), H->Of), GetTypeHash(At)), FMath::Min(Most, 5 * kYearS), [P, Zero, At](double T) { return FMath::Min(60.0, P->celsius(At.X, At.Y, Zero + T / DayS)); }, Written, 1,
			[P, Zero, At](double T) { return P->usual(At.X, At.Y, Zero + T / DayS); }, false, Told, Kills};
	}), 10);
	Put(Box, Words(Say(TEXT("On average over day and night. The fainter line is what it would have been.")), 14, false, Soft), 8);
	return Box;
}

// ---- What becomes of the Earth -------------------------------------------------------------------------------

FString SImpactPanel::WorldWarmth() const
{
	const FWarmHere* Now = WarmHere();
	if (!Now)
		return FString();
	const FWarmHere& H = *Now;
	const bool bHot = H.WorldHot.C > H.WorldUsualHot + 1, bCold = H.WorldCold.C < H.WorldUsualCold - 1;
	if (H.WorldHot.C > 60) // which is where the model ends
		return bCold && H.WorldCold.Days > H.WorldHot.Days ? Say(TEXT("{0} on average now, then hotter than {1}, and {2} later on"), {Celsius(H.WorldNow), Celsius(60), Celsius(H.WorldCold.C)}) : Say(TEXT("{0} on average now, then hotter than {1}"), {Celsius(H.WorldNow), Celsius(60)});
	return bHot && bCold ? Say(TEXT("{0} on average now, then up to {1} and down to {2}"), {Celsius(H.WorldNow), Celsius(H.WorldHot.C), Celsius(H.WorldCold.C)})
		: bHot ? Say(TEXT("{0} on average now, then up to {1}"), {Celsius(H.WorldNow), Celsius(H.WorldHot.C)}) : bCold ? Say(TEXT("{0} on average now, then down to {1}"), {Celsius(H.WorldNow), Celsius(H.WorldCold.C)}) : Say(TEXT("as warm as now"));
}

FString SImpactPanel::SeaOfIce() const
{
	const FWarmHere* Now = WarmHere();
	if (!Now)
		return FString();
	const FWarmHere& H = *Now;
	return H.Sealed >= 0 ? Say(TEXT("frozen over after {0}"), {Seconds(FMath::Max(0.0, H.Sealed - H.Zero) * DayS)}) : H.Frozen > 0.2 ? Say(TEXT("up to {0} of it frozen"), {Percent(FMath::RoundToInt32(100 * H.Frozen))}) : FString();
}

TSharedRef<SWidget> SImpactPanel::CityWarmth()
{
	// Large cities, by the average of a whole year.
	struct FCity
	{
		FString Name;
		double Now, First, Tenth;
	};
	struct FCities
	{
		uint32 Of = 0;
		TArray<FCity> All;
	};
	constexpr int32 MostCities = 14;
	const auto Cities = [this, Kept = MakeShared<FCities>()]() -> const TArray<FCity>& {
		const FWarmHere* H = Page != EPage::Place ? WarmHere() : nullptr;
		const FImpactPlaces* Places = FImpactPlaces::Get();
		if (H && Places && Kept->Of != H->Of)
		{
			Kept->Of = H->Of;
			Kept->All.Reset();
			const WarmYears& P = *Scene->Warm();
			const auto Mean = [&](const FImpactPlaces::FPlace& Of, double From, bool bUsual) {
				constexpr int32 Parts = 24;
				if (From + YearDays > H->Last && !bUsual)
					return std::numeric_limits<double>::quiet_NaN();
				double Sum = 0;
				for (int32 Part = 0; Part < Parts; ++Part)
				{
					const double Days = From + (Part + 0.5) * YearDays / Parts;
					Sum += bUsual ? P.usual(Of.LatitudeDeg, Of.LongitudeDeg, Days) : P.celsius(Of.LatitudeDeg, Of.LongitudeDeg, Days);
				}
				return Sum / Parts;
			};
			for (const FImpactPlaces::FPlace* One : Places->Largest(MostCities))
			{
				const FImpactPlaces::FPlace& Of = *One;
				Kept->All.Add({Places->Shown(Of), Mean(Of, 0, true), Mean(Of, H->Zero, false), Mean(Of, H->Zero + 9 * YearDays, false)});
			}
		}
		return Kept->All;
	};
	const TSharedRef<SGridPanel> Table = SNew(SGridPanel).FillColumn(0, 1.4f).FillColumn(1, 0.8f).FillColumn(2, 1).FillColumn(3, 1);
	for (int32 Line = 0; Line <= MostCities; ++Line)
		for (int32 Column = 0; Column < 4; ++Column)
		{
			const auto Mean = [Cities, Line, Column] { const FCity& C = Cities()[Line - 1]; return Column == 1 ? C.Now : Column == 2 ? C.First : C.Tenth; };
			const TSharedRef<STextBlock> Here = Words([Cities, Line, Column, Mean] {
				if (Line == 0)
					return Column == 0 ? Say(TEXT("City")) : Column == 1 ? Say(TEXT("Usual")) : Column == 2 ? Say(TEXT("Year 1")) : Say(TEXT("Year 10"));
				const TArray<FCity>& All = Cities();
				if (!All.IsValidIndex(Line - 1))
					return FString();
				const FCity& C = All[Line - 1];
				const double V = Mean();
				return Column == 0 ? C.Name : !FMath::IsFinite(V) ? FString(TEXT("–")) : V > 60 ? TEXT(">\u00A0") + Celsius(60) : Celsius(V);
			}, 14, false, Line == 0 || Column == 0 ? Soft : Ink);
			Table->AddSlot(Column, Line).Padding(0, 0, 4, Line == 0 ? 6 : 0)[ Line && Column ? RedIf([this, Cities, Line, Mean] { return Cities().IsValidIndex(Line - 1) && FMath::IsFinite(Mean()) && IsDeadly(Layer::Celsius, Mean()); }, Here) : Here ];
		}
	return When([Cities] { return !Cities().IsEmpty(); }, SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Words(Say(TEXT("Temperature in large cities")), 17, true) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 3, 0, 0)[ Words([this] { return IsPass() ? Say(TEXT("On average over a whole year, counted from when the star is closest to the Sun.")) : Say(TEXT("On average over a whole year, counted from when it begins.")); }, 14, false, Soft) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[ Table ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[ RedMeans() ]);
}
