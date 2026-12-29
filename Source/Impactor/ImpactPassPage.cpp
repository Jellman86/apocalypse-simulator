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
	const FWarmHere* H = WarmHere();
	if (!H)
		return Say(TEXT("Working out who lives and who dies here…"));
	const StarPass& P = *Scene->Passing().Known()->Pass;
	const FString What = FateOf(*Scene->Passing().Known());
	if (P.passage().hit() != Orb::Earth)
		return Then(What, TEXT("<red>") + Say(TEXT("Nobody survives that.")) + TEXT("</>"));
	return Then(What, WarmthVerdict(*H));
}

void SImpactPanel::TellPass(TFunctionRef<void(FEvent)> Add) const
{
	const FWarmHere* H = WarmHere();
	if (!H)
		return;
	const StarPass& P = *Scene->Passing().Known()->Pass;
	const auto When = [H](double Days) { return (Days - H->Zero) * DayS; };
	const bool bShines = starOf(P.passage().star()).light > 0;
	Add({When(H->Near.Days), Say(TEXT("close to us")), bShines ? Say(TEXT("The star is closest to us")) : Say(TEXT("It is closest to us")),
		Join(Say(TEXT("{0} away"), {MillionKm(H->Near.C)}), Join(bShines ? Say(TEXT("Seen from here it is {0}"), {AsBright(H->Brightest)}) : FString(), H->Tide >= 1.5 ? Say(TEXT("Its tides are {0} times as strong as those of the Moon"), {Num(TwoFigures(H->Tide))}) : H->Tide > 0.1 ? Say(TEXT("Its tides are {0} as strong as those of the Moon"), {Percent(FMath::RoundToInt32(TwoFigures(100 * H->Tide)))}) : FString()))});
	if (P.passage().hit() != Orb::Earth)
		Add({When(P.passage().hitDays()), Say(TEXT("the end")), HitBy(P.passage().hit()), P.passage().hit() == Orb::Moon ? Say(TEXT("Such an impact melts the surface of the whole Earth")) : FString()});
	else if (P.leftDays() >= 0)
		Add({When(P.leftDays()), Say(TEXT("away")), P.fate() == Fate::WithTheStar ? Say(TEXT("The star takes the Earth along")) : Say(TEXT("The Earth leaves the Sun")), P.fate() == Fate::WithTheStar ? Say(TEXT("From now on it goes around the other star")) : Say(TEXT("Nothing holds Earth now"))});
	TellWarmth(Add, *H);
}

// ---- What becomes of the Earth -------------------------------------------------------------------------------

FString SImpactPanel::PassOften() const
{
	const StarPass* P = IsPass() && Scene->Passing().Known() ? Scene->Passing().Known()->Pass.get() : nullptr;
	if (!P)
		return FString();
	const double Every = StarPass::yearsBetween(P->passage().star());
	return Every <= 0 || starOf(P->passage().star()).light <= 0 ? Say(TEXT("nobody knows")) : Every > 1.5 * UniverseYears ? Say(TEXT("once in {0} times the age of the universe"), {Big(TwoFigures(Every / UniverseYears))}) : Say(TEXT("one this close about every {0}"), {Years(Every)});
}

