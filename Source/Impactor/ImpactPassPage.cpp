// A passing star on the panel: its settings, and what becomes of the Earth and of the observer.
#include "ImpactPanel.h"

#include "ImpactChart.h"
#include "ImpactMap.h"
#include "ImpactMode.h"
#include "ImpactScene.h"
#include "ImpactVolcano.h"

#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SGridPanel.h"

using namespace impact;
using namespace ImpactText;
using namespace ImpactUi;

namespace
{
constexpr double DayS = 86400, YearDays = 365.25, JupiterSuns = 1 / 1047.35, BurnsSuns = 0.08; // below that no star can shine
constexpr double UniverseYears = 13.8e9;

FString MassOf(double Suns) { return Suns < BurnsSuns ? Say(TEXT("{0} × Jupiter"), {Exact(ThreeFigures(Suns / JupiterSuns))}) : Say(TEXT("{0} × Sun"), {Exact(ThreeFigures(Suns))}); }
FString YearOf(double Year) { return FString::FromInt(FMath::RoundToInt32(Year)); }
double YearsAt(double Day) { return FMath::FloorToDouble((Day + 1) / YearDays); } // whole ones since 2000
FString AsBright(double Share) { return Share >= 1.5 ? Say(TEXT("{0} times as bright as the Sun"), {Big(TwoFigures(Share))}) : Share >= 0.75 ? Say(TEXT("about as bright as the Sun")) : Share >= 0.01 ? Say(TEXT("{0} as bright as the Sun"), {Percent(FMath::RoundToInt32(100 * Share))})
	: Share > 0 ? Say(TEXT("{0} times fainter than the Sun"), {Big(TwoFigures(1 / Share))}) : Say(TEXT("dark")); }
// What the Earth ran into.
FString HitBy(Orb Which)
{
	return Which == Orb::Moon ? Say(TEXT("The Moon hits the Earth")) : Which == Orb::Sun ? Say(TEXT("The Earth falls into the Sun")) : Which == Orb::Visitor ? Say(TEXT("The Earth runs into the star")) : Say(TEXT("The Earth runs into another planet"));
}
} // namespace

// ---- What becomes of the observer ----------------------------------------------------------------------------

const SImpactPanel::FPassHere* SImpactPanel::PassHere() const
{
	const FImpactPass::FKnown* Known = IsPass() ? Scene->Passing().Known() : nullptr;
	if (!Known)
		return nullptr;
	FPassHere& H = Passed;
	const FVector2D At = Scene->ObserverPlace();
	if (H.Of == Known->Of && H.At == At)
		return &H;
	H = FPassHere();
	H.Of = Known->Of, H.At = At;
	const StarPass& P = *Known->Pass;
	H.Closest = P.passage().closestDays();
	H.Last = P.passage().hit() == Orb::Earth ? P.lastDays() : P.passage().hitDays();
	for (double Days = 0; Days < YearDays; Days += StarPass::kStepDays)
	{
		const double C = P.usual(At.X, At.Y, Days);
		H.UsualHot = FMath::Max(H.UsualHot, C), H.UsualCold = FMath::Min(H.UsualCold, C);
	}
	H.WorldNow = P.usualWorld();
	for (double Days = 0; Days <= H.Last; Days += StarPass::kStepDays)
	{
		const double C = P.celsius(At.X, At.Y, Days);
		const StarPass::Moment Now = P.at(Days);
		if (C > H.Hot.C)
			H.Hot = {C, Days};
		if (C < H.Cold.C)
			H.Cold = {C, Days};
		if (Now.world > H.WorldHot.C)
			H.WorldHot = {Now.world, Days};
		if (Now.world < H.WorldCold.C)
			H.WorldCold = {Now.world, Days};
		if (H.Near.C <= 0 || Now.starAu < H.Near.C)
			H.Near = {Now.starAu, Days};
		H.Brightest = FMath::Max(H.Brightest, Now.star.share);
		H.Tide = FMath::Max(H.Tide, Now.tide);
		H.Frozen = FMath::Max(H.Frozen, Now.frozenSea);
		if (H.Colder < 0 && C < H.UsualCold - 5)
			H.Colder = Days;
		if (H.Hotter < 0 && C > H.UsualHot + 5)
			H.Hotter = Days;
		if (H.Deep < 0 && C < -50 && H.UsualCold > -40)
			H.Deep = Days;
		if (H.Scorched < 0 && C > 50)
			H.Scorched = Days;
		if (H.Dead < 0 && (C < -80 || Now.world < -60))
			H.Dead = Days;
		if (H.Sealed < 0 && Now.frozenSea > 0.99)
			H.Sealed = Days;
		// The most that a month is ever off, in either direction.
		H.Most = FMath::Max(H.Most, FMath::Abs(C - P.usual(At.X, At.Y, Days)));
	}
	return &H;
}

