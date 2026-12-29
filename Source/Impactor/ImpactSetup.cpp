// The settings: what comes down, how, and where, all on one screen.
#include "ImpactPanel.h"

#include "ImpactCore/FluidRun.h"
#include "ImpactCore/Nuclear.h"
#include "ImpactCore/Volcano.h"
#include "ImpactFigures.h"
#include "ImpactMode.h"
#include "ImpactOcean.h"
#include "ImpactScene.h"

#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"

using namespace impact;
using namespace ImpactText;
using namespace ImpactUi;

static const TArray<TPair<FString, double>> kLength = {{TEXT("m"), 1}, {TEXT("km"), 1000}}, kPlain = {{TEXT(""), 1}}, kRockDensity = {{TEXT("kg/m3"), 1}, {TEXT("g/cm3"), 1000}};
static FString LengthOf(double V) { return V >= 1000 ? Exact(V / 1000) + TEXT("\u00A0km") : Exact(V) + TEXT("\u00A0m"); }
static FString DensityOf(double V) { return Exact(V) + TEXT("\u00A0kg/m³"); }
static FString AngleOf(double V) { return Exact(V, 1) + TEXT("°"); }

// A choice between four times of the year, by the day that each of them stands for.
TSharedRef<SWidget> SImpactPanel::Seasons(TFunction<int()> Read, TFunction<void(int)> Pick)
{
	TArray<FOption> All;
	const TPair<const TCHAR*, int> Months[] = {{TEXT("March"), 80}, {TEXT("June"), 172}, {TEXT("September"), 266}, {TEXT("December"), 355}};
	for (const TPair<const TCHAR*, int>& Month : Months)
		All.Add({Say(Month.Key), [Pick, Day = Month.Value] { Pick(Day); }, [Read, Day = Month.Value] { return FMath::Abs(Read() - Day) <= 45 || (Day == 355 && Read() < 35); }});
	return Switch(All);
}

TSharedRef<SWidget> SImpactPanel::SetupScreen()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	const auto Of = [this](EKind Which) { return [this, Which] { return Kind() == Which; }; };
	Put(Box, When([this] { return RealAgain && RealKind == Kind() && !IsReal(); }, SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Words(Say(TEXT("You have changed it, so this is no longer what really happened.")), 15, false, Soft) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[ Small(Say(TEXT("Back to what happened")), [this] {
			const TFunction<void()> Load = RealAgain;
			Load();
			GoTo(EScreen::Setup);
		}, "Real again") ]));
	Put(Box, When([this] { return IsRock(); }, AsteroidSettings()));
	Put(Box, When(Of(EKind::Quake), QuakeSettings()));
	Put(Box, When(Of(EKind::Star), StarSettings()));
	Put(Box, When(Of(EKind::Volcano), VolcanoSettings()));
	Put(Box, When(Of(EKind::Solar), SolarSettings()));
	Put(Box, When(Of(EKind::Pass), PassSettings()));
	Put(Box, When(Of(EKind::Still), StillSettings()));
	Put(Box, When(Of(EKind::Sunlight), SunlightSettings()));
	Put(Box, When(Of(EKind::Moon), MoonSettings()));
	Put(Box, When(Of(EKind::Weapon), WeaponSettings()));
	Put(Box, When(Of(EKind::War), WarSettings()));

	// It never gets lower again, or the settings above it would move under the pointer whenever something has been worked out.
	const TSharedRef<SWidget> Expected = Words([this] { return Scene.IsValid() ? Expectation() : FString(); });
	const TSharedRef<SBox> Steady = SNew(SBox).MinDesiredHeight_Lambda([this, Expected] { return FOptionalSize(Tallest = FMath::Max(Tallest, static_cast<float>(Expected->GetDesiredSize().Y))); })[ Expected ];
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)
		[ SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().VAlign(VAlign_Center)[ Words([this] { return !Scene.IsValid() ? FString() : IsSunlight() ? SunlightHeadline() : KindName(Kind()); }, 24, true) ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(12, 3, 0, 0)[ Small(Say(TEXT("All disasters")), [this] { GoTo(EScreen::Start); }, "Back") ] ]
		+ SVerticalBox::Slot().FillHeight(1)[ Scrolling(Box) ]
		+ SVerticalBox::Slot().AutoHeight()[ WorkList(false) ]
		+ SVerticalBox::Slot().AutoHeight()[ Rule() ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 13, 0, 0)[ Steady ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)[ Button([] { return FImpactReady::IsWanted() ? Say(TEXT("Work it out")) : Say(TEXT("Simulate")); }, [this] { Simulate(); }, "Simulate", true, [] { return !FImpactReady::IsWanted(); }) ]
		+ SVerticalBox::Slot().AutoHeight()[ SNew(SBox).HeightOverride(18) ];
}

// What it would do, by the quick formulas, while the settings change.
FString SImpactPanel::Expectation() const
{
	if (IsNuclear())
	{
		const FImpactAttack::FReach* Reach = Scene->Attack().Reach();
		const double Mt = Scene->Attack().Strike().yieldMt(), Times = 1000 * Mt / HiroshimaKt;
		FString Text = Times >= 1.5 ? Say(TEXT("{0} of TNT, {1} times the Hiroshima bomb."), {Upper(Energy(Mt)), Big(TwoFigures(Times))}) : Say(TEXT("{0} of TNT."), {Upper(Energy(Mt))});
		if (Reach && Reach->bPeople)
			Text = Then(Text, Reach->Toll.killed < 1 ? Say(TEXT("Nobody would die on the first day.")) : Say(TEXT("It would kill {0} and injure {1} on the first day."), {About(Reach->Toll.killed), About(Reach->Toll.injured)}));
		return Text;
	}
	if (IsQuake())
	{
		const FImpactQuake& Tremor = Scene->Tremor();
		FString Text = Say(TEXT("Rock breaks for {0} and slips by {1}."), {Rough(Tremor.Quake().lengthM()), Rough(Tremor.Quake().slipM())});
		if (Tremor.MovesSea())
			Text = Then(Text, Say(TEXT("It moves the sea floor and sends out a tsunami.")));
		if (Tremor.IsReachCurrent())
			Text = Then(Text, Tremor.Reach()->Deaths.killed.best < 1 ? Say(TEXT("The shaking would kill nobody.")) : Say(TEXT("The shaking would kill {0}."), {About(Tremor.Reach()->Deaths.killed.best)}));
		return Text;
	}
	if (IsStar())
	{
		const FImpactStar& Shine = Scene->Shine();
		const FString Text = Shine.Harms() ? Say(TEXT("It would destroy {0} of the world's ozone layer."), {Percent(FMath::Max(1, FMath::RoundToInt32(100 * Shine.Star().worstOfWorld())))}) : Say(TEXT("It would do no harm from there."));
		const double Every = Shine.Star().yearsBetween();
		return Then(Text, Every <= 0 ? FString() : Every > 4.5e9 ? Say(TEXT("One this near is not expected in the whole life of the Earth.")) : Say(TEXT("One this near or nearer happens about every {0}."), {Years(Every)}));
	}
	if (IsVolcano())
	{
		const FImpactVolcano::FKnown* Known = Scene->Vent().Known();
		if (!Known)
			return FString();
		const double Colder = Known->Volcano->eruption.coldestWorld().best;
		FString Text = Say(TEXT("Its ash rises {0} into the air."), {Rough(Known->Volcano->eruption.columnM())});
		if (Known->bPeople)
			Text = Then(Text, Known->Toll.killed.best < 1 ? Say(TEXT("It would kill nobody.")) : Say(TEXT("It would kill {0}, if nobody left."), {About(Known->Toll.killed.best)}));
		return Then(Text, Colder < 0.05 ? FString() : Say(TEXT("The whole world would get {0} colder."), {Degrees(Colder, false)}));
	}
	if (IsSolar())
	{
		const SolarStorm& Storm = Scene->Solar().Storm();
		const double Every = Storm.yearsBetween();
		return Then(Storm.strongestNt().best > -5 ? Say(TEXT("The cloud points north, so there is no storm.")) : Say(TEXT("The storm is {0}."), {AsStrongAsQuebec(Storm.strongestNt().best / famousSolarStorms()[1].measuredNt)}),
			Every <= 0 ? Say(TEXT("One like it comes every few years.")) : Say(TEXT("One this strong or stronger comes about every {0}."), {Years(Every)}));
	}
	if (IsPass())
		return PassExpectation();
	if (IsStill())
		return StillExpectation();
	if (IsSunlight())
		return SunlightExpectation();
	if (IsMoon())
		return MoonExpectation();
	if (IsComet())
		return CometExpectation();
	const Summary& S = Scene->Sim().summary();
	FString Text = S.outcome == Outcome::Airburst ? Say(TEXT("It bursts {0} above the ground and leaves no crater."), {Metres(S.burstAltitudeM)})
				   : Scene->GetScenario().waterDepthM > 0 && S.waterCraterDiameterM > 0 ? Say(TEXT("It opens a hole {0} wide in the sea and sends out tsunamis."), {Metres(TwoFigures(S.waterCraterDiameterM))})
				   : S.craterDiameterM.best > 0 ? Say(TEXT("It leaves a crater {0} wide."), {Between(S.craterDiameterM, [](double V) { return Metres(TwoFigures(V)); })}) : FString();
	const FString Often = S.recurrenceYears > 4.5e9 ? Say(TEXT("Nothing this big has hit since the Earth was young.")) : Say(TEXT("An impact this big or bigger happens about every {0}."), {Years(S.recurrenceYears)});
	return Then(Text, Often);
}

