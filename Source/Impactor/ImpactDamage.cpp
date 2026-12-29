// The pages about the event itself: what it does and how far that reaches, and what the whole world notices of it.
#include "ImpactPanel.h"
#include "ImpactCore/Veil.h"

#include "ImpactChart.h"
#include "ImpactFigures.h"
#include "ImpactFluid.h"
#include "ImpactMap.h"
#include "ImpactMode.h"
#include "ImpactOcean.h"
#include "ImpactOverlay.h"
#include "ImpactScene.h"

#include "HAL/PlatformProcess.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SGridPanel.h"

using namespace impact;
using namespace ImpactText;
using namespace ImpactUi;

FString SImpactPanel::Tnt(double Mt)
{
	const double Times = 1000 * Mt / HiroshimaKt;
	return Times >= 1.5 ? Say(TEXT("{0} of TNT, {1} times the Hiroshima bomb"), {Energy(Mt), Big(TwoFigures(Times))}) : Say(TEXT("{0} of TNT"), {Energy(Mt)});
}

// The number that matters most, large, and in red once anybody dies. The loading screen has the short text.
TSharedRef<SWidget> SImpactPanel::DeathToll(FTest Kind, const FString& Label, FWords Short, TFunction<TOptional<double>()> Killed, FWords Note)
{
	const auto IsOn = [this, Kind] { return Scene.IsValid() && Screen == EScreen::Results && Kind(); };
	Firsts.Add({Kind, Say(TEXT("Killed")), MoveTemp(Short)});
	return When(IsOn, SNew(SBox).Padding(FMargin(0, 0, 0, 16))
		[ SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ Words(Label, 15, true) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)
			[ SNew(STextBlock).Tag("Death toll").Font(Font(34, true)).AutoWrapText(true).Visibility(EVisibility::HitTestInvisible)
				.ColorAndOpacity_Lambda([IsOn, Killed] { return FSlateColor(IsOn() && Killed().Get(0) >= 0.5 ? Bad : Ink); })
				.Text_Lambda([IsOn, Killed] {
					const TOptional<double> N = IsOn() ? Killed() : TOptional<double>();
					return FText::FromString(!N ? FString(TEXT("…")) : *N < 0.5 ? Say(TEXT("Nobody")) : *N < 10 ? Say(TEXT("A few people")) : Bare(TwoFigures(*N)));
				}) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[ Words([IsOn, Note] { return IsOn() ? Note() : FString(); }, 15, false, Soft) ] ]);
}

// Beside energies that people have heard of. Those of the bombs and of the dinosaurs' asteroid are the ones that the app itself
// uses. The sunlight is all that meets the Earth: 1361 W/m² (Kopp & Lean 2011) on a disc of its size.
TSharedRef<SWidget> SImpactPanel::EnergyLine(TFunction<double()> Mt, FName Tag)
{
	double Dinosaurs = 0;
	for (const Preset& P : presets())
		if (!FCStringAnsi::Strcmp(P.id, "chicxulub"))
			Dinosaurs = UE_DOUBLE_PI / 6 * P.scenario.densityKgM3 * FMath::Cube(P.scenario.diameterM) * FMath::Square(P.scenario.speedMps) / 2 / 4.184e15;
	const double Hour = 1361 * UE_DOUBLE_PI * FMath::Square(kEarthRadiusM) * 3600 / 4.184e15;
	return When([Mt] { return Mt() > 0; }, SNew(SBox).Padding(FMargin(0, 2, 0, 14))[ Ladder(Mt, {{HiroshimaKt / 1000, Say(TEXT("Hiroshima"))}, {50, Say(TEXT("Tsar Bomba"))}, {Hour, Say(TEXT("an hour of sunlight"))}, {Dinosaurs, Say(TEXT("the dinosaurs' asteroid"))}}, Tag) ]);
}

bool SImpactPanel::IsDeadly(Layer Of, double Value) const { return worst(Scene->DangersOf(Of), Value) != Harm::None; }

