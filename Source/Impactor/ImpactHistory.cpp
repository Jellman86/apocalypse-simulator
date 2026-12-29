// The real events among the examples: what is known about each, beside what the model says about the same thing.
#include "ImpactPanel.h"

#include "ImpactCore/Blast.h"
#include "ImpactCore/Deaths.h"
#include "ImpactBlast.h"
#include "ImpactFluid.h"
#include "ImpactScene.h"
#include "ImpactText.h"

#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"

#include <algorithm>
#include <cmath>

using namespace impact;
using namespace ImpactText;
using namespace ImpactUi;

namespace
{
struct FKnown
{
	const TCHAR* What;
	const TCHAR* Known;
	FString (*Here)(const AImpactScene&);
	bool bBlast = false; // comes from the 3D simulation of the blast, which takes a while
};
struct FHappening
{
	const char* Id; // of the preset
	const TCHAR* Where;
	const TCHAR* About;
	TArray<FKnown> All;
	const TCHAR* Source;
};

const Summary& Rock(const AImpactScene& S) { return S.Sim().summary(); }
const Nuclear& Bomb(const AImpactScene& S) { return S.Attack().Bomb(); }
FString Up(double M) { return Say(TEXT("{0} up"), {Rough(M)}); }
FString OutTo(double M) { return Say(TEXT("out to {0}"), {Rough(M)}); }
FString None(const AImpactScene&) { return Say(TEXT("none")); }
FString Power(const AImpactScene& S) { return Energy(Rock(S).entryEnergyMt); }
FString BurstAt(const AImpactScene& S) { return Up(Rock(S).burstAltitudeM); }
FString Wide(const AImpactScene& S)
{
	double M = Rock(S).craterDiameterM.best;
	if (S.IsFluid())
	{
		const FluidProgress P = S.GetFluid()->Progress();
		if (!P.finished)
			return Say(TEXT("still simulating…"));
		M = P.rimDiameterM > 0 ? P.rimDiameterM : P.widestCavityM;
	}
	return M > 0 ? Say(TEXT("{0} wide"), {Rough(M)}) : Say(TEXT("none"));
}
FString Across(const AImpactScene& S) { return Say(TEXT("{0}, assumed here"), {Metres(S.GetScenario().diameterM)}); }
template <int32 Km> FString Debris(const AImpactScene& S)
{
	if (!S.IsFluid())
		return Rough(S.Sim().effectsAt(Km * 1000.0).ejectaThicknessM);
	const std::shared_ptr<const Air> Around = S.GetAir();
	if (!Around || !S.GetFluid()->Progress().finished)
		return Say(TEXT("still simulating…"));
	// It falls thicker on one side than on the other.
	double Kg = 0;
	constexpr int32 Sides = 6;
	for (int32 I = 0; I < Sides; ++I)
		Kg += Around->outlookAt(Km * 1000.0, UE_DOUBLE_TWO_PI * I / Sides).rockKgM2 / Sides;
	return Rough(Kg / 2700);
}

FString Victims(const AImpactScene& S)
{
	const TOptional<FImpactShare> All = S.KilledInAll();
	return !All ? Say(TEXT("counting…")) : All->Killed < 1 ? Say(TEXT("nobody")) : Say(TEXT("{0} of today's people"), {Many(TwoFigures(All->Killed))});
}

FString VictimsByBomb(const AImpactScene& S)
{
	const FImpactAttack::FReach* Reach = S.Attack().Reach();
	return !Reach || !Reach->bPeople ? Say(TEXT("counting…")) : Say(TEXT("{0} to {1} of today's people, on the first day"), {Bare(TwoFigures(Reach->Toll.killed)), Bare(TwoFigures(Reach->Toll.killedByDay))});
}

// Share of the people between two distances who die, if they are spread evenly.
template <int32 FromM, int32 ToM> FString Die(const AImpactScene& S)
{
	const auto Share = [Risk = bombRisk(Bomb(S))](double Exposed) {
		double Killed = 0, Area = 0;
		for (double D = FromM + 25; D < ToM; D += 50)
			Area += D, Killed += D * Risk.at(D, Exposed).all();
		return Killed / Area;
	};
	const FImpactShare Of{Share(BombRisk::kNight), Share(BombRisk::kOutdoors)};
	return Of.Text().IsEmpty() ? Say(TEXT("none")) : Of.Text();
}

// Pressures at which [MED] and Glasstone & Dolan have brick buildings and wooden homes collapse. See Docs/NUCLEAR.md.
FString Brick(const AImpactScene& S) { return OutTo(Bomb(S).radiusOfOverpressure(42600)); }
FString Wood(const AImpactScene& S) { return OutTo(Bomb(S).radiusOfOverpressure(26800)); }
FString BombCloud(const AImpactScene& S) { return Up(Bomb(S).summary().cloudTopM); }
template <int32 Calories> FString FireAt(const AImpactScene& S) { return OutTo(Bomb(S).radiusOfHeat(Calories * 41840)); } // per square centimetre

FString Shaken(const AImpactScene& S)
{
	const FImpactQuake& Q = S.Tremor();
	return !Q.IsReachCurrent() ? Say(TEXT("counting…")) : Q.Reach()->Deaths.killed.best < 1 ? Say(TEXT("nobody")) : Say(TEXT("{0} of today's people, by the shaking alone"), {Many(TwoFigures(Q.Reach()->Deaths.killed.best))});
}
FString MostSlip(const AImpactScene& S) { return Say(TEXT("up to {0}"), {Rough(S.Tremor().Quake().mostSlipM())}); }
FString Strength(const AImpactScene& S) { return Say(TEXT("{0}, assumed here"), {Fixed(S.Tremor().Scenario().magnitude, 1)}); }
// How far a place moved, sideways and up or down. In thousandths of a degree.
template <int32 Latitude, int32 Longitude> FString MovedAt(const AImpactScene& S)
{
	const Moved M = S.Tremor().Quake().moved(Latitude / 1000.0, Longitude / 1000.0);
	const FString Aside = Rough(std::hypot(M.eastM, M.northM));
	return Say(M.upM > 0 ? TEXT("{0} sideways and {1} up") : TEXT("{0} sideways and {1} down"), {Aside, Rough(FMath::Abs(M.upM))});
}

// Every number here is from the sources named, which Docs/EVIDENCE.md links to.
FString Rays(const AImpactScene& S) { return FString::Printf(TEXT("%s\u00A0mJ/m²"), *Num(TwoFigures(S.Shine().Star().raysJm2() * 1000))); }
FString OzoneGone(const AImpactScene& S) { return S.Shine().Star().worstAnywhere() < 0.0005 ? Say(TEXT("nothing that could be measured")) : Percent(FMath::RoundToInt32(100 * S.Shine().Star().worstAnywhere())); }
FString Harm(const AImpactScene& S) { return S.Shine().Harms() ? Say(TEXT("sunburn and poorer harvests")) : Say(TEXT("none")); }

FString GaleNt(const AImpactScene& S) { return TEXT("−") + Num(TwoFigures(-S.Solar().Storm().strongestNt().best)) + TEXT("\u00A0nT"); }
FString LightsDown(const AImpactScene& S) { return Say(TEXT("down to {0}°"), {FMath::RoundToInt32(S.Solar().Storm().lightsEdge(S.Solar().Storm().strongestNt().best))}); }
FString OnTheWay(const AImpactScene& S) { return Say(TEXT("{0} hours"), {Fixed(S.Solar().Storm().arrivalSeconds() / 3600, 1)}); }
FString SpeedHere(const AImpactScene& S) { return Num(TwoFigures(S.Solar().Storm().arrivalKmS())) + TEXT("\u00A0km/s"); }

const FImpactVolcano::FKnown* Vent(const AImpactScene& S) { return S.Vent().Known(); }
FString AshTop(const AImpactScene& S) { return !Vent(S) ? Say(TEXT("still simulating…")) : Up(Vent(S)->Volcano->eruption.columnM()); }
FString Buried(const AImpactScene& S) { return !Vent(S) ? Say(TEXT("still simulating…")) : Say(TEXT("bury {0} km²"), {Many(TwoFigures(Vent(S)->Volcano->eruption.flowsM2().best / 1e6))}); }
FString ColdFor(const AImpactScene& S) { return !Vent(S) ? Say(TEXT("still simulating…")) : Say(TEXT("{0}. The sea in this model takes too long to warm up again"), {Seconds(Vent(S)->Volcano->harmlessSeconds())}); }
FString Colder(const AImpactScene& S) { return !Vent(S) ? Say(TEXT("still simulating…")) : Say(TEXT("{0} colder on average"), {Degrees(Vent(S)->Volcano->eruption.coldestWorld().best, false)}); }
FString Unwarned(const AImpactScene& S) { return !Vent(S) || !Vent(S)->bPeople ? Say(TEXT("counting…")) : Say(TEXT("{0} of today's people, if nobody left"), {Many(TwoFigures(Vent(S)->Toll.killed.best))}); }
// How deep the ash lies somewhere. In thousandths of a degree.
template <int32 Latitude, int32 Longitude> FString AshAt(const AImpactScene& S) { return !Vent(S) ? Say(TEXT("still simulating…")) : Rough(Vent(S)->Volcano->ash.kgPerM2(Latitude / 1000.0, Longitude / 1000.0).best / AshFall::kDensity); }

const TArray<FHappening>& Happenings()
{
	static const TArray<FHappening> List = {
		{"chelyabinsk", TEXT("Chelyabinsk, Russia"), TEXT("15 February 2013, southern Russia. The largest asteroid to hit the Earth since Tunguska, caught on dashboard and security cameras."),
			{{TEXT("Energy"), TEXT("400 to 600 kilotons"), &Power},
				{TEXT("Burst height"), TEXT("30 km up"), &BurstAt},
				{TEXT("Blast in the city, 40 km off the path"), TEXT("2.6 to 3.8 kPa"), [](const AImpactScene& S) { return Pressure(S.Sim().overpressureAt(40e3, UE_DOUBLE_HALF_PI)); }, true},
				{TEXT("Windows break"), TEXT("out to 120 km"), [](const AImpactScene& S) { return OutTo(S.Sim().radiusOfOverpressure(kWindowBreakPa, UE_DOUBLE_HALF_PI)); }, true},
				{TEXT("Crater"), TEXT("none, but a hole 8 m wide in the ice of a lake"), &None},
				{TEXT("Killed"), TEXT("nobody. Over 1,000 asked for medical help"), &Victims, true}},
			TEXT("Popova et al. 2013, Science 342, 1069. Brown et al. 2013, Nature 503, 238.")},
		{"tunguska", TEXT("Tunguska, Siberia"), TEXT("30 June 1908, Siberia. An asteroid airburst flattened a forest where hardly anybody lived."),
			{{TEXT("Energy"), TEXT("10 to 20 megatons"), &Power},
				{TEXT("Burst height"), TEXT("11.5 km up (best estimate)"), &BurstAt},
				{TEXT("Forest flattened"), TEXT("2,150 km²"), [](const AImpactScene& S) {
					// Half the trees fall at 35 to 55 m/s, says the first source.
					const auto Area = [&S](double Mps) {
						if (const BlastMap* Map = S.Sim().simulatedBlast())
							return Num(TwoFigures(Map->windArea(Mps) / 1e6));
						double Sum = 0;
						constexpr int32 Sides = 36;
						for (int32 I = 0; I < Sides; ++I)
							for (double D = 250; D < 1e5; D += 500)
								if (S.Sim().windAt(D, UE_DOUBLE_TWO_PI * (I + 0.5) / Sides) >= Mps)
									Sum += D * 500 * UE_DOUBLE_TWO_PI / Sides;
						return Num(TwoFigures(Sum / 1e6));
					};
					return Say(TEXT("{0} to {1} km²"), {Area(55), Area(35)});
				}, true},
				{TEXT("Crater"), TEXT("none"), &None},
				{TEXT("Killed"), TEXT("at least 3"), &Victims, true}},
			TEXT("NASA/TM-220174, 2018. Boyarkina et al. 1964. Jenniskens et al. 2019, Icarus 327, 4.")},
		{"barringer", TEXT("the desert of Arizona"), TEXT("About 50,000 years ago, Arizona. An iron asteroid, and the best-preserved crater on Earth."),
			{{TEXT("Energy"), TEXT("9 megatons"), &Power},
				{TEXT("Energy reaching the ground"), TEXT("2.5 megatons"), [](const AImpactScene& S) { return Say(TEXT("{0}"), {Energy(Rock(S).surfaceEnergyJ / 4.184e15)}); }},
				{TEXT("Crater"), TEXT("1.2 km wide"), &Wide},
				{TEXT("Depth"), TEXT("170 m today, partly filled"), [](const AImpactScene& S) { return Say(TEXT("{0} when first formed"), {Rough(Rock(S).craterDepthM)}); }}},
			TEXT("Melosh and Collins 2005, Nature 434, 157, for the energy. The crater can be measured.")},
		{"ries", TEXT("Bavaria, Germany"), TEXT("About 15 million years ago, southern Germany. The town of Nördlingen stands inside the crater."),
			{{TEXT("Crater"), TEXT("24 km wide"), &Wide},
				{TEXT("Debris 19 km from the centre"), TEXT("up to 121 m deep"), &Debris<19>},
				{TEXT("Debris at 30 km"), TEXT("less than 40 m"), &Debris<30>}},
			TEXT("Wulf et al. 2014, EGU2014-6040.")},
		{"chicxulub", TEXT("Chicxulub, Mexico"), TEXT("66 million years ago, Mexico. The dinosaurs died out after it."),
			{{TEXT("Crater"), TEXT("180 to 200 km wide"), &Wide},
				{TEXT("Size"), TEXT("10 to 15 km, say most estimates"), [](const AImpactScene& S) { return Say(TEXT("{0}, the size that makes the right crater in this model"), {Metres(S.GetScenario().diameterM)}); }},
				{TEXT("How often"), TEXT("one 10 km impact every 250 million years (2021 study)"), [](const AImpactScene& S) { return Say(TEXT("one of {0} every {1}"), {Metres(S.GetScenario().diameterM), Years(Rock(S).recurrenceYears)}); }},
				{TEXT("Earthquake"), TEXT("magnitude 10 to 11"), [](const AImpactScene& S) { return Say(TEXT("magnitude {0}"), {Fixed(Rock(S).seismicMagnitude.best, 1)}); }},
				{TEXT("Debris at 300 km"), TEXT("10 to 80 m deep"), &Debris<300>},
				{TEXT("Debris at 2,250 km"), TEXT("1 to 10 cm"), &Debris<2250>},
				{TEXT("Debris at 9,500 km"), TEXT("1 to 10 mm"), &Debris<9500>}},
			TEXT("Schulte et al. 2010, Science 327, 1214. DePalma et al. 2019, PNAS 116, 8190. Nesvorný et al. 2021, Icarus 368, 114621.")},
		{"eltanin", TEXT("the sea off Cape Horn"), TEXT("About 2.5 million years ago, west of Cape Horn. The only asteroid known to have hit the deep ocean, found by the pieces it left in the mud."),
			{{TEXT("Size"), TEXT("1 to 2 km"), &Across},
				{TEXT("Sea depth there"), TEXT("4 to 5 km deep"), [](const AImpactScene& S) { return Say(TEXT("{0} deep"), {Metres(S.GetScenario().waterDepthM)}); }},
				{TEXT("Crater in the seabed"), TEXT("none found so far"), &Wide}},
			TEXT("Gersonde et al. 1997, Nature 390, 357. Shuvalov and Gersonde 2014, Meteoritics & Planetary Science 49, 1171. Speed and angle are our choice.")},
		{"2024yr4", TEXT("Lagos, Nigeria"), TEXT("Asteroid 2024 YR4 will miss the Earth. In February 2025 it had a 3.1% chance of hitting on 22 December 2032, the highest ever for an asteroid of its size, until better measurements ruled that out. Nigeria lay on its possible path, so here it falls on Lagos."),
			{{TEXT("Size"), TEXT("53 to 67 m"), [](const AImpactScene& S) { return Metres(S.GetScenario().diameterM); }},
				{TEXT("Energy"), TEXT("about 8 megatons"), &Power},
				{TEXT("Where it bursts"), TEXT("in the air, most likely"), &BurstAt}},
			TEXT("NASA Planetary Defense, 2025. Density and angle are our choice.")},
		{"hiroshima", TEXT("Hiroshima, Japan"), TEXT("6 August 1945, 8:15 in the morning."),
			{{TEXT("Brick buildings collapse"), TEXT("out to 1.34 km"), &Brick},
				{TEXT("Wooden homes ruined"), TEXT("out to 2 km"), &Wood},
				{TEXT("Killed within 1 km"), TEXT("86%"), &Die<0, 1000>},
				{TEXT("From 1 to 2.6 km"), TEXT("27%"), &Die<1000, 2600>},
				{TEXT("From 2.6 to 5 km"), TEXT("2%"), &Die<2600, 5000>},
				{TEXT("Killed"), TEXT("66,000 in the US count of 1946. The city says about 140,000 by the end of 1945"), &VictimsByBomb}},
			TEXT("Manhattan Engineer District 1946. City of Hiroshima. Glasstone and Dolan 1977, Table 12.09.")},
		{"nagasaki", TEXT("Nagasaki, Japan"), TEXT("9 August 1945, 11:02 in the morning. Hills sheltered part of the city. The model leaves them out."),
			{{TEXT("Brick buildings collapse"), TEXT("out to 1.62 km"), &Brick},
				{TEXT("Wooden homes ruined"), TEXT("out to 2.4 km"), &Wood},
				{TEXT("Killed within 1 km"), TEXT("88%"), &Die<0, 1000>},
				{TEXT("From 1 to 2.6 km"), TEXT("34%"), &Die<1000, 2600>},
				{TEXT("From 2.6 to 5 km"), TEXT("1%"), &Die<2600, 5000>},
				{TEXT("Killed"), TEXT("39,000 in the US count of 1946. The city says more than 70,000"), &VictimsByBomb}},
			TEXT("Manhattan Engineer District 1946. City of Nagasaki. Glasstone and Dolan 1977, Table 12.09.")},
		{"castle_bravo", TEXT("Bikini Atoll"), TEXT("1 March 1954, Bikini Atoll. The largest US nuclear test. Its fallout made people ill on islands far downwind."),
			{{TEXT("Mushroom cloud top"), TEXT("35 km up"), &BombCloud},
				{TEXT("Crater"), TEXT("1.83 km wide, 73 m deep, in wet coral"), [](const AImpactScene& S) { return Say(TEXT("{0} wide, {1} deep, in dry soil"), {Rough(2 * Bomb(S).summary().craterRadiusM.best), Rough(Bomb(S).summary().craterDepthM.best)}); }},
				{TEXT("Fallout dose 160 km downwind"), TEXT("33 Gy in four days"), [](const AImpactScene& S) {
					const std::optional<FalloutPoint> At = Bomb(S).falloutAt(160934, 0);
					return At ? Say(TEXT("{0}, with wind chosen to match"), {Dose(At->doseGy(At->arrivalSeconds, At->arrivalSeconds + 96 * 3600))}) : FString();
				}}},
			TEXT("DASA 1251, 1964. Glasstone and Dolan 1977, sections 9.104 to 9.120.")},
		{"tsar_bomba", TEXT("Novaya Zemlya, Russia"), TEXT("30 October 1961, Novaya Zemlya. The largest human-made explosion."),
			{{TEXT("Mushroom cloud top"), TEXT("64 km up"), &BombCloud},
				{TEXT("Homes ruined"), TEXT("out to 35 km"), &Wood},
				{TEXT("A village 55 km away"), TEXT("all buildings destroyed"), [](const AImpactScene& S) {
					const auto Blast = Bomb(S).effectsAt(55e3).blast;
					return Blast ? Join(Pressure(Blast->overpressurePa), Say(blastDamage(Blast->overpressurePa))) : FString();
				}},
				{TEXT("Windows break"), TEXT("in places out to 900 km, where the air bent the sound back down"), [](const AImpactScene& S) { return OutTo(Bomb(S).radiusOfOverpressure(kWindowBreakPa)); }}},
			TEXT("Nuclear Weapon Archive. It rests on Russian accounts, which nobody else could check.")},
		{"gnomon", TEXT("Nevada, USA"), TEXT("Edward Teller's laboratory in California worked on Gnomon in 1954. It was meant to trigger Sundial, an even larger bomb. Here it explodes on the ground at the test site in Nevada."),
			{{TEXT("Mushroom cloud top"), TEXT("nobody knows. The largest bomb ever tested reached 64 km"), &BombCloud},
				{TEXT("Crater"), TEXT("nobody knows"), [](const AImpactScene& S) { return Say(TEXT("{0} wide, {1} deep, in dry soil"), {Rough(2 * Bomb(S).summary().craterRadiusM.best), Rough(Bomb(S).summary().craterDepthM.best)}); }}},
			TEXT("US Atomic Energy Commission, General Advisory Committee, July 1954. Wellerstein 2021, Bulletin of the Atomic Scientists.")},
		{"sundial", TEXT("Nevada, USA"), TEXT("Edward Teller told US advisers about Sundial in July 1954. One said it would contaminate the Earth, another took it for an advertising stunt. Here it explodes 45 km above the test site in Nevada."),
			{{TEXT("Newspaper and dry leaves catch fire"), TEXT("550 km away within a second, on a clear day and from 50 km up"), &FireAt<10>},
				{TEXT("Clothes catch fire"), TEXT("405 km away within a second"), &FireAt<25>}},
			TEXT("US Atomic Energy Commission, General Advisory Committee, July 1954. Passell 1963, Stanford Research Institute. Wellerstein 2021, Bulletin of the Atomic Scientists.")},
		{"turkey2023", TEXT("Turkey and Syria"), TEXT("6 February 2023, 4:17 in the morning. A second earthquake almost as strong followed nine hours later, and is not simulated here."),
			{{TEXT("Killed"), TEXT("56,697 by both"), &Shaken},
				{TEXT("The fault slipped by"), TEXT("up to 7.5 m"), &MostSlip}},
			TEXT("NOAA Significant Earthquake Database. Satellite pictures, Scientific Reports 14, 2024.")},
		{"nepal2015", TEXT("Nepal"), TEXT("25 April 2015. The Himalayas are still being pushed up, in jumps like this one."),
			{{TEXT("Killed"), TEXT("8,957"), &Shaken},
				{TEXT("The hills north of Kathmandu"), TEXT("rose by 1.3 m"), &MovedAt<27801, 85279>}},
			TEXT("NOAA Significant Earthquake Database. GPS station KKN4, Remote Sensing 8, 559.")},
		{"tohoku2011", TEXT("Japan"), TEXT("11 March 2011. The strongest ever measured in Japan. Its tsunami ran over the sea walls and wrecked the Fukushima nuclear power station."),
			{{TEXT("Killed"), TEXT("18,423, about 17,000 of them by the tsunami"), &Shaken},
				{TEXT("Highest place the wave reached"), TEXT("nearly 40 m above the sea"), [](const AImpactScene&) { return Say(TEXT("not worked out. The model tracks the wave to the shore, not up valleys")); }},
				{TEXT("The fault slipped by"), TEXT("about 50 m in places"), [](const AImpactScene& S) { return MostSlip(S) + TEXT(". ") + Say(TEXT("The model spreads the slip more evenly")); }},
				{TEXT("The Oshika Peninsula"), TEXT("moved 5.3 m and sank 1.2 m"), &MovedAt<38301, 141501>}},
			TEXT("NOAA Significant Earthquake Database. Geospatial Information Authority of Japan, 2011. JAMSTEC 2011. Mori et al. 2011, Geophys. Res. Lett. 38, L00G14.")},
		{"haiti2010", TEXT("Haiti"), TEXT("12 January 2010. It struck beside the capital, where few buildings could withstand it."),
			{{TEXT("Killed"), TEXT("316,000, says the government. Others say far fewer"), &Shaken}},
			TEXT("NOAA Significant Earthquake Database.")},
		{"sumatra2004", TEXT("the Indian Ocean"), TEXT("26 December 2004. The fault broke for 1,300 km, and the tsunami crossed the Indian Ocean without warning."),
			{{TEXT("Killed"), TEXT("227,899, nearly all by the tsunami"), &Shaken}},
			TEXT("NOAA Significant Earthquake Database.")},
		{"alaska1964", TEXT("Alaska"), TEXT("27 March 1964. The second strongest ever measured, in a place with few people."),
			{{TEXT("Killed"), TEXT("139, most of them by tsunamis"), &Shaken},
				{TEXT("Montague Island"), TEXT("rose by up to 11.6 m"), &MovedAt<60000, -147700>}},
			TEXT("NOAA Significant Earthquake Database. Plafker 1969, USGS Professional Paper 543-I.")},
		{"valdivia1960", TEXT("Chile"), TEXT("22 May 1960. The strongest earthquake ever measured. Its tsunami killed people as far away as Hawaii and Japan."),
			{{TEXT("Killed"), TEXT("2,226, tsunami included"), &Shaken},
				{TEXT("Guamblin Island"), TEXT("rose by 5.7 m"), &MovedAt<-44850, -75080>}},
			TEXT("NOAA Significant Earthquake Database. US Geological Survey.")},
		{"sanfrancisco1906", TEXT("San Francisco"), TEXT("18 April 1906, 5:12 in the morning. Fires burnt for days afterwards and did more harm than the shaking."),
			{{TEXT("Killed"), TEXT("700 in the count at the time. Later estimates are higher"), &Shaken},
				{TEXT("The fault slipped by"), TEXT("up to 6.4 m"), &MostSlip}},
			TEXT("NOAA Significant Earthquake Database. US Geological Survey.")},
		{"cascadia", TEXT("the Pacific Northwest"), TEXT("The last great earthquake was on 26 January 1700, and Japanese records note when its tsunami arrived. The US Geological Survey gives about a 15% chance of another within 50 years."),
			{{TEXT("Magnitude"), TEXT("8.7 to 9.2 in 1700"), &Strength},
				{TEXT("Killed"), TEXT("3,000 to over 10,000 in official scenarios, most by the tsunami"), &Shaken}},
			TEXT("US Geological Survey, Fact Sheet 2025-3050. NOAA JetStream.")},
		{"shakeout", TEXT("Southern California"), TEXT("The scenario behind the yearly ShakeOut earthquake drills. This part of the San Andreas Fault has not broken for about 300 years."),
			{{TEXT("Magnitude"), TEXT("7.8 in the scenario"), &Strength},
				{TEXT("Killed"), TEXT("about 1,800 in the scenario"), &Shaken}},
			TEXT("Jones et al. 2008, USGS Open-File Report 2008-1150.")},
		{"nankai", TEXT("southern Japan"), TEXT("Earthquakes strike off this coast every 100 to 150 years, the last ones in 1944 and 1946. This is the worst case that the Japanese government plans for."),
			{{TEXT("Magnitude"), TEXT("9 in the worst case"), &Strength},
				{TEXT("Killed"), TEXT("up to 298,000 in the worst case, most by the tsunami"), &Shaken}},
			TEXT("Cabinet Office of Japan, March 2025.")},
		{"flare2004", TEXT("a dead star in the Milky Way"), TEXT("27 December 2004. A dead star on the far side of the Milky Way flared for a fifth of a second. No stronger flash from outside the solar system has ever reached us."),
			{{TEXT("Rays"), TEXT("0.8 mJ/m²"), &Rays},
				{TEXT("Ozone lost"), TEXT("nothing that could be measured, though it electrified the upper air down to 20 km"), &OzoneGone},
				{TEXT("Harm"), TEXT("none"), &Harm}},
			TEXT("Palmer et al. 2005, Nature 434, 1107. Inan et al. 2007, Geophysical Research Letters 34, L08103.")},
		{"burst2022", TEXT("a galaxy 2 billion light years away"), TEXT("9 October 2022. The brightest gamma-ray burst ever recorded. It dazzled the satellites that watch for them."),
			{{TEXT("Rays"), TEXT("0.22 mJ/m²"), &Rays},
				{TEXT("Harm"), TEXT("none"), &Harm}},
			TEXT("Frederiks et al. 2023, Astrophysical Journal Letters 949, L7.")},
		{"wr104", TEXT("WR 104"), TEXT("Two huge stars that circle each other, 8,000 light years away. One of them will explode within a few hundred thousand years. Nobody knows whether it will shoot out a gamma-ray burst when it does."),
			{{TEXT("Beam direction"), TEXT("within 16° of us in one study, about 42° away from us in a later one"), [](const AImpactScene&) { return Say(TEXT("straight at us, assumed here")); }}},
			TEXT("Tuthill et al. 2008, Astrophysical Journal 675, 698. Richardson et al. 2026, arXiv:2602.23606.")},
		{"betelgeuse", TEXT("Betelgeuse"), TEXT("The red star in the shoulder of Orion, 550 light years away. It will explode within the next 100,000 years or so."),
			{{TEXT("Brightness"), TEXT("like a half moon, for more than three months"), [](const AImpactScene& S) { return Say(TEXT("{0} of the full moon, at its brightest"), {Percent(FMath::RoundToInt32(100 * S.Shine().Star().fullMoons().value_or(0)))}); }},
				{TEXT("Harm"), TEXT("none. It is too far away"), &Harm}},
			TEXT("Goldberg, Bauer & Howell 2020, Research Notes of the AAS 4, 35. Joyce et al. 2020, Astrophysical Journal 902, 63.")},
		{"carrington", TEXT("the Sun"), TEXT("1 and 2 September 1859. The British astronomer Richard Carrington happened to be looking at the Sun when it flared. In the storm that followed, telegraph lines threw sparks that set fires."),
			{{TEXT("The cloud was on its way for"), TEXT("17.1 to 17.6 hours"), &OnTheWay},
				{TEXT("Strength of the storm"), TEXT("−949 nT, from readings taken in India"), &GaleNt},
				{TEXT("Lights overhead, from the magnetic equator"), TEXT("down to 25°"), &LightsDown}},
			TEXT("Cliver et al. 2022, Living Reviews in Solar Physics 19, 2. Hayakawa et al. 2022, Astrophysical Journal 928, 32.")},
		{"quebec1989", TEXT("the Sun"), TEXT("13 March 1989. The power grid of Quebec went down, and six million people had no electricity for up to nine hours."),
			{{TEXT("Strength of the storm"), TEXT("−589 nT"), &GaleNt},
				{TEXT("Lights overhead, from the magnetic equator"), TEXT("down to between 35° and 40°"), &LightsDown}},
			TEXT("Liu et al. 2014, Nature Communications 5, 3481. Boteler 2019, Space Weather 17, 1427.")},
		{"miss2012", TEXT("the Sun"), TEXT("23 July 2012. This cloud crossed the Earth's orbit where we had been nine days earlier, and hit a space probe instead."),
			{{TEXT("Speed on reaching the Earth"), TEXT("2,246 km/s"), &SpeedHere},
				{TEXT("Strength of the storm, had it hit us"), TEXT("−600 to −1,150 nT"), &GaleNt}},
			TEXT("Liu et al. 2014, Nature Communications 5, 3481. NASA 2014, Near Miss: The Solar Superstorm of July 2012.")},
		{"may2024", TEXT("the Sun"), TEXT("10 and 11 May 2024. Several clouds followed closely and caught up with each other. People saw the lights as far south as Mexico and as far north as Namibia."),
			{{TEXT("Strength of the storm"), TEXT("−412 nT"), &GaleNt},
				{TEXT("Lights overhead, from the magnetic equator"), TEXT("down to 30° in the south and 36° in the north"), &LightsDown}},
			TEXT("Hayakawa et al. 2024, Astrophysical Journal, doi:10.3847/1538-4357/ad9335.")},
		{"pinatubo", TEXT("Pinatubo"), TEXT("15 June 1991, Philippines. Scientists saw it coming, and 200,000 people got away in time."),
			{{TEXT("Ash cloud"), TEXT("35 km up"), &AshTop},
				{TEXT("Glowing flows"), TEXT("buried 400 km²"), &Buried},
				{TEXT("The whole world"), TEXT("0.5 °C colder"), &Colder},
				{TEXT("The cold lasted"), TEXT("about two years"), &ColdFor},
				{TEXT("Killed"), TEXT("189 under collapsing roofs"), &Unwarned}},
			TEXT("Newhall, Hendley and Stauffer 1997, USGS Fact Sheet 113-97. Newhall and Punongbayan 1996, Fire and Mud. NASA Earth Observatory.")},
		{"tambora", TEXT("Tambora"), TEXT("10 April 1815, Indonesia. The largest eruption in recorded history. In the cold summer that followed, harvests failed in Europe and North America."),
			{{TEXT("Ash cloud"), TEXT("43 km up"), &AshTop},
				{TEXT("The whole world"), TEXT("0.4 to 0.8 °C colder in the tropics and the north"), &Colder},
				{TEXT("Killed"), TEXT("over 71,000, most of them by hunger and disease"), &Unwarned}},
			TEXT("Oppenheimer 2003, Progress in Physical Geography 27, 230. Raible et al. 2016, WIREs Climate Change 7, 569.")},
		{"toba", TEXT("Toba"), TEXT("About 74,000 years ago, Indonesia. A lake about 100 km long fills the hole that it left."),
			{{TEXT("Glowing flows"), TEXT("buried 20,000 to 30,000 km²"), &Buried},
				{TEXT("Ash in central India"), TEXT("up to 10 cm"), &AshAt<24500, 82000>},
				{TEXT("The whole world"), TEXT("3.5 to 10.7 °C colder, say large climate models"), &Colder},
				{TEXT("Killed"), TEXT("nobody knows"), &Unwarned}},
			TEXT("Costa et al. 2014, Frontiers in Earth Science 2, 16. Enger et al. 2024, arXiv:2404.01675.")},
		{"yellowstone", TEXT("Yellowstone"), TEXT("The last great eruption was 640,000 years ago. The US Geological Survey puts the chance of another at about 1 in 730,000 a year. Smaller eruptions are far more likely."),
			{{TEXT("Ash in Billings, Montana"), TEXT("from a few cm to over 1 m"), &AshAt<45783, -108501>},
				{TEXT("Ash in Des Moines, Iowa"), TEXT("a few cm"), &AshAt<41600, -93609>},
				{TEXT("Ash in New York"), TEXT("a few mm or less"), &AshAt<40713, -74006>}},
			TEXT("US Geological Survey. Mastin, Van Eaton and Lowenstern 2014, Geochemistry, Geophysics, Geosystems 15, 3459.")},
	};
	return List;
}

const char* IdNow(const AImpactScene& S)
{
	const auto Placed = [&S](double Latitude, double Longitude) { return FMath::Abs(S.LatitudeDeg - Latitude) < 0.01 && FMath::Abs(S.LongitudeDeg - Longitude) < 0.01; };
	if (S.IsNuclear())
	{
		const FImpactAttack::FPlan& Plan = S.Attack().Plan();
		for (const NuclearPreset& P : nuclearPresets())
			if (P.latitudeDeg && Plan.Count == 1 && Plan.War < 0 && Plan.Weapon.yieldKt == P.scenario.yieldKt && Plan.Weapon.burstHeightM == P.scenario.burstHeightM && Plan.Weapon.fissionShare == P.scenario.fissionShare && Placed(*P.latitudeDeg, *P.longitudeDeg))
				return P.id;
		return nullptr;
	}
	if (S.IsQuake())
	{
		const QuakeScenario& Quake = S.Tremor().Scenario();
		for (const FamousQuake& P : famousQuakes())
			if (Quake.magnitude == P.scenario.magnitude && Quake.kind == P.scenario.kind && Quake.lengthM == P.scenario.lengthM && Quake.start == P.scenario.start && Quake.strikeDeg == P.scenario.strikeDeg && Placed(P.latitudeDeg, P.longitudeDeg))
				return P.id;
		return nullptr;
	}
	if (S.IsStar())
		return S.Shine().Famous();
	if (S.IsVolcano())
		return S.Vent().Famous();
	if (S.IsSolar())
		return S.Solar().Famous();
	if (S.IsEverywhere())
		return nullptr;
	const Scenario& Now = S.GetScenario();
	for (const Preset& P : presets())
		if (Now.diameterM == P.scenario.diameterM && Now.densityKgM3 == P.scenario.densityKgM3 && Now.speedMps == P.scenario.speedMps && Now.angleDeg == P.scenario.angleDeg && Now.strengthPa == P.scenario.strengthPa && Placed(P.latitudeDeg, P.longitudeDeg))
			return P.id;
	return nullptr;
}

const FHappening* HappeningNow(const AImpactScene* S)
{
	const char* Id = S ? IdNow(*S) : nullptr;
	return Id ? Happenings().FindByPredicate([Id](const FHappening& H) { return !FCStringAnsi::Strcmp(H.Id, Id); }) : nullptr;
}
} // namespace

