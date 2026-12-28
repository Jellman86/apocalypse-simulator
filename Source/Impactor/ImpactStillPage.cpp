// An Earth that turns more and more slowly on the panel: its settings, and what becomes of the sea, the world and the observer.
#include "ImpactPanel.h"

#include "ImpactChart.h"
#include "ImpactMap.h"
#include "ImpactMode.h"
#include "ImpactScene.h"

#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SGridPanel.h"

using namespace impact;
using namespace ImpactText;
using namespace ImpactUi;

namespace
{
constexpr double ThinnestKPa = StillEarth::highestTownKPa; // below that nobody lives for good

// How long a day grows from one to the next, at first.
double LongerS(const Slowing& S) { return 86400 * (1 - S.turning) / (S.years * 365.25); }
} // namespace

FString SImpactPanel::StillVerdict() const
{
	const auto Red = [](const FString& Text) { return TEXT("<red>") + Text + TEXT("</>"); };
	const FImpactStill::FKnown* Known = IsStill() ? Scene->Slowed().Known() : nullptr;
	if (!Known)
		return Say(TEXT("Working out where the sea goes…"));
	const FVector2D At = Scene->ObserverPlace();
	const Slowing& S = Scene->Slowed().Slowing();
	const StillEarth::Spot End = Known->Earth->at(At.X, At.Y, S.turning, true);
	const std::optional<double> When = Known->Earth->changesAt(At.X, At.Y, true);
	if (End.water)
		return When ? Then(Red(Say(TEXT("The sea comes here after {0}."), {Seconds(S.secondsAt(*When))})), Say(TEXT("In the end it is {0} deep. Whoever stays drowns."), {Rough(-End.aboveSeaM)})) : Say(TEXT("There is sea here, and it stays."));
	if (End.airKPa < ThinnestKPa)
		return Then(Say(TEXT("It stays dry here."), {}), Red(Say(TEXT("But the sea sinks so far that the air gets too thin to live in."))));
	return Then(Say(TEXT("It stays dry here, {0} above the new sea."), {Rough(End.aboveSeaM)}), End.airKPa < 75 ? Say(TEXT("The air gets as thin as high up in the mountains.")) : FString());
}

void SImpactPanel::TellStill(TFunctionRef<void(FEvent)> Add) const
{
	const FImpactStill::FKnown* Known = Scene->Slowed().Known();
	if (!Known)
		return;
	const Slowing& S = Scene->Slowed().Slowing();
	const FVector2D At = Scene->ObserverPlace();
	const StillEarth& E = *Known->Earth;
	// How the days grow. Each with how the sea stands by then.
	for (const double Hours : {25.0, 30.0, 48.0, 7 * 24.0, 30 * 24.0})
		if (const double T = S.secondsAt(StillEarth::turning(Hours)); T >= 0)
		{
			const StillEarth::Whole W = Known->World(StillEarth::turning(Hours));
			Add({T, DayLong(Hours), Say(TEXT("One day lasts {0}"), {DayLong(Hours)}), Say(TEXT("The sea stands up to {0} higher in the far north and south, and {1} lower at the equator"), {Rough(W.highestRiseM), Rough(-W.deepestFallM)})});
		}
	const double End = S.years * kYearS;
	if (S.turning <= 0)
		Add({End, Say(TEXT("standstill")), Say(TEXT("The Earth stands still")), Say(TEXT("The Sun rises once a year now, and in the west"))});
	else
		Add({End, Say(TEXT("steady")), Say(TEXT("It slows down no more")), Say(TEXT("From now on a day lasts {0}"), {DayLong(StillEarth::dayHours(S.turning))})});
	// And what comes here. The first moment that something holds, found by halving.
	const auto First = [&](TFunctionRef<bool(const StillEarth::Spot&)> Holds) {
		if (Holds(E.at(At.X, At.Y, 1, true)) || !Holds(E.at(At.X, At.Y, S.turning, true)))
			return -1.0;
		double From = 0, To = End;
		for (int32 i = 0; i < 30; ++i)
		{
			const double Middle = 0.5 * (From + To);
			(Holds(E.at(At.X, At.Y, S.at(Middle), true)) ? To : From) = Middle;
		}
		return To;
	};
	if (const double T = First([](const StillEarth::Spot& P) { return P.water; }); T >= 0)
		Add({T, Say(TEXT("sea")), Say(TEXT("The sea gets here")), Say(TEXT("It rises by {0} a day"), {Metres(TwoFigures(FMath::Max(0.0, E.at(At.X, At.Y, S.at(T), true).aboveSeaM - E.at(At.X, At.Y, S.at(T + 86400), true).aboveSeaM)))})});
	if (const double T = First([](const StillEarth::Spot& P) { return P.water && P.aboveSeaM < -8; }); T >= 0)
		Add({T, Say(TEXT("roofs")), Say(TEXT("The roofs of most houses are under water")), FString()});
	if (const double T = First([](const StillEarth::Spot& P) { return P.water && P.aboveSeaM < -300; }); T >= 0)
		Add({T, Say(TEXT("towers")), Say(TEXT("The sea is 300 m deep here")), Say(TEXT("Only the very highest towers would still stand out of it"))});
	if (const double T = First([](const StillEarth::Spot& P) { return !P.water && P.airKPa < 80; }); T >= 0)
		Add({T, Say(TEXT("thin air")), Say(TEXT("The air is as thin as in the mountains, 2,000 m up")), Say(TEXT("It sinks towards the poles together with the sea"))});
	if (const double T = First([](const StillEarth::Spot& P) { return !P.water && P.airKPa < ThinnestKPa; }); T >= 0)
		Add({T, Say(TEXT("too thin")), Say(TEXT("The air is thinner than in the highest town on Earth")), Say(TEXT("Nobody lives for good where it is as thin as this"))});
}

