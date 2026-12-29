// What happens at the observer's place, in order and in words. Worked out from the models, and kept until something it
// depends on changes.
#include "ImpactPanel.h"

#include "ImpactCore/Simulation.h"
#include "ImpactOcean.h"
#include "ImpactScene.h"

#include <cmath>

using namespace impact;
using namespace ImpactText;

// ---- Numbers from the air ------------------------------------------------------------------------------------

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
		Numbers.Far[i] = Around->outlookAt(TableM[i], UE_DOUBLE_HALF_PI);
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

const StrikeHere& SImpactPanel::HereAttacked() const
{
	const uint32 Now = Scene->Attack().Version();
	const FVector2D Place = Scene->ObserverPlace();
	if (Now != AttackedBy || !Place.Equals(AttackedAt, 1e-7))
	{
		AttackedBy = Now;
		AttackedAt = Place;
		Attacked = Scene->Attack().Strike().at(Place.X, Place.Y);
	}
	return Attacked;
}

bool SImpactPanel::IsHit(const Zone& Zone) const
{
	if (IsVolcano())
	{
		const VolcanoHere* H = Scene->VolcanoAtHome();
		const double Limit = FCStringAnsi::Atof(Zone.limit) * (FCStringAnsi::Strstr(Zone.limit, "mm") ? 0.001 : 0.01) * AshFall::kDensity; // "10 cm of ash"
		return H && (Zone.kind == ZoneKind::Ground ? H->flows : H->ashKgM2.best >= Limit);
	}
	if (IsQuake())
		return Scene->QuakeAtHome().intensity.best >= FCStringAnsi::Atof(FCStringAnsi::Strchr(Zone.limit, ' ')) - 0.5; // "intensity 8 of 12", which begins at 7.5
	if (IsComet())
	{
		const FImpactComet::FKnown* All = Scene->AllPieces();
		const FVector2D Here = Scene->ObserverPlace();
		for (int32 i = 0; All && i < All->Edges.Num(); ++i)
			if (All->Edges[i].Zone.kind == Zone.kind && !FCStringAnsi::Strcmp(All->Edges[i].Zone.name, Zone.name))
				return All->Comet->reaches(All->Radii[i], Here.X, Here.Y);
		return false;
	}
	const FImpactAttack& A = Scene->Attack();
	if (Zone.kind == ZoneKind::Fallout)
	{
		const double Level = FCStringAnsi::Atof(Zone.limit);
		return HereAttacked().falloutGy(0, kPlumeSeconds) >= Level;
	}
	// The burst that is worst here is the nearest one, unless they are of different sizes.
	const FVector2D Place = Scene->ObserverPlace();
	for (size_t i = 0; i < A.Strike().bursts().size(); ++i)
	{
		const impact::Burst& B = A.Strike().bursts()[i];
		const double Away = bearingTo(B.latitudeDeg, B.longitudeDeg, Place.X, Place.Y).distanceM;
		if (Away > Zone.radiusM)
			continue;
		if (!A.War())
			return true;
		for (const impact::Zone& Same : zones(A.Strike().weapon(i), true))
			if (Same.name == Zone.name && Same.radiusM >= Away)
				return true;
	}
	return false;
}

// ---- The story -----------------------------------------------------------------------------------------------

const TArray<SImpactPanel::FEvent>& SImpactPanel::Story() const
{
	if (StoryFrame == GFrameCounter)
		return Events;
	StoryFrame = GFrameCounter;
	Events.Reset();
	const auto Add = [this](FEvent E) { Events.Add(MoveTemp(E)); };
	if (IsNuclear())
		TellAttack(Add);
	else if (IsQuake())
		TellQuake(Add);
	else if (IsStar())
		TellStar(Add);
	else if (IsVolcano())
		TellVolcano(Add);
	else if (IsSolar())
		TellSolar(Add);
	else if (IsPass())
		TellPass(Add);
	else if (IsStill())
		TellStill(Add);
	else if (IsSunlight())
		TellSunlight(Add);
	else if (IsMoon())
		TellMoon(Add);
	else
		TellRock(Add);
	if (!IsNuclear() && !IsEverywhere())
		TellSea(Add);
	Events.StableSort([](const FEvent& A, const FEvent& B) { return A.Seconds < B.Seconds; });
	if (IsRock() && !IsComet() && !Scene->IsFluid() && Scene->Sim().effectsAt(Scene->ObserverM, Scene->ObserverBearing()).insideCrater)
		Events.RemoveAll([](const FEvent& E) { return E.Seconds > 0; }); // nobody is left to notice the rest
	return Events;
}