// The orbit is as good as the one it has: now 147 to 152 million km from the Sun.
static bool SameOrbit(Fate With, const OrbitShape& O) { return With == Fate::WithTheSun && O.closed && FMath::Abs(O.halfAxisAu - 1) < 0.01 && O.oval < 0.03; }

static FString FateOf(const FImpactPass::FWay& P)
{
	switch (P.Hit)
	{
	case Orb::Earth: break;
	case Orb::Moon: return Say(TEXT("The Moon falls on the Earth."));
	case Orb::Sun: return Say(TEXT("The Earth falls into the Sun."));
	case Orb::Visitor: return Say(TEXT("The Earth runs into the star."));
	default: return Say(TEXT("The Earth runs into another planet."));
	}
	switch (P.Fate)
	{
	case Fate::Alone: return Say(TEXT("The Earth drifts off into the dark."));
	case Fate::WithTheStar: return Say(TEXT("The Earth goes with the star."));
	default: return SameOrbit(P.Fate, P.Orbit) ? Say(TEXT("The Earth stays on its way around the Sun.")) : Say(TEXT("The Earth stays with the Sun, but on a new orbit."));
	}
}

FString SImpactPanel::PassVerdict() const
{
	const auto Red = [](const FString& Text) { return TEXT("<red>") + Text + TEXT("</>"); };
	const FPassHere* H = PassHere();
	if (!H)
		return Say(TEXT("Working out who lives and who dies here…"));
	const StarPass& P = *Scene->Passing().Known()->Pass;
	const FString What = FateOf(*Scene->Passing().Known());
	if (P.passage().hit() != Orb::Earth)
		return Then(What, Red(Say(TEXT("Nobody survives that."))));
	// At 50 degrees and 35% humidity a wet cloth is no colder than 35 degrees, and nobody can lose heat any more (Sherwood & Huber 2010).
	if (H->Scorched >= 0 && (H->Dead < 0 || H->Scorched < H->Dead))
		return Then(What, Red(Say(TEXT("It gets too hot here for anybody to live."))));
	if (H->Dead >= 0)
		return Then(What, Red(Say(TEXT("Nobody lives through the cold here without a shelter that makes its own heat."))));
	if (H->Most < 1.5)
		return Then(What, Say(TEXT("You would hardly notice it in the weather.")));
	return Then(What, Say(TEXT("It gets as hot as {0} here, and as cold as {1}."), {Celsius(H->Hot.C), Celsius(H->Cold.C)}));
}

