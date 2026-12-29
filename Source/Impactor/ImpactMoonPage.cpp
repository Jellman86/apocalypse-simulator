// A Moon that comes closer on the panel: its settings, and what becomes of the sea, the world and the observer.
#include "ImpactPanel.h"

#include "ImpactChart.h"
#include "ImpactFigures.h"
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
constexpr double HangsS = 60 * 86400; // longer than that from one pass to the next, and it looks as if it stood still
constexpr double DrownsM = 2;

double Wider(const NearMoon& M) { return NearMoon::widthDeg(M.distanceM) / NearMoon::widthDeg(NearMoon::kTodayM); }
double Harder(const NearMoon& M) { return NearMoon::pull(M.distanceM).highM / NearMoon::pull(NearMoon::kTodayM).highM; }
} // namespace

double SImpactPanel::HidesAt() const
{
	const NearMoon& M = Scene->Nearing().Moon();
	const FVector2D At = Scene->ShorePlace();
	if (HidesFor.Key != Scene->Nearing().Version() || HidesFor.Value != At)
	{
		HidesFor = {Scene->Nearing().Version(), At};
		HidesS = -1;
		for (double T = 0; T < M.days * 86400 && HidesS < 0; T += 240)
			if (M.hides(At.X, At.Y, T) > 0.999)
				HidesS = T;
	}
	return HidesS;
}

FString SImpactPanel::MoonHeadline() const { return Say(TEXT("The Moon comes to {0}"), {Metres(ThreeFigures(Scene->Nearing().Moon().distanceM))}); }

FString SImpactPanel::MoonExpectation() const
{
	const NearMoon& M = Scene->Nearing().Moon();
	if (Harder(M) < 1.05)
		return Say(TEXT("As far away as today."));
	return Then(Say(TEXT("It would look {0} times as wide as today."), {Num(TwoFigures(Wider(M)))}), Say(TEXT("It would pull at the sea {0} times as hard."), {Big(TwoFigures(Harder(M)))}));
}

FString SImpactPanel::MoonVerdict() const
{
	const auto Red = [](const FString& Text) { return TEXT("<red>") + Text + TEXT("</>"); };
	const Tides* Sea = Scene->Nearing().Sea();
	if (!Sea || !Sea->extremes())
		return Say(TEXT("Working out where the sea goes…"));
	const FVector2D At = Scene->ShorePlace();
	const Tides::Story Here = Sea->story(At.X, At.Y);
	if (Sea->at(At.X, At.Y, 0).groundM < 0)
		return Say(TEXT("There is sea here. It falls by up to {0} and rises by up to {1}."), {Rough(-Here.lowestM), Rough(Here.highestM)});
	if (Here.comesS < 0)
		return Here.highestM > 0.5 ? Say(TEXT("It stays dry here. On the nearest coast the sea rises by up to {0}."), {Rough(Here.highestM)}) : Say(TEXT("The sea does not get here."));
	const FString Comes = Say(TEXT("The sea comes here after {0}."), {Seconds(Here.comesS)});
	const FString Again = Here.floods > 1 ? Say(TEXT("The water runs off and comes back, {0} times in all."), {Here.floods}) : FString();
	if (Here.deepestM < DrownsM)
		return Then(Then(Comes, Say(TEXT("It gets {0} deep."), {Rough(Here.deepestM)})), Again);
	return Then(Then(Red(Comes), Say(TEXT("It gets {0} deep. Whoever stays drowns."), {Rough(Here.deepestM)})), Again);
}