double SImpactPanel::StoryStart() const { return IsRock() ? Scene->GetTime() - Scene->AirSeconds() : 0; }

// A blast that breaks nothing any more.
SImpactPanel::FEvent SImpactPanel::Boom(double Seconds, double Pa, bool bHeard)
{
	return bHeard ? FEvent{Seconds, Say(TEXT("boom")), Say(TEXT("You hear a boom")), Say(TEXT("Too weak to break windows. {0} of extra air pressure"), {Pressure(Pa)})}
						  : FEvent{Seconds, Say(TEXT("pressure wave")), Say(TEXT("Only instruments notice it")), Say(TEXT("The blast wave passes, too low-pitched and weak to hear. {0} of extra air pressure"), {Pressure(Pa)})};
}

void SImpactPanel::TellRock(TFunctionRef<void(FEvent)> Add) const
{
	const Summary& S = Scene->Sim().summary();
	const Effects E = Scene->Sim().effectsAt(Scene->ObserverM, Scene->ObserverBearing());
	const bool bLoud = Scene->Sim().heardAt(Scene->ObserverM, Scene->ObserverBearing());
	const auto Blast = [&](double Seconds, double Pa, double Mps, const FString& Damage) {
		if (Pa >= kWindowBreakPa)
			Add({Seconds, Say(TEXT("blast")), Say(TEXT("The blast hits")), Join(Damage, Say(TEXT("Wind of {0}, and {1} of extra air pressure"), {Wind(Mps), Pressure(Pa)}))});
		else if (Pa > 1)
			Add(Boom(Seconds, Pa, Scene->IsFluid() ? Pa >= kHeardPa : bLoud));
	};
	const auto Glow = [&Add](double Seconds, double FluxWm2) {
		if (FluxWm2 < 100)
			return;
		const std::optional<double> Burn = secondsToBurn(FluxWm2);
		const FString Worst = !Burn ? (FluxWm2 <= kSunshineWm2 ? Say(TEXT("It feels no hotter than strong sunshine")) : Say(TEXT("It feels hotter than strong sunshine, but bare skin can stand it"))) : *Burn < 1 ? Say(TEXT("Bare skin blisters in less than a second")) : Say(TEXT("Bare skin blisters in {0}"), {ImpactText::Seconds(*Burn)});
		Add({Seconds, Say(TEXT("glowing sky")), Say(TEXT("The sky glows")), Join(Worst, Say(TEXT("Debris falling back into the atmosphere heats the air until the sky glows, sending {0} of heat to the ground"), {Heat(FluxWm2)}))});
	};
	const auto Hottest = [&Add](double Seconds, double WarmerK) {
		if (WarmerK >= 0.5)
			Add({Seconds, Say(TEXT("hottest air")), Say(TEXT("The air is at its hottest")), Say(TEXT("{0} warmer than before"), {Degrees(WarmerK, false)})});
	};
	const FVector2D Night = Scene->DebrisDark();
	const double Under = Scene->PlumeDark();
	if (Under > 0 && (Night.X <= 0 || Under < Night.X))
		Add({Under, Say(TEXT("dark")), Say(TEXT("Day turns to night")), Say(TEXT("The cloud of the impact covers the sky. It is darker than after dusk"))});
	else if (Night.X > 0)
		Add({Night.X, Say(TEXT("dark")), Say(TEXT("Day turns to night")), Say(TEXT("Tiny glass beads high in the air shut out the Sun. It is darker than after dusk"))});
	if (Night.X > 0)
	{
		if (Night.Y > 0)
			Add({Night.Y, Say(TEXT("light again")), Say(TEXT("It gets light again")), Say(TEXT("After {0} in the dark"), {ImpactText::Seconds(Night.Y - (Under > 0 ? FMath::Min(Under, Night.X) : Night.X))})});
	}
	const auto Depth = [](double M) {
		Outlook Only;
		Only.airK.value = kCalmAirK;
		Only.rockKgM2 = M * 2700;
		const std::optional<Reading> R = read(Layer::Debris, Only);
		return R ? Say(R->meaning) : FString();
	};

	if (S.hasSeismic && E.effectiveMagnitude > 0 && !E.insideCrater && E.shakingIntensity >= 1.5)
		Add({E.seismicArrivalSeconds, Say(TEXT("shaking")), Say(TEXT("The ground shakes")), Join(Say(E.shaking), Say(TEXT("Strength {0} on a scale of 1 to 12"), {FString::Printf(TEXT("%.0f"), E.shakingIntensity)}))});

	if (Scene->IsFluid())
	{
		const std::shared_ptr<const Air> Around = Scene->GetAir();
		if (!Around)
			return;
		const Outlook& O = Here(Around);
		if (O.blastSeconds > 0)
			Blast(O.blastSeconds, O.overpressurePa.value, O.windMps.value, Say(blastDamage(O.overpressurePa.value)));
		Glow(O.groundFluxWm2.seconds, O.groundFluxWm2.value);
		Hottest(O.airK.seconds, O.airK.value - kCalmAirK);
		if (O.buriedSeconds > 0)
			Add({O.buriedSeconds, Say(TEXT("flying rock")), Say(TEXT("The wall of rock gets here")), Say(TEXT("It was thrown out by the impact, and buries everything"))});
		else if (O.rockKgM2 > 0.1)
			Add({Around->until(), Say(TEXT("fallen rock")), Say(TEXT("Fallen rock after a day")), Say(TEXT("{0} of fallen rock. {1}"), {Rough(O.rockKgM2 / 2700), Depth(O.rockKgM2 / 2700)})});
		return;
	}
	if (E.insideCrater)
	{
		Add({0, Say(TEXT("impact")), Say(TEXT("You are inside the crater")), Say(TEXT("Nothing here is left"))});
		return;
	}
	if (S.fireballRadiusM > 0 && E.thermalExposureJm2.best > 1000)
		Add({S.fireballPeakSeconds, Say(TEXT("flash")), Say(TEXT("A flash of heat")), Join(Say(E.thermalDamage), Say(TEXT("{0} of heat over {1}"), {ImpactText::Write(Layer::Flash, E.thermalExposureJm2.best), ImpactText::Seconds(S.irradiationSeconds)}))});
	Blast(E.blastArrivalSeconds, E.overpressurePa, E.windMps, Say(E.blastDamage));
	Glow(E.skyFluxSeconds, E.skyFluxWm2);
	Hottest(E.airWarmestSeconds, E.airWarmingK);
	if (E.ejectaThicknessM > 0.0001)
		Add({E.ejectaArrivalSeconds + Scene->DebrisSinksFor(), Say(TEXT("debris")), Say(TEXT("Debris rains down")), Say(TEXT("{0} deep by the end. {1}"), {Rough(E.ejectaThicknessM), Depth(E.ejectaThicknessM)})});
}

