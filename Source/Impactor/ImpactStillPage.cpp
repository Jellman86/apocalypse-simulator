// An Earth that turns more and more slowly on the panel: its settings, and what becomes of the sea, the world and the observer.
#include "ImpactPanel.h"

#include "ImpactChart.h"
#include "ImpactMap.h"
#include "ImpactMode.h"
#include "ImpactScene.h"

#include "ImpactCore/Ash.h"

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

bool SImpactPanel::IsRush() const { return IsStill() && Scene->Slowed().Slowing().sudden; }

FString SImpactPanel::RushVerdict() const
{
	const auto Red = [](const FString& Text) { return TEXT("<red>") + Text + TEXT("</>"); };
	const SuddenStop* Rush = Scene->Slowed().Rush();
	if (!Rush || !Rush->extremes())
		return Say(TEXT("Working out where the sea goes…"));
	const FVector2D At = Scene->ShorePlace();
	const SuddenStop::Story Here = Rush->story(At.X, At.Y);
	const FString Gust = Wind(Here.strongestMps);
	const double Lost = SuddenStop::groundSpeedMps(At.X, Scene->Slowed().Slowing().turning);
	if (Lost > SuddenStop::kThrownMps)
		return Then(Red(Say(TEXT("Nobody lives through this here."))), Then(Say(TEXT("People and houses keep moving at {0} when the ground stops."), {Wind(Lost)}),
			Here.comesS >= 0 && Here.deepestM >= 2 ? Say(TEXT("After {0} the sea comes, up to {1} deep."), {Seconds(Here.comesS), Rough(Here.deepestM)}) : Say(TEXT("The sea does not get here."))));
	if (Here.comesS >= 0 && Here.deepestM >= 2)
		return Then(Red(Say(TEXT("Nobody lives through this here."))), Say(TEXT("After {0} the sea comes, up to {1} deep."), {Seconds(Here.comesS), Rough(Here.deepestM)}));
	if (Here.strongestMps > SuddenStop::kStrongestTornadoMps)
		return Then(Red(Say(TEXT("Nobody lives through this here."))), Say(TEXT("The air keeps moving at {0}, faster than in any tornado ever measured. The sea does not reach here."), {Gust}));
	return Then(Say(TEXT("The wind blows at up to {0}."), {Gust}), Say(TEXT("The sea does not get here.")));
}

void SImpactPanel::TellRush(TFunctionRef<void(FEvent)> Add) const
{
	const SuddenStop* Rush = Scene->Slowed().Rush();
	const FVector2D At = Scene->ShorePlace();
	Add({0, Say(TEXT("stop")), Say(TEXT("The ground stops")), Say(TEXT("Everything else keeps moving east, here at {0}"), {Wind(SuddenStop::groundSpeedMps(At.X, Scene->Slowed().Slowing().turning))})});
	if (!Rush)
		return;
	const SuddenStop::Progress Run = Rush->progress();
	const SuddenStop::Story Here = Rush->story(At.X, At.Y);
	if (Here.comesS >= 0)
	{
		const SuddenStop::Here Then1 = Rush->at(At.X, At.Y, Here.comesS);
		Add({Here.comesS, Say(TEXT("sea")), Say(TEXT("The sea gets here")), Say(TEXT("It runs at {0}"), {Wind(FMath::Sqrt(FMath::Square(Then1.waterEastMps) + FMath::Square(Then1.waterNorthMps)))})});
		Add({Here.deepestS, Say(TEXT("highest water")), Say(TEXT("The water stands at its highest")), Say(TEXT("{0} deep"), {Rough(Here.deepestM)})});
	}
	// The first moment at which less than a tenth of the daylight comes through the dust.
	for (double T = 5; T < Run.seconds && (Here.comesS < 0 || T < Here.comesS); T *= 1.2)
		if (const SuddenStop::Dust Dust = Rush->dust(At.X, At.Y, T, Here.comesS); impact::lightThrough(Dust.depth()) < 0.1)
		{
			Add({T, Say(TEXT("dust")), Say(TEXT("Dust hides the Sun")), Say(TEXT("You can see up to {0} away"), {Rough(Dust.seesM())})});
			break;
		}
	if (Here.leavesS >= 0)
		Add({Here.leavesS, Say(TEXT("dry")), Say(TEXT("The water has run off")), FString()});
	if (Here.calmS > 0 && Here.calmS < Run.seconds - 3 * 3600)
		Add({Here.calmS, Say(TEXT("calmer")), Say(TEXT("The wind is no longer as strong as in a hurricane")), FString()});
	// The moment at which most of the land is under water, all over the world.
	double Most = 0, When = 0;
	for (double T = 1800; T <= Run.seconds; T += 1800)
		if (const double Wet = Rush->whole(T).landWet; Wet > Most)
			Most = Wet, When = T;
	if (Most > 0.01)
		Add({When, Say(TEXT("most flooded")), Say(TEXT("{0} of all land is under water"), {Percent(FMath::RoundToInt32(100 * Most))}), Say(TEXT("From now on more water leaves the land than reaches it"))});
}