// The ground here against the sea, or the air.
TSharedRef<SWidget> SImpactPanel::ShoreChart()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Put(Box, Words([this] { return ShoreLine == 0 ? Say(TEXT("How high the ground here lies above the sea")) : Say(TEXT("Air pressure here")); }, 15, true));
	Put(Box, Switch({{Say(TEXT("Sea")), [this] { ShoreLine = 0; }, [this] { return ShoreLine == 0; }}, {Say(TEXT("Air")), [this] { ShoreLine = 1; }, [this] { return ShoreLine == 1; }}}, false), 10);
	Put(Box, SNew(SDayChart).Tag("Shore here").Scene(Scene).Series([this]() -> SDayChart::FSeries {
		const FImpactStill::FKnown* Known = Screen == EScreen::Results && IsStill() ? Scene->Slowed().Known() : nullptr;
		if (!Known)
			return {};
		const FVector2D At = Scene->ObserverPlace();
		const uint64 Key = HashCombine(HashCombine(GetTypeHash(ShoreLine), Scene->Slowed().Version()), GetTypeHash(At));
		const auto There = [Earth = Known->Earth, S = Scene->Slowed().Slowing(), At](double T) { return Earth->at(At.X, At.Y, S.at(T), true); };
		if (ShoreLine == 1)
			return {Key, Scene->EndTime(), [There](double T) { return 1000 * There(T).airKPa; }, [](double V) { return Pressure(V); }, 1000};
		return {Key, Scene->EndTime(), [There](double T) { return There(T).aboveSeaM; }, [](double V) { return (V < 0 ? TEXT("−") : TEXT("")) + Rough(FMath::Abs(V)); }, 1, nullptr, false, [](double V) { return V < 0 ? Say(TEXT("{0} under the level of the sea"), {Rough(-V)}) : Rough(V); }};
	}), 10);
	return Box;
}