void SImpactPanel::TellPass(TFunctionRef<void(FEvent)> Add) const
{
	const FPassHere* H = PassHere();
	if (!H)
		return;
	const StarPass& P = *Scene->Passing().Known()->Pass;
	const auto When = [H](double Days) { return (Days - H->Closest) * DayS; };
	const bool bShines = starOf(P.passage().star()).light > 0;
	Add({When(H->Near.Days), Say(TEXT("close to us")), bShines ? Say(TEXT("The star is closest to us")) : Say(TEXT("It is closest to us")),
		Join(Say(TEXT("{0} away"), {MillionKm(H->Near.C)}), Join(bShines ? Say(TEXT("Seen from here it is {0}"), {AsBright(H->Brightest)}) : FString(), H->Tide >= 1.5 ? Say(TEXT("Its tides are {0} times as strong as those of the Moon"), {Num(TwoFigures(H->Tide))}) : H->Tide > 0.1 ? Say(TEXT("Its tides are {0} as strong as those of the Moon"), {Percent(FMath::RoundToInt32(TwoFigures(100 * H->Tide)))}) : FString()))});
	if (P.passage().hit() != Orb::Earth)
		Add({When(P.passage().hitDays()), Say(TEXT("the end")), HitBy(P.passage().hit()), P.passage().hit() == Orb::Moon ? Say(TEXT("Such an impact melts the surface of the whole Earth")) : FString()});
	else if (P.leftDays() >= 0)
		Add({When(P.leftDays()), Say(TEXT("away")), P.fate() == Fate::WithTheStar ? Say(TEXT("The star takes the Earth along")) : Say(TEXT("The Earth leaves the Sun")), P.fate() == Fate::WithTheStar ? Say(TEXT("From now on it goes around the other star")) : Say(TEXT("From now on nothing holds it"))});
	if (H->Hotter >= 0)
		Add({When(H->Hotter), Say(TEXT("too hot")), Say(TEXT("Hotter than any usual summer")), Say(TEXT("Above {0} here, on average over day and night"), {Celsius(H->UsualHot + 5)})});
	if (H->Colder >= 0)
		Add({When(H->Colder), Say(TEXT("too cold")), Say(TEXT("Colder than any usual winter")), Say(TEXT("Below {0} here, on average over day and night"), {Celsius(H->UsualCold - 5)})});
	if (H->Deep >= 0)
		Add({When(H->Deep), TEXT("−50\u00A0°C"), Say(TEXT("Below {0}"), {Celsius(-50)}), Say(TEXT("As cold as the coldest towns on Earth in winter"))});
	if (H->Sealed >= 0)
		Add({When(H->Sealed), Say(TEXT("frozen sea")), Say(TEXT("The last open sea freezes over")), Say(TEXT("Under the ice it stays liquid for thousands of years"))});
	if (H->Hotter >= 0 && H->Hot.Days > H->Hotter + 60)
		Add({When(H->Hot.Days), Say(TEXT("hottest")), Say(TEXT("The hottest time here")), H->Hot.C > 60 ? Say(TEXT("Above {0} on average over day and night"), {Celsius(60)}) : Say(TEXT("{0} on average over day and night"), {Celsius(H->Hot.C)})});
	if (H->Colder >= 0 && H->Cold.Days > H->Colder + 60 && H->Cold.Days < H->Last - YearDays)
		Add({When(H->Cold.Days), Say(TEXT("coldest")), Say(TEXT("The coldest time here")), Say(TEXT("{0} on average over day and night"), {Celsius(H->Cold.C)})});
	if (P.passage().hit() == Orb::Earth)
		Add({When(H->Last), Say(TEXT("{0} later"), {Seconds((H->Last - H->Closest) * DayS)}), Say(TEXT("{0} later"), {Seconds((H->Last - H->Closest) * DayS)}), Say(TEXT("It is {0} here, and {1} on average all over the world"), {Warmth(P.celsius(H->At.X, H->At.Y, H->Last)), Warmth(P.at(H->Last).world)})});
}

// The first years here, or a lifetime all over the world.
TSharedRef<SWidget> SImpactPanel::WarmthChart()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Put(Box, Words([this] { return WarmthLine == 0 ? Say(TEXT("Temperature here in the first years")) : Say(TEXT("Temperature of the whole world")); }, 15, true));
	Put(Box, Switch({{Say(TEXT("Here")), [this] { WarmthLine = 0; }, [this] { return WarmthLine == 0; }}, {Say(TEXT("Whole world")), [this] { WarmthLine = 1; }, [this] { return WarmthLine == 1; }}}, false), 10);
	Put(Box, SNew(SDayChart).Tag("Warmth here").Scene(Scene).Series([this]() -> SDayChart::FSeries {
		const FPassHere* H = Screen == EScreen::Results ? PassHere() : nullptr;
		if (!H)
			return {};
		const std::shared_ptr<const StarPass> P = Scene->Passing().Known()->Pass;
		const double Zero = H->Closest, Most = (H->Last - Zero) * DayS, Now = H->WorldNow;
		const FVector2D At = H->At;
		const auto Written = [](double V) { return Celsius(V); };
		const auto Told = [](double V) { return V >= 60 ? Say(TEXT("above {0}"), {Celsius(60)}) : Celsius(V); };
		if (WarmthLine == 1)
			return {HashCombine(GetTypeHash(1), H->Of), Most, [P, Zero](double T) { return FMath::Min(60.0, P->at(Zero + T / DayS).world); }, Written, 1, [Now](double) { return Now; }, false, Told};
		return {HashCombine(HashCombine(GetTypeHash(0), H->Of), GetTypeHash(At)), FMath::Min(Most, 5 * kYearS), [P, Zero, At](double T) { return FMath::Min(60.0, P->celsius(At.X, At.Y, Zero + T / DayS)); }, Written, 1,
			[P, Zero, At](double T) { return P->usual(At.X, At.Y, Zero + T / DayS); }, false, Told};
	}), 10);
	Put(Box, Words(Say(TEXT("On average over day and night. The fainter line is what it would have been.")), 14, false, Soft), 8);
	return Box;
}