FString SImpactPanel::StillVerdict() const
{
	if (IsRush())
		return RushVerdict();
	const auto Red = [](const FString& Text) { return TEXT("<red>") + Text + TEXT("</>"); };
	const FImpactStill::FKnown* Known = IsStill() ? Scene->Slowed().Known() : nullptr;
	if (!Known)
		return Say(TEXT("Working out where the sea goes…"));
	const FVector2D At = Scene->ShorePlace();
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
	if (IsRush())
		return TellRush(Add);
	const FImpactStill::FKnown* Known = Scene->Slowed().Known();
	if (!Known)
		return;
	const Slowing& S = Scene->Slowed().Slowing();
	const FVector2D At = Scene->ShorePlace();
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
		Add({End, Say(TEXT("steady")), Say(TEXT("It stops slowing down")), Say(TEXT("From now on a day lasts {0}"), {DayLong(StillEarth::dayHours(S.turning))})});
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
		Add({T, Say(TEXT("towers")), Say(TEXT("The sea is 300 m deep here")), Say(TEXT("Only the tallest towers would rise above it"))});
	if (const double T = First([](const StillEarth::Spot& P) { return !P.water && P.airKPa < 80; }); T >= 0)
		Add({T, Say(TEXT("thin air")), Say(TEXT("The air is as thin as in the mountains, 2,000 m up")), Say(TEXT("It sinks towards the poles together with the sea"))});
	if (const double T = First([](const StillEarth::Spot& P) { return !P.water && P.airKPa < ThinnestKPa; }); T >= 0)
		Add({T, Say(TEXT("too thin")), Say(TEXT("The air is thinner than in the highest town on Earth")), Say(TEXT("Nobody lives permanently where the air is this thin"))});
}