TSharedRef<SWidget> SImpactPanel::StillPage()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	const auto Known = [this]() -> const FImpactStill::FKnown* { return IsStill() ? Scene->Slowed().Known() : nullptr; };
	const auto Of = [this, Known](TFunction<FString(const StillEarth::Whole&)> Text) { return [this, Known, Text] { return Known() ? Text(Known()->World(Scene->Slowed().Slowing().turning)) : FString(); }; };
	const auto Story = [this] {
		const char* Id = IsStill() ? Scene->Slowed().Imagined() : nullptr;
		for (const ImaginedStop& One : imaginedStops())
			if (Id && !FCStringAnsi::Strcmp(One.id, Id))
				return Say(One.about);
		return FString();
	};
	const auto Km2 = [](double V) { return Many(TwoFigures(V)) + TEXT("\u00A0km²"); };
	const auto Lives = [this](TFunction<FString(const StillEarth::Lives&)> Text) { return [this, Text] {
		const TOptional<StillEarth::Lives> L = IsStill() ? Scene->Slowed().Lives(Scene->Slowed().Slowing().turning) : TOptional<StillEarth::Lives>();
		return L ? Text(*L) : Say(TEXT("still counting…"));
	}; };
	Put(Box, When([Story] { return !Story().IsEmpty(); }, SNew(SBox).Padding(FMargin(0, 0, 0, 12))[ Words(Story) ]));
	Put(Box, Words(Say(TEXT("In the end")), 17, true));
	Put(Box, Fact(Say(TEXT("One day")), [this] { return IsStill() ? Say(TEXT("lasts {0}"), {DayLong(StillEarth::dayHours(Scene->Slowed().Slowing().turning))}) : FString(); }), 8);
	Put(Box, Fact(Say(TEXT("Must leave")), Lives([](const StillEarth::Lives& L) { return Say(TEXT("{0}, who live where the sea will be"), {About(L.drowned)}); })));
	Put(Box, Fact(Say(TEXT("Thin air")), Lives([](const StillEarth::Lives& L) { return L.noAir < 1 ? FString() : Say(TEXT("{0} would have to go lower, because nobody can live in it for good"), {About(L.noAir)}); })));
	Put(Box, Fact(Say(TEXT("Sea")), Of([](const StillEarth::Whole& W) { return Say(TEXT("up to {0} higher in the far north and south, and up to {1} lower at the equator"), {Rough(W.highestRiseM), Rough(-W.deepestFallM)}); })));
	Put(Box, Fact(Say(TEXT("Flooded")), Of([Km2](const StillEarth::Whole& W) { return Km2(W.floodedKm2); })));
	Put(Box, Fact(Say(TEXT("New land")), Of([Km2](const StillEarth::Whole& W) { return Km2(W.driedKm2); })));
	Put(Box, Fact(Say(TEXT("All land")), Of([Known](const StillEarth::Whole& W) { return Say(TEXT("{0} of the Earth, {1} today"), {Percent(FMath::RoundToInt32(100 * W.landShare)), Percent(FMath::RoundToInt32(100 * Known()->Worlds[0].landShare))}); })));
	Put(Box, Fact(Say(TEXT("Weight")), [this, Known] {
		const double More = Known() ? 100 * Known()->Earth->at(0, 0, Scene->Slowed().Slowing().turning).heavier : 0;
		return More < 0.01 ? FString() : Say(TEXT("everything weighs {0}% more at the equator"), {Fixed(More, 2)});
	}));
	Put(Box, Fact(Say(TEXT("How often")), [this] { return IsStill() ? Say(TEXT("never this fast. The Moon slows the Earth as well, but so gently that a day will take 200 million years to last 25 hours")) : FString(); }));

	// Large cities.
	struct FCity
	{
		FString Name;
		double Before, After, Comes;
		bool bUnder;
	};
	struct FCities
	{
		uint32 Of = 0;
		TArray<FCity> All;
	};
	constexpr int32 MostCities = 16;
	const auto Cities = [this, Known, Kept = MakeShared<FCities>()]() -> const TArray<FCity>& {
		const FImpactPlaces* Places = FImpactPlaces::Get();
		if (Page != EPage::Place && Known() && Places && Kept->Of != Scene->Slowed().Version())
		{
			Kept->Of = Scene->Slowed().Version();
			Kept->All.Reset();
			const Slowing& S = Scene->Slowed().Slowing();
			for (int32 i = 0; i < FMath::Min(MostCities, Places->All().Num()); ++i) // the largest come first
			{
				const FImpactPlaces::FPlace& P = Places->All()[i];
				const StillEarth::Spot End = Known()->Earth->at(P.LatitudeDeg, P.LongitudeDeg, S.turning, true);
				const std::optional<double> When = Known()->Earth->changesAt(P.LatitudeDeg, P.LongitudeDeg, true);
				Kept->All.Add({P.Name, End.groundM, End.aboveSeaM, When ? S.secondsAt(*When) : -1, End.water});
			}
		}
		return Kept->All;
	};
	const TSharedRef<SGridPanel> Table = SNew(SGridPanel).FillColumn(0, 1.3f).FillColumn(1, 1.2f).FillColumn(2, 1);
	for (int32 Line = 0; Line <= MostCities; ++Line)
		for (int32 Column = 0; Column < 3; ++Column)
			Table->AddSlot(Column, Line).Padding(0, 0, 4, Line == 0 ? 6 : 0)[ Words([Cities, Line, Column] {
				if (Line == 0)
					return Column == 0 ? Say(TEXT("City")) : Column == 1 ? Say(TEXT("In the end")) : Say(TEXT("Sea comes after"));
				const TArray<FCity>& All = Cities();
				if (!All.IsValidIndex(Line - 1))
					return FString();
				const FCity& C = All[Line - 1];
				return Column == 0 ? C.Name : Column == 2 ? (C.bUnder && C.Comes >= 0 ? Seconds(C.Comes) : FString(TEXT("–"))) : C.bUnder ? Say(TEXT("{0} deep"), {Rough(-C.After)}) : Say(TEXT("{0} above it"), {Rough(C.After)});
			}, 14, false, Line == 0 || Column == 0 ? Soft : Ink) ];
	Put(Box, When([Cities] { return !Cities().IsEmpty(); }, SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Words(Say(TEXT("Large cities and the new sea")), 17, true) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[ Table ]), 16);
	Put(Box, Words(Say(TEXT("Because it turns, the Earth is 21 km thicker at the equator than from pole to pole, and the sea bulges with it. The slower it turns, the less holds the water up there. The model follows the water, its own pull, and how the rock gives way at once. Over thousands of years the rock would flow as well, and the sea would come back.")), 14, false, Soft), 14);
	return Box;
}