TSharedRef<SWidget> SImpactPanel::Expander(const FString& Name, const FString& Close, FName Tag, TSharedRef<SWidget> Content)
{
	const TSharedRef<bool> Open = MakeShared<bool>(false);
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Small([Open, Name, Close] { return *Open ? Close : Name; }, [Open] { *Open = !*Open; }, Tag) ]
		+ SVerticalBox::Slot().AutoHeight()[ When([Open] { return *Open; }, Content) ];
}

// ---- An asteroid ---------------------------------------------------------------------------------------------

TSharedRef<SWidget> SImpactPanel::AsteroidSettings()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox), Lone = SNew(SVerticalBox), Broken = SNew(SVerticalBox);
	const FTest IsLone = [this] { return !IsComet(); }, IsBroken = [this] { return IsComet(); }, IsStraight = [this] { return IsComet() && !Scene->Comet().Plan.bCircling; };
	Put(Broken, CometSettings());
	Put(Broken, Control({.Label = Say(TEXT("Size of each piece")), .Tag = "Piece size", .Low = 10, .High = 9000, .Units = kLength, .Format = LengthOf,
		.Marks = {{Say(TEXT("Tunguska")), 60}, {Say(TEXT("Shoemaker-Levy 9")), 500}}}, &Scenario::diameterM), 16);
	Put(Broken, When(IsStraight, Control({.Label = Say(TEXT("Speed")), .Tag = "Comet speed", .Low = 16600, .High = 72000, .Step = 100, .Units = {{TEXT("km/s"), 1000}, {TEXT("m/s"), 1}},
		.Format = [](double V) { return Exact(V / 1000) + TEXT("\u00A0km/s"); }, .Marks = {{Say(TEXT("comets")), 51000}, {Say(TEXT("fastest")), 72000}}}, &Scenario::speedMps)), 12);
	Put(Box, When(IsBroken, Broken), 18);
	Put(Lone, Control({.Label = Say(TEXT("Size")), .Tag = "Diameter", .Low = 1, .High = 500000, .Units = kLength, .Format = LengthOf,
		.Marks = {{Say(TEXT("car")), 4}, {Say(TEXT("Tunguska")), 60}, {Say(TEXT("dinosaur killer")), 18000}}}, &Scenario::diameterM), 18);
	Put(Lone, ToScale([this] {
		TArray<FThing> Both;
		if (const double Size = Scene.IsValid() && Screen == EScreen::Setup && IsRock() ? Scene->GetScenario().diameterM : 0; Size > 0)
			Both = {{FThing::EShape::Rock, Size, Size, Say(TEXT("this asteroid")), true}, BesideFor(Size)};
		return Both;
	}, "Asteroid to scale"), 8);

	TArray<FOption> Rocks;
	const TPair<const char*, const TCHAR*> Names[] = {{"ice", TEXT("Ice")}, {"rubble", TEXT("Rubble")}, {"stone", TEXT("Stone")}, {"iron", TEXT("Iron")}};
	for (const TPair<const char*, const TCHAR*>& Name : Names)
		for (const Material& M : materials())
			if (!FCStringAnsi::Strcmp(M.id, Name.Key))
				Rocks.Add({Say(Name.Value), [this, &M] { ChangeRock([&M](Scenario& S) { S.densityKgM3 = M.densityKgM3, S.speedMps = M.speedMps, S.strengthPa = 0; }); },
					[this, &M] { return Scene.IsValid() && &madeOf(Scene->GetScenario().densityKgM3) == &M; }});
	Put(Lone, Words(Say(TEXT("Made of")), 15, true), 8);
	Put(Lone, Switch(Rocks), 8);
	Put(Lone, Words([this] { return Scene.IsValid() ? Say(madeOf(Scene->GetScenario().densityKgM3).about) : FString(); }, 14, false, Soft), 6);

	Put(Lone, Control({.Label = Say(TEXT("Speed")), .Tag = "Speed", .Low = 11000, .High = 72000, .Step = 100, .Units = {{TEXT("km/s"), 1000}, {TEXT("m/s"), 1}},
		.Format = [](double V) { return Exact(V / 1000) + TEXT("\u00A0km/s"); }, .Marks = {{Say(TEXT("asteroids")), 17000}, {Say(TEXT("comets")), 51000}, {Say(TEXT("fastest")), 72000}}}, &Scenario::speedMps), 16);
	Put(Box, When(IsLone, Lone));
	Put(Box, Control({.Label = Say(TEXT("Angle")), .Tag = "Angle", .Low = 5, .High = 90, .Step = 0.5, .Units = kPlain, .Format = AngleOf,
		.Marks = {{Say(TEXT("shallow")), 10}, {Say(TEXT("most likely")), 45}, {Say(TEXT("straight down")), 90}}}, &Scenario::angleDeg), 12);
	Put(Box, Control({.Label = Say(TEXT("Comes from")), .Tag = "Heading", .Low = 0, .High = 360, .Step = 1, .Units = kPlain, .Format = AngleOf,
		.Note = [this] { return Compass(Scene.IsValid() ? Scene->HeadingDeg + 180 : 0); },
		.Marks = {{Say(TEXT("N")), 0}, {Say(TEXT("E")), 90}, {Say(TEXT("S")), 180}, {Say(TEXT("W")), 270}, {Say(TEXT("N")), 360}},
		.Read = [this] { return Scene.IsValid() ? FMath::Fmod(Scene->HeadingDeg + 180, 360.0) : 0.0; },
		.Write = [this](double V) { Scene->HeadingDeg = FMath::Fmod(V + 180, 360.0); },
		.Problem = [](double V) { return V >= 0 && V <= 360 ? FString() : Say(TEXT("Between 0 and 360 degrees, clockwise from north.")); }}), 12);
	Put(Box, PlaceSettings(), 10);

	const auto Strength = [](double Pa) { return Pa >= 1e6 ? Exact(Pa / 1e6) + TEXT("\u00A0MPa") : Pa >= 1000 ? Exact(Pa / 1000) + TEXT("\u00A0kPa") : Exact(Pa) + TEXT("\u00A0Pa"); };
	const auto Volume = [](double DiameterM) { return UE_DOUBLE_PI / 6 * FMath::Cube(DiameterM); };
	const TSharedRef<SVerticalBox> More = SNew(SVerticalBox);
	// The number is typed over what is shown, so whatever Tonnes() puts behind it has to be understood.
	TArray<TPair<FString, double>> Weights = {{TEXT("tonnes"), 1e3}, {TEXT("t"), 1e3}, {TEXT("kg"), 1}};
	static const TPair<const TCHAR*, double> Shown[] = {{TEXT("{0} tonnes"), 1e3}, {TEXT("{0} million tonnes"), 1e9}, {TEXT("{0} billion tonnes"), 1e12}, {TEXT("{0} trillion tonnes"), 1e15}};
	for (const TPair<const TCHAR*, double>& Unit : Shown)
		for (const FString& Form : UnitsIn(Unit.Key))
			Weights.Add({Form, Unit.Value});
	for (const TPair<const TCHAR*, double>& Step : Myriads())
		for (const FString& Form : UnitsIn(TEXT("{0} tonnes")))
			Weights.Add({Step.Key + Form, 1e3 * Step.Value});
	Put(More, Control({.Label = Say(TEXT("Mass")), .Tag = "Mass", .Low = 500 * Volume(1), .High = 10000 * Volume(500000),
		.Units = MoveTemp(Weights), .Format = Tonnes, .Note = [this] { return IsComet() ? Say(TEXT("of each piece")) : FString(); },
		.Read = [this] { return Scene.IsValid() ? Scene->Sim().summary().massKg : 1.0; },
		.Write = [this](double Kg) { ChangeRock([Kg](Scenario& S) { S.diameterM = FMath::Clamp(ThreeFigures(FMath::Pow(Kg / S.densityKgM3 * 6 / UE_DOUBLE_PI, 1.0 / 3)), 1.0, 500000.0); }); },
		.Problem = [this](double Kg) {
			Scenario Next = Scene->GetScenario();
			Next.diameterM = FMath::Pow(FMath::Max(Kg, 0.0) / Next.densityKgM3 * 6 / UE_DOUBLE_PI, 1.0 / 3);
			return validate(Next).empty() ? FString() : Say(TEXT("That would make it smaller than 1 m or larger than 500 km."));
		}}), 12);
	Put(More, Control({.Label = Say(TEXT("Density")), .Tag = "Density", .Low = 500, .High = 10000, .Step = 10, .Units = kRockDensity, .Format = DensityOf}, &Scenario::densityKgM3), 12);
	Put(More, Control({.Label = Say(TEXT("Strength")), .Tag = "Strength", .Low = 1000, .High = 1e9, .bZero = true, .Units = {{TEXT("pa"), 1}, {TEXT("kpa"), 1000}, {TEXT("mpa"), 1e6}},
		.Format = [this, Strength](double V) { return Strength(V > 0 || !Scene.IsValid() ? V : ThreeFigures(Scene->Sim().summary().strengthPa)); },
		.Note = [this] { return Scene.IsValid() && Scene->GetScenario().strengthPa > 0 ? FString() : Say(TEXT("from its density")); }}, &Scenario::strengthPa), 12);
	Put(More, Control({.Label = Say(TEXT("Density of the ground")), .Tag = "Rock density", .Low = 1000, .High = 4000, .Step = 10, .Units = kRockDensity, .Format = DensityOf}, &Scenario::targetDensityKgM3), 12);
	Put(More, Control({.Label = Say(TEXT("Depth of water")), .Tag = "Water depth", .Low = 0, .High = 11000, .Step = 10, .Units = kLength, .Format = LengthOf,
		.Note = [this] { return Scene.IsValid() && Scene->GetScenario().waterDepthM > 0 ? Say(TEXT("at sea")) : Say(TEXT("dry land")); }}, &Scenario::waterDepthM), 12);
	Put(More, Coordinates(), 12);
	Put(More, When([this] { return Scene.IsValid() && FluidRun::suits(Scene->GetScenario()); }, DetailControl()), 12);
	Put(Box, Expander(Say(TEXT("More settings")), Say(TEXT("Fewer settings")), "More", More), 16);
	Put(Box, SNew(SBox), 20);
	return Box;
}