bool SImpactPanel::IsReal() const { return HappeningNow(Scene.Get()) != nullptr; }
const char* AImpactScene::Famous() const { return IdNow(*this); }

bool SImpactPanel::IsForecast() const
{
	const FHappening* Now = IsQuake() || IsStar() || IsVolcano() ? HappeningNow(Scene.Get()) : nullptr;
	if (Now && std::any_of(famousEruptions().begin(), famousEruptions().end(), [Now](const FamousEruption& E) { return E.year == 0 && !FCStringAnsi::Strcmp(E.id, Now->Id); }))
		return true;
	if (Now && std::any_of(famousStars().begin(), famousStars().end(), [Now](const FamousStar& S) { return S.year == 0 && !FCStringAnsi::Strcmp(S.id, Now->Id); }))
		return true;
	return Now && std::any_of(famousQuakes().begin(), famousQuakes().end(), [Now](const FamousQuake& Q) { return Q.year == 0 && !FCStringAnsi::Strcmp(Q.id, Now->Id); });
}

FString SImpactPanel::RealPlace() const
{
	const FHappening* Now = HappeningNow(Scene.Get());
	return Now ? Say(Now->Where) : FString();
}

FString SImpactPanel::RealAbout() const
{
	const FHappening* Now = HappeningNow(Scene.Get());
	return Now ? Say(Now->About) : FString();
}