TSharedRef<SWidget> SImpactPanel::DamagePage()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	const TSharedRef<SVerticalBox> Rock = SNew(SVerticalBox), Bomb = SNew(SVerticalBox), Tremor = SNew(SVerticalBox), Shine = SNew(SVerticalBox), Fire = SNew(SVerticalBox), Gust = SNew(SVerticalBox);

	const FTest IsOne = [this] { return IsRock() && !IsComet(); }, IsBomb = [this] { return IsNuclear(); }, Shakes = [this] { return IsQuake(); }, Shines = [this] { return IsStar(); }, Erupts = [this] { return IsVolcano(); },
		Storms = [this] { return IsSolar(); };
	// ---- An asteroid. The formulas give way to the fluid simulation when it is running.
	const auto S = [this]() -> const Summary& { return Scene->Sim().summary(); };
	const auto Quick = [this](FWords Text) { return [this, Text] { return Scene->IsFluid() ? FString() : Text(); }; };
	Put(Rock, When([this] { return IsComet(); }, CometFacts()));
	Put(Rock, DeathToll(IsOne, Say(TEXT("Killed on the first day")), [this] {
		const TOptional<FImpactShare> All = Scene->KilledInAll();
		return !All ? Say(TEXT("counting…")) : Say(TEXT("{0} on the first day"), {About(All->Killed)});
	}, [this]() -> TOptional<double> {
		const TOptional<FImpactShare> All = Scene->KilledInAll();
		return All ? All->Killed : TOptional<double>();
	}, [this] {
		const TOptional<FImpactShare> All = Scene->KilledInAll();
		return !All || All->Killed < 1 ? FString() : Say(Scene->GetScenario().waterDepthM > 0 ? TEXT("Tsunamis, fires, hunger and cold would kill more later.") : TEXT("Fires, hunger and cold would kill more later."));
	}));
	Put(Rock, Early(IsOne, Say(TEXT("Energy")), [S] { return Tnt(S().entryEnergyMt); }));
	Put(Rock, EnergyLine([this, S] { return IsRock() && !IsComet() && Page == EPage::Damage ? S().entryEnergyMt : 0; }, "Energy of the impact"));
	Put(Rock, Fact(Say(TEXT("How often")), [this, S] { return IsComet() ? FString() : S().recurrenceYears > 4.5e9 ? Say(TEXT("not once since the Earth was young")) : Say(TEXT("an impact this big or bigger about every {0}, somewhere on Earth"), {Years(S().recurrenceYears)}); }));
	Put(Rock, Fact(Say(TEXT("Breaks up")), [S] { return S().breaksUp ? Say(TEXT("{0} up"), {Metres(S().breakupAltitudeM)}) : FString(); }));
	Put(Rock, Fact(Say(TEXT("Impact speed")), [S] { return S().outcome == Outcome::Crater ? Num(S().finalSpeedMps / 1000) + TEXT("\u00A0km/s") : FString(); }));
	Put(Rock, Fact(Say(TEXT("Hole in the sea")), Quick([S] { return S().waterCraterDiameterM > 0 ? Say(TEXT("{0} wide"), {Metres(TwoFigures(S().waterCraterDiameterM))}) : FString(); })));
	Put(Rock, Early(IsOne, Say(TEXT("Crater")), [this, S] {
		if (Scene->IsFluid())
		{
			const FluidProgress P = Scene->GetFluid()->Progress();
			const FString Widest = Metres(TwoFigures(P.widestCavityM));
			return P.widestCavityM <= 0 ? FString() : P.rimDiameterM > 0 ? Say(TEXT("opens to {0} wide, then settles at {1}"), {Widest, Metres(TwoFigures(P.rimDiameterM))}) : Say(TEXT("opens to {0} wide"), {Widest});
		}
		return S().craterDiameterM.best <= 0 ? Say(TEXT("none")) : Say(TEXT("{0} wide, {1} deep"), {Between(S().craterDiameterM, [](double V) { return Metres(TwoFigures(V)); }), Metres(TwoFigures(S().craterDepthM))});
	}));
	Put(Rock, Fact(Say(TEXT("Rock melted")), Quick([S] { return S().meltVolumeM3 > 1e5 ? Num(TwoFigures(S().meltVolumeM3 / 1e9)) + TEXT("\u00A0km³") : FString(); })));
	// Measured in the simulation, not predicted by a formula.
	const auto Fluid = [this](TFunction<FString(const FluidProgress&)> Text) {
		return [this, Text] {
			if (!Scene->IsFluid())
				return FString();
			const FluidProgress P = Scene->GetFluid()->Progress();
			return P.seconds > 0 ? Text(P) : FString();
		};
	};
	const auto Masses = [this](double Kg) {
		const double Times = TwoFigures(Kg / Scene->Sim().summary().massKg);
		return Times >= 0.95 && Times < 1.05 ? Say(TEXT("as much as the asteroid itself")) : Say(TEXT("{0} times the asteroid's own weight"), {Num(Times)});
	};
	Put(Rock, Fact(Say(TEXT("Rock falling back")), Fluid([Masses](const FluidProgress& P) { return Masses(P.fallingKg); })));
	Put(Rock, Fact(Say(TEXT("Rock lost to space")), Fluid([Masses](const FluidProgress& P) { return Masses(P.escapedKg); })));
	Put(Rock, Fact(Say(TEXT("Rock melted")), Fluid([Masses](const FluidProgress& P) { return Masses(P.meltedKg); })));
	Put(Rock, Fact(Say(TEXT("Rock vaporised")), Fluid([Masses](const FluidProgress& P) { return Masses(P.vaporisedKg); })));
	Put(Rock, Early(IsOne, Say(TEXT("Fireball")), Quick([S] { return S().fireballRadiusM > 0 ? Say(TEXT("{0} wide"), {Metres(TwoFigures(2 * S().fireballRadiusM))}) : FString(); })));
	Put(Rock, Early(IsOne, Say(TEXT("Earthquake")), [S] { return S().hasSeismic ? Say(TEXT("magnitude {0}"), {Between(S().seismicMagnitude, [](double V) { return Fixed(V, 1); })}) : FString(); }));

	// ---- Nuclear weapons. Rows about one weapon mean little when they are all different.
	const auto Each = [this](TFunction<FString(const NuclearSummary&)> Text) { return [this, Text] { return IsNuclear() && !IsWar() ? Text(Scene->Attack().Bomb().summary()) : FString(); }; };
	const auto Counted = [this](TFunction<FString(const Toll&)> Which) {
		return [this, Which] {
			const FImpactAttack::FReach* Reach = IsNuclear() ? Scene->Attack().Reach() : nullptr;
			return Reach && Reach->bPeople ? Which(Reach->Toll) : Say(TEXT("counting…"));
		};
	};
	Put(Bomb, Words([this] { return IsWar() ? Say(Scene->Attack().War()->about.c_str()) : FString(); }));
	Put(Bomb, When([this] { return IsWar(); }, SNew(SBox).HeightOverride(12)));
	Put(Bomb, DeathToll(IsBomb, Say(TEXT("Killed on the first day")), Counted([](const Toll& T) {
		return T.killedByDay > 1.1 * T.killed ? Say(TEXT("{0} at night, {1} on a sunny afternoon"), {About(T.killed), About(T.killedByDay)}) : About(T.killed);
	}), [this]() -> TOptional<double> {
		const FImpactAttack::FReach* Reach = IsNuclear() ? Scene->Attack().Reach() : nullptr;
		return Reach && Reach->bPeople ? Reach->Toll.killed : TOptional<double>();
	}, [this] {
		const FImpactAttack::FReach* Reach = IsNuclear() ? Scene->Attack().Reach() : nullptr;
		if (!Reach || !Reach->bPeople)
			return FString();
		const FString More = Say(TEXT("Without warning. Fallout and fires would kill more."));
		return Reach->Toll.killedByDay > 1.1 * Reach->Toll.killed ? Then(Say(TEXT("That is at night. On a sunny afternoon, with more people outdoors, it is {0}."), {About(Reach->Toll.killedByDay)}), More) : More;
	}));
	Put(Bomb, Early(IsBomb, Say(TEXT("Injured")), Counted([](const Toll& T) { return About(T.injured); })));
	Put(Bomb, Early(IsBomb, Say(TEXT("Energy")), [this] { return IsNuclear() ? Tnt(Scene->Attack().Strike().yieldMt()) : FString(); }));
	Put(Bomb, EnergyLine([this] { return IsNuclear() && Page == EPage::Damage ? Scene->Attack().Strike().yieldMt() : 0; }, "Energy of the bombs"));
	Put(Bomb, Fact(Say(TEXT("Weapons")), [this] {
		const int32 Count = IsNuclear() ? static_cast<int32>(Scene->Attack().Strike().bursts().size()) : 1;
		const double Last = IsNuclear() ? Scene->Attack().Strike().lastSeconds() : 0;
		return Count < 2 ? FString() : Last > 0 ? Say(TEXT("{0}, spread over {1}"), {Num(Count), Seconds(Last)}) : Say(TEXT("{0}, all at once"), {Num(Count)});
	}));
	Put(Bomb, Fact(Say(TEXT("Explodes")), [this] {
		return !IsNuclear() || IsWar() ? FString() : Scene->Attack().Plan().Weapon.burstHeightM <= 0 ? Say(TEXT("on the ground")) : Say(TEXT("{0} up"), {Metres(Scene->Attack().Plan().Weapon.burstHeightM)});
	}));
	Put(Bomb, Early(IsBomb, Say(TEXT("Fireball")), Each([](const NuclearSummary& M) { return Say(TEXT("{0} wide, and glows for {1}"), {Metres(TwoFigures(2 * M.fireballRadiusM)), Seconds(M.fadedSeconds)}); })));
	Put(Bomb, Fact(Say(TEXT("Crater")), Each([](const NuclearSummary& M) { return M.craterRadiusM.best > 0 ? Say(TEXT("{0} wide, {1} deep"), {Metres(TwoFigures(2 * M.craterRadiusM.best)), Metres(TwoFigures(M.craterDepthM.best))}) : Say(TEXT("none")); })));
	// The simulations behind the numbers of giant clouds (Tools/giant_cloud.cpp) end about 500 km out and 850 km up. The fireball of the test Teak
	// was slowed down by the magnetic field from 300 km up, which they know nothing of.
	static const auto AtLeast = [](double CloudTopM) { return Metres(1e5 * FMath::Clamp(FMath::FloorToInt32(CloudTopM / 1e5), 1, 3)); };
	Put(Bomb, Early(IsBomb, Say(TEXT("Mushroom cloud")), Each([](const NuclearSummary& M) {
		if (M.cloudThin)
			return Say(TEXT("hardly any. The hot air shoots more than {0} up, out of the atmosphere"), {AtLeast(M.cloudTopM)});
		if (M.cloudRadiusM > 400e3)
			return Say(TEXT("shoots more than {0} up, out of the atmosphere, and is more than {1} wide after {2}"), {AtLeast(M.cloudTopM), Metres(1e5 * FMath::Floor(M.cloudRadiusM / 5e4)), Seconds(M.cloudStableSeconds)});
		return Say(M.cloudLeaves ? TEXT("shoots {0} up, out of the atmosphere, and is {1} wide after {2}") : TEXT("rises to {0}, and is {1} wide after {2}"), {Metres(TwoFigures(M.cloudTopM)), Metres(TwoFigures(2 * M.cloudRadiusM)), Seconds(M.cloudStableSeconds)});
	})));
	Put(Bomb, ToScale([this] {
		TArray<FThing> Both;
		if (IsNuclear() && !IsWar() && Screen == EScreen::Results && Page == EPage::Damage && !Scene->Attack().Bomb().summary().cloudThin && Scene->Attack().Bomb().summary().cloudTopM < 3e5)
		{
			static const NuclearSummary Largest = [] { NuclearScenario Tsar; Tsar.yieldKt = 50000, Tsar.burstHeightM = 4000; return impact::Nuclear(Tsar).summary(); }();
			const NuclearSummary& M = Scene->Attack().Bomb().summary();
			Both = {{FThing::EShape::Cloud, M.cloudTopM, 2 * M.cloudHighestRadiusM, Say(TEXT("this cloud, {0}"), {Metres(TwoFigures(M.cloudTopM))}), true},
				M.cloudLeaves ? FThing{FThing::EShape::Cloud, Largest.cloudTopM, 2 * Largest.cloudRadiusM, Say(TEXT("Tsar Bomba"))} : BesideFor(M.cloudTopM)};
		}
		return Both;
	}, "Cloud to scale"), 4);
	Put(Bomb, SNew(SBox), 10);
	Put(Bomb, Early(IsBomb, Say(TEXT("Fallout")), Each([](const NuclearSummary& M) { return !M.makesFallout ? Say(TEXT("little, because the fireball stays clear of the ground")) : M.spreadsFallout ? Say(TEXT("all around the world. Nobody can say how much falls where")) : M.nearFalloutLimit ? Say(TEXT("some, perhaps heavy, downwind")) : Say(TEXT("heavy, downwind")); })));

	// ---- Earthquakes
	const auto Felt = [this](TFunction<FString(const FImpactQuake&)> Text) { return [this, Text] { return IsQuake() ? Text(Scene->Tremor()) : FString(); }; };
	const auto Toll = [this](TFunction<FString(const Quake::Deaths&)> Text) { return [this, Text] { return !IsQuake() ? FString() : Scene->Tremor().IsReachCurrent() ? Text(Scene->Tremor().Reach()->Deaths) : Say(TEXT("counting…")); }; };
	Put(Tremor, DeathToll(Shakes, Say(TEXT("Killed by the shaking")), Toll([](const Quake::Deaths& D) { return D.killed.best < 1 ? About(D.killed.best) : Say(TEXT("{0} by the shaking, or anything from {1} to {2}"), {About(D.killed.best), Many(TwoFigures(D.killed.low)), Many(TwoFigures(D.killed.high))}); }), [this]() -> TOptional<double> { return IsQuake() && Scene->Tremor().IsReachCurrent() ? Scene->Tremor().Reach()->Deaths.killed.best : TOptional<double>(); }, [this] {
		if (!IsQuake())
			return FString();
		const FImpactQuake& Q = Scene->Tremor();
		const FString More = Q.MovesSea() ? Say(TEXT("The tsunami would kill more. How many depends on who gets to high ground in time.")) : Say(TEXT("Fires and landslides could kill more."));
		return Q.IsReachCurrent() && Q.Reach()->Deaths.killed.best >= 1 ? Then(Say(TEXT("Or anything from {0} to {1}."), {Many(TwoFigures(Q.Reach()->Deaths.killed.low)), Many(TwoFigures(Q.Reach()->Deaths.killed.high))}), More) : More;
	}));
	Put(Tremor, Early(Shakes, Say(TEXT("Shaken hard")), Toll([](const Quake::Deaths& D) { return Say(TEXT("{0}, at strength 6 or more out of 12"), {About(D.shaken)}); })));
	Put(Tremor, Early(Shakes, Say(TEXT("Energy")), Felt([](const FImpactQuake& Q) { return Tnt(Q.Quake().energyJ() / 4.184e15); })));
	Put(Tremor, EnergyLine([this] { return IsQuake() && Page == EPage::Damage ? Scene->Tremor().Quake().energyJ() / 4.184e15 : 0; }, "Energy of the earthquake"));
	Put(Tremor, Early(Shakes, Say(TEXT("What breaks")), Felt([](const FImpactQuake& Q) { return Say(TEXT("a fault {0} long and {1} wide, within {2}"), {Rough(Q.Quake().lengthM()), Rough(Q.Quake().widthM()), Seconds(Q.Quake().seconds())}); })));
	Put(Tremor, Fact(Say(TEXT("It slips by")), Felt([](const FImpactQuake& Q) { return Say(TEXT("{0} on average, {1} at most"), {Rough(Q.Quake().slipM()), Rough(Q.Quake().mostSlipM())}); })));
	Put(Tremor, Fact(Say(TEXT("Starts")), Felt([](const FImpactQuake& Q) { return Say(TEXT("{0} down"), {Rough(Q.Quake().depthM())}); })));
	Put(Tremor, Early(Shakes, Say(TEXT("Sea floor")), Felt([](const FImpactQuake& Q) { return Q.MovesSea() ? Say(TEXT("rises or sinks by up to {0}"), {Rough(Q.Reach()->SeaFloorM)}) : FString(); })));
	Put(Tremor, Fact(Say(TEXT("Aftershocks")), Felt([](const FImpactQuake& Q) {
		// Down to a magnitude that people notice.
		const double Main = Q.Scenario().magnitude, Least = Main >= 7 ? 5 : 4, Day = aftershocks(Main, Least, 0, 86400), Year = aftershocks(Main, Least, 0, 365 * 86400.0);
		return Year < 1 ? FString() : Say(TEXT("about {0} of magnitude {1} or more on the first day, and {2} in all within a year"), {Num(FMath::RoundToDouble(TwoFigures(Day))), Num(Least), Num(FMath::RoundToDouble(TwoFigures(Year)))});
	})));

	// ---- Exploding stars
	const auto Lit = [this](TFunction<FString(const FImpactStar&)> Text) { return [this, Text] { return IsStar() ? Text(Scene->Shine()) : FString(); }; };
	const auto Share = [](double V) { return V < 0.0005 ? Say(TEXT("nothing that could be measured")) : V < 0.01 ? Percent(1) : Percent(FMath::RoundToInt32(100 * V)); };
	Put(Shine, Fact(Say(TEXT("Killed")), Lit([](const FImpactStar& S) { return S.Harms() ? Say(TEXT("not known. The harm comes slowly, through the sun, the harvests and the sea")) : Say(TEXT("nobody")); })));
	Put(Shine, Early(Shines, Say(TEXT("Ozone lost")), Lit([Share](const FImpactStar& S) { return !S.Harms() ? Say(TEXT("too little to matter")) : Say(TEXT("{0} worldwide, and {1} in the worst places"), {Share(S.Star().worstOfWorld()), Share(S.Star().worstAnywhere())}); })));
	Put(Shine, Early(Shines, Say(TEXT("Recovers after")), Lit([](const FImpactStar& S) { return S.Harms() ? Seconds(S.Star().recoveredSeconds()) : FString(); })));
	Put(Shine, Fact(Say(TEXT("Rays")), Lit([](const FImpactStar& S) {
		const double Rays = TwoFigures(S.Star().raysJm2());
		const FString Written = Rays >= 1000 ? Num(Rays / 1000) + TEXT("\u00A0kJ/m²") : Rays >= 1 ? Num(Rays) + TEXT("\u00A0J/m²") : Num(Rays * 1000) + TEXT("\u00A0mJ/m²");
		return Say(TEXT("{0}, within {1}"), {Written, Seconds(S.Scenario().seconds)});
	})));
	Put(Shine, Early(Shines, Say(TEXT("Brightness")), Lit([](const FImpactStar& S) {
		const std::optional<double> Moons = S.Star().fullMoons();
		return !Moons ? FString() : *Moons >= 1.5 ? Say(TEXT("{0} full moons, at its brightest"), {Num(TwoFigures(*Moons))}) : Say(TEXT("{0} of the full moon, at its brightest"), {Percent(FMath::Max(1, FMath::RoundToInt32(100 * *Moons)))});
	})));
	Put(Shine, Fact(Say(TEXT("How often")), Lit([](const FImpactStar& S) { return S.Star().yearsBetween() <= 0 ? Say(TEXT("nobody knows")) : Say(TEXT("one this near about every {0}"), {Years(S.Star().yearsBetween())}); })));
	Put(Shine, SNew(SBox), 8);
	Put(Shine, Words(Say(TEXT("A team at the University of Kansas worked out in detail what bursts of three strengths do to the ozone layer. This app uses their results and fills in what lies between. It leaves out the acid rain and the brown haze that follow.")), 14, false, Soft), 6);

	// ---- Storms from the Sun
	const auto Blown = [this](TFunction<FString(const SolarStorm&)> Text) { return [this, Text] { return IsSolar() ? Text(Scene->Solar().Storm()) : FString(); }; };
	const auto Tesla = [](double Nt) { return FString(TEXT("−")) + Num(TwoFigures(-Nt)) + TEXT("\u00A0nT"); };
	Put(Gust, Fact(Say(TEXT("Killed")), Blown([](const SolarStorm&) { return Say(TEXT("nobody by the storm itself. Long power cuts would kill, and that is not simulated")); })));
	Put(Gust, Early(Storms, Say(TEXT("Flare")), Blown([](const SolarStorm& S) { return Say(TEXT("class {0}"), {FlareClass(S.scenario().flareX)}); })));
	Put(Gust, Fact(Say(TEXT("Radio")), Blown([](const SolarStorm& S) { return S.radioSeconds() < 600 ? Say(TEXT("hardly disturbed")) : Say(TEXT("short-wave radio silent on the day side for {0}"), {Seconds(S.radioSeconds())}); })));
	Put(Gust, Early(Storms, Say(TEXT("Cloud")), Blown([](const SolarStorm& S) { return Say(TEXT("gets here after {0}, at {1}"), {Seconds(S.arrivalSeconds()), Num(TwoFigures(S.arrivalKmS())) + TEXT("\u00A0km/s")}); })));
	Put(Gust, Early(Storms, Say(TEXT("Storm")), Blown([Tesla](const SolarStorm& S) { const Range& Of = S.strongestNt(); return Of.best > -5 ? Say(TEXT("none, because the cloud points north")) : Say(TEXT("{0} on the Dst scale, or anything from {1} to {2}"), {Tesla(Of.best), Tesla(Of.low), Tesla(Of.high)}); })));
	Put(Gust, Fact(FString(), Blown([](const SolarStorm& S) { return S.strongestNt().best > -5 ? FString() : AsStrongAsQuebec(S.strongestNt().best / famousSolarStorms()[1].measuredNt); })));
	Put(Gust, Early(Storms, Say(TEXT("Lights overhead")), Blown([](const SolarStorm& S) { return Say(TEXT("down to {0}° from the magnetic equator, on both sides of it"), {FMath::RoundToInt32(S.lightsEdge(S.strongestNt().best))}); })));
	Put(Gust, Fact(Say(TEXT("How often")), Blown([](const SolarStorm& S) { return S.yearsBetween() <= 0 ? Say(TEXT("every few years")) : Say(TEXT("one this strong about every {0}"), {Years(S.yearsBetween())}); })));

	// Large cities, those where power lines are pulled hardest first.
	struct FShone
	{
		FString Name;
		const FImpactPlaces::FPlace* Place;
		double Lights, Volts;
	};
	struct FShoneAll
	{
		uint32 Of = 0;
		TArray<FShone> All;
	};
	constexpr int32 MostShone = 14;
	const auto Under = [this, Kept = MakeShared<FShoneAll>()]() -> const TArray<FShone>& {
		const FImpactPlaces* Places = FImpactPlaces::Get();
		if (IsSolar() && Screen == EScreen::Results && Page == EPage::Damage && Places && Kept->Of != Scene->Solar().Version())
		{
			Kept->Of = Scene->Solar().Version();
			Kept->All.Reset();
			const SolarStorm& S = Scene->Solar().Storm();
			for (const FImpactPlaces::FPlace& P : Places->All()) // the largest come first
				if (P.People < 1000000)
					break;
				else if (const double High = S.lightsDeg(P.LatitudeDeg, P.LongitudeDeg, S.strongestNt().best); High >= 10 && !Kept->All.ContainsByPredicate([&P](const FShone& Other) { return P.IsNeighbour(*Other.Place); }))
					Kept->All.Add({Places->Shown(P), &P, High, S.voltsPerKm(P.LatitudeDeg, P.LongitudeDeg).best});
			Kept->All.StableSort([](const FShone& A, const FShone& B) { return A.Volts > B.Volts; });
			Kept->All.SetNum(FMath::Min(Kept->All.Num(), MostShone));
		}
		return Kept->All;
	};
	const TSharedRef<SGridPanel> Shone = SNew(SGridPanel).FillColumn(0, 1.4f).FillColumn(1, 1).FillColumn(2, 1.1f);
	for (int32 Line = 0; Line <= MostShone; ++Line)
		for (int32 Column = 0; Column < 3; ++Column)
			Shone->AddSlot(Column, Line).Padding(0, 0, 4, Line == 0 ? 6 : 0)[ Words([Under, Line, Column] {
				if (Line == 0)
					return Column == 0 ? Say(TEXT("City")) : Column == 1 ? Say(TEXT("Lights")) : Say(TEXT("Power lines"));
				const TArray<FShone>& All = Under();
				return !All.IsValidIndex(Line - 1) ? FString() : Column == 0 ? All[Line - 1].Name : Write(Column == 1 ? Layer::Lights : Layer::Power, Column == 1 ? All[Line - 1].Lights : All[Line - 1].Volts);
			}, 14, false, Line == 0 || Column == 0 ? Soft : Ink) ];
	Put(Gust, When([Under] { return !Under().IsEmpty(); }, SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Words(Say(TEXT("Cities where it is strongest")), 17, true) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 3, 0, 0)[ Words([this] { return Say(TEXT("How high the lights reach if it is dark there, and the voltage along each kilometre of power line. In Quebec in 1989 it was about {0}, by the same sums."), {Write(Layer::Power, SolarStorm(famousSolarStorms()[1].scenario).voltsPerKm(46.8, -71.2).best)}); }, 14, false, Soft) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[ Shone ]), 16);
	Put(Gust, Words(Say(TEXT("Such a storm also disrupts satellites and navigation. That is not simulated, nor is how long power stays off.")), 14, false, Soft), 14);

	// ---- Volcanoes
	using FVent = FImpactVolcano::FKnown;
	const auto Vented = [this](TFunction<FString(const FVent&)> Text) { return [this, Text] { return IsVolcano() && Scene->Vent().Known() ? Text(*Scene->Vent().Known()) : FString(); }; };
	const auto Counts = [this](TFunction<FString(const VolcanoToll&)> Text) { return [this, Text] { return !IsVolcano() ? FString() : Scene->Vent().Known() && Scene->Vent().Known()->bPeople ? Text(Scene->Vent().Known()->Toll) : Say(TEXT("counting…")); }; };
	const auto Km2 = [](double M2) { return Many(TwoFigures(M2 / 1e6)) + TEXT("\u00A0km²"); };
	Put(Fire, DeathToll(Erupts, Say(TEXT("Killed if nobody leaves")), Counts([](const VolcanoToll& T) { return T.killed.high < 1 ? Say(TEXT("nobody")) : Say(TEXT("{0} if nobody leaves, or anything from {1} to {2}"), {About(T.killed.best), Many(TwoFigures(T.killed.low)), Many(TwoFigures(T.killed.high))}); }), [this]() -> TOptional<double> { return IsVolcano() && Scene->Vent().Known() && Scene->Vent().Known()->bPeople ? Scene->Vent().Known()->Toll.killed.best : TOptional<double>(); }, Counts([](const VolcanoToll& T) {
		return T.killed.high < 1 ? FString() : Say(TEXT("Or anything from {0} to {1}."), {Many(TwoFigures(T.killed.low)), Many(TwoFigures(T.killed.high))});
	})));
	Put(Fire, Fact(FString(), Counts([](const VolcanoToll& T) { return T.killed.best < 1 ? FString() : Say(TEXT("{0} in the glowing flows, and {1} under collapsing roofs"), {Many(TwoFigures(T.inFlows)), Many(TwoFigures(T.underRoofs))}); })));
	Put(Fire, Fact(FString(), Vented([](const FVent& V) { return Then(Say(TEXT("Volcanoes usually give warning signs before a large eruption, so that people can get away.")), V.Volcano->eruption.coldestWorld().best >= 0.5 ? Say(TEXT("Hunger after lost harvests could kill far more.")) : FString()); })));
	Put(Fire, Early(Erupts, Say(TEXT("Molten rock")), Vented([](const FVent& V) {
		const double Km3 = V.Volcano->eruption.scenario().magmaKm3, Times = Km3 / famousEruptions().front().scenario.magmaKm3;
		const FString Size = Num(ThreeFigures(Km3)) + TEXT("\u00A0km³");
		return Times < 1.5 ? Size : Say(TEXT("{0}, {1} times as much as Pinatubo in 1991"), {Size, Num(TwoFigures(Times))});
	})));
	Put(Fire, Early(Erupts, Say(TEXT("Ash cloud")), Vented([](const FVent& V) { return Say(TEXT("rises to {0}"), {Rough(V.Volcano->eruption.columnM())}); })));
	Put(Fire, Fact(Say(TEXT("Ash")), Vented([Km2](const FVent& V) { const double M2 = V.Volcano->ash.areaM2(10); return M2 <= 0 ? FString() : Say(TEXT("1 cm or more on {0}"), {Km2(M2)}); })));
	Put(Fire, Fact(FString(), Counts([](const VolcanoToll& T) { return T.ashPeople < 1 ? FString() : Say(TEXT("where {0} live"), {About(T.ashPeople)}); })));
	Put(Fire, Fact(Say(TEXT("Glowing flows")), Vented([Km2](const FVent& V) { const Eruption& E = V.Volcano->eruption; return E.flowsM2().best <= 0 ? Say(TEXT("no glowing flows")) : Say(TEXT("bury {0}, and run for up to {1}"), {Km2(E.flowsM2().best), Rough(E.flowsReachM().best)}); })));
	Put(Fire, Fact(Say(TEXT("Haze")), Vented([](const FVent& V) { const double Mt = V.Volcano->eruption.scenario().sulphurMt; return Mt <= 0 ? FString() : Say(TEXT("from {0} of sulphur dioxide"), {Tonnes(TwoFigures(Mt) * 1e9)}); })));
	Put(Fire, Early(Erupts, Say(TEXT("Cold")), Vented([](const FVent& V) { const Eruption& E = V.Volcano->eruption; return E.coldestWorld().best < 0.05 ? Say(TEXT("too little to notice")) : Say(TEXT("{0} colder all over the world on average, after {1}"), {Degrees(E.coldestWorld().best, false), Seconds(E.coldestSeconds())}); })));
	Put(Fire, Fact(Say(TEXT("How often")), Vented([](const FVent& V) {
		const Eruption& E = V.Volcano->eruption;
		const double Between = E.yearsBetween();
		return Between <= 0 ? Say(TEXT("several every year, somewhere on Earth")) : Say(E.scenario().magmaKm3 > Eruption::kCountedKm3 ? TEXT("less than once in {0}, somewhere on Earth") : TEXT("an eruption this big or bigger about every {0}, somewhere on Earth"), {Years(Between)});
	})));

	// The largest cities that get ash, those with the most of it first.
	struct FDusty
	{
		FString Name;
		const FImpactPlaces::FPlace* Place;
		double Metres, Begins;
	};
	struct FDustyAll
	{
		uint32 Of = 0;
		TArray<FDusty> All;
	};
	constexpr int32 MostCities = 12;
	const auto Cities = [this, Kept = MakeShared<FDustyAll>()]() -> const TArray<FDusty>& {
		const FVent* Known = IsVolcano() && Screen == EScreen::Results && Page == EPage::Damage ? Scene->Vent().Known() : nullptr;
		const FImpactPlaces* Places = FImpactPlaces::Get();
		if (Known && Places && Kept->Of != Known->Of)
		{
			Kept->Of = Known->Of;
			Kept->All.Reset();
			for (const FImpactPlaces::FPlace& P : Places->All()) // the largest come first
				if (const double Deep = Known->Volcano->ash.kgPerM2(P.LatitudeDeg, P.LongitudeDeg).best / AshFall::kDensity; Deep >= 0.001 && !Kept->All.ContainsByPredicate([&P](const FDusty& Other) { return P.IsNeighbour(*Other.Place); }))
					if (Kept->All.Add({Places->Shown(P), &P, Deep, Known->Volcano->ash.secondsAt(P.LatitudeDeg, P.LongitudeDeg, 0.02)}) == MostCities - 1)
						break;
			Kept->All.Sort([](const FDusty& A, const FDusty& B) { return A.Metres > B.Metres; });
		}
		return Kept->All;
	};
	const TSharedRef<SGridPanel> Dusty = SNew(SGridPanel).FillColumn(0, 1.5f).FillColumn(1, 1).FillColumn(2, 1.1f);
	for (int32 Line = 0; Line <= MostCities; ++Line)
		for (int32 Column = 0; Column < 3; ++Column)
		{
			const TSharedRef<STextBlock> Here = Words([Cities, Line, Column] {
				if (Line == 0)
					return Column == 0 ? Say(TEXT("City")) : Column == 1 ? Say(TEXT("Depth of ash")) : Say(TEXT("Begins after"));
				const TArray<FDusty>& All = Cities();
				return !All.IsValidIndex(Line - 1) ? FString() : Column == 0 ? All[Line - 1].Name : Column == 1 ? Rough(All[Line - 1].Metres) : Seconds(All[Line - 1].Begins);
			}, 14, false, Line == 0 || Column == 0 ? Soft : Ink);
			Dusty->AddSlot(Column, Line).Padding(0, 0, 4, Line == 0 ? 6 : 0)[ Line && Column == 1 ? RedIf([this, Cities, Line] { return Cities().IsValidIndex(Line - 1) && IsDeadly(Layer::Ash, Cities()[Line - 1].Metres); }, Here) : Here ];
		}
	Put(Fire, When([Cities] { return !Cities().IsEmpty(); }, SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Words(Say(TEXT("Ash on large cities")), 17, true) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[ Dusty ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[ RedMeans() ]), 16);

	Put(Box, When([this] { return IsVolcano(); }, Fire));
	Put(Box, When([this] { return IsSolar(); }, Gust));
	Put(Box, When([this] { return IsPass(); }, PassPage()));
	Put(Box, When([this] { return IsStill(); }, StillPage()));
	Put(Box, When([this] { return IsSunlight(); }, SunlightPage()));
	Put(Box, When([this] { return IsMoon(); }, MoonPage()));
	Put(Box, When([this] { return IsRock(); }, Rock));
	Put(Box, When([this] { return IsNuclear(); }, Bomb));
	Put(Box, When([this] { return IsStar(); }, Shine));
	Put(Box, When([this] { return IsQuake(); }, Tremor));

	Put(Box, When([this] { return Scene.IsValid() && Screen == EScreen::Results && !Scene->Zones().empty(); }, SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Words(Say(TEXT("How far it reaches")), 17, true) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 3, 0, 8)[ Words([this] { return IsQuake() ? Say(TEXT("Tick what to show on the map. Distances are from the nearest part of the fault.")) : IsWar() ? Say(TEXT("Tick what to show on the map. Distances are from the centre of the explosion that reaches furthest.")) : Say(TEXT("Tick what to show on the map. Distances are from the centre.")); }, 14, false, Soft) ]
		+ SVerticalBox::Slot().AutoHeight()[ RingList() ]), 22);
	Put(Box, WarNotes());
	Put(Box, Words([this, S] {
		if (!Scene.IsValid() || Screen != EScreen::Results || IsWar() || IsStar() || IsSolar() || IsEverywhere())
			return FString();
		if (IsVolcano())
			return Say(TEXT("The ash is spread by the month's usual winds, averaged over many days. On any single day it would fall in a narrower strip and lie deeper."));
		if (IsQuake())
			return Say(TEXT("Real shaking changes from street to street with the soil, and houses are only known as an average for each country. One earthquake can be several times deadlier than another of the same magnitude."));
		if (IsRock() && Scene->IsFluid())
			return Say(TEXT("The crater's final shape comes from the simulation too. Details smaller than {0} are not reliable."), {Metres(TwoFigures(2 * Scene->GetFluid()->Progress().spacingM))});
		FString Text;
		for (const std::string& Line : IsNuclear() ? Scene->Attack().Bomb().summary().notes : S().notes)
			Text += (Text.IsEmpty() ? TEXT("") : TEXT("\n")) + Say(Line.c_str());
		return Text;
	}, 14, false, Soft), 18);
	return Box;
}