TSharedRef<SWidget> SImpactPanel::DetailControl()
{
	const auto Set = [this](bool bOn, double Detail) { return [this, bOn, Detail] { Scene->SetFluid(bOn, bOn ? Detail : Scene->FluidDetail()); }; };
	const auto Is = [this](bool bOn, double Detail) { return [this, bOn, Detail] { return Scene.IsValid() && Scene->WantsFluid() == bOn && (!bOn || Scene->FluidDetail() == Detail); }; };
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Words(Say(TEXT("Detailed impact simulation")), 15, true) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 3, 0, 8)[ Words(Say(TEXT("The rock moves as a fluid, and the crater, debris and blast come out of that. Higher detail shows more, but takes longer.")), 14, false, Soft) ]
		+ SVerticalBox::Slot().AutoHeight()[ Switch({{Say(TEXT("Off")), Set(false, 0), Is(false, 0)}, {Say(TEXT("Low")), Set(true, 5), Is(true, 5)}, {Say(TEXT("Medium")), Set(true, 7), Is(true, 7)}, {Say(TEXT("High")), Set(true, 10), Is(true, 10)}}) ];
}

// ---- Places --------------------------------------------------------------------------------------------------

bool SImpactPanel::HasHome() const { return Scene.IsValid() && !Scene->GetHome().Name.IsEmpty(); }

TSharedRef<SWidget> SImpactPanel::HomeRow(const FString& Head)
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Put(Box, HeadOf(SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[ SNew(SBox).WidthOverride(11).HeightOverride(11)[ SNew(SBorder).BorderImage(&FLook::Get().Round).BorderBackgroundColor(You) ] ]
		+ SHorizontalBox::Slot().VAlign(VAlign_Center)[ Words(Head, 15, true) ],
		Small([this] { return Scene.IsValid() && Scene->bPickingHome ? Say(TEXT("Cancel")) : Say(TEXT("Pick on map")); }, [this] { if (Controller()) Controller()->PickHome(!Scene->bPickingHome); }, "Point to home", 14)));
	Put(Box, HomeSearch(Say(TEXT("Your town, to see what happens there"))), 8);
	Put(Box, Words([this] { return HasHome() || Awaited ? FString() : Say(TEXT("It stays on this device. Map pictures are downloaded.")); }, 14, false, Soft), 6);
	Put(Box, Words([this] { return Awaited ? ForFingers() ? Say(TEXT("Where are you? Type your town above, or tap the map.")) : Say(TEXT("Where are you? Type your town above, or click the map.")) : FString(); }, 15, true, You), 6);
	return Box;
}

TSharedRef<SWidget> SImpactPanel::PlaceSettings()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Put(Box, When([this] { return HasPlace(); }, SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ HeadOf(Words([this] { return IsNuclear() ? Say(TEXT("Where it explodes")) : IsQuake() ? Say(TEXT("Starts under")) : IsStar() ? Say(TEXT("Stands right above")) : IsVolcano() ? Say(TEXT("Erupts at")) : IsComet() ? Say(TEXT("The first piece hits")) : Say(TEXT("Hits")); }, 15, true), Words(Say(ForFingers() ? TEXT("or tap the map") : TEXT("or click the map")), 14, false, Soft)) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 18)
		[ Search("Impact", [this] { return Scene.IsValid() ? ImpactPlace() : FString(); }, Say(TEXT("Town or coordinates")), [this](const FString&, double Latitude, double Longitude) { SetImpactPlace(Latitude, Longitude); },
			[this] {
				if (!Scene.IsValid() || IsNuclear() || IsStar())
					return FString();
				const double Deep = IsQuake() || IsVolcano() ? UImpactOcean::DepthAt(Scene->LatitudeDeg, Scene->LongitudeDeg) : Scene->GetScenario().waterDepthM;
				return Deep > 0 ? Say(TEXT("{0} deep"), {Metres(TwoFigures(Deep))}) : Say(TEXT("land"));
			}) ]));
	Put(Box, HomeRow(Say(TEXT("You are in"))));
	Put(Box, Words([this] { return HasHome() ? Say(IsStar() || IsSolar() || IsEverywhere() ? TEXT("Remembered on this device only.") : IsWar() ? TEXT("{0} from the nearest explosion. Remembered on this device only.") : TEXT("{0} away. Remembered on this device only."), {Metres(Scene->ObserverM)}) : FString(); }, 14, false, Soft), 6);
	Put(Box, When([this] { return HasPlace() && !IsStar() && HasHome(); }, Expander(Say(TEXT("Set the distance from you")), Say(TEXT("Hide the distance")), "From you", FromYou())), 10);
	Put(Box, When([this] { return Scene.IsValid() && Scene->HasHours() && HasHome(); }, Expander(Say(TEXT("Time of day and clouds there")), Say(TEXT("Hide time and clouds")), "Sky there", SkySettings(false))), 8);
	return Box;
}

TSharedRef<SWidget> SImpactPanel::SkySettings(bool bBeside)
{
	using ECover = FImpactSky::ECover;
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Put(Box, Control({.Label = Say(TEXT("Time of day")), .Tag = bBeside ? "Hour there" : "Hour", .Low = 0, .High = 24, .Step = 0.25, .Format = &FImpactSky::WriteHour,
		.Note = [this, bBeside] {
			if (!Scene.IsValid() || bBeside)
				return FString();
			const double Night = Scene->DaytimeAtHome().Night;
			return Night > 0.95 ? Say(TEXT("night")) : Night > 0.02 || Scene->DaytimeAtHome().SunHighDeg < 0 ? Say(TEXT("twilight")) : Say(TEXT("daylight"));
		},
		.Marks = {{TEXT("6:00"), 6}, {TEXT("12:00"), 12}, {TEXT("18:00"), 18}},
		.Read = [this] { return Scene.IsValid() ? Scene->GetHour() : 12.0; }, .Write = [this](double V) { if (Scene.IsValid()) Scene->SetHour(V); },
		.Problem = [](double) { return FString(); }, .Reads = &FImpactSky::ReadHour}));
	Put(Box, When([this] { return Scene.IsValid() && Scene->RealHour() && !FMath::IsNearlyEqual(*Scene->RealHour(), Scene->GetHour(), 0.01); },
		Small(FWords([this] { const TOptional<double> Real = Scene.IsValid() ? Scene->RealHour() : TOptional<double>(); return Real ? Say(TEXT("As it was: {0}"), {FImpactSky::WriteHour(*Real)}) : FString(); }), [this] { if (Scene.IsValid()) Scene->UseRealHour(); }, bBeside ? "Real hour there" : "Real hour", 14)), 8);
	const auto Pick = [this](const TCHAR* Name, ECover Which) { return FOption{Say(Name), [this, Which] { if (Scene.IsValid()) Scene->SetCover(Which); }, [this, Which] { return Scene.IsValid() && Scene->GetCover() == Which; }}; };
	Put(Box, Words(Say(TEXT("Clouds")), 15, true), 14);
	Put(Box, Switch({Pick(TEXT("None"), ECover::Clear), Pick(TEXT("Some"), ECover::Some), Pick(TEXT("Overcast"), ECover::Overcast)}), 8);
	if (!bBeside)
		Put(Box, Words(Say(TEXT("This only changes the view from your place, not the numbers. The Sun is highest at 12:00. Nights always have a full Moon, so that you can see something.")), 14, false, Soft), 8);
	return Box;
}