// Of the land within some 4 km: a town by the sea reaches from the harbour to the hills.
static double LowestNear(const FVector2D& Place)
{
	double Least = 1e9;
	for (int32 Row = -3; Row <= 3 && UImpactOcean::Relief(); ++Row)
		for (int32 Column = -3; Column <= 3; ++Column)
			if (const impact::Place At = UImpactOcean::Relief()->at(Place.X + 0.012 * Row, Place.Y + 0.012 * Column / FMath::Max(0.05, FMath::Cos(FMath::DegreesToRadians(Place.X)))); !At.ocean)
				Least = FMath::Min(Least, At.heightM);
	return Least;
}

// The wave at the coast nearest to the observer, if they are near enough to care.
static bool IsWave(const SeaAt& At) { return At.arrivalSeconds >= 0 && At.peakM.best >= 0.05 && At.coastKm <= FMath::Max(50.0, 1.5 * At.inlandKm); }

const SeaAt* SImpactPanel::WaveHere() const
{
	const SeaAt* At = Scene->GetOcean()->Home();
	return At && IsWave(*At) ? At : nullptr;
}

bool SImpactPanel::IsSeaWorst(const SeaAt& At) { return IsWave(At) && At.shoreM.best >= 1 && (At.floodM >= 0.1 || At.coastKm <= FMath::Max(5.0, At.inlandKm)); }