void SImpactPanel::TellMoon(TFunctionRef<void(FEvent)> Add) const
{
	const NearMoon& M = Scene->Nearing().Moon();
	const FVector2D At = Scene->ShorePlace();
	const double Comes = M.comesDays * 86400;
	const auto Looks = [](double DistanceM) { return Say(TEXT("It looks {0} times as wide as today"), {Num(TwoFigures(NearMoon::widthDeg(DistanceM) / NearMoon::widthDeg(NearMoon::kTodayM)))}); };
	Add({0, Say(TEXT("start")), Say(TEXT("The Moon sets out")), Say(TEXT("It is {0} away, as it is today"), {Metres(ThreeFigures(NearMoon::kTodayM))})});
	if (M.distanceM < 0.3 * NearMoon::kTodayM) // by the same share every hour
		Add({Comes * FMath::Loge(2.0) / FMath::Loge(NearMoon::kTodayM / M.distanceM), Say(TEXT("half as far")), Say(TEXT("It is half as far away as today")), Say(TEXT("It pulls at the sea more than eight times as hard"))});
	if (Comes > 0)
		Add({Comes, Say(TEXT("arrival")), Say(TEXT("The Moon has come, and stays")), Looks(M.distanceM)});
	if (const double T = HidesAt(); T >= 0)
		Add({T, Say(TEXT("eclipse")), Say(TEXT("The Moon hides the Sun here")), Say(TEXT("It gets as dark as at dusk or darker"))});
	const Tides* Sea = Scene->Nearing().Sea();
	if (!Sea || !Sea->extremes())
		return;
	const Tides::Story Here = Sea->story(At.X, At.Y);
	if (Here.comesS >= 0)
	{
		Add({Here.comesS, Say(TEXT("sea")), Say(TEXT("The sea gets here")), Here.fastestMps > 0.3 ? Say(TEXT("At its fastest it runs at {0}"), {Wind(Here.fastestMps)}) : FString()});
		if (Here.deepestS > Here.comesS + 1800)
			Add({Here.deepestS, Say(TEXT("highest water")), Say(TEXT("The water stands at its highest")), Say(TEXT("{0} deep"), {Rough(Here.deepestM)})});
	}
}

int32 SImpactPanel::Tide() const
{
	const Tides* Sea = Screen == EScreen::Results && IsMoon() ? Scene->Nearing().Sea() : nullptr;
	if (TideLine >= 0 || !Sea || !Sea->extremes())
		return FMath::Max(0, TideLine);
	const FVector2D At = Scene->ShorePlace();
	if (const uint32 Key = HashCombine(GetTypeHash(Sea), GetTypeHash(At)); DryFor.Key != Key)
	{
		const Tides::Story Here = Sea->story(At.X, At.Y);
		DryFor = {Key, Sea->at(At.X, At.Y, 0).groundM >= 0 && Here.comesS < 0 && Here.highestM > 0.5 ? 1 : 0};
	}
	return DryFor.Value;
}

TSharedRef<SWidget> SImpactPanel::TideChart()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Put(Box, Words([this] { return Tide() == 0 ? Say(TEXT("How deep the water is here")) : Say(TEXT("How high the sea stands on the nearest coast")); }, 15, true));
	Put(Box, Switch({{Say(TEXT("Here")), [this] { TideLine = 0; }, [this] { return Tide() == 0; }}, {Say(TEXT("Coast")), [this] { TideLine = 1; }, [this] { return Tide() == 1; }}}, false), 10);
	Put(Box, SNew(SDayChart).Tag("Tide here").Scene(Scene).Series([this]() -> SDayChart::FSeries {
		const std::shared_ptr<const Tides> Sea = Screen == EScreen::Results && IsMoon() ? Scene->Nearing().SharedSea() : nullptr;
		if (!Sea || Sea->progress().seconds <= 0)
			return {};
		const FVector2D At = Scene->ShorePlace();
		const int32 Line = Tide();
		const uint64 Key = HashCombine(HashCombine(GetTypeHash(Line), GetTypeHash(FMath::FloorToInt32(Sea->progress().seconds / 7200))), HashCombine(GetTypeHash(Sea.get()), GetTypeHash(At)));
		constexpr double Nothing = std::numeric_limits<double>::quiet_NaN();
		const double Known = Sea->progress().seconds; // no further than it has been worked out
		if (Line == 0)
			return {Key, Scene->EndTime(), [Sea, At, Known](double T) { return T > Known ? Nothing : Sea->at(At.X, At.Y, T).waterM; }, [](double V) { return Rough(V); }, 1, nullptr, false, nullptr, SDayChart::FSeries::MarksOf(Scene->DangersOf(Layer::Flood))};
		return {Key, Scene->EndTime(), [Sea, At, Known](double T) { return T > Known ? Nothing : Sea->at(At.X, At.Y, T).seaM; }, [](double V) { return (V < 0 ? TEXT("−") : TEXT("")) + Rough(FMath::Abs(V)); }, 1, nullptr, false, [](double V) { return V < 0 ? Say(TEXT("{0} lower than today"), {Rough(-V)}) : Say(TEXT("{0} higher than today"), {Rough(V)}); }};
	}), 10);
	return Box;
}