// Every ring with its distance and the people inside it.
TSharedRef<SWidget> SImpactPanel::RingList()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	const auto Furthest = [this] {
		double Most = 0;
		if (Scene.IsValid())
			for (const Zone& Z : Scene->Zones())
				Most = FMath::Max(Most, Z.radiusM);
		return Most;
	};
	Put(Box, Words([this, Furthest] { return Scene.IsValid() && Screen == EScreen::Results && HasHome() && Scene->ObserverM <= Furthest() ? Say(TEXT("The yellow line is where you are.")) : FString(); }, 14, false, Soft));
	Put(Box, Words([this] {
		const TOptional<Layer> Now = Scene.IsValid() && Screen == EScreen::Results ? Scene->GetOverlay()->Chosen : TOptional<Layer>();
		return Now ? Say(TEXT("The map is coloured by something else now: {0}. Tick a line to see its ring again."), {NameOf(*Now, Scene->GetEvent())}) : FString();
	}, 14, false, Soft), 4);
	Put(Box, SNew(SBox), 6);
	for (int32 i = 0; i < 20; ++i)
	{
		const auto Ring = [this, i]() -> const Zone* {
			if (!Scene.IsValid())
				return nullptr;
			const std::vector<Zone>& All = Scene->Zones();
			return i < static_cast<int32>(All.size()) ? &All[i] : nullptr;
		};
		Put(Box, When([Ring] { return Ring() != nullptr; }, SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ Rule() ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)
			[ SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()[ ImpactUi::Tick([Ring] { return Ring() ? Say(Ring()->name) : FString(); }, [this, Ring] {
					if (Ring() && Scene->bShowRings)
						Scene->SwitchRing(*Ring());
					Scene->bShowRings = true;
					// To see them, in place of whatever colours the map.
					Scene->GetOverlay()->Chosen.Reset();
					if (Rig() && !Rig()->IsMap())
						Rig()->ShowMap();
				}, [this, Ring] { return Ring() && Scene->bShowRings && Scene->IsRingOn(*Ring()); }, FName(FString::Printf(TEXT("Ring %d"), i + 1)), [Ring] { return Ring() ? RingColour(Ring()->kind) : Ink; }) ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)[ SNew(STextBlock).Font(Font(15, true)).ColorAndOpacity(Ink).Visibility(EVisibility::HitTestInvisible).Text_Lambda([this, Ring] { return FText::FromString(Ring() ? Scene->ReachOf(*Ring()) : FString()); }) ] ]
			+ SVerticalBox::Slot().AutoHeight().Padding(27, 0, 0, 5)
			[ ImpactUi::Reach([this, Ring, Furthest] { return Ring() && Page == EPage::Damage && Furthest() > 0 ? Ring()->radiusM / Furthest() : 0; }, [Ring] { return Ring() ? RingColour(Ring()->kind) : Ink; },
				[this, Furthest] { return Page == EPage::Damage && HasHome() && Scene->ObserverM <= Furthest() ? Scene->ObserverM / Furthest() : -1; }) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(27, 0, 0, 8)
			[ Words([this, Ring, i] {
				const TOptional<double> People = Ring() ? Scene->PeopleIn(i) : TOptional<double>();
				if (!People)
					return FString();
				const TOptional<FImpactShare> Killed = Scene->KilledIn(i);
				const bool bYou = !Scene->GetHome().Name.IsEmpty() && (!IsRock() || IsComet() ? IsHit(*Ring()) : Scene->ObserverM <= Scene->EdgeOf(*Ring(), Scene->ObserverBearing()));
				const FString Who = *People < 0.5 ? Say(TEXT("Nobody lives there.")) : *People < 9.5 ? Say(bYou ? TEXT("Hardly anybody lives there, but you do.") : TEXT("Hardly anybody lives there."))
					: Say(bYou ? TEXT("{0} people live there, and you.") : TEXT("{0} people live there."), {Many(TwoFigures(*People))});
				const FString Share = Killed ? Killed->Text() : FString();
				const TOptional<FImpactShare> Edge = Share.IsEmpty() ? TOptional<FImpactShare>() : Scene->KilledNearEdge(i);
				const FString There = Edge ? Edge->Text() : Share;
				const FString Die = !Killed || *People < 9.5 ? FString() : Share.IsEmpty() ? (Killed->Killed < 1.5 ? Say(TEXT("None of them die.")) : Say(TEXT("About {0} of them die."), {Bare(TwoFigures(Killed->Killed))}))
					: There == Share ? Say(TEXT("{0} die."), {Upper(Share)}) : There.IsEmpty() ? Say(TEXT("{0} die, but near the edge hardly anybody."), {Upper(Share)}) : Say(TEXT("{0} die, and near the edge {1}."), {Upper(Share), There});
				const FString When = Ring()->kind == ZoneKind::Fallout ? Say(TEXT("Radiation dose over {0} in the first day."), {Say(Ring()->limit)}) : Ring()->kind == ZoneKind::Radiation ? Say(TEXT("Within the first minute."))
					: Ring()->seconds >= 1 ? Say(TEXT("After {0}."), {Seconds(Ring()->seconds)}) : FString();
				const FString Out = Who;
				return Then(Then(Out, Die), When);
			}, 14, false, Soft) ]));
	}
	Put(Box, Rule());
	return Box;
}