TSharedRef<SWidget> SImpactPanel::FromYou()
{
	// From the one to the other, clockwise from north.
	const auto Towards = [this] {
		const FVector Mine = FRotator(Scene->GetHome().LatitudeDeg, Scene->GetHome().LongitudeDeg, 0).Vector(), To = FRotator(Scene->LatitudeDeg, Scene->LongitudeDeg, 0).Vector();
		const FVector East = FVector(-Mine.Y, Mine.X, 0).GetSafeNormal(1e-12, FVector::RightVector), North = FVector::CrossProduct(Mine, East);
		const double E = To | East, N = To | North;
		return FVector2D(E, N).Size() * impact::kEarthRadiusM < 30 ? AwayDeg : FMath::Fmod(FMath::RadiansToDegrees(FMath::Atan2(E, N)) + 360, 360.0);
	};
	const auto Go = [this](double Far_, double Degrees) {
		AwayDeg = Degrees;
		const FVector2D To = AImpactScene::PlaceFrom(Scene->GetHome().LatitudeDeg, Scene->GetHome().LongitudeDeg, Far_, Degrees);
		SetImpactPlace(To.X, To.Y);
	};
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)[ Control({.Label = Say(TEXT("Distance from you")), .Tag = "Away", .Low = 1000, .High = 2e7, .bZero = true, .Units = {{TEXT("m"), 1}, {TEXT("km"), 1000}, {TEXT("mi"), 1609.344}, {TEXT("miles"), 1609.344}}, .Format = Metres,
			.Marks = {{Metres(1e4), 1e4}, {Metres(1e5), 1e5}, {Metres(1e6), 1e6}},
			.Read = [this] { return Scene.IsValid() ? Scene->ObserverM : 1e4; }, .Write = [Go, Towards](double V) { Go(V, Towards()); },
			.Problem = [](double V) { return V >= 0 && V <= 2.0015e7 ? FString() : Say(TEXT("Nowhere on Earth is further than 20,000 km away.")); }}) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[ Control({.Label = Say(TEXT("Direction from you")), .Tag = "Away direction", .Low = 0, .High = 360, .Step = 1, .Units = kPlain, .Format = AngleOf,
			.Note = [this, Towards] { return Scene.IsValid() ? Compass(Towards()) : FString(); },
			.Read = [this, Towards] { return Scene.IsValid() ? Towards() : 0.0; }, .Write = [this, Go](double V) { Go(Scene->ObserverM, V); },
			.Problem = [](double V) { return V >= 0 && V <= 360 ? FString() : Say(TEXT("Direction must be between 0° and 360°.")); }}) ];
}

TSharedRef<SWidget> SImpactPanel::Coordinates()
{
	// The language goes before English: "O" is east in German and west in Spanish.
	const auto Sides = [](const TCHAR* Plus, const TCHAR* Minus) {
		TArray<TPair<FString, double>> Out = {{FString(), 1}};
		for (const FString& Name : SideNames(Plus))
			Out.Add({Name, 1});
		for (const FString& Name : SideNames(Minus))
			Out.Add({Name, -1});
		Out.Append({{FString(Plus).ToLower(), 1}, {FString(Minus).ToLower(), -1}});
		return Out;
	};
	const auto One = [this](const FString& Label, FName Tag, double Most, TArray<TPair<FString, double>> Units, TFunction<FString(double)> Format, double AImpactScene::*Field, const FString& Wrong) {
		return Control({.Label = Label, .Tag = Tag, .Low = -Most, .High = Most, .Step = 0.1, .Units = MoveTemp(Units), .Format = MoveTemp(Format),
			.Read = [this, Field] { return Scene.IsValid() ? Scene.Get()->*Field : 0.0; },
			.Write = [this, Field](double V) { Scene.Get()->*Field = V; },
			.Problem = [Most, Wrong](double V) { return FMath::Abs(V) <= Most ? FString() : Wrong; }});
	};
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ One(Say(TEXT("Latitude")), "Latitude", 90, Sides(TEXT("N"), TEXT("S")), Latitude, &AImpactScene::LatitudeDeg, Say(TEXT("Latitude must be between 90° S and 90° N."))) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)[ One(Say(TEXT("Longitude")), "Longitude", 180, Sides(TEXT("E"), TEXT("W")), Longitude, &AImpactScene::LongitudeDeg, Say(TEXT("Longitude must be between 180° W and 180° E."))) ];
}

// ---- Exploding stars -----------------------------------------------------------------------------------------

void SImpactPanel::ChangeStar(TFunctionRef<void(StarScenario&)> Change)
{
	if (!Scene.IsValid())
		return;
	Mistake.Empty();
	StarScenario Next = Scene->Shine().Scenario();
	Change(Next);
	Scene->SetStar(Next, false);
}

TSharedRef<SWidget> SImpactPanel::StarSettings()
{
	const auto Now = [this]() -> const StarScenario& { return Scene->Shine().Scenario(); };
	// The two kinds of supernova are one choice, with a tick.
	const auto Is = [this, Now](StarKind Kind) { return [this, Now, Kind] { return Scene.IsValid() && (Now().kind == Kind || (Kind == StarKind::Supernova && Now().kind == StarKind::BrightSupernova)); }; };
	const auto Make = [this](StarKind Kind) {
		return [this, Kind] {
			ChangeStar([Kind](StarScenario& S) {
				const int Day = S.day;
				S = typicalStar(Kind);
				S.day = Day;
			});
		};
	};
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Put(Box, Switch({{Say(TEXT("Gamma-ray burst")), Make(StarKind::Burst), Is(StarKind::Burst)}, {Say(TEXT("Supernova")), Make(StarKind::Supernova), Is(StarKind::Supernova)}, {Say(TEXT("Flare")), Make(StarKind::Flare), Is(StarKind::Flare)}}), 18);
	Put(Box, Words([this, Now] {
		if (!Scene.IsValid())
			return FString();
		switch (Now().kind)
		{
		case StarKind::Burst: return Say(TEXT("When some huge stars collapse, they shoot two narrow beams of gamma rays into space for a few seconds. This one points at us."));
		case StarKind::Flare: return Say(TEXT("Some dead stars have magnetic fields so strong they crack and flare for a fraction of a second. None we know of is near us."));
		default: return Say(TEXT("A star much heavier than the Sun runs out of fuel, collapses and explodes. No star nearer than about 250 light years could do that soon."));
		}
	}, 14, false, Soft), 6);
	Put(Box, When(Is(StarKind::Supernova), ImpactUi::Tick([] { return Say(TEXT("Hits gas around the star")); }, [Now, Make] { Now().kind == StarKind::Supernova ? Make(StarKind::BrightSupernova)() : Make(StarKind::Supernova)(); },
		[this, Now] { return Scene.IsValid() && Now().kind == StarKind::BrightSupernova; }, "Bright supernova")), 8);
	Put(Box, When(Is(StarKind::Supernova), Words(Say(TEXT("Then it shines in X-rays for half a year, and does harm from much further away.")), 14, false, Soft)), 2);

	// Each kind matters at distances of its own.
	using FMarks = TArray<TPair<FString, double>>;
	const TPair<FString, double> Nearest = {Say(TEXT("nearest star")), 4.2}, Wolf = {Say(TEXT("WR 104")), 8000}, Spica = {Say(TEXT("Spica")), 250}, Orion = {Say(TEXT("Betelgeuse")), 548};
	const TPair<StarKind, FMarks> Kinds[] = {TPair<StarKind, FMarks>(StarKind::Burst, FMarks({Wolf})), TPair<StarKind, FMarks>(StarKind::Supernova, FMarks({Nearest, Spica, Orion})), TPair<StarKind, FMarks>(StarKind::Flare, FMarks({Nearest}))};
	for (const TPair<StarKind, FMarks>& Kind : Kinds)
	{
		const impact::Reach Span = reachOf(Kind.Key);
		FMarks Units = {{TEXT("ly"), 1}};
		for (const FString& Form : UnitsIn(TEXT("{0} light years")))
			Units.Add({Form, 1});
		FMarks Marks;
		for (const TPair<FString, double>& Mark : Kind.Value)
			if (Mark.Value >= Span.nearLy && Mark.Value <= Span.farLy)
				Marks.Add(Mark);
		const FName Tag(FString::Printf(TEXT("Light years %d"), static_cast<int32>(Kind.Key)));
		Put(Box, When(Is(Kind.Key), Control({.Label = Say(TEXT("How far away")), .Tag = Tag, .Low = Span.nearLy, .High = Span.farLy, .Units = MoveTemp(Units), .Format = LightYears, .Marks = MoveTemp(Marks),
			.Read = [this, Now] { return Scene.IsValid() ? Now().distanceLy : 100.0; }, .Write = [this](double V) { ChangeStar([V](StarScenario& S) { S.distanceLy = V; }); },
			.Problem = [](double V) { return V >= 1 && V <= 1e10 ? FString() : Say(TEXT("The distance must be between 1 light year and 10 billion light years.")); }})), 14);
	}
	const TSharedRef<SVerticalBox> More = SNew(SVerticalBox);
	Put(More, Control({.Label = Say(TEXT("How strong it is")), .Tag = "Star strength", .Low = 0.01, .High = 100, .Units = {{TEXT("×"), 1}, {TEXT("x"), 1}}, .Format = [](double V) { return Num(TwoFigures(V)) + TEXT("×"); },
		.Marks = {{Say(TEXT("typical")), 1}},
		.Read = [this, Now] { return Scene.IsValid() ? Now().raysJ / typicalStar(Now().kind).raysJ : 1.0; }, .Write = [this](double V) { ChangeStar([V](StarScenario& S) { S.raysJ = V * typicalStar(S.kind).raysJ; }); },
		.Problem = [](double V) { return V >= 0.01 && V <= 1000 ? FString() : Say(TEXT("Between 0.01 and 1,000 times a typical one.")); }}), 14);
	Put(More, Words(Say(TEXT("Time of the year")), 15, true), 12);
	// The four that the ozone layer was worked out for. In between it would make little difference.
	Put(More, Seasons([this, Now] { return Scene.IsValid() ? Now().day : 80; }, [this](int Day) { ChangeStar([Day](StarScenario& S) { S.day = Day; }); }), 8);
	Put(More, Words(Say(TEXT("It decides where the ozone layer suffers most.")), 14, false, Soft), 6);
	Put(Box, PlaceSettings(), 16);
	Put(Box, Expander(Say(TEXT("More settings")), Say(TEXT("Fewer settings")), "More star", More), 14);
	return Box;
}