TSharedRef<SWidget> SImpactPanel::MoonPage()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	const auto Of = [this](TFunction<FString(const NearMoon&)> Text) { return [this, Text] { return IsMoon() ? Text(Scene->Nearing().Moon()) : FString(); }; };
	const auto Story = [this] {
		const char* Id = IsMoon() ? Scene->Nearing().Imagined() : nullptr;
		for (const ImaginedMoon& One : imaginedMoons())
			if (Id && !FCStringAnsi::Strcmp(One.id, Id))
				return Say(One.about);
		return FString();
	};
	Put(Box, When([Story] { return !Story().IsEmpty(); }, SNew(SBox).Padding(FMargin(0, 0, 0, 12))[ Words(Story) ]));
	Put(Box, Words(Say(TEXT("The Moon")), 17, true));
	Put(Box, Fact(Say(TEXT("Distance")), Of([](const NearMoon& M) { return Say(TEXT("{0} ({1} today)"), {Metres(ThreeFigures(M.distanceM)), Metres(ThreeFigures(NearMoon::kTodayM))}); })), 8);
	Put(Box, Fact(Say(TEXT("Once round")), Of([](const NearMoon& M) { return Say(TEXT("in {0}, and in {1} today"), {Seconds(NearMoon::monthS(M.distanceM)), Seconds(NearMoon::monthS(NearMoon::kTodayM))}); })));
	Put(Box, Early([this] { return IsMoon(); }, Say(TEXT("In the sky")), Of([](const NearMoon& M) { return Say(TEXT("{0} times as wide as today, and {1} times as bright when it is full"), {Num(TwoFigures(Wider(M))), Big(TwoFigures(FMath::Square(Wider(M))))}); })));
	Put(Box, Fact(Say(TEXT("Rises")), Of([](const NearMoon& M) {
		const double Every = M.passesS();
		return FMath::Abs(Every) > HangsS ? Say(TEXT("never again: it stays where it is in the sky")) : Every > 0 ? Say(TEXT("in the east, every {0}"), {Seconds(Every)}) : Say(TEXT("in the west, every {0}, because it goes round faster than the Earth turns"), {Seconds(-Every)});
	})));

	const auto Whole = [this](TFunction<FString(const Tides::Extremes&)> Text) { return [this, Text] {
		const Tides* Sea = IsMoon() ? Scene->Nearing().Sea() : nullptr;
		const std::shared_ptr<const Tides::Extremes> Worst = Sea ? Sea->extremes() : nullptr;
		return !Worst ? FString() : Sea->progress().finished ? Text(*Worst) : Say(TEXT("still working it out…"));
	}; };
	Put(Box, Words(Say(TEXT("The sea")), 17, true), 16);
	Put(Box, Early([this] { return IsMoon(); }, Say(TEXT("People")), Whole([this](const Tides::Extremes&) { return Scene->Nearing().Toll() ? Say(TEXT("{0} live where the water gets more than 2 m deep"), {Upper(About(Scene->Nearing().Toll()->flooded))}) : Say(TEXT("still counting…")); })), 8);
	Put(Box, Fact(Say(TEXT("Land")), Whole([this](const Tides::Extremes&) {
		if (!Scene->Nearing().Toll())
			return Say(TEXT("still counting…"));
		const double Share = Scene->Nearing().Toll()->land;
		return Share < 0.0005 ? Say(TEXT("hardly any of it is flooded")) : Say(TEXT("{0} of it is flooded at some time"), {Share < 0.095 ? Say(TEXT("{0}%"), {Fixed(100 * Share, 1)}) : Percent(FMath::RoundToInt32(100 * Share))});
	})));
	Put(Box, Early([this] { return IsMoon(); }, Say(TEXT("Pull")), Of([](const NearMoon& M) { return Say(TEXT("{0} times as strong as today. If the sea had time to keep up, it would stand {1} higher beneath the Moon"), {Big(TwoFigures(Harder(M))), Rough(NearMoon::pull(M.distanceM).highM)}); })));
	Put(Box, Fact(Say(TEXT("Rock")), Of([](const NearMoon& M) { return Say(TEXT("the ground itself goes up and down by {0}"), {Rough(NearMoon::rockM(M.distanceM))}); })));
	const auto After = [this, Whole](TFunction<FString(const Tides::Braking&)> Text) { return Whole([this, Text](const Tides::Extremes& E) { return Text(Tides::braking(E, Scene->Nearing().Moon().distanceM)); }); };
	Put(Box, Words(Say(TEXT("After a year of such tides")), 17, true), 16);
	// To one figure only: from one round of the Moon to the next it differs by up to a few times.
	const auto Hardly = [](double V) { const double Step = FMath::Pow(10, FMath::Floor(FMath::LogX(10, FMath::Max(V, 1e-9)))); return Seconds(FMath::RoundToDouble(V / Step) * Step); };
	Put(Box, Fact(Say(TEXT("Length of a day")), After([Hardly](const Tides::Braking& B) { return !B.known ? Say(TEXT("not known: the Moon passes too slowly to tell from a few days")) : FMath::Abs(B.dayLongerS) < 1e-6 ? Say(TEXT("as today")) : B.dayLongerS > 0 ? Say(TEXT("{0} longer"), {Hardly(B.dayLongerS)}) : Say(TEXT("{0} shorter, because the Moon pulls the Earth along"), {Hardly(-B.dayLongerS)}); })), 8);
	Put(Box, Fact(Say(TEXT("The Moon")), After([](const Tides::Braking& B) { return !B.known ? Say(TEXT("not known, for the same reason")) : FMath::Abs(B.moonAwayM) < 1e-3 ? Say(TEXT("stays as far away")) : B.moonAwayM > 0 ? Say(TEXT("{0} further away"), {Rough(B.moonAwayM)}) : B.stays ? Say(TEXT("{0} closer"), {Rough(-B.moonAwayM)}) : Say(TEXT("{0} closer, and in the end it would fall"), {Rough(-B.moonAwayM)}); })));
	Put(Box, Fact(Say(TEXT("Warmer sea")), After([](const Tides::Braking& B) { return B.seaWarmerC < 0.01 ? FString() : B.seaWarmerC > 80 ? Say(TEXT("the friction would make it boil")) : Say(TEXT("by {0} from the friction, if none of the heat got away"), {Degrees(B.seaWarmerC, false)}); })));
	Put(Box, Fact(Say(TEXT("How often")), Of([](const NearMoon&) { return Say(TEXT("never: nothing we know of could move the Moon like this")); })), 16);

	// Large cities.
	struct FCity
	{
		FString Name;
		double Deepest, Comes;
	};
	struct FCities
	{
		const void* Of = nullptr;
		double By = -1;
		TArray<FCity> All;
	};
	constexpr int32 MostCities = 16;
	const auto Cities = [this, Kept = MakeShared<FCities>()]() -> const TArray<FCity>& {
		const FImpactPlaces* Places = FImpactPlaces::Get();
		const Tides* Sea = IsMoon() ? Scene->Nearing().Sea() : nullptr;
		if (Page != EPage::Place && Places && Sea && (Kept->Of != Sea || Kept->By != Sea->progress().seconds))
		{
			Kept->Of = Sea, Kept->By = Sea->progress().seconds;
			Kept->All.Reset();
			for (const FImpactPlaces::FPlace* One : Places->Largest(Sea->progress().finished ? MostCities : 0))
			{
				const FImpactPlaces::FPlace& P = *One;
				const FVector2D Land = AImpactScene::Ashore({P.LatitudeDeg, P.LongitudeDeg});
				const Tides::Story Here = Sea->story(Land.X, Land.Y);
				Kept->All.Add({Places->Shown(P), Here.deepestM, Here.comesS});
			}
		}
		return Kept->All;
	};
	const TSharedRef<SGridPanel> Table = SNew(SGridPanel).FillColumn(0, 1.3f).FillColumn(1, 1.2f).FillColumn(2, 1);
	for (int32 Line = 0; Line <= MostCities; ++Line)
		for (int32 Column = 0; Column < 3; ++Column)
		{
			const TSharedRef<STextBlock> Here = Words([Cities, Line, Column] {
				if (Line == 0)
					return Column == 0 ? Say(TEXT("City")) : Column == 1 ? Say(TEXT("Highest water")) : Say(TEXT("Sea comes after"));
				const TArray<FCity>& All = Cities();
				if (!All.IsValidIndex(Line - 1))
					return FString();
				const FCity& C = All[Line - 1];
				return Column == 0 ? C.Name : Column == 1 ? (C.Comes >= 0 ? Rough(C.Deepest) : Say(TEXT("stays dry"))) : C.Comes >= 0 ? Seconds(C.Comes) : FString(TEXT("–"));
			}, 14, false, Line == 0 || Column == 0 ? Soft : Ink);
			Table->AddSlot(Column, Line).Padding(0, 0, 4, Line == 0 ? 6 : 0)[ Line && Column == 1 ? RedIf([Cities, Line] { return Cities().IsValidIndex(Line - 1) && Cities()[Line - 1].Comes >= 0 && Cities()[Line - 1].Deepest >= dangers(Layer::Flood)[0].some; }, Here) : Here ];
		}
	Put(Box, When([Cities] { return !Cities().IsEmpty(); }, SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Words(Say(TEXT("Large cities")), 17, true) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[ Table ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[ RedMeans() ]), 16);
	Put(Box, Words(Say(TEXT("The model tracks Earth's water in 70 km squares as the Moon and Sun pull on it. It skips rivers and narrow bays, where water piles up higher, and leaves out wind, earthquakes and volcanoes that such a pull might trigger.")), 14, false, Soft), 14);
	return Box;
}