double SImpactPanel::SeaRises(const SeaAt& At) { return FMath::Max(1.0, At.highSeconds >= 0 ? At.highSeconds : FMath::Max(At.peakSeconds, At.arrivalSeconds)); }

// When anybody would notice the first wave. The simulation counts it from the first centimetre, which can be long before that.
double SImpactPanel::SeaComes(const SeaAt& At) { return FMath::Max(At.arrivalSeconds, At.highSeconds); }

// Whether the wave is still on its way through the simulation, so that nobody knows yet what it does here.
bool SImpactPanel::IsWaveToCome() const
{
	const UImpactOcean* Ocean = Scene->GetOcean();
	return (IsRock() || IsQuake()) && Ocean->IsRunning() && !Ocean->Progress().finished && !WaveHere() && (!Ocean->Home() || Ocean->Home()->coastKm < 100);
}

FString SImpactPanel::SeaVerdict(double Share) const
{
	const SeaAt* At = IsQuake() || (IsRock() && Share < 0.1) ? WaveHere() : nullptr;
	if (!At || !IsSeaWorst(*At))
		return FString();
	const FString Text = Then(TEXT("<red>") + Say(TEXT("The tsunami is the main danger here.")) + TEXT("</>"), Say(TEXT("The highest wave comes after {0}, about {1} high where it runs up a beach."), {ImpactText::Seconds(FMath::Max(At->peakSeconds, At->arrivalSeconds + 1)), Rough(At->shoreM.best)}));
	if (IsRock())
		return Then(Text, Share < 0.0005 ? Say(TEXT("Hardly anybody dies of anything else on the first day.")) : Say(TEXT("About {0} die of other things on the first day."), {OneIn(Share)}));
	return Then(Text, Share < 0.0005 ? Say(TEXT("Hardly anybody dies of the shaking.")) : Say(TEXT("About {0} die of the shaking."), {OneIn(Share)}));
}

void SImpactPanel::TellSea(TFunctionRef<void(FEvent)> Add) const
{
	const SeaAt* At = WaveHere();
	if (!At)
		return;
	const bool bAtSea = At->coastKm <= 0;
	Add({SeaComes(*At), Say(TEXT("tsunami")), Say(TEXT("The tsunami arrives")), bAtSea ? Say(TEXT("The first wave gets here")) : Say(TEXT("The first wave reaches the nearest coast, {0} from you"), {Metres(1000 * At->coastKm)})});
	const FString Height = At->peakM.high > 1.05 * At->peakM.low ? Between(At->peakM, Rough) : Rough(At->peakM.best);
	FString Detail;
	if (bAtSea)
		Detail = Say(TEXT("{0} above normal sea level"), {Height});
	else
	{
		Detail = Say(TEXT("{0} above normal at sea, and about {1} as it runs up a beach. On flat ground it could reach {2} inland."), {Height, Rough(At->shoreM.best), Rough(1000 * At->inlandKm)});
		Detail = Then(Detail, At->floodM > 0.1 ? Say(TEXT("Water {0} deep covers the land here"), {Rough(At->floodM)})
				  : At->place.heightM > At->shoreM.best ? (LowestNear(Scene->ObserverPlace()) > At->shoreM.best ? Say(TEXT("Your ground is higher than the wave")) : Say(TEXT("The middle of town is higher than the wave, but the lower parts are not"))) : At->coastKm > At->inlandKm ? Say(TEXT("You are further inland than that")) : Say(TEXT("It could reach you")));
	}
	Add({FMath::Max(At->peakSeconds, At->arrivalSeconds + 1), Say(TEXT("highest wave")), Say(TEXT("The highest wave")), Detail});
}