TSharedRef<SWidget> SImpactPanel::PassPage()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	const auto Of = [this](TFunction<FString(const FWarmHere&, const StarPass&)> Text) { return [this, Text] { const FWarmHere* H = WarmHere(); return H ? Text(*H, *Scene->Passing().Known()->Pass) : FString(); }; };
	const auto Story = [this] {
		const char* Id = IsPass() ? Scene->Passing().Imagined() : nullptr;
		for (const ImaginedPass& One : imaginedPasses())
			if (Id && !FCStringAnsi::Strcmp(One.id, Id))
				return Say(One.about);
		return FString();
	};
	Put(Box, When([Story] { return !Story().IsEmpty(); }, SNew(SBox).Padding(FMargin(0, 0, 0, 12))[ Words(Story) ]));
	Put(Box, Early([this] { return IsPass(); }, Say(TEXT("Killed")), Of([this](const FWarmHere& H, const StarPass& P) { return P.passage().hit() != Orb::Earth ? Say(TEXT("everybody")) : WarmthKilled(H); })));
	Put(Box, Early([this] { return IsPass(); }, Say(TEXT("The Earth")), Of([](const FWarmHere& H, const StarPass& P) {
		if (P.passage().hit() != Orb::Earth)
			return Say(TEXT("lost after {0}"), {Seconds(FMath::Max(0.0, P.passage().hitDays() - H.Zero) * DayS)});
		return P.fate() == Fate::Alone ? Say(TEXT("leaves the Sun and drifts alone")) : P.fate() == Fate::WithTheStar ? Say(TEXT("goes with the star")) : SameOrbit(P.fate(), P.orbit()) ? Say(TEXT("keeps its orbit")) : Say(TEXT("stays with the Sun"));
	})));
	Put(Box, Fact(Say(TEXT("New orbit")), Of([](const FWarmHere&, const StarPass& P) {
		return P.passage().hit() != Orb::Earth || !P.orbit().closed || SameOrbit(P.fate(), P.orbit()) ? FString()
			: P.fate() == Fate::WithTheStar ? Say(TEXT("between {0} and {1} from the star"), {MillionKm(P.orbit().closestAu), MillionKm(P.orbit().farthestAu)}) : Say(TEXT("between {0} and {1} from the Sun"), {MillionKm(P.orbit().closestAu), MillionKm(P.orbit().farthestAu)});
	})));
	Put(Box, Fact(Say(TEXT("Length of a year")), Of([](const FWarmHere&, const StarPass& P) { return P.passage().hit() != Orb::Earth || !P.orbit().closed || SameOrbit(P.fate(), P.orbit()) ? FString() : Seconds(P.orbit().years * YearDays * DayS); })));
	Put(Box, Fact(Say(TEXT("The Moon")), Of([](const FWarmHere&, const StarPass& P) { return P.passage().hit() == Orb::Moon ? Say(TEXT("hits the Earth")) : P.passage().hit() != Orb::Earth ? FString() : P.keepsMoon() ? Say(TEXT("stays with the Earth")) : Say(TEXT("is lost")); })));
	Put(Box, Early([this] { return IsPass(); }, Say(TEXT("World temperature")), [this] { return WorldWarmth(); }));
	Put(Box, Early([this] { return IsPass(); }, Say(TEXT("Sea")), [this] { return SeaOfIce(); }));
	Put(Box, Fact(Say(TEXT("Tides")), Of([](const FWarmHere& H, const StarPass&) { return H.Tide < 0.1 ? Say(TEXT("as usual")) : H.Tide < 1.5 ? Say(TEXT("{0} as strong as those of the Moon"), {Percent(FMath::RoundToInt32(TwoFigures(100 * H.Tide)))}) : Say(TEXT("{0} times as strong as those of the Moon"), {Num(TwoFigures(H.Tide))}); })));
	Put(Box, Fact(Say(TEXT("How often")), [this] { return PassOften(); }));

	// What luck has to do with it.
	const auto Odds = [this](TFunction<FString(const PassageOdds&)> Text) { return [this, Text] { const PassageOdds* O = IsPass() ? Scene->Passing().Odds() : nullptr; return O ? Text(*O) : FString(); }; };
	const auto Share = [](double V) { return V > 0 && V < 0.01 ? Say(TEXT("less than 1%")) : Percent(FMath::RoundToInt32(100 * V)); };
	Put(Box, When([this] { return IsPass() && Scene->Passing().Odds(); }, SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Words(Say(TEXT("If it came from another side")), 17, true) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 3, 0, 10)[ Words(Say(TEXT("How the same flyby would end for us from any side and on any day of the year.")), 14, false, Soft) ]
		+ SVerticalBox::Slot().AutoHeight()[ Fact(Say(TEXT("Thrown out")), Odds([Share](const PassageOdds& O) { return Share(O.away); })) ]
		+ SVerticalBox::Slot().AutoHeight()[ Fact(Say(TEXT("Taken along")), Odds([Share](const PassageOdds& O) { return Share(O.taken); })) ]
		+ SVerticalBox::Slot().AutoHeight()[ Fact(Say(TEXT("Collision")), Odds([Share](const PassageOdds& O) { return Share(O.burnt); })) ]
		+ SVerticalBox::Slot().AutoHeight()[ Fact(Say(TEXT("Still with the Sun")), Odds([Share](const PassageOdds& O) { return Share(FMath::Max(0.0, 1 - O.away - O.taken - O.burnt)); })) ]), 16);

	Put(Box, CityWarmth(), 16);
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
	Put(Box, SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth()[ Small(Say(TEXT("Random side and day")), [this] {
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