// The ground here against the sea, or the air.
TSharedRef<SWidget> SImpactPanel::ShoreChart()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Put(Box, Words([this] { return IsRush() ? (ShoreLine == 0 ? Say(TEXT("How deep the water is here")) : Say(TEXT("The wind here"))) : ShoreLine == 0 ? Say(TEXT("How high the ground here lies above the sea")) : Say(TEXT("Air pressure here")); }, 15, true));
	Put(Box, Switch({{Say(TEXT("Sea")), [this] { ShoreLine = 0; }, [this] { return ShoreLine == 0; }}, {Say(TEXT("Air")), [this] { ShoreLine = 1; }, [this] { return ShoreLine == 1; }}}, false), 10);
	Put(Box, SNew(SDayChart).Tag("Shore here").Scene(Scene).Series([this]() -> SDayChart::FSeries {
		const FImpactStill::FKnown* Known = Screen == EScreen::Results && IsStill() ? Scene->Slowed().Known() : nullptr;
		if (!Known)
			return {};
		const FVector2D At = Scene->ShorePlace();
		if (IsRush())
		{
			const std::shared_ptr<const SuddenStop> Rush = Scene->Slowed().SharedRush();
			if (!Rush || Rush->progress().seconds <= 0)
				return {};
			const uint64 Key = HashCombine(HashCombine(GetTypeHash(ShoreLine), GetTypeHash(FMath::FloorToInt32(Rush->progress().seconds / 3600))), HashCombine(GetTypeHash(Rush.get()), GetTypeHash(At)));
			if (ShoreLine == 1)
				return {Key, Scene->EndTime(), [Rush, At](double T) { const SuddenStop::Here H = Rush->at(At.X, At.Y, T); return H.nearGround * FMath::Sqrt(FMath::Square(H.windEastMps) + FMath::Square(H.windNorthMps)); }, [](double V) { return Wind(V); }, 1 / 3.6, nullptr, false, nullptr, SDayChart::FSeries::MarksOf(Scene->DangersOf(Layer::Wind))};
			return {Key, Scene->EndTime(), [Rush, At](double T) { return Rush->at(At.X, At.Y, T).waterM; }, [](double V) { return Rough(V); }, 1, nullptr, false, nullptr, SDayChart::FSeries::MarksOf(Scene->DangersOf(Layer::Flood))};
		}
		const uint64 Key = HashCombine(HashCombine(GetTypeHash(ShoreLine), Scene->Slowed().Version()), GetTypeHash(At));
		const auto There = [Earth = Known->Earth, S = Scene->Slowed().Slowing(), At](double T) { return Earth->at(At.X, At.Y, S.at(T), true); };
		if (ShoreLine == 1)
			return {Key, Scene->EndTime(), [There](double T) { return 1000 * There(T).airKPa; }, [](double V) { return AirKPa(V); }, 1000, nullptr, false, nullptr, SDayChart::FSeries::MarksOf(Scene->DangersOf(Layer::Breath))};
		return {Key, Scene->EndTime(), [There](double T) { return There(T).aboveSeaM; }, [](double V) { return (V < 0 ? TEXT("−") : TEXT("")) + Rough(FMath::Abs(V)); }, 1, nullptr, false, [](double V) { return V < 0 ? Say(TEXT("{0} below sea level"), {Rough(-V)}) : Rough(V); }};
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
	// After a sudden stop, first what the sea and the air do on their way.
	const auto Rushing = [this](TFunction<FString(const SuddenStop&)> Text) { return [this, Text] { const SuddenStop* Rush = IsRush() ? Scene->Slowed().Rush() : nullptr; return Rush && Rush->extremes() ? Text(*Rush) : FString(); }; };
	const auto Tolled = [this](TFunction<FString(const SuddenStop::Toll&)> Text) { return [this, Text] { return !IsRush() ? FString() : Scene->Slowed().Toll() ? Text(*Scene->Slowed().Toll()) : Say(TEXT("still counting…")); }; };
	const TSharedRef<SVerticalBox> First = SNew(SVerticalBox);
	Put(First, Words(Say(TEXT("In the first days")), 17, true));
	Put(First, Early([this] { return IsRush(); }, Say(TEXT("People")), Tolled([](const SuddenStop::Toll& T) { return T.thrown < 1 ? FString() : Say(TEXT("{0} keep moving faster than {1} when the ground stops"), {About(T.thrown), Wind(SuddenStop::kThrownMps)}); })), 8);
	Put(First, Early([this] { return IsRush(); }, Say(TEXT("Sea")), Tolled([](const SuddenStop::Toll& T) { return Say(TEXT("comes to where {0} live"), {About(T.flooded)}); })));
	Put(First, Early([this] { return IsRush(); }, Say(TEXT("Wind")), Tolled([](const SuddenStop::Toll& T) { return T.blown < 1 ? FString() : Say(TEXT("harder than in any tornado ever measured, where another {0} live"), {About(T.blown)}); })));
	Put(First, Fact(Say(TEXT("Land")), Rushing([this](const SuddenStop& S) { return Say(TEXT("{0} of it is under water now"), {Percent(FMath::RoundToInt32(100 * S.whole(Scene->GetTime()).landWet))}); })));
	Put(First, Fact(Say(TEXT("Warmer air")), Rushing([](const SuddenStop& S) { return Say(TEXT("by about {0} from the friction, if none of the heat gets away"), {Degrees(S.whole(1e9).airWarmerC, false)}); })));
	Put(First, Fact(Say(TEXT("Warmer sea")), Rushing([](const SuddenStop& S) { return Say(TEXT("by about {0} for the same reason"), {Degrees(S.whole(1e9).seaWarmerC, false)}); })));
	Put(Box, When([this] { return IsRush(); }, SNew(SBox).Padding(FMargin(0, 0, 0, 18))[ First ]));
	Put(Box, Words(Say(TEXT("In the end")), 17, true));
	Put(Box, Early([this] { return IsStill() && !IsRush(); }, Say(TEXT("Length of a day")), [this] { return IsStill() ? DayLong(StillEarth::dayHours(Scene->Slowed().Slowing().turning)) : FString(); }), 8);
	Put(Box, Early([this] { return IsStill() && !IsRush(); }, Say(TEXT("Must leave")), Lives([this](const StillEarth::Lives& L) { return IsRush() ? FString() : Say(TEXT("{0}, who live where the sea will be"), {About(L.drowned)}); })));
	Put(Box, Fact(Say(TEXT("Thin air")), Lives([this](const StillEarth::Lives& L) { return L.noAir < 1 || IsRush() ? FString() : Say(TEXT("{0} would have to move lower; nobody can live permanently in such thin air"), {About(L.noAir)}); })));
	Put(Box, Early([this] { return IsStill() && !IsRush(); }, Say(TEXT("Sea")), Of([](const StillEarth::Whole& W) { return Say(TEXT("up to {0} higher in the far north and south, and up to {1} lower at the equator"), {Rough(W.highestRiseM), Rough(-W.deepestFallM)}); })));
	Put(Box, Fact(Say(TEXT("Flooded")), Of([Km2](const StillEarth::Whole& W) { return Km2(W.floodedKm2); })));
	Put(Box, Fact(Say(TEXT("New land")), Of([Km2](const StillEarth::Whole& W) { return Km2(W.driedKm2); })));
	Put(Box, Fact(Say(TEXT("All land")), Of([Known](const StillEarth::Whole& W) { return Say(TEXT("{0} of the Earth, {1} today"), {Percent(FMath::RoundToInt32(100 * W.landShare)), Percent(FMath::RoundToInt32(100 * Known()->Worlds[0].landShare))}); })));
	Put(Box, Fact(Say(TEXT("Weight")), [this, Known] {
		const double More = Known() ? 100 * Known()->Earth->at(0, 0, Scene->Slowed().Slowing().turning).heavier : 0;
		return More < 0.01 ? FString() : Say(TEXT("everything weighs {0}% more at the equator"), {Fixed(More, 2)});
	}));
	Put(Box, Fact(Say(TEXT("How often")), [this] { return IsRush() ? Say(TEXT("never")) : IsStill() ? Say(TEXT("never this fast. The Moon slows Earth too, so gently that it takes 200 million years for a day to reach 25 hours")) : FString(); }));

	// Large cities.
	struct FCity
	{
		FString Name;
		double Deepest; // the water, after a sudden stop
		double After, Comes;
		bool bUnder;
	};
	struct FCities
	{
		uint32 Of = 0;
		bool bRun = false; // from a sudden stop that has run to its end
		TArray<FCity> All;
	};
	constexpr int32 MostCities = 16;
	const auto Cities = [this, Known, Kept = MakeShared<FCities>()]() -> const TArray<FCity>& {
		const FImpactPlaces* Places = FImpactPlaces::Get();
		const SuddenStop* Rush = IsRush() ? Scene->Slowed().Rush() : nullptr;
		const bool bRun = Rush && Rush->progress().finished;
		if (Page != EPage::Place && Known() && Places && (Kept->Of != Scene->Slowed().Version() || Kept->bRun != bRun))
		{
			Kept->Of = Scene->Slowed().Version(), Kept->bRun = bRun;
			Kept->All.Reset();
			const Slowing& S = Scene->Slowed().Slowing();
			for (const FImpactPlaces::FPlace* One : Places->Largest(IsRush() && !bRun ? 0 : MostCities))
			{
				const FImpactPlaces::FPlace& P = *One;
				const StillEarth::Spot End = Known()->Earth->at(P.LatitudeDeg, P.LongitudeDeg, S.turning, true);
				if (IsRush())
				{
					const FVector2D Land = AImpactScene::Ashore({P.LatitudeDeg, P.LongitudeDeg});
					const SuddenStop::Story Here = Rush->story(Land.X, Land.Y);
					Kept->All.Add({Places->Shown(P), Here.deepestM, End.aboveSeaM, Here.comesS, Here.comesS >= 0});
					continue;
				}
				const std::optional<double> When = Known()->Earth->changesAt(P.LatitudeDeg, P.LongitudeDeg, true);
				Kept->All.Add({Places->Shown(P), 0, End.aboveSeaM, When ? S.secondsAt(*When) : -1, End.water});
			}
		}
		return Kept->All;
	};
	const TSharedRef<SGridPanel> Table = SNew(SGridPanel).FillColumn(0, 1.3f).FillColumn(1, 1.2f).FillColumn(2, 1);
	for (int32 Line = 0; Line <= MostCities; ++Line)
		for (int32 Column = 0; Column < 3; ++Column)
		{
			const TSharedRef<STextBlock> Here = Words([this, Cities, Line, Column] {
				if (Line == 0)
					return Column == 0 ? Say(TEXT("City")) : Column == 1 ? (IsRush() ? Say(TEXT("Highest water")) : Say(TEXT("In the end"))) : Say(TEXT("Sea comes after"));
				const TArray<FCity>& All = Cities();
				if (!All.IsValidIndex(Line - 1))
					return FString();
				const FCity& C = All[Line - 1];
				return Column == 0 ? C.Name : Column == 2 ? (C.bUnder && C.Comes >= 0 ? Seconds(C.Comes) : FString(TEXT("–"))) : IsRush() ? (C.bUnder ? Rough(C.Deepest) : Say(TEXT("stays dry"))) : C.bUnder ? Say(TEXT("{0} deep"), {Rough(-C.After)}) : Say(TEXT("{0} above it"), {Rough(C.After)});
			}, 14, false, Line == 0 || Column == 0 ? Soft : Ink);
			Table->AddSlot(Column, Line).Padding(0, 0, 4, Line == 0 ? 6 : 0)[ Line && Column == 1 ? RedIf([this, Cities, Line] { return IsRush() && Cities().IsValidIndex(Line - 1) && Cities()[Line - 1].Deepest >= dangers(Layer::Flood)[0].some && Cities()[Line - 1].bUnder; }, Here) : Here ];
		}
	Put(Box, When([Cities] { return !Cities().IsEmpty(); }, SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Words(Say(TEXT("Large cities and the new sea")), 17, true) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[ Table ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[ When([this] { return IsRush(); }, RedMeans()) ]), 16);
	Put(Box, Words(Say(TEXT("Because Earth turns, its surface is 21 km further from the centre at the equator than at the poles, and the sea bulges there. As rotation slows, less force holds that water at the equator. The model tracks the water, its own gravity, and the rock flexing straight away. Over thousands of years the rock would flow too, and the sea would return.")), 14, false, Soft), 14);
	return Box;
}

FString SImpactPanel::StillHeadline() const
{
	const Slowing& S = Scene->Slowed().Slowing();
	if (S.sudden)
		return S.turning <= 0 ? Say(TEXT("The Earth stops at once")) : Say(TEXT("All at once a day lasts {0}"), {DayLong(StillEarth::dayHours(S.turning))});
	return S.turning <= 0 ? Say(TEXT("The Earth stops turning")) : Say(TEXT("The day grows to {0}"), {DayLong(StillEarth::dayHours(S.turning))});
}

FString SImpactPanel::StillExpectation() const
{
	const FImpactStill& Slowed = Scene->Slowed();
	const Slowing& S = Slowed.Slowing();
	const FImpactStill::FKnown* Known = Slowed.Known();
	const FString Day = Say(TEXT("One day would last {0}."), {DayLong(StillEarth::dayHours(S.turning))});
	if (S.sudden)
		return Then(Day, Say(TEXT("The sea and air would keep moving at up to {0}."), {Wind(SuddenStop::groundSpeedMps(0, S.turning))}));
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
	Put(Box, One({.Label = Say(TEXT("Final speed")), .Tag = "Turning", .Low = 0, .High = 99, .Step = 1, .Units = {{TEXT("%"), 1}, {TEXT(""), 1}}, .Format = [](double V) { return V < 0.05 ? Say(TEXT("stands still")) : Say(TEXT("{0}%"), {Exact(ThreeFigures(V))}); },
		.Marks = {{Say(TEXT("still")), 0}, {Say(TEXT("half")), 50}, {Say(TEXT("almost today")), 99}}}, [](const Slowing& S) { return 100 * S.turning; }, [](Slowing& S, double V) { S.turning = V / 100; }), 18);
	Put(Box, Words([this] { return !Scene.IsValid() ? FString() : Scene->Slowed().Slowing().turning <= 0 ? Say(TEXT("One day then lasts a whole year, and the Sun rises in the west.")) : Say(TEXT("Of how fast it turns today. One day then lasts {0}."), {DayLong(StillEarth::dayHours(Scene->Slowed().Slowing().turning))}); }, 14, false, Soft), 2);
	const auto Sudden = [this] { return IsRush(); };
	const auto Gradual = [this] { return !IsRush(); };
	Put(Box, Switch({{Say(TEXT("Slowly")), [this] { ChangeStill([](Slowing& S) { S.sudden = false; }); }, Gradual}, {Say(TEXT("At once")), [this] { ChangeStill([](Slowing& S) { S.sudden = true; }); }, Sudden}}), 16);
	const TSharedRef<SVerticalBox> Slow = SNew(SVerticalBox);
	Put(Slow, One({.Label = Say(TEXT("How long that takes")), .Tag = "Slowing years", .Low = 1, .High = 200, .Units = {{TEXT(""), 1}}, .Format = [](double V) { return V < 1.005 ? Say(TEXT("1 year")) : Say(TEXT("{0} years"), {Exact(ThreeFigures(V))}); },
		.Marks = {{Say(TEXT("ten years")), 10}, {Say(TEXT("a lifetime")), 80}}}, [](const Slowing& S) { return S.years; }, [](Slowing& S, double V) { S.years = V; }), 14);
	Put(Slow, Words([this] { return Scene.IsValid() ? Say(TEXT("At first every day is {0} longer than the one before."), {Seconds(LongerS(Scene->Slowed().Slowing()))}) : FString(); }, 14, false, Soft), 2);
	Put(Box, When(Gradual, Slow));
	Put(Box, When(Sudden, Words(Say(TEXT("The ground stops instantly. Everything not part of the rock keeps moving east: people, houses, the sea and the air.")), 14, false, Soft)), 6);
	Put(Box, Words(Say(TEXT("Nothing we know of could do this. If it did happen, this is where the sea would go.")), 14), 16);
	Put(Box, PlaceSettings(), 18);
	Put(Box, SNew(SBox), 20);
	return Box;
}