void SImpactPanel::TellQuake(TFunctionRef<void(FEvent)> Add) const
{
	const QuakeHere& H = Scene->QuakeAtHome();
	if (H.intensity.best < 1.5)
		return;
	if (H.strongSeconds - H.firstSeconds >= 2)
		Add({H.firstSeconds, Say(TEXT("first tremors")), Say(TEXT("The first tremors arrive")), Say(TEXT("Quick and weak. They arrive {0} before the strong shaking"), {ImpactText::Seconds(H.strongSeconds - H.firstSeconds)})});
	Add({H.strongSeconds, Say(TEXT("shaking")), Say(TEXT("The ground shakes")), Join(Say(shakingText(H.intensity.best)), Say(TEXT("Strength {0} on a scale of 1 to 12"), {FMath::FloorToInt32(H.intensity.best + 0.5)}))});
	const double Aside = std::hypot(H.moved.eastM, H.moved.northM), Up = H.moved.upM;
	if (FMath::Max(Aside, FMath::Abs(Up)) >= 0.01)
	{
		const FString Way = Toward(Aside, FMath::RadiansToDegrees(std::atan2(H.moved.eastM, H.moved.northM)));
		Add({H.strongSeconds + 1, Say(TEXT("ground shift")), Say(TEXT("The ground has shifted for good")), FMath::Abs(Up) < 0.01 ? Way : Say(Up > 0 ? TEXT("{0} and {1} up") : TEXT("{0} and {1} down"), {Way, Rough(FMath::Abs(Up))})});
	}
	if (H.endSeconds - H.strongSeconds >= 5)
		Add({H.endSeconds, Say(TEXT("shaking eases")), Say(TEXT("The shaking begins to ease")), Say(TEXT("It lasted {0}, while waves from the whole length of the fault passed. Aftershocks follow"), {ImpactText::Seconds(H.endSeconds - H.strongSeconds)})});
}

void SImpactPanel::TellStar(TFunctionRef<void(FEvent)> Add) const
{
	const FImpactStar& Shine = Scene->Shine();
	const Star& S = Shine.Star();
	const StarHere& H = Scene->StarAtHome();
	const double Lasts = Shine.Scenario().seconds;
	if (const std::optional<double> Moons = S.fullMoons())
	{
		if (S.everRises(Scene->ObserverPlace().X))
			Add({0, Say(TEXT("new star")), Say(TEXT("A new star appears")), Join(*Moons >= 1.5 ? Say(TEXT("As bright as {0} full moons"), {Num(TwoFigures(*Moons))}) : Say(TEXT("{0} as bright as the full moon"), {Percent(FMath::Max(1, FMath::RoundToInt32(100 * *Moons)))}),
				*Moons >= 0.002 ? Say(TEXT("It can be seen by day, and fades over months")) : Say(TEXT("It fades over months")))}); // Venus, a 600th of the full moon, can just be seen by day
	}
	else if (Shine.Harms())
	{
		if (H.height <= 0)
			Add({0, Say(TEXT("rays")), Say(TEXT("The rays hit the other side of the Earth")), Say(TEXT("The Earth itself shields you. What they do to the air spreads around the world within months"))});
		else
			// About 60 W/m2 of strong sunshine is ultraviolet.
			Add({0, Say(TEXT("rays")), Say(TEXT("The rays arrive")), Join(Say(TEXT("The air stops them {0} up and glows, for {1}"), {Metres(35000), Seconds(Lasts)}), Say(TEXT("As much ultraviolet light reaches the ground as in {0} of midday sun, though a harsher kind"), {ImpactText::Seconds(FMath::Max(1.0, H.flashJm2.best / 60))}))});
	}
	if (!Shine.Harms())
		return;
	Add({H.mostLostSeconds, Say(TEXT("thinnest ozone")), Say(TEXT("The ozone layer is at its thinnest")), Say(TEXT("{0} of it is gone here. It blocks the Sun's ultraviolet light"), {Percent(FMath::RoundToInt32(100 * H.mostLost))})});
	if (H.worst.index >= 3)
		Add({H.worst.seconds, Say(TEXT("strongest sun")), Say(TEXT("The sun is at its strongest")), Join(Say(TEXT("UV index {0} at noon, where {1} is usual for the day"), {FString::Printf(TEXT("%.0f"), H.worst.index), FString::Printf(TEXT("%.0f"), H.worst.usualIndex)}), H.worst.index >= 11 ? Say(TEXT("11 or more is called extreme")) : FString())});
	Add({S.recoveredSeconds(), Say(TEXT("ozone back")), Say(TEXT("The ozone layer has recovered")), Say(TEXT("99% of it is back, averaged over the whole world"))});
}