TSharedRef<SWidget> SImpactPanel::RealPage()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	const auto Text = [this](const FLinearColor& Colour, bool bBold, TFunction<FString(const FHappening&)> Write, float Size = 15) {
		return Words([this, Write] {
			const FHappening* Now = Screen == EScreen::Results && Page == EPage::Real ? HappeningNow(Scene.Get()) : nullptr;
			return Now ? Write(*Now) : FString();
		}, Size, bBold, Colour);
	};
	const auto Line = [](TSharedRef<SWidget> Known, TSharedRef<SWidget> Here) {
		return SNew(SHorizontalBox) + SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 12, 0)[ Known ] + SHorizontalBox::Slot().FillWidth(1)[ Here ];
	};
	Put(Box, Text(Ink, false, [](const FHappening& H) { return Say(H.About); }));
	Put(Box, Line(Words([this] { return IsForecast() ? Say(TEXT("What experts expect")) : Say(TEXT("What is known")); }, 14, true, Soft), Words(Say(TEXT("What this simulation says")), 14, true, Soft)), 18);
	Put(Box, SNew(SBox), 8);
	int32 Most = 0;
	for (const FHappening& H : Happenings())
		Most = FMath::Max(Most, H.All.Num());
	struct FLast
	{
		const FHappening* Of = nullptr;
		double Seconds = 0;
		bool bDone = false;
		FString Text;
	};
	for (int32 i = 0; i < Most; ++i)
	{
		const auto Known = [i](const FHappening& H) {
			const FString Fact = i < H.All.Num() ? H.All[i].Known : FString();
			const FString Share = Fact.LeftChop(1);
			return Fact.EndsWith(TEXT("%")) && Share.IsNumeric() ? Percent(FCString::Atoi(*Share)) : Say(*Fact); // languages write a bare share in their own way
		};
		// Some take a millisecond to work out, so not every frame.
		const auto Simulated = [this, i, Last = MakeShared<FLast>()](const FHappening& H) {
			const double Now = FPlatformTime::Seconds();
			const bool bDone = Scene->IsFluid() && Scene->GetFluid()->Progress().finished;
			if (Last->Of != &H || Last->bDone != bDone || (!bDone && Now - Last->Seconds > 0.3))
				*Last = {&H, Now, bDone, i >= H.All.Num() ? FString() : H.All[i].bBlast && Scene->GetBlast()->IsWorking() ? Say(TEXT("still simulating…")) : H.All[i].Here(*Scene)};
			return Last->Text;
		};
		Put(Box, When([this, i] { const FHappening* Now = HappeningNow(Scene.Get()); return Now && i < Now->All.Num(); }, SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ Rule() ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 2)[ Text(Soft, false, [i](const FHappening& H) { return i < H.All.Num() ? Say(H.All[i].What) : FString(); }, 14) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[ Line(Text(Ink, false, Known), Text(Ink, true, Simulated)) ]));
	}
	Put(Box, Rule());
	Put(Box, Text(Soft, false, [](const FHappening& H) { return Say(TEXT("Sources: {0}"), {Say(H.Source)}); }, 14), 10);
	return Box;
}