// ---- Storms from the Sun -------------------------------------------------------------------------------------

void SImpactPanel::ChangeSolar(TFunctionRef<void(SolarScenario&)> Change)
{
	if (!Scene.IsValid())
		return;
	Mistake.Empty();
	const FImpactSun& Sun = Scene->Solar();
	SolarScenario Next = Sun.Scenario();
	Change(Next);
	// Whether it was night or day here stays as it was, however fast the cloud is now.
	const FVector2D Here = Scene->ObserverPlace();
	const bool bNight = sunHeight(Here.X, Here.Y, Sun.Storm().dayOf(Sun.Storm().strongestSeconds())) < 0;
	Scene->SetSolar(Next, Sun.When() != FImpactSun::EWhen::AsGiven ? Sun.When() : bNight ? FImpactSun::EWhen::Night : FImpactSun::EWhen::Day, false);
}

TSharedRef<SWidget> SImpactPanel::SolarControl(FControl Settings, double SolarScenario::*Field)
{
	Settings.Read = [this, Field] { return Scene.IsValid() ? Scene->Solar().Scenario().*Field : 1.0; };
	Settings.Write = [this, Field](double V) { ChangeSolar([Field, V](SolarScenario& S) { S.*Field = V; }); };
	Settings.Problem = [this, Field](double V) {
		SolarScenario Next = Scene->Solar().Scenario();
		Next.*Field = V;
		return FImpactSun::Problem(Next);
	};
	return Control(MoveTemp(Settings));
}