TSharedRef<SWidget> SImpactPanel::WarNotes()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	const auto Add = [this, &Box](const FString& Title, std::string War::*Field) {
		Put(Box, Words(Title, 17, true), 20);
		Put(Box, Words([this, Field] { return IsWar() ? Say((Scene->Attack().War()->*Field).c_str()) : FString(); }, 15, false, Soft), 4);
	};
	Add(Say(TEXT("What the plan says")), &War::documented);
	Add(Say(TEXT("What we had to assume")), &War::assumed);
	Put(Box, Words([this] { return !IsWar() || Scene->Attack().War()->assumed == "Nothing." ? FString() : Say(TEXT("Where the plan does not say, bombs explode at the height that flattens the most houses. When several bombs hit one place, they are spread out until their circles of destruction touch.")); }, 15, false, Soft), 8);
	Add(Say(TEXT("Where it comes from")), &War::source);
	Put(Box, Link(Say(TEXT("Read the source")), [this] { if (IsWar()) FPlatformProcess::LaunchURL(UTF8_TO_TCHAR(Scene->Attack().War()->link.c_str()), nullptr, nullptr); }, "Source"), 6);
	return When([this] { return IsWar(); }, Box);
}

// ---- The whole world -----------------------------------------------------------------------------------------

TSharedRef<SWidget> SImpactPanel::WorldPage()
{
	const TSharedRef<SVerticalBox> Whole = SNew(SVerticalBox), Box = SNew(SVerticalBox);
	const auto Around = [this] { return IsRock() ? Scene->GetAir() : nullptr; };
	const auto Fluid = [this] { return Scene.IsValid() && Scene->IsFluid(); };

	Put(Box, When([this] { return IsComet(); }, SNew(SBox).Padding(FMargin(0, 0, 0, 16))[ Words([this] { return IsComet() ? Say(IsDark() ? TEXT("The numbers for the first day are those of piece {0} alone. The years after are those of the whole comet.") : TEXT("These numbers are those of piece {0} alone."), {Scene->Comet().Shown + 1}) : FString(); }, 15, false, Soft) ]));
	Put(Box, Words(Say(TEXT("The air all over the world")), 15, true));
	Put(Box, Words([this, Around, Fluid] {
		if (!IsRock())
			return FString();
		const std::shared_ptr<const Air> A = Around();
		const double Warming = A ? Planet(A).AirK.Value - kCalmAirK : Scene->Sim().summary().mostAirWarmingK;
		return Fluid() && !A ? TEXT("…") : Warming < 0.05 ? Say(TEXT("No warmer")) : Degrees(Warming);
	}, 34, true), 2);
	Put(Box, Words([this, Around, Fluid] {
		if (!IsRock())
			return FString();
		if (const std::shared_ptr<const Air> A = Around(); A && Planet(A).AirK.Value - kCalmAirK >= 0.05)
			return Say(TEXT("on average, {0} after the impact. That makes {1} instead of {2}."), {Seconds(Planet(A).AirK.Seconds), Celsius(kWorldC + Planet(A).AirK.Value - kCalmAirK), Celsius(kWorldC)});
		return Fluid() && !Around() ? Say(TEXT("The simulation has not got that far yet.")) : Around() || Scene->Sim().summary().mostAirWarmingK < 0.05 ? Say(TEXT("This impact is too small to warm the world's air."))
			: Say(TEXT("at most, if all the impact's energy went into the air."));
	}, 15, false, Soft), 2);
	const TSharedRef<SVerticalBox> Day = SNew(SVerticalBox);
	Put(Day, Switch({{Say(TEXT("Temperature")), [this] { WorldChart = 0; }, [this] { return WorldChart == 0; }}, {Say(TEXT("Strongest wind")), [this] { WorldChart = 1; }, [this] { return WorldChart == 1; }, Fluid}, {Say(TEXT("Heat")), [this] { WorldChart = 2; }, [this] { return WorldChart == 2; }}}, false));
	Put(Day, SNew(SDayChart).Tag("Day everywhere").Scene(Scene).Series([this, Fluid]() -> SDayChart::FSeries {
		const int32 Which = Fluid() || WorldChart == 2 ? WorldChart : 0;
		const std::shared_ptr<const Air> Of = Scene->GetAir();
		if (!Of)
			return {};
		return {HashCombine(GetTypeHash(Which), GetTypeHash(Of.get())), Of->until(), [Which, Of](double At) {
			const std::optional<World> W = Of->worldAt(At);
			return !W ? std::numeric_limits<double>::quiet_NaN() : Which == 0 ? W->airK - kCalmAirK : Which == 1 ? W->windMps * 3.6 : W->groundFluxWm2;
		}, [Which](double V) { return Which == 0 ? (V == 0 ? Say(TEXT("before")) : Degrees(V)) : Which == 1 ? Num(V) + TEXT("\u00A0km/h") : Heat(V); }, Which == 0 ? 0.1 : 1e-6, nullptr, false, nullptr,
			SDayChart::FSeries::MarksOf(Scene->DangersOf(Which == 0 ? Layer::Warming : Which == 1 ? Layer::Wind : Layer::SkyHeat), Which == 1 ? 3.6 : 1)};
	}), 10);
	Put(Day, Words([this] { return WorldChart == 2 ? Say(TEXT("Heat reaching the ground from glowing debris and hot air. Averaged over day, night and the whole Earth, sunshine is 0.2 kW/m².")) : Say(TEXT("This is only the first day.")); }, 14, false, Soft), 8);
	Put(Box, When([this, Around] { return Around() && (Planet(Around()).AirK.Value - kCalmAirK >= 0.05 || Planet(Around()).HeatWm2.Value >= 20); }, Day), 14); // or the lines would be flat
	Put(Box, When([this, Around] { return Around() && Planet(Around()).AirK.Value - kCalmAirK >= 0.05; }, Small(Say(TEXT("See where it gets warmest")), [this] {
		Scene->GetOverlay()->Chosen = Layer::Warming;
		Scene->GetOverlay()->bNow = false;
		if (Rig())
			Rig()->ShowMap();
	}, "Warmest")), 12);
	Put(Box, When([this] { return IsDark(); }, DarkPage()), 24);
	Put(Box, When([this] { return IsRock() && impact::seaBoilsAway(Scene->Sim().summary().entryEnergyJ); }, SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Words(Say(TEXT("The sea boils away")), 17, true) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[ Words(Say(TEXT("Half the energy of this impact could turn the whole sea into steam, leaving none for a tsunami to cross.")), 15, false, Soft) ]), 24);
	Put(Box, When([this] { return IsRock() && impact::steamsUp(Scene->Sim().summary().entryEnergyJ); }, SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Words(Say(TEXT("The years after")), 17, true) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[ Words(Say(TEXT("This impact has enough energy to boil off more sea water than the whole atmosphere weighs. What follows is not simulated.")), 15, false, Soft) ]), 24);

	// The same impact felt from further and further away.
	Put(Box, Words(Say(TEXT("Worst effects by distance")), 17, true), 24);
	const TSharedRef<SGridPanel> Grid = SNew(SGridPanel).FillColumn(4, 1); // each as wide as what is in it, because the words differ in length between languages
	const auto Cell = [&](int32 Column, int32 Line, FWords Text, TFunction<bool()> Kills = nullptr) {
		const TSharedRef<STextBlock> Here = Words([this, Text] { return Scene.IsValid() && Page == EPage::World && IsRock() ? Text() : FString(); }, 13, false, Line == 0 || Column == 0 ? Soft : Ink);
		if (Kills)
			RedIf([this, Kills] { return Scene.IsValid() && Page == EPage::World && IsRock() && Kills(); }, Here);
		Here->SetAutoWrapText(Line == 0); // or a line would end inside km/h
		Grid->AddSlot(Column, Line).Padding(0, 0, Column < 4 ? 8 : 0, 6)[ Here ];
	};
	const TCHAR* Heads[] = {TEXT("Distance"), TEXT("Pressure"), TEXT("Wind"), TEXT("Warming"), TEXT("Shaking")};
	for (int32 i = 0; i < UE_ARRAY_COUNT(Heads); ++i)
		Cell(i, 0, [Text = Heads[i]] { return Say(Text); });
	for (int32 i = 0; i < UE_ARRAY_COUNT(TableM); ++i)
	{
		const double Far = TableM[i];
		// From the simulated air when there is some, otherwise from the formulas.
		const auto Either = [this, Around, i, Far](TFunction<FString(const Outlook&)> Simulated, TFunction<FString(const Effects&)> Quick, bool bFirst = false) {
			return [this, Around, i, Far, Simulated, Quick, bFirst] {
				if (!Scene->IsFluid())
					return Quick(Scene->Sim().effectsAt(Far));
				const std::shared_ptr<const Air> A = Around();
				return !A ? FString(TEXT("…")) : Planet(A).Far[i].airK.value == 0 ? bFirst ? Say(TEXT("buried")) : FString(TEXT("–")) : Simulated(Planet(A).Far[i]);
			};
		};
		// Down to the last distance at which somebody could notice something.
		const auto Calm = [this, Around, i, Far] {
			const Effects E = Scene->Sim().effectsAt(Far);
			const bool bShakes = Scene->Sim().summary().hasSeismic && E.shakingIntensity >= 1.5;
			const std::shared_ptr<const Air> A = Scene->IsFluid() ? Around() : nullptr;
			return !bShakes && (Scene->IsFluid() ? A && Planet(A).Far[i].airK.value > 0 && Planet(A).Far[i].overpressurePa.value < kHeardPa && Planet(A).Far[i].airK.value - kCalmAirK < 0.05
				: E.overpressurePa < kHeardPa && E.airWarmingK < 0.05);
		};
		// Where it is enough to kill, by the same limits as those on the maps.
		const auto Deadly = [this, Around, i, Far](Layer Of, double (*Simulated)(const Outlook&), double (*Quick)(const Effects&)) {
			return [this, Around, i, Far, Of, Simulated, Quick] {
				const std::shared_ptr<const Air> A = Scene->IsFluid() ? Around() : nullptr;
				return (!Scene->IsFluid() || A) && IsDeadly(Of, A && Simulated ? Simulated(Planet(A).Far[i]) : Quick(Scene->Sim().effectsAt(Far)));
			};
		};
		const auto Unless = [Calm](FWords Text) { return [Calm, Text] { return Calm() ? FString() : Text(); }; };
		Cell(0, i + 1, Unless([Far] { return Kilometres(Far); }));
		Cell(1, i + 1, Unless(Either([](const Outlook& O) { return Pressure(O.overpressurePa.value); }, [](const Effects& E) { return Pressure(E.overpressurePa); }, true)), Deadly(Layer::Pressure, [](const Outlook& O) { return O.overpressurePa.value; }, [](const Effects& E) { return E.overpressurePa; }));
		Cell(2, i + 1, Unless(Either([](const Outlook& O) { return Wind(O.windMps.value); }, [](const Effects& E) { return Wind(E.windMps); })), Deadly(Layer::Wind, [](const Outlook& O) { return O.windMps.value; }, [](const Effects& E) { return E.windMps; }));
		Cell(3, i + 1, Unless(Either([](const Outlook& O) { return Degrees(O.airK.value - kCalmAirK); }, [](const Effects& E) { return E.airWarmingK > 0 ? Degrees(E.airWarmingK) : FString(TEXT("–")); })), Deadly(Layer::Warming, [](const Outlook& O) { return O.airK.value - kCalmAirK; }, [](const Effects& E) { return E.airWarmingK; }));
		Cell(4, i + 1, Unless([this, Far] { return Scene->Sim().summary().hasSeismic ? FString::Printf(TEXT("%.0f"), Scene->Sim().effectsAt(Far).shakingIntensity) : FString(TEXT("–")); }), Deadly(Layer::Shaking, nullptr, [](const Effects& E) { return E.shakingIntensity; }));
	}
	Put(Box, Grid, 10);
	Put(Box, Words(Say(TEXT("Red: people start to die. Shaking is on a scale from 1, which nobody feels, to 12, which leaves nothing standing.")), 14, false, Soft), 2);
	Put(Whole, When([this] { return IsRock(); }, Box));
	Put(Whole, When([this] { return IsVolcano(); }, ColdPage()));
	Put(Whole, When([this] { return IsNuclear(); }, YearsPage()));

	// Tsunamis at the ports of the world, in the order they get there.
	const auto Sorted = [this] {
		TArray<const UImpactOcean::FPlace*> Out;
		if (Scene.IsValid() && Page == EPage::World)
			for (const UImpactOcean::FPlace& P : Scene->GetOcean()->Places())
				if (!P.Name.IsEmpty() && P.Sea.arrivalSeconds >= 0 && P.Sea.peakM.best >= 0.05)
					Out.Add(&P);
		Out.Sort([](const UImpactOcean::FPlace& A, const UImpactOcean::FPlace& B) { return A.Sea.arrivalSeconds < B.Sea.arrivalSeconds; });
		return Out;
	};
	const TSharedRef<SGridPanel> Coasts = SNew(SGridPanel).FillColumn(0, 1.4f).FillColumn(1, 1).FillColumn(2, 0.9f).FillColumn(3, 0.9f);
	const TCHAR* Titles[] = {TEXT("Port"), TEXT("First wave"), TEXT("At sea"), TEXT("On shore")};
	for (int32 Line = 0; Line <= 15; ++Line)
		for (int32 Column = 0; Column < 4; ++Column)
		{
			const TSharedRef<STextBlock> Here = Words([Sorted, Line, Column, Title = Titles[Column]] {
					if (Line == 0)
						return Say(Title);
					const TArray<const UImpactOcean::FPlace*> All = Sorted();
					if (Line > All.Num())
						return FString();
					const UImpactOcean::FPlace& P = *All[Line - 1];
					return Column == 0 ? (FImpactPlaces::Get() ? FImpactPlaces::Get()->Shown(P.Name, P.LatitudeDeg, P.LongitudeDeg) : P.Name) : Column == 1 ? Seconds(P.Sea.arrivalSeconds) : Metres(TwoFigures(Column == 2 ? P.Sea.peakM.best : P.Sea.shoreM.best));
				}, 13, false, Line == 0 || Column == 0 ? Soft : Ink);
			// Water as deep as this stands on the lowest ground by the shore.
			Coasts->AddSlot(Column, Line).Padding(0, 0, 4, Line == 0 ? 6 : 0)[ Line && Column == 3 ? RedIf([this, Sorted, Line] { return Sorted().IsValidIndex(Line - 1) && Sorted()[Line - 1]->Sea.shoreM.best >= dangers(Layer::Flood)[0].some; }, Here) : Here ];
		}
	const auto Waves = [this] { return Scene.IsValid() && !IsNuclear() && Scene->GetOcean()->IsRunning(); };
	Whole->AddSlot().AutoHeight().Padding(TAttribute<FMargin>::CreateLambda([this] { return FMargin(0, IsQuake() ? 0 : 24, 0, 0); }))[ When(Waves, SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Words(Say(TEXT("Tsunamis")), 17, true) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[ When([Sorted] { return !Sorted().IsEmpty(); }, SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[ Coasts ] + SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[ RedMeans() ]) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)[ Words([this, Waves, Sorted] {
			if (!Waves())
				return FString();
			const SeaProgress P = Scene->GetOcean()->Progress();
			if (!P.finished)
				return Say(TEXT("Simulating the tsunami: {0} of {1} hours done."), {FMath::FloorToInt32(P.seconds / 3600), FMath::RoundToInt32(FMath::Max(P.until, 1.0) / 3600)});
			if (Sorted().IsEmpty())
				return Say(TEXT("No wave higher than 5 cm reaches any of the listed ports."));
			return Then(Say(TEXT("The highest wave of the first day, above normal sea level.")), P.craterWave == CraterWave::Estimated ? Say(TEXT("Wave heights from an impact this small are rough estimates, and could be several times too high or too low."))
				: IsQuake() ? Say(TEXT("In tests against eight real tsunamis, heights on far coasts were mostly between half and twice those measured. Close to the earthquake, the real waves were two to three times as high as shown here."))
				: Say(TEXT("In tests against the 2011 Japan tsunami, open-coast heights were within about 60%, while real waves in harbours were under half as high as shown here. Impact waves are even less certain.")));
		}, 14, false, Soft) ]) ];
	return Whole;
}