// ---- What becomes of the Earth -------------------------------------------------------------------------------

TSharedRef<SWidget> SImpactPanel::PassPage()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	const auto Of = [this](TFunction<FString(const FPassHere&, const StarPass&)> Text) { return [this, Text] { const FPassHere* H = PassHere(); return H ? Text(*H, *Scene->Passing().Known()->Pass) : FString(); }; };
	const auto Story = [this] {
		const char* Id = IsPass() ? Scene->Passing().Imagined() : nullptr;
		for (const ImaginedPass& One : imaginedPasses())
			if (Id && !FCStringAnsi::Strcmp(One.id, Id))
				return Say(One.about);
		return FString();
	};
	Put(Box, When([Story] { return !Story().IsEmpty(); }, SNew(SBox).Padding(FMargin(0, 0, 0, 12))[ Words(Story) ]));
	Put(Box, Fact(Say(TEXT("Killed")), Of([](const FPassHere& H, const StarPass& P) {
		return P.passage().hit() != Orb::Earth || H.WorldHot.C > 50 ? Say(TEXT("everybody")) : H.WorldCold.C < -60 ? Say(TEXT("everybody without a shelter that makes its own heat"))
			: H.WorldCold.C < H.WorldNow - 3 || H.WorldHot.C > H.WorldNow + 3 ? Say(TEXT("not known. Harvests would fail, and hunger would follow")) : Say(TEXT("hardly anybody"));
	})));
	Put(Box, Fact(Say(TEXT("The Earth")), Of([](const FPassHere& H, const StarPass& P) {
		if (P.passage().hit() != Orb::Earth)
			return Say(TEXT("lost after {0}"), {Seconds(FMath::Max(0.0, P.passage().hitDays() - H.Closest) * DayS)});
		return P.fate() == Fate::Alone ? Say(TEXT("leaves the Sun and drifts alone")) : P.fate() == Fate::WithTheStar ? Say(TEXT("goes with the star")) : SameOrbit(P.fate(), P.orbit()) ? Say(TEXT("stays on its orbit")) : Say(TEXT("stays with the Sun"));
	})));
	Put(Box, Fact(Say(TEXT("New orbit")), Of([](const FPassHere&, const StarPass& P) {
		return P.passage().hit() != Orb::Earth || !P.orbit().closed || SameOrbit(P.fate(), P.orbit()) ? FString()
			: P.fate() == Fate::WithTheStar ? Say(TEXT("between {0} and {1} from the star"), {MillionKm(P.orbit().closestAu), MillionKm(P.orbit().farthestAu)}) : Say(TEXT("between {0} and {1} from the Sun"), {MillionKm(P.orbit().closestAu), MillionKm(P.orbit().farthestAu)});
	})));
	Put(Box, Fact(Say(TEXT("Length of a year")), Of([](const FPassHere&, const StarPass& P) { return P.passage().hit() != Orb::Earth || !P.orbit().closed || SameOrbit(P.fate(), P.orbit()) ? FString() : Seconds(P.orbit().years * YearDays * DayS); })));
	Put(Box, Fact(Say(TEXT("The Moon")), Of([](const FPassHere&, const StarPass& P) { return P.passage().hit() == Orb::Moon ? Say(TEXT("hits the Earth")) : P.passage().hit() != Orb::Earth ? FString() : P.keepsMoon() ? Say(TEXT("stays with the Earth")) : Say(TEXT("is lost")); })));
	Put(Box, Fact(Say(TEXT("World temperature")), Of([](const FPassHere& H, const StarPass&) {
		const bool bHot = H.WorldHot.C > H.WorldNow + 1, bCold = H.WorldCold.C < H.WorldNow - 1;
		if (H.WorldHot.C > 60) // which is where the model ends
			return bCold && H.WorldCold.Days > H.WorldHot.Days ? Say(TEXT("{0} on average now, then hotter than {1}, and {2} later on"), {Celsius(H.WorldNow), Celsius(60), Celsius(H.WorldCold.C)}) : Say(TEXT("{0} on average now, then hotter than {1}"), {Celsius(H.WorldNow), Celsius(60)});
		return bHot && bCold ? Say(TEXT("{0} on average now, then up to {1} and down to {2}"), {Celsius(H.WorldNow), Celsius(H.WorldHot.C), Celsius(H.WorldCold.C)})
			: bHot ? Say(TEXT("{0} on average now, then up to {1}"), {Celsius(H.WorldNow), Celsius(H.WorldHot.C)}) : bCold ? Say(TEXT("{0} on average now, then down to {1}"), {Celsius(H.WorldNow), Celsius(H.WorldCold.C)}) : Say(TEXT("as warm as now"));
	})));
	Put(Box, Fact(Say(TEXT("Sea")), Of([](const FPassHere& H, const StarPass&) { return H.Sealed >= 0 ? Say(TEXT("frozen over after {0}"), {Seconds(FMath::Max(0.0, H.Sealed - H.Closest) * DayS)}) : H.Frozen > 0.2 ? Say(TEXT("up to {0} of it frozen"), {Percent(FMath::RoundToInt32(100 * H.Frozen))}) : FString(); })));
	Put(Box, Fact(Say(TEXT("Tides")), Of([](const FPassHere& H, const StarPass&) { return H.Tide < 0.1 ? Say(TEXT("as usual")) : H.Tide < 1.5 ? Say(TEXT("{0} as strong as those of the Moon"), {Percent(FMath::RoundToInt32(TwoFigures(100 * H.Tide)))}) : Say(TEXT("{0} times as strong as those of the Moon"), {Num(TwoFigures(H.Tide))}); })));
	Put(Box, Fact(Say(TEXT("How often")), Of([](const FPassHere&, const StarPass& P) {
		const double Every = StarPass::yearsBetween(P.passage().star());
		return Every <= 0 || starOf(P.passage().star()).light <= 0 ? Say(TEXT("nobody knows")) : Every > 1.5 * UniverseYears ? Say(TEXT("one this close in {0} times the age of the universe"), {Big(TwoFigures(Every / UniverseYears))}) : Say(TEXT("one this close about every {0}"), {Years(Every)});
	})));

	// What luck has to do with it.
	const auto Odds = [this](TFunction<FString(const PassageOdds&)> Text) { return [this, Text] { const PassageOdds* O = IsPass() ? Scene->Passing().Odds() : nullptr; return O ? Text(*O) : FString(); }; };
	const auto Share = [](double V) { return V > 0 && V < 0.01 ? Say(TEXT("less than 1%")) : Percent(FMath::RoundToInt32(100 * V)); };
	Put(Box, When([this] { return IsPass() && Scene->Passing().Odds(); }, SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Words(Say(TEXT("If it came from another side")), 17, true) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 3, 0, 10)[ Words(Say(TEXT("How the same passage would end for us from any side and on any day of the year.")), 14, false, Soft) ]
		+ SVerticalBox::Slot().AutoHeight()[ Fact(Say(TEXT("Thrown out")), Odds([Share](const PassageOdds& O) { return Share(O.away); })) ]
		+ SVerticalBox::Slot().AutoHeight()[ Fact(Say(TEXT("Taken along")), Odds([Share](const PassageOdds& O) { return Share(O.taken); })) ]
		+ SVerticalBox::Slot().AutoHeight()[ Fact(Say(TEXT("Collision")), Odds([Share](const PassageOdds& O) { return Share(O.burnt); })) ]
		+ SVerticalBox::Slot().AutoHeight()[ Fact(Say(TEXT("Still with the Sun")), Odds([Share](const PassageOdds& O) { return Share(FMath::Max(0.0, 1 - O.away - O.taken - O.burnt)); })) ]), 16);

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
		const FPassHere* H = Page != EPage::Place ? PassHere() : nullptr;
		const FImpactPlaces* Places = FImpactPlaces::Get();
		if (H && Places && Kept->Of != H->Of)
		{
			Kept->Of = H->Of;
			Kept->All.Reset();
			const StarPass& P = *Scene->Passing().Known()->Pass;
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
			for (int32 i = 0; i < FMath::Min(MostCities, Places->All().Num()); ++i) // the largest come first
			{
				const FImpactPlaces::FPlace& Of = Places->All()[i];
				Kept->All.Add({Of.Name, Mean(Of, 0, true), Mean(Of, H->Closest, false), Mean(Of, H->Closest + 9 * YearDays, false)});
			}
		}
		return Kept->All;
	};
	const TSharedRef<SGridPanel> Table = SNew(SGridPanel).FillColumn(0, 1.4f).FillColumn(1, 0.8f).FillColumn(2, 1).FillColumn(3, 1);
	for (int32 Line = 0; Line <= MostCities; ++Line)
		for (int32 Column = 0; Column < 4; ++Column)
			Table->AddSlot(Column, Line).Padding(0, 0, 4, Line == 0 ? 6 : 0)[ Words([Cities, Line, Column] {
				if (Line == 0)
					return Column == 0 ? Say(TEXT("City")) : Column == 1 ? Say(TEXT("Usual")) : Column == 2 ? Say(TEXT("Year 1")) : Say(TEXT("Year 10"));
				const TArray<FCity>& All = Cities();
				if (!All.IsValidIndex(Line - 1))
					return FString();
				const FCity& C = All[Line - 1];
				const double V = Column == 1 ? C.Now : Column == 2 ? C.First : C.Tenth;
				return Column == 0 ? C.Name : !FMath::IsFinite(V) ? FString(TEXT("–")) : V > 60 ? TEXT(">\u00A0") + Celsius(60) : Celsius(V);
			}, 14, false, Line == 0 || Column == 0 ? Soft : Ink) ];
	Put(Box, When([Cities] { return !Cities().IsEmpty(); }, SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Words(Say(TEXT("Temperature in large cities")), 17, true) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 3, 0, 0)[ Words(Say(TEXT("On average over a whole year, counted from when the star is closest to the Sun.")), 14, false, Soft) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[ Table ]), 16);
	Put(Box, Words(Say(TEXT("The paths of the star and the planets are exact, by Newton's law. The temperatures are a sketch. They leave out clouds that thicken or vanish, and the steam of a boiling sea.")), 14, false, Soft), 14);
	return Box;
}