TSharedRef<SWidget> SImpactPanel::SolarSettings()
{
	const auto Now = [this]() -> const SolarScenario& { return Scene->Solar().Scenario(); };
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Put(Box, Words(Say(TEXT("First comes a flash of X-rays, the flare. A cloud of hot gas follows a day or so later and shakes the Earth's magnetic field.")), 14, false, Soft), 18);
	Put(Box, SolarControl({.Label = Say(TEXT("Flare")), .Tag = "Flare", .Low = 0.1, .High = 1000, .Units = {{TEXT("X"), 1}, {TEXT("M"), 0.1}, {TEXT("x"), 1}, {TEXT("m"), 0.1}}, .Format = FlareClass,
		.Marks = {{Say(TEXT("May 2024")), 1}, {Say(TEXT("Carrington, 1859")), 45}}}, &SolarScenario::flareX), 14);
	Put(Box, Words([this] {
		const double Seconds0 = Scene.IsValid() ? Scene->Solar().Storm().radioSeconds() : 0;
		return Seconds0 < 600 ? Say(TEXT("Too weak to matter much to anybody.")) : Say(TEXT("It silences short-wave radio on the day side of the Earth for {0}."), {Seconds(Seconds0)});
	}, 14, false, Soft), 2);
	Put(Box, SolarControl({.Label = Say(TEXT("Speed of the cloud")), .Tag = "Cloud speed", .Low = 450, .High = 5000, .Units = {{TEXT("km/s"), 1}}, .Format = [](double V) { return Exact(V) + TEXT("\u00A0km/s"); },
		.Marks = {{Say(TEXT("May 2024")), 1226}, {Say(TEXT("Carrington, 1859")), 2356}}}, &SolarScenario::cloudKmS), 14);
	Put(Box, Words([this] { return Scene.IsValid() ? Say(TEXT("It gets here after {0}."), {Seconds(Scene->Solar().Storm().arrivalSeconds())}) : FString(); }, 14, false, Soft), 2);
	Put(Box, SolarControl({.Label = Say(TEXT("Its magnetic field")), .Tag = "South", .Low = 2, .High = 150, .bZero = true, .Units = {{TEXT("nT"), 1}, {TEXT("nt"), 1}}, .Format = [](double V) { return V <= 0 ? Say(TEXT("points north")) : Exact(V) + TEXT("\u00A0nT"); },
		.Marks = {{Say(TEXT("a usual cloud")), 10}, {Say(TEXT("May 2024")), 50}}}, &SolarScenario::southNt), 14);
	Put(Box, Words(Say(TEXT("How strongly it points south. That is what makes a storm. A cloud that points north slides past the Earth and does next to nothing, and nobody can tell which it is until about an hour before.")), 14, false, Soft), 2);
	Put(Box, PlaceSettings(), 16);
	const auto Hour = [this](FImpactSun::EWhen Which) {
		return FOption{Which == FImpactSun::EWhen::Night ? Say(TEXT("Night")) : Say(TEXT("Day")), [this, Which] { if (Scene.IsValid()) Scene->SetSolar(SolarScenario(Scene->Solar().Scenario()), Which, false); },
			[this, Which] {
				if (!Scene.IsValid())
					return false;
				const FVector2D Here = Scene->ObserverPlace();
				const SolarStorm& S = Scene->Solar().Storm();
				return (sunHeight(Here.X, Here.Y, S.dayOf(S.strongestSeconds())) < 0) == (Which == FImpactSun::EWhen::Night);
			}};
	};
	Put(Box, When([this] { return Scene.IsValid() && !Scene->GetHome().Name.IsEmpty(); }, SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Words(Say(TEXT("At the height of the storm it is")), 15, true) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[ Switch({Hour(FImpactSun::EWhen::Night), Hour(FImpactSun::EWhen::Day)}) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[ Words(Say(TEXT("where you are. The lights can only be seen in the dark.")), 14, false, Soft) ]), 16);

	const TSharedRef<SVerticalBox> More = SNew(SVerticalBox);
	Put(More, SolarControl({.Label = Say(TEXT("The Earth's own magnetic field")), .Tag = "Shield", .Low = 0.05, .High = 1, .Units = {{TEXT("%"), 0.01}, {TEXT(""), 0.01}}, .Format = [](double V) { return Percent(FMath::RoundToInt32(100 * V)); },
		.Marks = {{Say(TEXT("41,000 years ago")), 0.1}, {Say(TEXT("today")), 1}}}, &SolarScenario::shield), 14);
	Put(More, Words(Say(TEXT("It blocks the solar wind. When the magnetic poles wander or flip, it can drop to about a tenth, and the lights reach the tropics.")), 14, false, Soft), 2);
	Put(More, Words(Say(TEXT("Time of the year")), 15, true), 14);
	Put(More, Seasons([this, Now] { return Scene.IsValid() ? Now().day : 80; }, [this](int Day) { ChangeSolar([Day](SolarScenario& S) { S.day = Day; }); }), 8);
	Put(More, Words(Say(TEXT("Towards the poles, summer nights are too bright to see the lights.")), 14, false, Soft), 6);
	Put(Box, Expander(Say(TEXT("More settings")), Say(TEXT("Fewer settings")), "More solar", More), 14);
	Put(Box, SNew(SBox), 20);
	return Box;
}

// ---- Volcanoes -----------------------------------------------------------------------------------------------

void SImpactPanel::ChangeVolcano(TFunctionRef<void(VolcanoScenario&)> Change)
{
	if (!Scene.IsValid())
		return;
	Mistake.Empty();
	VolcanoScenario Next = Scene->Vent().Scenario();
	Change(Next);
	Scene->SetVolcano(Next, false);
}

TSharedRef<SWidget> SImpactPanel::VolcanoControl(FControl Settings, TFunction<double(const VolcanoScenario&)> Read, TFunction<void(VolcanoScenario&, double)> Write)
{
	Settings.Read = [this, Read] { return Scene.IsValid() ? Read(Scene->Vent().Scenario()) : 1.0; };
	Settings.Write = [this, Write](double V) { ChangeVolcano([&Write, V](VolcanoScenario& S) { Write(S, V); }); };
	Settings.Problem = [this, Write](double V) {
		VolcanoScenario Next = Scene->Vent().Scenario();
		Write(Next, V);
		return FImpactVolcano::Problem(Next);
	};
	return Control(MoveTemp(Settings));
}

TSharedRef<SWidget> SImpactPanel::VolcanoSettings()
{
	const auto Now = [this]() -> const VolcanoScenario& { return Scene->Vent().Scenario(); };
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Put(Box, VolcanoControl({.Label = Say(TEXT("Molten rock")), .Tag = "Magma", .Low = 0.1, .High = 6000, .Units = {{TEXT("km³"), 1}, {TEXT("km3"), 1}}, .Format = [](double V) { return Exact(V) + TEXT("\u00A0km³"); },
		.Marks = {{Say(TEXT("Pinatubo")), 5}, {Say(TEXT("Tambora")), 41}, {Say(TEXT("Toba")), 5300}}},
		[](const VolcanoScenario& S) { return S.magmaKm3; }, [](VolcanoScenario& S, double V) { S.magmaKm3 = V, S.sulphurMt = TwoFigures(usualSulphurMt(FMath::Max(V, 0.01))); }), 18);
	Put(Box, Words([this, Now] { return Scene.IsValid() ? Say(TEXT("As much as a cube {0} high. It comes out as ash and glowing flows."), {Rough(1000 * FMath::Pow(Now().magmaKm3, 1.0 / 3))}) : FString(); }, 14, false, Soft), 2);
	Put(Box, ToScale([this, Now] {
		TArray<FThing> Both;
		if (Scene.IsValid() && Screen == EScreen::Setup && IsVolcano())
		{
			const double Side = 1000 * FMath::Pow(Now().magmaKm3, 1.0 / 3);
			Both = {{FThing::EShape::Cube, Side, Side, Say(TEXT("the molten rock")), true}, BesideFor(Side)};
		}
		return Both;
	}, "Magma to scale"), 8);

	TArray<TPair<FString, double>> Lengths = {{TEXT("h"), 1}};
	for (const FString& Form : UnitsIn(TEXT("{0} hours")))
		Lengths.Add({Form, 1});
	for (const FString& Form : UnitsIn(TEXT("{0} days")))
		Lengths.Add({Form, 24});
	Put(Box, VolcanoControl({.Label = Say(TEXT("Lasts")), .Tag = "Hours", .Low = 1, .High = 1000, .Units = MoveTemp(Lengths), .Format = [](double V) { return V < 72 ? Some(ThreeFigures(V), TEXT("1 hour"), TEXT("{0} hours")) : Some(ThreeFigures(V / 24), TEXT("1 day"), TEXT("{0} days")); },
		.Marks = {{Say(TEXT("Pinatubo")), 9}, {Say(TEXT("a week")), 168}}},
		[](const VolcanoScenario& S) { return S.hours; }, [](VolcanoScenario& S, double V) { S.hours = V; }), 14);

	Put(Box, Words(Say(TEXT("Erupts in")), 15, true), 16);
	static const TCHAR* Months[] = {TEXT("Jan"), TEXT("Feb"), TEXT("Mar"), TEXT("Apr"), TEXT("May"), TEXT("Jun"), TEXT("Jul"), TEXT("Aug"), TEXT("Sep"), TEXT("Oct"), TEXT("Nov"), TEXT("Dec")};
	for (int32 Half = 0; Half < 2; ++Half)
	{
		TArray<FOption> Row;
		for (int32 i = 6 * Half; i < 6 * Half + 6; ++i)
			Row.Add({Say(Months[i]), [this, i] { ChangeVolcano([i](VolcanoScenario& S) { S.month = i; }); }, [this, Now, i] { return Scene.IsValid() && Now().month == i; }});
		Put(Box, Switch(Row), Half ? -1 : 8);
	}
	Put(Box, Words(Say(TEXT("The usual winds of that month carry the ash away.")), 14, false, Soft), 6);

	// Towns can be searched for, and a volcano hardly ever has the name of one. Smithsonian Institution, Global Volcanism Program.
	struct FKnownOne
	{
		const TCHAR* Name;
		double LatitudeDeg, LongitudeDeg;
	};
	static constexpr FKnownOne Known[] = {{TEXT("Campi Flegrei, Italy"), 40.827, 14.139}, {TEXT("Etna, Italy"), 37.748, 14.999}, {TEXT("Fuji, Japan"), 35.361, 138.728}, {TEXT("Krakatoa, Indonesia"), -6.102, 105.423}, {TEXT("Laacher See, Germany"), 50.41, 7.27},
		{TEXT("Mount Rainier, United States"), 46.853, -121.76}, {TEXT("Popocatépetl, Mexico"), 19.023, -98.622}, {TEXT("Santorini, Greece"), 36.404, 25.396}, {TEXT("Taupo, New Zealand"), -38.82, 176}, {TEXT("Vesuvius, Italy"), 40.821, 14.426}, {TEXT("Yellowstone, United States"), 44.43, -110.67}};
	const TSharedRef<SVerticalBox> Real = SNew(SVerticalBox);
	for (const FKnownOne& One : Known)
		Put(Real, SNew(SButton).ButtonStyle(&FLook::Get().Row).IsFocusable(false).ContentPadding(FMargin(0, 7)).HAlign(HAlign_Fill).Cursor(EMouseCursor::Hand).Tag(FName(One.Name))
			.OnClicked_Lambda([this, &One] { SetImpactPlace(One.LatitudeDeg, One.LongitudeDeg); return FReply::Handled(); })
			[ SNew(STextBlock).Text(FText::FromString(Say(One.Name))).ColorAndOpacity(Ink)
				.Font_Lambda([this, &One] { return Font(15, Scene.IsValid() && FMath::Abs(Scene->LatitudeDeg - One.LatitudeDeg) < 0.01 && FMath::Abs(Scene->LongitudeDeg - One.LongitudeDeg) < 0.01); }) ]);
	Put(Box, Expander(Say(TEXT("Well-known volcanoes")), Say(TEXT("Close the list")), "Volcanoes", Real), 16);
	Put(Box, PlaceSettings(), 12);
	Put(Box, Words([this] { return IsVolcano() && UImpactOcean::DepthAt(Scene->LatitudeDeg, Scene->LongitudeDeg) > 0 ? Say(TEXT("The sea would hold back some of the ash. The simulation leaves that out.")) : FString(); }, 14, false, Soft), 6);

	const TSharedRef<SVerticalBox> More = SNew(SVerticalBox);
	Put(More, VolcanoControl({.Label = Say(TEXT("Sulphur dioxide")), .Tag = "Sulphur", .Low = 0.1, .High = 5000, .bZero = true, .Units = {{TEXT("Mt"), 1}, {TEXT("mt"), 1}}, .Format = [](double V) { return Exact(V) + TEXT("\u00A0Mt"); },
		.Note = [this, Now] { return Scene.IsValid() && Now().sulphurMt == TwoFigures(usualSulphurMt(Now().magmaKm3)) ? Say(TEXT("usual for its size")) : FString(); }},
		[](const VolcanoScenario& S) { return S.sulphurMt; }, [](VolcanoScenario& S, double V) { S.sulphurMt = V; }), 12);
	Put(More, Words(Say(TEXT("Millions of tonnes that rise above the weather. There they turn into a haze that dims the Sun.")), 14, false, Soft), 2);
	Put(More, VolcanoControl({.Label = Say(TEXT("Blown out as ash")), .Tag = "Ash share", .Low = 0.05, .High = 1, .Step = 0.01, .Units = {{TEXT("%"), 0.01}, {TEXT(""), 0.01}}, .Format = [](double V) { return Percent(FMath::RoundToInt32(100 * V)); }},
		[](const VolcanoScenario& S) { return S.ashShare; }, [](VolcanoScenario& S, double V) { S.ashShare = V; }), 12);
	Put(More, Words(Say(TEXT("The rest runs over the ground as glowing flows.")), 14, false, Soft), 2);
	Put(More, Coordinates(), 12);
	Put(Box, Expander(Say(TEXT("More settings")), Say(TEXT("Fewer settings")), "More volcano", More), 14);
	Put(Box, SNew(SBox), 20);
	return Box;
}

// ---- Earthquakes ---------------------------------------------------------------------------------------------

void SImpactPanel::ChangeQuake(TFunctionRef<void(QuakeScenario&)> Change)
{
	if (!Scene.IsValid())
		return;
	Mistake.Empty();
	QuakeScenario Next = Scene->Tremor().Scenario();
	Change(Next);
	Scene->SetQuake(Next, false);
}

TSharedRef<SWidget> SImpactPanel::QuakeControl(FControl Settings, TFunction<double(const QuakeScenario&)> Read, TFunction<void(QuakeScenario&, double)> Write)
{
	Settings.Read = [this, Read] { return Scene.IsValid() ? Read(Scene->Tremor().Scenario()) : 0.0; };
	Settings.Write = [this, Write](double V) { ChangeQuake([&Write, V](QuakeScenario& S) { Write(S, V); }); };
	Settings.Problem = [this, Write](double V) {
		QuakeScenario Next = Scene->Tremor().Scenario();
		Write(Next, V);
		return FImpactQuake::Problem(Next);
	};
	return Control(MoveTemp(Settings));
}

TSharedRef<SWidget> SImpactPanel::QuakeSettings()
{
	const auto Now = [this]() -> const QuakeScenario& { return Scene->Tremor().Scenario(); };
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	const auto Most = [this, Now] { return Scene.IsValid() ? greatestMagnitude(Now().kind) : 9.6; };
	const TSharedRef<SWidget> Magnitude = Control({.Label = Say(TEXT("Magnitude")), .Tag = "Magnitude", .Low = 5, .High = greatestMagnitude(FaultKind::Subduction), .Step = 0.1, .Units = kPlain, .Format = [](double V) { return Fixed(V, 1); },
		.Note = [this, Now, Most] { return Scene.IsValid() && Now().magnitude > Most() - 0.05 ? Say(TEXT("highest for this kind")) : FString(); },
		.Marks = {{Say(TEXT("Kobe")), 6.9}, {Say(TEXT("San Francisco")), 7.9}, {Say(TEXT("Japan 2011")), 9.1}},
		.Read = [this, Now] { return Scene.IsValid() ? Now().magnitude : 7.0; },
		.Write = [this, Most](double V) { ChangeQuake([V, Most](QuakeScenario& S) { S.magnitude = FMath::Min(V, Most()), S.lengthM.reset(); }); },
		.Problem = [Most](double V) { return V >= 5 && V <= Most() + 1e-9 ? FString() : Say(TEXT("Between {0} and {1} for this kind of earthquake."), {Fixed(5, 1), Fixed(Most(), 1)}); }});
	const auto Plate = [this] { return Scene.IsValid() && Scene->Tremor().Quake().onKnownPlate(); };
	Put(Box, Magnitude, 18);
	// Whether faults there are known to be that strong.
	Put(Box, Words([this, Now, Plate] {
		const std::optional<PlateEdges::Near> Edge = Scene.IsValid() && IsQuake() && !Plate() && !IsReal() ? Scene->NearestEdge() : std::nullopt;
		const double Greatest = Edge ? Edge->greatest() : 0;
		return Greatest > 0 && Now().magnitude > Greatest + 0.05 ? Say(TEXT("Hardly any earthquake on the nearest plate boundary is stronger than magnitude {0}."), {Fixed(Greatest, 1)}) : FString();
	}, 14, true), 2);
	Put(Box, Words(Say(TEXT("Going up by one, say from 6 to 7, means 32 times the energy.")), 14, false, Soft), 2);
	const auto Is = [this, Now](FaultKind Kind) { return [this, Now, Kind] { return Scene.IsValid() && Now().kind == Kind; }; };
	const auto Make = [this](FaultKind Kind) {
		return [this, Kind] {
			ChangeQuake([this, Kind](QuakeScenario& S) {
				const double Start = S.start;
				S = Scene->UsualFault(Kind, S.magnitude);
				S.start = Start;
			});
		};
	};
	Put(Box, Words(Say(TEXT("How the ground breaks")), 15, true), 16);
	Put(Box, Switch({{Say(TEXT("Plates")), Make(FaultKind::Subduction), Is(FaultKind::Subduction), [this] { return Scene.IsValid() && Scene->HasPlate(); }}, {Say(TEXT("Sideways")), Make(FaultKind::StrikeSlip), Is(FaultKind::StrikeSlip)},
		{Say(TEXT("Up")), Make(FaultKind::Reverse), Is(FaultKind::Reverse)}, {Say(TEXT("Down")), Make(FaultKind::Normal), Is(FaultKind::Normal)}}), 8);
	Put(Box, Words([this, Now] {
		if (!Scene.IsValid())
			return FString();
		switch (Now().kind)
		{
		case FaultKind::Subduction: return Say(TEXT("The Earth's surface is made of huge plates of rock, and one slides under another here. The strongest earthquakes are of this kind, and so are most that cause tsunamis."));
		case FaultKind::StrikeSlip: return Say(TEXT("The two sides slide past each other, as along the San Andreas Fault."));
		case FaultKind::Reverse: return Say(TEXT("One side is pushed up over the other, as under mountains that are still growing."));
		default: return Say(TEXT("One side drops, as in places where the land is being pulled apart."));
		}
	}, 14, false, Soft), 6);

	// Where the direction comes from.
	Put(Box, Words([this, Now, Plate] {
		if (!Scene.IsValid() || !IsQuake() || Plate() || IsReal() || !FImpactQuake::Edges())
			return FString();
		const std::optional<PlateEdges::Near> Edge = Scene->NearestEdge();
		if (!Edge)
			return Say(TEXT("No plate boundary is nearby, so the fault direction is a guess."));
		const double Off = FMath::Abs(FMath::FindDeltaAngleDegrees(2 * Now().strikeDeg, 2 * Edge->strikeDeg)) / 2; // it has no front and no back
		return Off < 1 ? Say(TEXT("The fault runs the same way as the nearest plate boundary, {0} away."), {Rough(Edge->distanceM)})
					   : Say(TEXT("The nearest plate boundary is {0} away and runs another way, towards {1}."), {Rough(Edge->distanceM), Compass(Edge->strikeDeg)});
	}, 14, false, Soft), 8);
	Put(Box, PlaceSettings(), 16);
	const auto Free = [Plate] { return !Plate(); };
	const TSharedRef<SVerticalBox> Shape = SNew(SVerticalBox), More = SNew(SVerticalBox);
	Put(Shape, QuakeControl({.Label = Say(TEXT("Depth")), .Tag = "Depth", .Low = 0, .High = 70000, .Step = 1000, .Units = kLength, .Format = LengthOf, .Note = [] { return Say(TEXT("where it starts")); }},
		[](const QuakeScenario& S) { return S.depthM; }, [](QuakeScenario& S, double V) { S.depthM = V; }), 12);
	Put(Shape, QuakeControl({.Label = Say(TEXT("Fault runs towards")), .Tag = "Strike", .Low = 0, .High = 360, .Step = 1, .Units = kPlain, .Format = AngleOf,
		.Note = [this, Now] { return Compass(Scene.IsValid() ? Now().strikeDeg : 0); },
		.Marks = {{Say(TEXT("N")), 0}, {Say(TEXT("E")), 90}, {Say(TEXT("S")), 180}, {Say(TEXT("W")), 270}, {Say(TEXT("N")), 360}}},
		[](const QuakeScenario& S) { return S.strikeDeg; }, [](QuakeScenario& S, double V) { S.strikeDeg = V; }), 12);
	Put(Shape, QuakeControl({.Label = Say(TEXT("Slope of the fault")), .Tag = "Dip", .Low = 1, .High = 90, .Step = 1, .Units = kPlain, .Format = AngleOf, .Marks = {{Say(TEXT("nearly flat")), 10}, {Say(TEXT("straight down")), 90}}},
		[](const QuakeScenario& S) { return S.dipDeg; }, [](QuakeScenario& S, double V) { S.dipDeg = V; }), 12);
	Put(More, When(Free, Shape));
	Put(More, Words([this, Plate] { return Plate() ? Say(TEXT("The plate is {0} below this place. Its shape, as mapped by the US Geological Survey, sets which way the fault runs and how steeply it slopes."), {Rough(Scene->Tremor().Quake().depthM())}) : FString(); }, 14, false, Soft), 12);
	Put(More, QuakeControl({.Label = Say(TEXT("Length that breaks")), .Tag = "Fault length", .Low = 1000, .High = 1600000, .bZero = true, .Units = kLength,
		.Format = [this](double V) { return Rough(V > 0 || !Scene.IsValid() ? V : Scene->Tremor().Quake().lengthM()); },
		.Note = [this, Now] { return Scene.IsValid() && Now().lengthM ? FString() : Say(TEXT("usual for its magnitude")); }},
		[](const QuakeScenario& S) { return S.lengthM.value_or(0); }, [](QuakeScenario& S, double V) { S.lengthM = V > 0 ? std::optional<double>(V) : std::nullopt; }), 12);
	Put(More, Coordinates(), 12);
	Put(Box, Expander(Say(TEXT("More settings")), Say(TEXT("Fewer settings")), "More", More), 16);
	Put(Box, SNew(SBox), 20);
	return Box;
}

// ---- Nuclear weapons -----------------------------------------------------------------------------------------

void SImpactPanel::ChangePlan(TFunctionRef<void(FImpactAttack::FPlan&)> Change)
{
	if (!Scene.IsValid())
		return;
	Mistake.Empty();
	FImpactAttack::FPlan Next = Scene->Attack().Plan();
	Change(Next);
	Scene->SetPlan(Next, false);
	if (Screen == EScreen::Setup && Rig() && Rig()->IsMap())
		Rig()->ShowMap(); // so that the rings stay in view
}

TSharedRef<SWidget> SImpactPanel::PlanControl(FControl Settings, TFunction<double(const FImpactAttack::FPlan&)> Read, TFunction<void(FImpactAttack::FPlan&, double)> Write)
{
	Settings.Read = [this, Read] { return Scene.IsValid() ? Read(Scene->Attack().Plan()) : 1.0; };
	Settings.Write = [this, Write](double V) { ChangePlan([&Write, V](FImpactAttack::FPlan& P) { Write(P, V); }); };
	Settings.Problem = [this, Write](double V) {
		FImpactAttack::FPlan Next = Scene->Attack().Plan();
		Write(Next, V);
		return FImpactAttack::Problem(Next);
	};
	return Control(MoveTemp(Settings));
}

TSharedRef<SWidget> SImpactPanel::WeaponSettings()
{
	using FPlan = FImpactAttack::FPlan;
	const auto Plan = [this]() -> const FPlan& { return Scene->Attack().Plan(); };
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Put(Box, PlanControl({.Label = Say(TEXT("Explosive power")), .Tag = "Yield", .Low = 0.01, .High = kNuclearMostKt, .Units = {{TEXT("kt"), 1}, {TEXT("mt"), 1000}, {TEXT("t"), 0.001}}, .Format = Yield,
		.Marks = {{Say(TEXT("smallest")), 0.02}, {Say(TEXT("Hiroshima")), 16}, {Say(TEXT("Tsar Bomba")), 50000}, {Say(TEXT("Sundial")), kNuclearMostKt}}},
		[](const FPlan& P) { return P.Weapon.yieldKt; }, [](FPlan& P, double V) { P.Weapon.yieldKt = V, P.Weapon.burstHeightM = FMath::Min(P.Weapon.burstHeightM, highestBurstM(V)); }), 18);
	const auto Giant = [this, Plan] { return Scene.IsValid() && Plan().Weapon.yieldKt > kNuclearGiantKt; };
	Put(Box, When(Giant, Words(Say(TEXT("Nothing this large was ever built. The largest bomb ever tested had 50 megatons. These numbers come from formulas and simulations.")), 14, false, Soft)), 6);

	const TSharedRef<SVerticalBox> Real = SNew(SVerticalBox);
	for (const NuclearPreset& P : nuclearPresets())
		if (!P.latitudeDeg)
			Put(Real, SNew(SButton).ButtonStyle(&FLook::Get().Row).IsFocusable(false).ContentPadding(FMargin(0, 7)).HAlign(HAlign_Fill).Cursor(EMouseCursor::Hand).Tag(FName(P.id))
				.OnClicked_Lambda([this, &P] {
					ChangePlan([&P](FPlan& Next) {
						const NuclearScenario Was = Next.Weapon;
						Next.Weapon = P.scenario;
						Next.Weapon.windMps = Was.windMps, Next.Weapon.windToDeg = Was.windToDeg, Next.Weapon.visibilityM = Was.visibilityM;
						Next.bBestHeight = true;
					});
					return FReply::Handled();
				})
				[ SNew(STextBlock).Text(FText::FromString(Say(P.name))).Font_Lambda([this, Plan, &P] { return Font(15, Scene.IsValid() && Plan().Weapon.yieldKt == P.scenario.yieldKt && Plan().Weapon.fissionShare == P.scenario.fissionShare); }).ColorAndOpacity(Ink) ]);
	Put(Real, Words(Say(TEXT("Exact explosive powers are secret. These are estimates by the Federation of American Scientists and others.")), 14, false, Soft), 6);
	Put(Box, Expander(Say(TEXT("Weapons in service today")), Say(TEXT("Close the list")), "Weapons", Real), 6);

	Put(Box, Words(Say(TEXT("Explodes")), 15, true), 18);
	const auto InAir = [this, Plan] { return Scene.IsValid() && (Plan().bBestHeight || Plan().Weapon.burstHeightM > 0); };
	Put(Box, Switch({{Say(TEXT("In the air")), [this] { ChangePlan([](FPlan& P) { P.bBestHeight = true; }); }, InAir},
		{Say(TEXT("On the ground")), [this] { ChangePlan([](FPlan& P) { P.bBestHeight = false, P.Weapon.burstHeightM = 0; }); }, [InAir] { return !InAir(); }}}), 8);
	Put(Box, When([Giant, InAir] { return Giant() && InAir(); }, Switch({{Say(TEXT("For its blast")), [this] { ChangePlan([](FPlan& P) { P.bBestHeight = true, P.bForHeat = false; }); }, [this, Plan] { return Scene.IsValid() && Plan().bBestHeight && !Plan().bForHeat; }},
		{Say(TEXT("For its heat")), [this] { ChangePlan([](FPlan& P) { P.bBestHeight = P.bForHeat = true; }); }, [this, Plan] { return Scene.IsValid() && Plan().bBestHeight && Plan().bForHeat; }}})), 8);
	Put(Box, Words([this, Plan, InAir, Giant] {
		return !Scene.IsValid() ? FString() : !InAir() ? Giant() ? Say(TEXT("Digs a crater, and throws radioactive dust around the whole world")) : Say(TEXT("Digs a crater, and the dust falls back as radioactive fallout")) : Plan().bBestHeight && Plan().bForHeat && Giant() ? Say(TEXT("{0} up, where it burns people furthest away"), {Metres(Plan().Weapon.burstHeightM)}) : Plan().bBestHeight ? Say(TEXT("{0} up, where it flattens the most houses"), {Metres(Plan().Weapon.burstHeightM)}) : Say(TEXT("{0} up"), {Metres(Plan().Weapon.burstHeightM)});
	}, 14, false, Soft), 6);

	const auto Fallout = [this] { return IsNuclear() && Scene->Attack().HasFallout(); };
	const TSharedRef<SVerticalBox> Winds = SNew(SVerticalBox);
	Put(Winds, PlanControl({.Label = Say(TEXT("Wind")), .Tag = "Wind", .Low = 0, .High = 50, .Step = 0.1, .Units = {{TEXT("km/h"), 1 / 3.6}, {TEXT("m/s"), 1}, {TEXT("mph"), 0.44704}}, .Format = [](double V) { return Exact(V * 3.6, 0) + TEXT("\u00A0km/h"); },
		.Note = [] { return Say(TEXT("carries the fallout")); }}, [](const FPlan& P) { return P.Weapon.windMps; }, [](FPlan& P, double V) { P.Weapon.windMps = V; }));
	Put(Winds, PlanControl({.Label = Say(TEXT("Blows towards")), .Tag = "Wind direction", .Low = 0, .High = 360, .Step = 1, .Units = kPlain, .Format = AngleOf,
		.Note = [this, Plan] { return Compass(Scene.IsValid() ? Plan().Weapon.windToDeg : 0); },
		.Marks = {{Say(TEXT("N")), 0}, {Say(TEXT("E")), 90}, {Say(TEXT("S")), 180}, {Say(TEXT("W")), 270}, {Say(TEXT("N")), 360}}}, [](const FPlan& P) { return P.Weapon.windToDeg; }, [](FPlan& P, double V) { P.Weapon.windToDeg = V; }), 10);
	Put(Box, When(Fallout, Winds), 16);

	Put(Box, PlanControl({.Label = Say(TEXT("How many bombs")), .Tag = "Count", .Low = 1, .High = FImpactAttack::MostWeapons, .Units = kPlain, .Format = [](double V) { return Exact(V, 0); },
		.Marks = {{Say(TEXT("one")), 1}, {Say(TEXT("a missile's load")), 6}, {Say(TEXT("for a big city")), 60}}}, [](const FPlan& P) { return static_cast<double>(P.Count); }, [](FPlan& P, double V) { P.Count = FMath::RoundToInt32(V); }), 16);
	Put(Box, PlaceSettings(), 10);

	const TSharedRef<SVerticalBox> More = SNew(SVerticalBox);
	const auto Height = [this](FName Tag, double Highest) {
		return PlanControl({.Label = Say(TEXT("Height of the explosion")), .Tag = Tag, .Low = 10, .High = Highest, .bZero = true, .Units = kLength, .Format = LengthOf},
			[](const FPlan& P) { return P.Weapon.burstHeightM; }, [](FPlan& P, double V) { P.Weapon.burstHeightM = V, P.bBestHeight = false; });
	};
	Put(More, When([Giant] { return !Giant(); }, Height("Height", kNuclearMaxBurstM)), 12);
	Put(More, When(Giant, Height("Height of a giant", kNuclearGiantBurstM)));
	Put(More, When([this, Plan] { return Scene.IsValid() && Plan().Count > 1; }, PlanControl({.Label = Say(TEXT("Distance between them")), .Tag = "Spacing", .Low = 100, .High = 100000, .bZero = true, .Units = kLength,
		.Format = [this](double V) { return Metres(V > 0 || !Scene.IsValid() ? V : Scene->Attack().SpacingM()); },
		.Note = [this, Plan] { return Scene.IsValid() && Plan().SpacingM > 0 ? FString() : Say(TEXT("side by side")); }}, [](const FPlan& P) { return P.SpacingM; }, [](FPlan& P, double V) { P.SpacingM = V; })), 12);
	Put(More, Coordinates(), 12);
	Put(Box, Expander(Say(TEXT("More settings")), Say(TEXT("Fewer settings")), "More", More), 16);
	Put(Box, SNew(SBox), 20);
	return Box;
}

TSharedRef<SWidget> SImpactPanel::WarSettings()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Put(Box, Words(Say(TEXT("None of these happened. They come from exercises and studies that are over 40 years old. Death counts use today's population.")), 15, false, Soft), 16);
	Put(Box, PlaceSettings(), 18);
	const std::vector<War>& All = FImpactAttack::Wars();
	const auto IsCity = [](const War& W) {
		for (const Burst& B : W.bursts)
			if (FMath::Abs(B.latitudeDeg - W.bursts[0].latitudeDeg) > 1)
				return false;
		return true;
	};
	bool bCities = false;
	for (int32 i = 0; i < static_cast<int32>(All.size()); ++i)
	{
		const War& W = All[i];
		if (!bCities && IsCity(W)) // these come last
		{
			bCities = true;
			Put(Box, Words(Say(TEXT("An attack on one city")), 17, true), 20);
		}
		double Megatons = 0;
		for (const Burst& B : W.bursts)
			Megatons += B.weapon.yieldKt / 1000;
		Put(Box, Choice(List(Say(W.name.c_str()), FString::FromInt(W.year)), Then(W.bursts.size() == 1 ? Say(TEXT("One weapon of {0}."), {Energy(Megatons)}) : Say(TEXT("{0} weapons, {1} in all."), {Num(static_cast<double>(W.bursts.size())), Energy(Megatons)}), Say(W.about.c_str())),
			[this, i] {
				ChangePlan([i](FImpactAttack::FPlan& P) { P.War = i; });
			}, FName(W.id.c_str()), [this, i] { return IsWar() && Scene->Attack().Plan().War == i; }), i == 0 ? 18 : 9);
	}
	Put(Box, SNew(SBox), 20);
	return Box;
}