// The haze of a volcano dims the sun everywhere for years.
TSharedRef<SWidget> SImpactPanel::ColdPage()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	const auto Known = [this](TFunction<FString(const Eruption&)> Text) { return [this, Text] { return IsVolcano() && Page == EPage::World && Scene->Vent().Known() ? Text(Scene->Vent().Known()->Volcano->eruption) : FString(); }; };
	Put(Box, Words(Say(TEXT("The air all over the world")), 15, true));
	Put(Box, Words(Known([](const Eruption& E) { return Degrees(-E.coldestWorld().best); }), 34, true), 2);
	Put(Box, Words(Known([](const Eruption& E) { return Say(TEXT("on average, {0} after the eruption begins. Other estimates go from {1} to {2}."), {Seconds(E.coldestSeconds()), Degrees(-E.coldestWorld().low), Degrees(-E.coldestWorld().high)}); }), 15, false, Soft), 2);
	Put(Box, ColdChart(true, "Cold everywhere"), 14);
	Put(Box, Words(Known([](const Eruption& E) {
		double Land = 0;
		for (double T = 0; T < 5 * 365.25 * 86400; T += 30 * 86400)
			Land = FMath::Max(Land, E.overLand(T));
		return Say(TEXT("Sulphur dioxide turns into a haze high above the weather. It spreads around the world and blocks some sunlight until it rains out. The land cools by up to {0}, and the sea less."), {Degrees(Land, false)});
	}), 14, false, Soft), 8);
	Put(Box, Small(Say(TEXT("See where it gets coldest")), [this] {
		Scene->GetOverlay()->Chosen = Layer::Cooling;
		Scene->GetOverlay()->bNow = false;
		if (Rig())
			Rig()->ShowMap();
	}, "Coldest"), 12);
	Put(Box, Words(Say(TEXT("What that means")), 17, true), 24);
	Put(Box, Words(Say(TEXT("After Tambora erupted in 1815, much of the northern half of the world cooled by less than a degree. That was enough to ruin harvests in Europe and North America.")), 15, false, Soft), 4);
	Put(Box, Words(Known([](const Eruption& E) { return E.coldestWorld().best < 1.5 ? FString() : Say(TEXT("At the height of the last ice age, the whole world was about 6 °C colder than before the age of industry.")); }), 15, false, Soft), 8);
	return Box;
}