void SImpactPanel::TellSolar(TFunctionRef<void(FEvent)> Add) const
{
	const SolarStorm& S = Scene->Solar().Storm();
	const SolarHere& H = Scene->SolarAtHome();
	constexpr double Matters = 3; // MHz. The short waves begin there
	const bool bSilent = H.radioMHz >= Matters && H.radioSeconds >= 600, bSouth = H.magneticDeg < 0;
	Add({0, Say(TEXT("flare")), Say(TEXT("The Sun flares up")), Join(H.radioMHz <= 0 ? Say(TEXT("It is below your horizon, so you notice nothing")) : bSilent ? Say(TEXT("Short-wave radio falls silent here")) : Say(TEXT("It is too weak to matter here")), Say(TEXT("Its light left the Sun eight minutes ago, and no warning can travel faster")))});
	if (bSilent)
		Add({H.radioSeconds, Say(TEXT("radio back")), Say(TEXT("Radio works again")), FString()});
	Add({S.arrivalSeconds(), Say(TEXT("cloud")), Say(TEXT("The cloud reaches the Earth")), Say(TEXT("It hits the Earth's magnetic field at {0}, and compass needles begin to swing"), {Num(TwoFigures(S.arrivalKmS())) + TEXT("\u00A0km/s")})});

	const auto High = [bSouth](double Deg) {
		return Deg >= 89 ? Say(TEXT("They stand right overhead")) : Deg < 10 ? Say(bSouth ? TEXT("A glow just above the southern horizon") : TEXT("A glow just above the northern horizon"))
			: Say(bSouth ? TEXT("They reach {0}° up into the southern sky") : TEXT("They reach {0}° up into the northern sky"), {FMath::RoundToInt32(Deg)});
	};
	if (H.lightsSeconds > 0)
	{
		const bool bLater = H.seenBest - H.seenFrom > 3600, bAlone = bLater && FMath::Abs(H.seenBest - S.strongestSeconds()) > 1800;
		const double First = S.lightsDeg(Scene->ObserverPlace().X, Scene->ObserverPlace().Y, S.strengthNt(H.seenFrom));
		Add({H.seenFrom, Say(TEXT("lights")), Say(bSouth ? TEXT("The southern lights appear") : TEXT("The northern lights appear")), Join(High(bLater ? First : H.seenDeg), Say(TEXT("You need a clear sky")))});
		if (bAlone)
			Add({H.seenBest, Say(TEXT("best lights")), Say(TEXT("The lights are at their best")), High(H.seenDeg)});
	}
	else if (H.lightsDeg > 0)
		Add({S.strongestSeconds() - 1, Say(TEXT("lights")), Say(TEXT("The lights are up there, but nobody sees them")), Say(TEXT("It is never dark here while they last"))});

	const double Pull = Scene->PowerAgainstQuebec();
	const FString Best = H.lightsSeconds > 0 && H.seenBest - H.seenFrom > 3600 && FMath::Abs(H.seenBest - S.strongestSeconds()) <= 1800 ? High(H.seenDeg) : FString();
	Add({S.strongestSeconds(), Say(TEXT("height")), Say(TEXT("The storm is at its height")), Join(Best, Pull >= 1.15 ? Say(TEXT("It pulls on power lines here {0} times as hard as it did in Quebec in 1989, when the grid went down. The power could fail for hours or longer"), {Num(TwoFigures(Pull))})
		: Pull >= 0.95 ? Say(TEXT("It pulls on power lines here as hard as it did in Quebec in 1989, when the grid went down. The power could fail for hours or longer"))
		: Pull >= 0.2 ? Say(TEXT("It pulls on power lines here {0} as hard as it did in Quebec in 1989, when the grid went down"), {Percent(FMath::RoundToInt32(100 * Pull))}) : Say(TEXT("Power lines here hardly notice")))});
	double Over = S.strongestSeconds();
	while (Over < S.endSeconds() - 3600 && S.strengthNt(Over) < -50)
		Over += 1800;
	Add({Over, Say(TEXT("calm")), Say(TEXT("The storm has died down")), FString()});
}

