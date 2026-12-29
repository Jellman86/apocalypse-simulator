// A Sun that fades, brightens or goes out on the panel: its settings, and what becomes of the Earth and of the observer.
#include "ImpactPanel.h"

#include "ImpactMode.h"
#include "ImpactScene.h"

#include "Widgets/Layout/SBox.h"

using namespace impact;
using namespace ImpactText;
using namespace ImpactUi;

namespace
{
constexpr double DayS = 86400, YearDays = 365.25;
constexpr double JupiterAu = 5.2, SaturnAu = 9.58;

bool GoesOut(const SunChange& C) { return C.share <= 0 && C.years <= 0; } // like a lamp
// How the light of the Sun compares with what it once was, or will be.
FString InItsLife(double Share)
{
	const double In = SunYears::yearsFromNow(Share);
	return Share <= 0 || FMath::IsNearlyEqual(Share, 1, 0.004) ? FString() : !FMath::IsFinite(In) ? Say(TEXT("Not even the newborn Sun was that faint."))
		: In < 0 ? Say(TEXT("The Sun was that faint about {0} ago, when it was younger."), {Years(-In)}) : Say(TEXT("The Sun will be that bright in about {0}. It grows brighter as it ages."), {Years(In)});
}
} // namespace

// ---- What becomes of the observer ----------------------------------------------------------------------------

FString SImpactPanel::SunlightVerdict() const
{
	const FWarmHere* H = WarmHere();
	if (!H)
		return Say(TEXT("Working out who lives and who dies here…"));
	return Then(Scene->Sunlight().Change().share <= 0 ? Say(TEXT("It gets dark, and it stays dark.")) : FString(), WarmthVerdict(*H));
}

void SImpactPanel::TellSunlight(TFunctionRef<void(FEvent)> Add) const
{
	const SunChange& C = Scene->Sunlight().Change();
	const FString Left = Say(TEXT("It gives {0} of today's light"), {Percent(FMath::RoundToInt32(100 * C.share))});
	if (GoesOut(C))
	{
		Add({0, Say(TEXT("dark")), Say(TEXT("The Sun goes dark")), Say(TEXT("It went out {0} ago. Its last light has just arrived"), {Seconds(kSunlightS)})});
		const LastGlow Jupiter = lastGlow(JupiterAu), Saturn = lastGlow(SaturnAu);
		Add({Jupiter.least, Say(TEXT("planets")), Say(TEXT("The planets go out")), Say(TEXT("Jupiter after {0} to {1}, Saturn after {2} to {3}. The Sun's last light has to reach them and return here. The stars stay"), {Seconds(Jupiter.least), Seconds(Jupiter.most), Seconds(Saturn.least), Seconds(Saturn.most)})});
	}
	else if (C.years <= 0)
		Add({0, Say(TEXT("start")), C.share < 1 ? Say(TEXT("The Sun gets darker")) : Say(TEXT("The Sun gets brighter")), Left});
	else
	{
		Add({0, Say(TEXT("start")), C.share < 1 ? Say(TEXT("The Sun begins to fade")) : Say(TEXT("The Sun begins to grow brighter")), FString()});
		Add({C.years * YearDays * DayS, Say(TEXT("complete")), C.share <= 0 ? Say(TEXT("The Sun has gone out")) : Say(TEXT("The Sun stops changing")), C.share <= 0 ? FString() : Left});
	}
	if (const FWarmHere* H = WarmHere())
		TellWarmth(Add, *H);
}

// ---- What becomes of the Earth -------------------------------------------------------------------------------

FString SImpactPanel::SunlightOften() const { return IsSunlight() ? InItsLife(Scene->Sunlight().Change().share) : FString(); }