FString SImpactPanel::PassHeadline() const
{
	const PassingStar& S = Scene->Passing().Star();
	if (const char* Id = Scene->Passing().Imagined())
		for (const ImaginedPass& One : imaginedPasses())
			if (!FCStringAnsi::Strcmp(One.id, Id))
				return Say(One.name);
	const FString Away = MillionKm(S.closestAu);
	return S.massSuns < BurnsSuns ? Say(TEXT("A dark planet passes {0} from the Sun"), {Away}) : S.shines ? Say(TEXT("A star passes {0} from the Sun"), {Away}) : Say(TEXT("A dead star passes {0} from the Sun"), {Away});
}

FString SImpactPanel::PassExpectation() const
{
	const FImpactPass::FWay* Way = Scene->Passing().Way();
	if (!Way)
		return FString();
	const PassageOdds* Odds = Scene->Passing().Odds();
	const double Leaves = Odds ? Odds->away + Odds->taken + Odds->burnt : -1;
	return Then(FateOf(*Way), Leaves < 0 ? FString() : Leaves < 0.005 ? Say(TEXT("One like this never takes us from the Sun, whichever side it comes from.")) : Say(TEXT("If it came from another side or on another day, the Earth would be lost in {0} of all cases."), {Percent(FMath::Max(1, FMath::RoundToInt32(100 * Leaves)))}));
}