void SImpactPanel::TellVolcano(TFunctionRef<void(FEvent)> Add) const
{
	const VolcanoHere* H = Scene->VolcanoAtHome();
	const FImpactVolcano::FKnown* Known = Scene->Vent().Known();
	if (!H || !Known)
		return;
	const Eruption& E = Known->Volcano->eruption;
	const double AshM = H->ashKgM2.best / AshFall::kDensity;
	if (H->flows || H->maybeFlows)
		Add({E.scenario().hours * 3600 / 2, Say(TEXT("glowing flows")), H->flows ? Say(TEXT("Glowing ash flows bury the place")) : Say(TEXT("Glowing ash flows could get this far")),
			H->flows ? Say(TEXT("Hot ash and gas rush down from the volcano, faster than anybody can run. The hour is a guess: it can happen at any time of the eruption")) : Say(TEXT("They are hot ash and gas that rush down from the volcano, faster than anybody can run. Some eruptions of this size have buried three times as much ground as is usual"))});
	if (H->darkUntil - H->darkFrom > 1800)
	{
		Add({H->darkFrom, Say(TEXT("dark")), Say(TEXT("Day turns to night")), Say(TEXT("Under the ash it is darker than after dusk"))});
		Add({H->darkUntil, Say(TEXT("light again")), Say(TEXT("It gets light again")), Say(TEXT("After {0} in the dark"), {Seconds(H->darkUntil - H->darkFrom)})});
	}
	if (AshM >= 1e-4)
	{
		Add({H->begins, Say(TEXT("ash")), Say(TEXT("Ash begins to fall")), Say(TEXT("It is ground rock and glass, as fine as sand or flour. It gets into eyes, lungs, engines and drinking water"))});
		const std::optional<Reading> There = H->flows ? std::nullopt : read(Layer::Ash, *Known->Volcano, Scene->ObserverPlace().X, Scene->ObserverPlace().Y, {});
		Add({H->ends, Say(TEXT("ash stops")), Say(TEXT("The last of the ash is down")), Join(Say(TEXT("It lies {0} deep"), {Rough(AshM)}), There && *There->meaning ? Say(There->meaning) : FString())});
	}
	if (H->colder.best >= 0.1)
	{
		const FString Growing = H->months >= H->usualMonths ? FString() : H->months < 1 ? Say(TEXT("No month of that year is warm enough for crops to grow"))
			: Say(TEXT("Only {0} of the {1} months that crops usually have to grow are warm enough"), {H->months, H->usualMonths});
		Add({H->coldestSeconds, Say(TEXT("coldest")), Say(TEXT("The coldest time")), Join(H->colder.high - H->colder.low < 0.15 ? Say(TEXT("{0} colder than usual"), {Degrees(H->colder.best, false)})
			: Say(TEXT("{0} colder than usual. Other estimates go from {1} to {2}"), {Degrees(H->colder.best, false), Degrees(H->colder.low, false), Degrees(H->colder.high, false)}), Growing)});
		if (Known->Volcano->harmlessSeconds() > H->coldestSeconds)
			Add({Known->Volcano->harmlessSeconds(), Say(TEXT("warm again")), Say(TEXT("The cold is over")), Say(TEXT("The world is less than 0.2 °C colder than usual. One year differs from the next by as much"))});
	}
}

