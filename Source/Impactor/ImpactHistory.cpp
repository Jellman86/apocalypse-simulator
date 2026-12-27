// The real events among the examples: what is known about each, beside what the model says about the same thing.
#include "ImpactPanel.h"

#include "ImpactCore/Deaths.h"
#include "ImpactScene.h"
#include "ImpactText.h"

#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"

using namespace impact;
using namespace ImpactText;

namespace
{
struct FKnown
{
	const TCHAR* What;
	const TCHAR* Known;
	FString (*Here)(const AImpactScene&);
};
struct FHappening
{
	const char* Id; // of the preset
	const TCHAR* About;
	TArray<FKnown> All;
	const TCHAR* Source;
};

const Summary& Rock(const AImpactScene& S) { return S.Sim().summary(); }
const Nuclear& Bomb(const AImpactScene& S) { return S.Attack().Bomb(); }
FString Up(double M) { return Metres(M) + TEXT(" up"); }
FString None(const AImpactScene&) { return TEXT("none"); }
FString Kilopascals(double Pa) { return Num(Pa / 1000) + TEXT(" kPa"); }
FString Power(const AImpactScene& S) { return Energy(Rock(S).entryEnergyMt); }
FString BurstAt(const AImpactScene& S) { return Up(Rock(S).burstAltitudeM); }
FString Wide(const AImpactScene& S) { return Rock(S).craterDiameterM.best > 0 ? Metres(Rock(S).craterDiameterM.best) : FString(TEXT("none")); }
FString Across(const AImpactScene& S) { return Metres(S.GetScenario().diameterM) + TEXT(", our choice"); }
template <int32 Km> FString Debris(const AImpactScene& S) { return Metres(S.Sim().effectsAt(Km * 1000.0).ejectaThicknessM); }

FString Victims(const AImpactScene& S)
{
	const TOptional<FImpactShare> All = S.KilledInAll();
	return !All ? FString(TEXT("counting…")) : All->Killed < 1 ? FString(TEXT("nobody")) : TEXT("about ") + Many(ThreeFigures(All->Killed)) + TEXT(" of today's people");
}

FString VictimsByBomb(const AImpactScene& S)
{
	const FImpactAttack::FReach* Reach = S.Attack().Reach();
	return !Reach || !Reach->bPeople ? FString(TEXT("counting…")) : Many(ThreeFigures(Reach->Toll.killed)) + TEXT(" to ") + Many(ThreeFigures(Reach->Toll.killedByDay)) + TEXT(" of today's people");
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
	return Of.Text().IsEmpty() ? FString(TEXT("none")) : Of.Text();
}

// Pressures at which [MED] and Glasstone & Dolan have brick buildings and wooden homes collapse. See Docs/NUCLEAR.md.
FString Brick(const AImpactScene& S) { return Metres(Bomb(S).radiusOfOverpressure(42600)); }
FString Wood(const AImpactScene& S) { return Metres(Bomb(S).radiusOfOverpressure(26800)); }
FString BombCloud(const AImpactScene& S) { return Up(Bomb(S).summary().cloudTopM); }

// Every number here is from the sources named, which Docs/EVIDENCE.md links to.
const TArray<FHappening>& Happenings()
{
	static const TArray<FHappening> List = {
		{"chelyabinsk", TEXT("15 February 2013, southern Russia. The largest to hit since Tunguska, caught by dashboard and security cameras."),
			{{TEXT("Energy"), TEXT("400 to 600 kt"), &Power},
				{TEXT("Bursts"), TEXT("30 km up"), &BurstAt},
				{TEXT("In the city, 40 km to the side"), TEXT("2.6 to 3.8 kPa"), [](const AImpactScene& S) { return Kilopascals(S.Sim().overpressureAt(40e3, UE_DOUBLE_HALF_PI)); }},
				{TEXT("Windows break"), TEXT("out to 120 km"), [](const AImpactScene& S) { return TEXT("out to ") + Metres(S.Sim().radiusOfOverpressure(kWindowBreakPa, UE_DOUBLE_HALF_PI)); }},
				{TEXT("Crater"), TEXT("none, but a hole 8 m wide in the ice of a lake"), &None},
				{TEXT("Killed"), TEXT("nobody. Over 1,000 asked for medical help"), &Victims}},
			TEXT("Popova et al. 2013, Science 342, 1069. Brown et al. 2013, Nature 503, 238.")},
		{"tunguska", TEXT("30 June 1908, Siberia. It flattened a forest where hardly anybody lived."),
			{{TEXT("Energy"), TEXT("10 to 20 Mt"), &Power},
				{TEXT("Bursts"), TEXT("11.5 km up, in the best fit"), &BurstAt},
				{TEXT("Forest felled"), TEXT("2,150 km²"), [](const AImpactScene& S) {
					// Half the trees fall at 35 to 55 m/s, says the first source.
					const auto Area = [&S](double Mps) {
						double Sum = 0;
						constexpr int32 Sides = 36;
						for (int32 I = 0; I < Sides; ++I)
							for (double D = 250; D < 1e5; D += 500)
								if (S.Sim().effectsAt(D, UE_DOUBLE_TWO_PI * (I + 0.5) / Sides).windMps >= Mps)
									Sum += D * 500 * UE_DOUBLE_TWO_PI / Sides;
						return Num(Sum / 1e6);
					};
					return Area(55) + TEXT(" to ") + Area(35) + TEXT(" km²");
				}},
				{TEXT("Crater"), TEXT("none"), &None},
				{TEXT("Killed"), TEXT("at least 3"), &Victims}},
			TEXT("NASA/TM-220174, 2018. Boyarkina et al. 1964. Jenniskens et al. 2019, Icarus 327, 4.")},
		{"barringer", TEXT("About 50,000 years ago, Arizona. An iron asteroid, and the best preserved crater on Earth."),
			{{TEXT("Energy"), TEXT("9 Mt"), &Power},
				{TEXT("Reaches the ground"), TEXT("2.5 Mt of it"), [](const AImpactScene& S) { return Energy(Rock(S).surfaceEnergyJ / 4.184e15) + TEXT(" of it"); }},
				{TEXT("Crater"), TEXT("1.2 km wide"), [](const AImpactScene& S) { return Wide(S) + TEXT(" wide"); }},
				{TEXT("Depth"), TEXT("170 m today, partly filled"), [](const AImpactScene& S) { return Metres(Rock(S).craterDepthM) + TEXT(" when fresh"); }}},
			TEXT("Melosh and Collins 2005, Nature 434, 157, for the energy. The crater can be measured.")},
		{"ries", TEXT("About 15 million years ago, southern Germany. The town of Nördlingen stands inside the crater."),
			{{TEXT("Crater"), TEXT("24 km wide"), [](const AImpactScene& S) { return Wide(S) + TEXT(" wide"); }},
				{TEXT("Debris 19 km from the middle"), TEXT("up to 121 m deep"), &Debris<19>},
				{TEXT("Debris at 30 km"), TEXT("less than 40 m"), &Debris<30>}},
			TEXT("Wulf et al. 2014, EGU2014-6040.")},
		{"chicxulub", TEXT("66 million years ago, Mexico. The dinosaurs died out after it."),
			{{TEXT("Crater"), TEXT("180 to 200 km wide"), [](const AImpactScene& S) { return Wide(S) + TEXT(" wide"); }},
				{TEXT("Earthquake"), TEXT("magnitude 10 to 11"), [](const AImpactScene& S) { return FString::Printf(TEXT("magnitude %.1f"), Rock(S).seismicMagnitude.best); }},
				{TEXT("Debris at 300 km"), TEXT("10 to 80 m deep"), &Debris<300>},
				{TEXT("Debris at 2,250 km"), TEXT("1 to 10 cm"), &Debris<2250>},
				{TEXT("Debris at 9,500 km"), TEXT("1 to 10 mm"), &Debris<9500>}},
			TEXT("Schulte et al. 2010, Science 327, 1214. DePalma et al. 2019, PNAS 116, 8190.")},
		{"eltanin", TEXT("About 2.5 million years ago, west of Cape Horn. The only asteroid known to have hit the deep ocean, found by the pieces it left in the mud."),
			{{TEXT("Size"), TEXT("1 to 2 km"), &Across},
				{TEXT("Sea there"), TEXT("4 to 5 km deep"), [](const AImpactScene& S) { return Metres(S.GetScenario().waterDepthM) + TEXT(" deep"); }},
				{TEXT("Crater in the seabed"), TEXT("none found so far"), [](const AImpactScene& S) { return Wide(S) + TEXT(" wide"); }}},
			TEXT("Gersonde et al. 1997, Nature 390, 357. Shuvalov and Gersonde 2014, Meteoritics & Planetary Science 49, 1171. Speed and angle are our choice.")},
		{"2024yr4", TEXT("It will miss. In February 2025 it had a chance of 3.1% to hit on 22 December 2032, the highest ever for one of its size, until better measurements ruled that out. Nigeria lay on its possible path, so here it falls on Lagos."),
			{{TEXT("Size"), TEXT("53 to 67 m"), [](const AImpactScene& S) { return Metres(S.GetScenario().diameterM); }},
				{TEXT("Energy"), TEXT("about 8 Mt"), &Power},
				{TEXT("Bursts"), TEXT("in the air, most likely"), &BurstAt}},
			TEXT("NASA Planetary Defense, 2025. Density and angle are our choice.")},
		{"hiroshima", TEXT("6 August 1945, 8:15 in the morning."),
			{{TEXT("Brick buildings fall"), TEXT("out to 1.34 km"), [](const AImpactScene& S) { return TEXT("out to ") + Brick(S); }},
				{TEXT("Wooden homes ruined"), TEXT("out to 2 km"), [](const AImpactScene& S) { return TEXT("out to ") + Wood(S); }},
				{TEXT("Die within 1 km"), TEXT("86%"), &Die<0, 1000>},
				{TEXT("From 1 to 2.6 km"), TEXT("27%"), &Die<1000, 2600>},
				{TEXT("From 2.6 to 5 km"), TEXT("2%"), &Die<2600, 5000>},
				{TEXT("Killed"), TEXT("66,000 by the count of 1946. Later ones are higher"), &VictimsByBomb}},
			TEXT("Manhattan Engineer District 1946. Glasstone and Dolan 1977, Table 12.09.")},
		{"nagasaki", TEXT("9 August 1945, 11:02 in the morning. Hills sheltered part of the city, which the model leaves out."),
			{{TEXT("Brick buildings fall"), TEXT("out to 1.62 km"), [](const AImpactScene& S) { return TEXT("out to ") + Brick(S); }},
				{TEXT("Wooden homes ruined"), TEXT("out to 2.4 km"), [](const AImpactScene& S) { return TEXT("out to ") + Wood(S); }},
				{TEXT("Die within 1 km"), TEXT("88%"), &Die<0, 1000>},
				{TEXT("From 1 to 2.6 km"), TEXT("34%"), &Die<1000, 2600>},
				{TEXT("From 2.6 to 5 km"), TEXT("1%"), &Die<2600, 5000>},
				{TEXT("Killed"), TEXT("39,000 by the count of 1946. Later ones are higher"), &VictimsByBomb}},
			TEXT("Manhattan Engineer District 1946. Glasstone and Dolan 1977, Table 12.09.")},
		{"castle_bravo", TEXT("1 March 1954, Bikini. The largest American test. Its fallout made people ill on islands far downwind."),
			{{TEXT("Cloud"), TEXT("35 km up"), &BombCloud},
				{TEXT("Crater"), TEXT("1.83 km wide, 73 m deep, in wet coral"), [](const AImpactScene& S) { return Metres(2 * Bomb(S).summary().craterRadiusM.best) + TEXT(" wide, ") + Metres(Bomb(S).summary().craterDepthM.best) + TEXT(" deep, in dry soil"); }},
				{TEXT("Dose 160 km downwind"), TEXT("33 Gy in four days"), [](const AImpactScene& S) {
					const std::optional<FalloutPoint> At = Bomb(S).falloutAt(160934, 0);
					return At ? Num(At->doseGy(At->arrivalSeconds, At->arrivalSeconds + 96 * 3600)) + TEXT(" Gy, with a wind chosen to fit") : FString();
				}}},
			TEXT("DASA 1251, 1964. Glasstone and Dolan 1977, sections 9.104 to 9.120.")},
		{"tsar_bomba", TEXT("30 October 1961, Novaya Zemlya. The largest explosion people have ever made."),
			{{TEXT("Cloud"), TEXT("64 km up"), &BombCloud},
				{TEXT("Homes ruined"), TEXT("out to 35 km"), [](const AImpactScene& S) { return TEXT("out to ") + Wood(S); }},
				{TEXT("A village 55 km away"), TEXT("all buildings destroyed"), [](const AImpactScene& S) {
					const auto Blast = Bomb(S).effectsAt(55e3).blast;
					return Blast ? Kilopascals(Blast->overpressurePa) + TEXT(": ") + UTF8_TO_TCHAR(blastDamage(Blast->overpressurePa)) : FString();
				}},
				{TEXT("Windows break"), TEXT("in places out to 900 km, where the air bent the sound back down"), [](const AImpactScene& S) { return TEXT("out to ") + Metres(Bomb(S).radiusOfOverpressure(kWindowBreakPa)); }}},
			TEXT("Nuclear Weapon Archive. It rests on Russian accounts, which nobody else could check.")},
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

TSharedRef<SWidget> SImpactPanel::History()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	const auto Text = [this](FLinearColor Colour, TFunction<FString(const FHappening&)> Write) {
		return SNew(STextBlock).Font(Font(9)).ColorAndOpacity(Colour).AutoWrapText(true).Text_Lambda([this, Write] {
			const FHappening* Now = HappeningNow(Scene.Get());
			return Now ? FText::FromString(Write(*Now)) : FText();
		});
	};
	const auto Line = [&](TSharedRef<SWidget> What, TSharedRef<SWidget> Known, TSharedRef<SWidget> Here) {
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[ SNew(SBox).WidthOverride(96).Padding(FMargin(0, 0, 8, 6))[ What ] ]
			+ SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 8, 6)[ Known ]
			+ SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 0, 6)[ Here ];
	};
	const auto Head = [](const TCHAR* Title) { return SNew(STextBlock).Font(Font(8, true)).ColorAndOpacity(Muted).Text(FText::FromString(Title)); };
	Box->AddSlot().AutoHeight()[ Heading(TEXT("What really happened")) ];
	Box->AddSlot().AutoHeight().Padding(0, 6, 0, 8)[ Text(Ink, [](const FHappening& H) { return FString(H.About); }) ];
	Box->AddSlot().AutoHeight()[ Line(SNew(SBox), Head(TEXT("Known")), Head(TEXT("Simulated"))) ];
	int32 Most = 0;
	for (const FHappening& H : Happenings())
		Most = FMath::Max(Most, H.All.Num());
	struct FLast
	{
		const FHappening* Of = nullptr;
		double Seconds = 0;
		FString Text;
	};
	for (int32 i = 0; i < Most; ++i)
	{
		// Some take a millisecond to work out, so not every frame.
		const auto Simulated = [this, i, Last = MakeShared<FLast>()](const FHappening& H) {
			const double Now = FPlatformTime::Seconds();
			if (Last->Of != &H || Now - Last->Seconds > 0.3)
				*Last = {&H, Now, i < H.All.Num() ? H.All[i].Here(*Scene) : FString()};
			return Last->Text;
		};
		Box->AddSlot().AutoHeight()[ When([this, i] { const FHappening* Now = HappeningNow(Scene.Get()); return Now && i < Now->All.Num(); },
			Line(Text(Muted, [i](const FHappening& H) { return i < H.All.Num() ? FString(H.All[i].What) : FString(); }), Text(Ink, [i](const FHappening& H) { return i < H.All.Num() ? FString(H.All[i].Known) : FString(); }),
				Text(Ink, Simulated))) ];
	}
	Box->AddSlot().AutoHeight().Padding(0, 2, 0, 0)[ Note([this] { const FHappening* Now = HappeningNow(Scene.Get()); return Now ? TEXT("Known from: ") + FString(Now->Source) : FString(); }) ];
	return When([this] { return HappeningNow(Scene.Get()) != nullptr; }, Box);
}