// Soot, dust and sulphur after a large asteroid.
TSharedRef<SWidget> SImpactPanel::DarkPage()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	const auto Known = [this](TFunction<FString(const DarkSpread&)> Text) { return [this, Text] { return IsDark() && Page == EPage::World ? Text(Scene->DarkYears()->Years) : FString(); }; };
	Put(Box, Words(Say(TEXT("The years after")), 17, true));
	Put(Box, Words(Say(TEXT("Soot from the fires, fine dust and sulphur get above the weather, where no rain can wash them out. They dim the Sun all over the world until they sink back down.")), 15, false, Soft), 4);
	Put(Box, Words(Known([](const DarkSpread& Y) { return Degrees(-Y.best->coldestWorld()); }), 34, true), 14);
	Put(Box, Words(Known([](const DarkSpread& Y) {
		const Range Most = Y.over([](const DarkYears& One) { return One.coldestWorld(); });
		const FString Least = Degrees(-Most.low), Greatest = Degrees(-Most.high);
		return Least == Greatest ? Say(TEXT("all over the world on average, in the coldest year.")) : Say(TEXT("all over the world on average, in the coldest year. Other estimates go from {0} to {1}."), {Least, Greatest});
	}), 15, false, Soft), 2);
	// Dai & Timmermann 2025, their case with the most dust. This model gets less of it up there.
	Put(Box, When([this] { return IsDark() && !IsComet() && Scene->GetScenario().diameterM >= 350 && Scene->GetScenario().diameterM <= 800; },
		Words(Say(TEXT("A study of an asteroid 500 m across found that it could get up to 4 °C colder, if 400 million tonnes of dust rise that high.")), 15, false, Soft)), 6);
	Put(Box, ColdChart(true, "Years after everywhere"), 14);
	const auto Fact = [&Box](const FString& Name, TFunction<FString()> Text, float Above = 0) {
		Put(Box, SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.42f)[ Words(Name, 15, false, Soft) ]
			+ SHorizontalBox::Slot().FillWidth(0.58f)[ Words(MoveTemp(Text), 15) ], Above);
	};
	const auto Spread = [](double Low, double High) { return High < 1.3 * Low ? Tonnes(TwoFigures(High)) : Say(TEXT("{0} to {1}"), {Tonnes(TwoFigures(Low)), Tonnes(TwoFigures(High))}); };
	Fact(Say(TEXT("Soot")), Known([Spread](const DarkSpread& Y) { return Y.loads.most.soot < 1e6 ? Say(TEXT("hardly any")) : Spread(Y.loads.least.soot, Y.loads.most.soot); }), 14);
	Fact(Say(TEXT("Fine dust")), Known([Spread](const DarkSpread& Y) { return Spread(Y.loads.least.rock, Y.loads.most.rock + Y.loads.most.vapour); }), 8);
	Fact(Say(TEXT("Sulphur")), Known([](const DarkSpread& Y) { return Tonnes(TwoFigures(Y.loads.best.sulphur)); }), 8);
	Fact(Say(TEXT("Sunlight")), Known([](const DarkSpread& Y) {
		double Least = 1;
		for (double Days = 0; Days < 365; Days += Veil::kStepDays)
			Least = FMath::Min(Least, Y.best->light(Days));
		return Say(TEXT("{0} less at the worst time"), {Percent(FMath::RoundToInt32(100 * (1 - Least)))});
	}), 8);
	Fact(Say(TEXT("Too dark for plants")), Known([](const DarkSpread& Y) {
		const Range Days = Y.over([](const DarkYears& One) { return One.darkDays(); });
		return Days.high <= 0 ? Say(TEXT("never")) : Days.best <= 0 ? Say(TEXT("for {0} at most"), {Seconds(86400 * Days.high)}) : Say(TEXT("for about {0}"), {Seconds(86400 * Days.best)});
	}), 8);
	Put(Box, Small(Say(TEXT("See where it gets coldest")), [this] {
		Scene->GetOverlay()->Chosen = Layer::Cooling;
		if (Rig())
			Rig()->ShowMap();
	}, "Coldest after"), 14);
	Put(Box, Words(Known([](const DarkSpread& Y) { return Y.best->coldestWorld() < 1.5 ? FString() : Say(TEXT("At the height of the last ice age, the whole world was about 6 °C colder than before the age of industry.")); }), 15, false, Soft), 14);
	Put(Box, Words(Say(TEXT("For an impact in June. Harvests would fail. How many would die of hunger is not simulated.")), 15, false, Soft), 8);
	Put(Box, Words(Say(TEXT("Soot and dust: Toon et al. 2016. Compared with Coupe et al. 2019, Tabor et al. 2020 and Dai and Timmermann 2025.")), 13, false, Soft), 12);
	return Box;
}