TSharedRef<SWidget> SImpactPanel::SunlightPage()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	const auto Of = [this](TFunction<FString(const SunChange&)> Text) { return [this, Text] { return IsSunlight() ? Text(Scene->Sunlight().Change()) : FString(); }; };
	const auto Story = [this] {
		const char* Id = IsSunlight() ? Scene->Sunlight().Imagined() : nullptr;
		for (const ImaginedSun& One : imaginedSuns())
			if (Id && !FCStringAnsi::Strcmp(One.id, Id))
				return Say(One.about);
		return FString();
	};
	Put(Box, When([Story] { return !Story().IsEmpty(); }, SNew(SBox).Padding(FMargin(0, 0, 0, 12))[ Words(Story) ]));
	Put(Box, Early([this] { return IsSunlight(); }, Say(TEXT("Killed")), [this] { const FWarmHere* H = IsSunlight() ? WarmHere() : nullptr; return H ? WarmthKilled(*H) : FString(); }));
	Put(Box, Fact(Say(TEXT("Sunlight")), Of([this](const SunChange& C) {
		const double Now = SunYears::shareAt(C, Scene->GetTime() / DayS);
		return Now <= 0 ? Say(TEXT("none")) : Say(TEXT("{0} of today's"), {Percent(FMath::RoundToInt32(100 * Now))});
	})));
	Put(Box, Early([this] { return IsSunlight(); }, Say(TEXT("World temperature")), [this] { return IsSunlight() ? WorldWarmth() : FString(); }));
	Put(Box, Early([this] { return IsSunlight(); }, Say(TEXT("Sea")), [this] { return IsSunlight() ? SeaOfIce() : FString(); }));
	// Then only the heat from within the Earth is left: 92 mW/m2 (Davies and Davies 2010), which a black body gives off at 36 K.
	Put(Box, Fact(Say(TEXT("In the end")), Of([](const SunChange& C) { return C.share > 0 ? FString() : Say(TEXT("about {0}. Only the heat from inside the Earth is left then"), {Celsius(-237)}); })));
	Put(Box, Fact(Say(TEXT("How often")), Of([](const SunChange& C) { return C.share <= 0 ? Say(TEXT("never")) : InItsLife(C.share); })));
	Put(Box, CityWarmth(), 16);
	Put(Box, Words(Of([](const SunChange& C) {
		return Then(Say(TEXT("The temperatures are a sketch. They follow the heat of the land, the sea and the ice, but they leave out clouds that thicken or vanish.")),
			C.share <= 0 && C.years <= 0 ? Say(TEXT("Some books say −73 °C after a year. That leaves out how long the sea keeps its heat, and the ice that then covers it.")) : C.share > 1.05 ? Say(TEXT("Above 110% sunlight, the sea would begin to boil away. That is not simulated.")) : FString());
	}), 14, false, Soft), 14);
	return Box;
}

FString SImpactPanel::SunlightHeadline() const
{
	const SunChange& C = Scene->Sunlight().Change();
	if (const char* Id = Scene->Sunlight().Imagined())
		for (const ImaginedSun& One : imaginedSuns())
			if (!FCStringAnsi::Strcmp(One.id, Id))
				return Say(One.name);
	const FString Tenths = Percent(FMath::RoundToInt32(100 * FMath::Abs(1 - C.share)));
	return C.share <= 0 ? (C.years > 0 ? Say(TEXT("The Sun fades away")) : Say(TEXT("The Sun goes out"))) : C.share < 0.995 ? Say(TEXT("The Sun loses {0} of its light"), {Tenths}) : C.share < 1.005 ? Say(TEXT("The Sun stays as it is")) : Say(TEXT("The Sun gets {0} brighter"), {Tenths});
}

FString SImpactPanel::SunlightExpectation() const
{
	const std::shared_ptr<const WarmYears> Years = Scene->Warm();
	if (!Years)
		return FString();
	const SunChange& C = Scene->Sunlight().Change();
	const double Soon = C.years > 0 ? C.years : 1, Late = Soon + (C.share < 0.5 ? 10 : 100);
	const auto After = [&](double Of) { return Seconds(Of * YearDays * DayS); };
	return Say(TEXT("The world averages {0} today. After {1} it would be {2}, and after {3}, {4}."), {Celsius(Years->usualWorld()), After(Soon), Warmth(Years->world(Soon * YearDays)), After(Late), Warmth(Years->world(Late * YearDays))});
}