// ---- The settings --------------------------------------------------------------------------------------------

void SImpactPanel::ChangePass(TFunctionRef<void(PassingStar&)> Change)
{
	if (!Scene.IsValid())
		return;
	Mistake.Empty();
	PassingStar Next = Scene->Passing().Star();
	Change(Next);
	Scene->SetPass(Next, false);
}

TSharedRef<SWidget> SImpactPanel::PassSettings()
{
	const auto Now = [this]() -> const PassingStar& { return Scene->Passing().Star(); };
	const auto One = [this, Now](FControl Settings, TFunction<double(const PassingStar&)> Read, TFunction<void(PassingStar&, double)> Write) {
		Settings.Read = [this, Now, Read] { return Scene.IsValid() ? Read(Now()) : 1.0; };
		Settings.Write = [this, Write](double V) { ChangePass([&Write, V](PassingStar& S) { Write(S, V); }); };
		Settings.Problem = [Now, Write](double V) {
			PassingStar Next = Now();
			Write(Next, V);
			return FImpactPass::Problem(Next);
		};
		return Control(MoveTemp(Settings));
	};
	const auto Units = [](std::initializer_list<TPair<const TCHAR*, double>> Forms) {
		TArray<TPair<FString, double>> Out;
		for (const TPair<const TCHAR*, double>& Form : Forms)
			for (const FString& Name : UnitsIn(Form.Key))
				Out.Add({Name, Form.Value});
		return Out;
	};
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Put(Box, One({.Label = Say(TEXT("How heavy")), .Tag = "Star mass", .Low = 0.001, .High = 20, .Units = Units({{TEXT("{0} × Sun"), 1}, {TEXT("{0} × Jupiter"), JupiterSuns}}), .Format = MassOf,
		.Marks = {{Say(TEXT("Jupiter")), 0.001}, {Say(TEXT("red star")), 0.2}, {Say(TEXT("Sun")), 1}}}, [](const PassingStar& S) { return S.massSuns; }, [](PassingStar& S, double V) { S.massSuns = V; }), 18);
	Put(Box, Words([this, Now] {
		if (!Scene.IsValid())
			return FString();
		const PassingStar& S = Now();
		if (S.massSuns < 0.013)
			return Say(TEXT("A planet that lost its own star. It gives no light, so it could come unseen."));
		if (S.massSuns < BurnsSuns)
			return Say(TEXT("Too heavy for a planet and too light to shine like a star."));
		if (!S.shines)
			return S.massSuns < 3 ? Say(TEXT("What is left of a star that has burnt out. It is tiny and dark.")) : Say(TEXT("A black hole. Nobody would see it coming."));
		const double Light = starOf(S).light;
		return Light >= 0.75 && Light < 1.5 ? Say(TEXT("A star like the Sun.")) : Light < 0.75 ? Say(TEXT("A small star, {0}."), {AsBright(Light)}) : Say(TEXT("A large star, {0}."), {AsBright(Light)});
	}, 14, false, Soft), 2);
	Put(Box, When([this, Now] { return Scene.IsValid() && Now().massSuns >= BurnsSuns; }, ImpactUi::Tick([] { return Say(TEXT("It is dead and dark")); }, [this] { ChangePass([](PassingStar& S) { S.shines = !S.shines; }); }, [this, Now] { return Scene.IsValid() && !Now().shines; }, "Dark star")), 6);
	constexpr double Au = impact::kAuM / 1e9; // in millions of kilometres
	TArray<TPair<FString, double>> Lengths = Units({{TEXT("{0} million km"), 1 / Au}, {TEXT("{0} billion km"), 1000 / Au}});
	Lengths.Add({TEXT("km"), 1e-6 / Au});
	for (const TPair<const TCHAR*, double>& Step : Myriads())
		Lengths.Add({FString(Step.Key) + TEXT("km"), 1e-6 / Au * Step.Value});
	Put(Box, One({.Label = Say(TEXT("How close to the Sun")), .Tag = "Star closest", .Low = 0.05, .High = 100, .Units = MoveTemp(Lengths), .Format = MillionKm,
		.Marks = {{Say(TEXT("Mercury")), 0.387}, {Say(TEXT("Earth")), 1}, {Say(TEXT("Jupiter")), 5.2}, {Say(TEXT("Neptune")), 30.1}}}, [](const PassingStar& S) { return S.closestAu; }, [](PassingStar& S, double V) { S.closestAu = V; }), 14);
	Put(Box, One({.Label = Say(TEXT("Speed")), .Tag = "Star speed", .Low = 5, .High = 200, .Units = {{TEXT("km/s"), 1}}, .Format = [](double V) { return Exact(V) + TEXT("\u00A0km/s"); }, .Marks = {{Say(TEXT("typical")), 40}}},
		[](const PassingStar& S) { return S.speedKmS; }, [](PassingStar& S, double V) { S.speedKmS = V; }), 14);
	Put(Box, Words(Say(TEXT("Measured far from the Sun. The slower it is, the longer it pulls at us.")), 14, false, Soft), 2);
	Put(Box, Words(Say(TEXT("Much depends on luck: on which side it passes, and where the Earth is just then.")), 14), 16);
	Put(Box, SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth()[ Small(Say(TEXT("Try another side and day")), [this] {
		ChangePass([](PassingStar& S) {
			S.fromLongitudeDeg = FMath::RoundToDouble(FMath::FRandRange(0.0, 359.0)), S.fromLatitudeDeg = FMath::RoundToDouble(FMath::RadiansToDegrees(FMath::Asin(FMath::FRandRange(-1.0, 1.0))));
			S.turnDeg = FMath::RoundToDouble(FMath::FRandRange(0.0, 359.0));
			S.day = FMath::RoundToDouble(YearsAt(S.day) * YearDays + FMath::FRandRange(1.0, 364.0));
		});
	}, "Another side") ], 6);
	Put(Box, PlaceSettings(), 18);

	const TSharedRef<SVerticalBox> More = SNew(SVerticalBox);
	Put(More, One({.Label = Say(TEXT("Year")), .Tag = "Star year", .Low = 2026, .High = 2100, .Step = 1, .Units = {{TEXT(""), 1}}, .Format = YearOf},
		[](const PassingStar& S) { return 2000 + YearsAt(S.day); }, [](PassingStar& S, double V) { S.day = (FMath::RoundToDouble(V) - 2000) * YearDays + S.day - YearsAt(S.day) * YearDays; }), 14);
	Put(More, Words(Say(TEXT("Time of the year")), 15, true), 12);
	Put(More, Seasons([this, Now] { return Scene.IsValid() ? FMath::RoundToInt32(Now().day - YearsAt(Now().day) * YearDays) + 1 : 80; }, [this](int Day) { ChangePass([Day](PassingStar& S) { S.day = YearsAt(S.day) * YearDays + Day - 1; }); }), 8);
	const auto Angle = [](double V) { return Exact(V, 1) + TEXT("°"); };
	const TArray<TPair<FString, double>> Deg = {{TEXT(""), 1}};
	Put(More, One({.Label = Say(TEXT("Side it comes from")), .Tag = "Star from", .Low = 0, .High = 360, .Step = 1, .Units = Deg, .Format = Angle}, [](const PassingStar& S) { return S.fromLongitudeDeg; }, [](PassingStar& S, double V) { S.fromLongitudeDeg = V; }), 14);
	Put(More, One({.Label = Say(TEXT("Angle above the planets' orbits")), .Tag = "Star height", .Low = -90, .High = 90, .Step = 1, .Units = Deg, .Format = [](double V) { return (V < 0 ? TEXT("−") : TEXT("")) + Exact(FMath::Abs(V), 1) + TEXT("°"); }}, [](const PassingStar& S) { return S.fromLatitudeDeg; }, [](PassingStar& S, double V) { S.fromLatitudeDeg = V; }), 14);
	Put(More, One({.Label = Say(TEXT("Side of the Sun it passes")), .Tag = "Star turn", .Low = 0, .High = 360, .Step = 1, .Units = Deg, .Format = Angle}, [](const PassingStar& S) { return S.turnDeg; }, [](PassingStar& S, double V) { S.turnDeg = V; }), 14);
	Put(Box, Expander(Say(TEXT("More settings")), Say(TEXT("Fewer settings")), "More star pass", More), 14);
	Put(Box, SNew(SBox), 20);
	return Box;
}