// Burning cities send up smoke, which can dim the sun for years. How much of it gets high enough is in dispute.
TSharedRef<SWidget> SImpactPanel::YearsPage()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	const auto Known = [this](TFunction<FString(const FImpactWinter::FKnown&)> Text) { return [this, Text] { return IsNuclear() && Page == EPage::World && Scene->YearsAfter() ? Text(*Scene->YearsAfter()) : FString(); }; };
	using FAfter = FImpactWinter::FKnown;
	Put(Box, Words(Say(TEXT("The years after")), 17, true));
	Put(Box, Words(Say(TEXT("Burning cities make smoke. If it rises above the weather, no rain can wash it out, and it dims the Sun all over the world for years.")), 15, false, Soft), 4);
	Put(Box, Words(Say(TEXT("If all of it rises that high")), 15, true), 18);
	Put(Box, Words(Known([](const FAfter& A) { return Degrees(-A.Years->coldestWorld()); }), 34, true), 2);
	Put(Box, Words(Known([](const FAfter& A) { return Say(TEXT("all over the world on average, {0} after the war"), {Seconds(A.Years->coldestSeconds())}); }), 15, false, Soft), 2);
	Put(Box, ColdChart(true, "Years after everywhere"), 14);
	const auto Fact = [&Box](const FString& Name, TFunction<FString()> Text, float Above = 0) {
		Put(Box, SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.42f)[ Words(Name, 15, false, Soft) ]
			+ SHorizontalBox::Slot().FillWidth(0.58f)[ Words(MoveTemp(Text), 15) ], Above);
	};
	Fact(Say(TEXT("Smoke")), Known([](const FAfter& A) { return Say(TEXT("{0} of soot, or anything from {1} to {2}"), {Tonnes(TwoFigures(A.Soot.mt.best) * 1e9), Tonnes(TwoFigures(A.Soot.mt.low) * 1e9), Tonnes(TwoFigures(A.Soot.mt.high) * 1e9)}); }), 14);
	Fact(Say(TEXT("From the homes of")), Known([](const FAfter& A) { return About(A.Soot.people); }), 8);
	Fact(Say(TEXT("Sunlight")), Known([](const FAfter& A) {
		double Most = 0;
		for (double T = 0; T < 3 * impact::kYearS; T += impact::kMonthS)
			Most = FMath::Max(Most, A.Years->darker(T));
		return Say(TEXT("{0} less at the worst time"), {Percent(FMath::RoundToInt32(100 * Most))});
	}), 8);
	Fact(Say(TEXT("Farmland")), Known([](const FAfter& A) {
		double Most = 0;
		for (double T = 0; T < 5 * impact::kYearS; T += impact::kMonthS)
			Most = FMath::Max(Most, A.Years->colderFarms(T));
		return Say(TEXT("up to {0} colder"), {Degrees(Most, false)});
	}), 8);
	Fact(Say(TEXT("Without food")), Known([](const FAfter& A) { return Say(TEXT("{0} at the end of the second year, if countries stop trading food"), {About(A.Years->hungry() * A.Everybody)}); }), 8);
	Put(Box, Words(Known([](const FAfter& A) { return A.Years->beyond() ? Say(TEXT("No study has modelled this much soot. These numbers are for {0}, so it could be worse."), {Tonnes(impact::SmokeRuns::kMostMt * 1e9)}) : FString(); }), 14, false, Soft), 8);
	Put(Box, Small(Say(TEXT("See where it gets coldest")), [this] {
		Scene->GetOverlay()->Chosen = Layer::Cooling;
		if (Rig())
			Rig()->ShowMap();
	}, "Coldest after"), 14);
	Put(Box, Words(Say(TEXT("If hardly any of it does")), 15, true), 24);
	Put(Box, Words(Say(TEXT("Then next to nothing changes. Scientists still argue about which of the two is right. It depends on how much there is to burn, on the wind, and on how damp the air is.")), 15, false, Soft), 4);
	Put(Box, Words(Say(TEXT("Soot: Toon et al. 2007. Cold, sunlight and food: Xia et al. 2022, for a war in May. Against it: Reisner et al. 2018 and Wagman et al. 2020.")), 13, false, Soft), 18);
	return Box;
}