FString SImpactPanel::StillHeadline() const
{
	const Slowing& S = Scene->Slowed().Slowing();
	return S.turning <= 0 ? Say(TEXT("The Earth stops turning")) : Say(TEXT("The Earth slows down until a day lasts {0}"), {DayLong(StillEarth::dayHours(S.turning))});
}

FString SImpactPanel::StillExpectation() const
{
	const FImpactStill& Slowed = Scene->Slowed();
	const Slowing& S = Slowed.Slowing();
	const FImpactStill::FKnown* Known = Slowed.Known();
	const FString Day = Say(TEXT("One day would last {0}."), {DayLong(StillEarth::dayHours(S.turning))});
	if (!Known)
		return Day;
	const TOptional<StillEarth::Lives> L = Slowed.Lives(S.turning);
	return Then(Day, L ? Say(TEXT("The sea would come to {0}."), {About(L->drowned)}) : Say(TEXT("The sea would rise by up to {0} in the far north and south."), {Rough(Known->World(S.turning).highestRiseM)}));
}

// ---- The settings --------------------------------------------------------------------------------------------

void SImpactPanel::ChangeStill(TFunctionRef<void(Slowing&)> Change)
{
	if (!Scene.IsValid())
		return;
	Mistake.Empty();
	Slowing Next = Scene->Slowed().Slowing();
	Change(Next);
	Scene->SetStill(Next, false);
}

TSharedRef<SWidget> SImpactPanel::StillSettings()
{
	const auto One = [this](FControl Settings, TFunction<double(const Slowing&)> Read, TFunction<void(Slowing&, double)> Write) {
		Settings.Read = [this, Read] { return Scene.IsValid() ? Read(Scene->Slowed().Slowing()) : 1.0; };
		Settings.Write = [this, Write](double V) { ChangeStill([&Write, V](Slowing& S) { Write(S, V); }); };
		Settings.Problem = [this, Write](double V) {
			Slowing Next = Scene->Slowed().Slowing();
			Write(Next, V);
			return FImpactStill::Problem(Next);
		};
		return Control(MoveTemp(Settings));
	};
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Put(Box, One({.Label = Say(TEXT("Speed in the end")), .Tag = "Turning", .Low = 0, .High = 99, .Step = 1, .Units = {{TEXT("%"), 1}, {TEXT(""), 1}}, .Format = [](double V) { return V < 0.05 ? Say(TEXT("stands still")) : Say(TEXT("{0}%"), {Exact(ThreeFigures(V))}); },
		.Marks = {{Say(TEXT("still")), 0}, {Say(TEXT("half")), 50}, {Say(TEXT("today")), 99}}}, [](const Slowing& S) { return 100 * S.turning; }, [](Slowing& S, double V) { S.turning = V / 100; }), 18);
	Put(Box, Words([this] { return !Scene.IsValid() ? FString() : Scene->Slowed().Slowing().turning <= 0 ? Say(TEXT("One day then lasts a whole year, and the Sun rises in the west.")) : Say(TEXT("Of how fast it turns today. One day then lasts {0}."), {DayLong(StillEarth::dayHours(Scene->Slowed().Slowing().turning))}); }, 14, false, Soft), 2);
	Put(Box, One({.Label = Say(TEXT("How long that takes")), .Tag = "Slowing years", .Low = 1, .High = 200, .Units = {{TEXT(""), 1}}, .Format = [](double V) { return V < 1.005 ? Say(TEXT("1 year")) : Say(TEXT("{0} years"), {Exact(ThreeFigures(V))}); },
		.Marks = {{Say(TEXT("ten years")), 10}, {Say(TEXT("a lifetime")), 80}}}, [](const Slowing& S) { return S.years; }, [](Slowing& S, double V) { S.years = V; }), 14);
	Put(Box, Words([this] { return Scene.IsValid() ? Say(TEXT("At first every day is {0} longer than the one before."), {Seconds(LongerS(Scene->Slowed().Slowing()))}) : FString(); }, 14, false, Soft), 2);
	Put(Box, Words(Say(TEXT("Nothing we know of could do this. If it did happen, this is where the sea would go.")), 14), 16);
	Put(Box, PlaceSettings(), 18);
	Put(Box, SNew(SBox), 20);
	return Box;
}