// ---- The settings --------------------------------------------------------------------------------------------

void SImpactPanel::ChangeMoon(TFunctionRef<void(NearMoon&)> Change)
{
	if (!Scene.IsValid())
		return;
	Mistake.Empty();
	NearMoon Next = Scene->Nearing().Moon();
	Change(Next);
	Scene->SetMoon(Next, false);
}

TSharedRef<SWidget> SImpactPanel::MoonSettings()
{
	const auto One = [this](FControl Settings, TFunction<double(const NearMoon&)> Read, TFunction<void(NearMoon&, double)> Write) {
		Settings.Read = [this, Read] { return Scene.IsValid() ? Read(Scene->Nearing().Moon()) : 1.0; };
		Settings.Write = [this, Write](double V) { ChangeMoon([&Write, V](NearMoon& M) { Write(M, V); }); };
		Settings.Problem = [this, Write](double V) {
			NearMoon Next = Scene->Nearing().Moon();
			Write(Next, V);
			return FImpactMoon::Problem(Next);
		};
		return Control(MoveTemp(Settings));
	};
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Put(Box, One({.Label = Say(TEXT("Final distance")), .Tag = "Moon distance", .Low = NearMoon::kNearestM / 1000, .High = NearMoon::kTodayM / 1000, .Units = {{TEXT("km"), 1}}, .Format = [](double V) { return Metres(1000 * ThreeFigures(V)); },
		.Marks = {{Say(TEXT("nearest")), NearMoon::kNearestM / 1000}, {Say(TEXT("hangs still")), 42336}, {Say(TEXT("today")), NearMoon::kTodayM / 1000}}}, [](const NearMoon& M) { return M.distanceM / 1000; }, [](NearMoon& M, double V) { M.distanceM = 1000 * V; }), 18);
	Put(Box, Words([this] { return Scene.IsValid() ? Say(TEXT("Centre to centre, Earth to Moon. One orbit would take {0}, compared with {1} today."), {Seconds(NearMoon::monthS(Scene->Nearing().Moon().distanceM)), Seconds(NearMoon::monthS(NearMoon::kTodayM))}) : FString(); }, 14, false, Soft), 2);
	Put(Box, Words(Say(TEXT("How large it would look in the sky")), 15, true), 16);
	Put(Box, TwoMoons([this] { return Scene.IsValid() && IsMoon() ? NearMoon::kTodayM / Scene->Nearing().Moon().distanceM : 1; }, "Moon in the sky"), 8);
	Put(Box, One({.Label = Say(TEXT("How long it takes to come")), .Tag = "Moon comes", .Low = 1, .High = 30, .Step = 1, .Units = {{TEXT(""), 1}}, .Format = [](double V) { return Some(V, TEXT("1 day"), TEXT("{0} days")); },
		.Marks = {{Say(TEXT("a week")), 7}, {Say(TEXT("a month")), 30}}}, [](const NearMoon& M) { return M.comesDays; }, [](NearMoon& M, double V) { M.comesDays = V; }), 18);
	Put(Box, Words(Say(TEXT("Nothing we know of could do this. If it did happen, this is what the sea would do.")), 14), 16);
	Put(Box, PlaceSettings(), 18);
	Put(Box, SNew(SBox), 20);
	return Box;
}