void SImpactPanel::TellAttack(TFunctionRef<void(FEvent)> Add) const
{
	const StrikeHere& H = HereAttacked();
	const std::vector<impact::Burst>& Bursts = Scene->Attack().Strike().bursts();
	const auto From = [&](int32 Index, double Away) {
		if (Bursts.size() < 2)
			return FString();
		const FString Place = UTF8_TO_TCHAR(Bursts[Index].place.c_str());
		return Place.IsEmpty() ? Say(TEXT("From the bomb {0} away"), {Metres(Away)}) : Say(TEXT("From the bomb on {0}, {1} away"), {Place, Metres(Away)});
	};
	if (H.heatFrom >= 0 && H.heat.exposureJm2 > 1000)
		Add({H.heatSeconds, Say(TEXT("flash")), Say(TEXT("A flash of heat")),
			Join(Join(H.heat.burn == NuclearBurn::None ? Say(TEXT("Bare skin feels warm")) : Say(TEXT("{0} on bare skin outdoors"), {Say(toString(H.heat.burn))}), Say(TEXT("{0} of heat within {1}"), {ImpactText::Write(Layer::Flash, H.heat.exposureJm2), ImpactText::Seconds(H.heat.seconds)})), From(H.heatFrom, H.heatDistanceM))});
	const bool bDead = H.risk(BombRisk::kOutdoors).all() >= 0.9; // then what they would have felt or fallen ill with later no longer matters
	if (H.promptGy.best > 0.01 && (!bDead || H.promptGy.best >= 6))
		Add({H.heatSeconds + 1, Say(TEXT("radiation")), Say(TEXT("Radiation from the fireball")), Join(Say(radiationEffect(H.promptGy.best)), Say(TEXT("{0} outdoors in the first minute"), {Dose(H.promptGy.best)}))});
	if (H.blastFrom >= 0 && H.blast.overpressurePa > 1)
	{
		FEvent One = Boom(H.blastSeconds, H.blast.overpressurePa, H.blast.overpressurePa >= kHeardPa);
		if (H.blast.overpressurePa >= kWindowBreakPa)
		{
			One = {H.blastSeconds, Say(TEXT("blast")), Say(TEXT("The blast hits")), Join(Say(H.blast.damage), Say(TEXT("Wind of {0}, and {1} of extra air pressure"), {Wind(H.blast.windMps), Pressure(H.blast.overpressurePa)}))};
			if (H.blastDistanceM < 0.6 * Bursts[H.blastFrom].weapon.burstHeightM)
				One.Detail = Join(One.Detail, Say(TEXT("Right under the bomb the blast comes from above, so there is little wind")));
		}
		One.Detail = Join(One.Detail, From(H.blastFrom, H.blastDistanceM));
		Add(One);
	}
	if (const double Day = H.falloutGy(0, H.falloutSeconds + 86400); !H.fallout.empty() && Day > 0.001 && !bDead)
		Add({H.falloutSeconds, Say(TEXT("fallout")), Say(TEXT("Fallout comes down")),
			Join(Say(radiationEffect(Day)), Say(TEXT("{0} if you stay outdoors for the next day, {1} in a basement"), {Dose(Day), Dose(H.falloutGy(0, H.falloutSeconds + 86400, 10))}))});
}