// ---- The settings --------------------------------------------------------------------------------------------

void SImpactPanel::ChangeSunlight(TFunctionRef<void(SunChange&)> Change)
{
	if (!Scene.IsValid())
		return;
	Mistake.Empty();
	SunChange Next = Scene->Sunlight().Change();
	Change(Next);
	Scene->SetSunlight(Next, false);
}

TSharedRef<SWidget> SImpactPanel::SunlightSettings()
{
	const auto Now = [this]() -> const SunChange& { return Scene->Sunlight().Change(); };
	const auto One = [this, Now](FControl Settings, TFunction<double(const SunChange&)> Read, TFunction<void(SunChange&, double)> Write) {
		Settings.Read = [this, Now, Read] { return Scene.IsValid() ? Read(Now()) : 1.0; };
		Settings.Write = [this, Write](double V) { ChangeSunlight([&Write, V](SunChange& C) { Write(C, V); }); };
		Settings.Problem = [Now, Write](double V) {
			SunChange Next = Now();
			Write(Next, V);
			return FImpactSunlight::Problem(Next);
		};
		return Control(MoveTemp(Settings));
	};
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Put(Box, One({.Label = Say(TEXT("Final sunlight")), .Tag = "Sunlight", .Low = 0, .High = 100 * SunYears::kBoils, .Step = 1, .Units = {{TEXT("%"), 1}, {TEXT(""), 1}}, .Format = [](double V) { return V < 0.05 ? Say(TEXT("none")) : Say(TEXT("{0}%"), {Exact(ThreeFigures(V))}); },
		.Marks = {{Say(TEXT("no light")), 0}, {Say(TEXT("half as bright")), 50}, {Say(TEXT("today")), 100}}}, [](const SunChange& C) { return 100 * C.share; }, [](SunChange& C, double V) { C.share = V / 100; }), 18);
	Put(Box, Words([this, Now] { return !Scene.IsValid() ? FString() : Now().share <= 0 ? Say(TEXT("The Sun goes out. Its last light takes eight minutes to reach us.")) : InItsLife(Now().share); }, 14, false, Soft), 2);
	Put(Box, One({.Label = Say(TEXT("How long that takes")), .Tag = "Sunlight years", .Low = 0, .High = 200, .Step = 1, .Units = {{TEXT(""), 1}}, .Format = [](double V) { return V < 0.005 ? Say(TEXT("at once")) : V < 1.005 ? Say(TEXT("1 year")) : Say(TEXT("{0} years"), {Exact(ThreeFigures(V))}); },
		.Marks = {{Say(TEXT("at once")), 0}, {Say(TEXT("a lifetime")), 80}}}, [](const SunChange& C) { return C.years; }, [](SunChange& C, double V) { C.years = V; }), 14);
	Put(Box, Words(Say(TEXT("Begins in")), 15, true), 16);
	Put(Box, Seasons([this, Now] { return Scene.IsValid() ? FMath::RoundToInt32(Now().day) : 80; }, [this](int Day) { ChangeSunlight([Day](SunChange& C) { C.day = Day; }); }), 8);
	Put(Box, Words(Say(TEXT("Sets which half of the Earth starts in summer.")), 14, false, Soft), 6);
	Put(Box, Words([this, Now] { return Scene.IsValid() && Now().share < 0.7 ? Say(TEXT("The Sun could not do this. The heat inside it would keep it shining for millions of years. But it shows what its light does for us.")) : Now().share < 1 ? Say(TEXT("The Sun was this faint long ago, and has grown brighter ever since.")) : Say(TEXT("The Sun does change like this, but over hundreds of millions of years.")); }, 14), 16);
	Put(Box, PlaceSettings(), 18);
	Put(Box, SNew(SBox), 20);
	return Box;
}
