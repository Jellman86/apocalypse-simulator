// Everything on the panels that is about nuclear weapons: the questions, the settings and the results.
#include "ImpactPanel.h"

#include "ImpactMap.h"
#include "ImpactMode.h"
#include "ImpactScene.h"
#include "ImpactText.h"

#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformProcess.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SGridPanel.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"

using namespace impact;
using namespace ImpactText;

namespace
{
constexpr double HiroshimaKt = 16;

FString Yield(double Kt) { return Kt >= 1000 ? Exact(Kt / 1000) + TEXT(" Mt") : Exact(Kt) + TEXT(" kt"); }
FString Dose(double Gray) { return Gray >= 0.1 ? Num(Gray) + TEXT(" Gy") : Num(Gray * 1000) + TEXT(" mGy"); }
FString Dead(double People) { return People < 1 ? FString(TEXT("nobody")) : TEXT("about ") + Many(ThreeFigures(People)); }
// At night, and by day where that is noticeably more.
FString Killed(const Toll& T) { return T.killedByDay > 1.05 * T.killed + 1 ? Many(ThreeFigures(T.killed)) + TEXT(" to ") + Many(ThreeFigures(T.killedByDay)) : Dead(T.killed); }

// "50 × 100 kt", or its name.
FString Described(const FImpactAttack& A)
{
	if (const War* W = A.War())
		return FString::Printf(TEXT("%s, %d"), UTF8_TO_TCHAR(W->name.c_str()), W->year);
	return (A.Plan().Count > 1 ? FString::FromInt(A.Plan().Count) + TEXT(" × ") : FString()) + Yield(A.Plan().Weapon.yieldKt);
}

FString Where(const NuclearScenario& Weapon)
{
	return Weapon.burstHeightM <= 0 ? FString(TEXT("on the ground")) : Metres(Weapon.burstHeightM) + TEXT(" above the ground");
}

void AddTo(const TSharedRef<SVerticalBox>& Box, TSharedRef<SWidget> Widget, float Top = 0) { Box->AddSlot().AutoHeight().Padding(0, Top, 0, 0)[ Widget ]; }
} // namespace

bool SImpactPanel::IsNuclear() const { return Scene.IsValid() && Scene->IsNuclear(); }
bool SImpactPanel::IsWar() const { return IsNuclear() && Scene->Attack().War(); }

void SImpactPanel::ChangePlan(TFunctionRef<void(FImpactAttack::FPlan&)> Change)
{
	if (!Scene.IsValid())
		return;
	Mistake.Empty();
	FImpactAttack::FPlan Next = Scene->Attack().Plan();
	Change(Next);
	Scene->SetPlan(Next, false);
}

// ---- Settings ------------------------------------------------------------------------------------------------

TSharedRef<SWidget> SImpactPanel::YieldControl()
{
	return Control({.Label = TEXT("Yield"), .Low = 0.01, .High = 100000, .Units = {{TEXT("kt"), 1}, {TEXT("mt"), 1000}, {TEXT("t"), 0.001}}, .Format = Yield,
		.Note = [] { return FString(TEXT("as so much TNT")); },
		.Read = [this] { return Scene.IsValid() ? Scene->Attack().Plan().Weapon.yieldKt : 1.0; },
		.Write = [this](double V) { ChangePlan([V](FImpactAttack::FPlan& P) { P.Weapon.yieldKt = V; }); },
		.Problem = [this](double V) {
			FImpactAttack::FPlan P = Scene->Attack().Plan();
			P.Weapon.yieldKt = V;
			return FImpactAttack::Problem(P);
		}});
}

TSharedRef<SWidget> SImpactPanel::HeightControl()
{
	return Control({.Label = TEXT("Height of burst"), .Low = 10, .High = kNuclearMaxBurstM, .bZero = true, .Units = {{TEXT("m"), 1}, {TEXT("km"), 1000}},
		.Format = [](double V) { return V <= 0 ? FString(TEXT("0 m")) : V >= 1000 ? Exact(V / 1000) + TEXT(" km") : Exact(V) + TEXT(" m"); },
		.Note = [this] { return FString(Scene.IsValid() && Scene->Attack().Plan().bBestHeight ? TEXT("widest damage") : TEXT("")); },
		.Read = [this] { return Scene.IsValid() ? Scene->Attack().Plan().Weapon.burstHeightM : 0.0; },
		.Write = [this](double V) { ChangePlan([V](FImpactAttack::FPlan& P) { P.Weapon.burstHeightM = V, P.bBestHeight = false; }); },
		.Problem = [this](double V) {
			FImpactAttack::FPlan P = Scene->Attack().Plan();
			P.Weapon.burstHeightM = V;
			return FImpactAttack::Problem(P);
		}});
}

TSharedRef<SWidget> SImpactPanel::CountControl()
{
	return Control({.Label = TEXT("Number of weapons"), .Low = 1, .High = FImpactAttack::MostWeapons, .Units = {{TEXT(""), 1}}, .Format = [](double V) { return Exact(V, 0); },
		.Read = [this] { return Scene.IsValid() ? static_cast<double>(Scene->Attack().Plan().Count) : 1.0; },
		.Write = [this](double V) { ChangePlan([V](FImpactAttack::FPlan& P) { P.Count = FMath::RoundToInt32(V); }); },
		.Problem = [this](double V) {
			FImpactAttack::FPlan P = Scene->Attack().Plan();
			P.Count = FMath::RoundToInt32(V);
			return FImpactAttack::Problem(P);
		}});
}

TSharedRef<SWidget> SImpactPanel::SpacingControl()
{
	return When([this] { return IsNuclear() && Scene->Attack().Plan().Count > 1; }, Control({.Label = TEXT("Distance between them"), .Low = 100, .High = 100000, .bZero = true, .Units = {{TEXT("m"), 1}, {TEXT("km"), 1000}},
		.Format = [this](double V) { return Metres(V > 0 || !Scene.IsValid() ? V : Scene->Attack().SpacingM()); },
		.Note = [this] { return FString(Scene.IsValid() && Scene->Attack().Plan().SpacingM > 0 ? TEXT("") : TEXT("circles of destruction touch")); },
		.Read = [this] { return Scene.IsValid() ? Scene->Attack().Plan().SpacingM : 0.0; },
		.Write = [this](double V) { ChangePlan([V](FImpactAttack::FPlan& P) { P.SpacingM = V; }); },
		.Problem = [this](double V) {
			FImpactAttack::FPlan P = Scene->Attack().Plan();
			P.SpacingM = V;
			return FImpactAttack::Problem(P);
		}}));
}

TSharedRef<SWidget> SImpactPanel::WindControls()
{
	const auto Wind = [this](const TCHAR* Label, double High, double By, TArray<TPair<const TCHAR*, double>> Units, TFunction<FString(double)> Format, TFunction<FString()> Note, double NuclearScenario::*Field) {
		return Control({.Label = Label, .Low = 0, .High = High, .Step = By, .Units = MoveTemp(Units), .Format = MoveTemp(Format), .Note = MoveTemp(Note),
			.Read = [this, Field] { return Scene.IsValid() ? Scene->Attack().Plan().Weapon.*Field : 0.0; },
			.Write = [this, Field](double V) { ChangePlan([V, Field](FImpactAttack::FPlan& P) { P.Weapon.*Field = V; }); },
			.Problem = [this, Field](double V) {
				FImpactAttack::FPlan P = Scene->Attack().Plan();
				P.Weapon.*Field = V;
				return FImpactAttack::Problem(P);
			}});
	};
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Wind(TEXT("Wind"), 50, 0.1, {{TEXT("km/h"), 1 / 3.6}, {TEXT("m/s"), 1}, {TEXT("mph"), 0.44704}}, [](double V) { return Exact(V * 3.6, 0) + TEXT(" km/h"); },
			[] { return FString(TEXT("average up to the cloud")); }, &NuclearScenario::windMps) ]
		+ SVerticalBox::Slot().AutoHeight()[ Wind(TEXT("Wind direction"), 360, 1, {{TEXT(""), 1}}, [](double V) { return Exact(V, 0) + TEXT("°"); },
			[this] { return TEXT("to the ") + Compass(Scene.IsValid() ? Scene->Attack().Plan().Weapon.windToDeg : 0); }, &NuclearScenario::windToDeg) ];
}

// The warheads of today and the bombs of the past, as buttons.
TSharedRef<SWidget> SImpactPanel::WeaponButtons()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	for (const bool bToday : {true, false})
	{
		const TSharedRef<SWrapBox> Wrap = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(5, 5));
		for (const NuclearPreset& Preset : nuclearPresets())
			if (bToday == !Preset.latitudeDeg)
				Wrap->AddSlot()[ Button(FText::FromString(UTF8_TO_TCHAR(Preset.name)), [this, &Preset] {
					ChangePlan([&Preset](FImpactAttack::FPlan& P) {
						const NuclearScenario Was = P.Weapon;
						P.Weapon = Preset.scenario;
						P.Weapon.windMps = Was.windMps, P.Weapon.windToDeg = Was.windToDeg, P.Weapon.visibilityM = Was.visibilityM;
						P.bBestHeight = !Preset.latitudeDeg;
						P.War = -1;
					});
				}, [this, &Preset] {
					return IsNuclear() && !IsWar() && Scene->Attack().Plan().Weapon.yieldKt == Preset.scenario.yieldKt && Scene->Attack().Plan().Weapon.fissionShare == Preset.scenario.fissionShare;
				}) ];
		AddTo(Box, Heading(bToday ? TEXT("In service now") : TEXT("From the past")), bToday ? 0 : 10);
		AddTo(Box, Wrap, 6);
	}
	return Box;
}

TSharedRef<SWidget> SImpactPanel::AttackInputs()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	const TSharedRef<SVerticalBox> Own = SNew(SVerticalBox);
	AddTo(Own, Heading(TEXT("Weapon")));
	AddTo(Own, YieldControl(), 6);
	AddTo(Own, HeightControl());
	const TSharedRef<SWrapBox> Heights = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(5, 5));
	Heights->AddSlot()[ Button(FText::FromString(TEXT("Air burst")), [this] { ChangePlan([](FImpactAttack::FPlan& P) { P.bBestHeight = true; }); }, [this] { return IsNuclear() && Scene->Attack().Plan().bBestHeight; }) ];
	Heights->AddSlot()[ Button(FText::FromString(TEXT("Ground burst")), [this] { ChangePlan([](FImpactAttack::FPlan& P) { P.bBestHeight = false, P.Weapon.burstHeightM = 0; }); },
		[this] { return IsNuclear() && !Scene->Attack().Plan().bBestHeight && Scene->Attack().Plan().Weapon.burstHeightM == 0; }) ];
	AddTo(Own, Heights);
	AddTo(Own, CountControl(), 8);
	AddTo(Own, SpacingControl());
	AddTo(Own, Heading(TEXT("Wind, which carries the fallout")), 4);
	AddTo(Own, WindControls(), 6);
	AddTo(Own, WeaponButtons(), 4);
	AddTo(Box, When([this] { return !IsWar(); }, Own));
	AddTo(Box, When([this] { return IsWar(); }, SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Heading(TEXT("Published plan")) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[ SNew(STextBlock).Font(Font(11, true)).ColorAndOpacity(Ink).AutoWrapText(true).Text_Lambda([this] { return IsWar() ? FText::FromString(Described(Scene->Attack())) : FText(); }) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[ Paragraph(TEXT("Its places and weapons are fixed. Choose a place below to look at the explosion nearest to it.")) ]));
	return Box;
}

// ---- Questions -----------------------------------------------------------------------------------------------

TSharedRef<SWidget> SImpactPanel::WeaponPage()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	AddTo(Box, YieldControl(), 10);
	AddTo(Box, WeaponButtons(), 4);
	AddTo(Box, Paragraph(TEXT("About 1,300 of Russia's warheads are of the 100 kt kind. Yields are secret, so these are estimates by the Federation of American Scientists and others.")), 10);
	return Box;
}

TSharedRef<SWidget> SImpactPanel::HeightPage()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	AddTo(Box, Choice(TEXT("In the air"), TEXT("At the height that flattens the most houses. The usual choice against a city. Hardly any fallout."), [this] { ChangePlan([](FImpactAttack::FPlan& P) { P.bBestHeight = true; }); },
		[this] { return IsNuclear() && Scene->Attack().Plan().bBestHeight; }), 10);
	AddTo(Box, Choice(TEXT("On the ground"), TEXT("Against bunkers and runways. Destroys less, but digs a crater and sends the dust downwind as deadly fallout."), [this] { ChangePlan([](FImpactAttack::FPlan& P) { P.bBestHeight = false, P.Weapon.burstHeightM = 0; }); },
		[this] { return IsNuclear() && !Scene->Attack().Plan().bBestHeight && Scene->Attack().Plan().Weapon.burstHeightM == 0; }), 8);
	AddTo(Box, HeightControl(), 14);
	AddTo(Box, When([this] { return IsNuclear() && Scene->Attack().HasFallout(); }, SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Heading(TEXT("Wind, which carries the fallout")) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[ WindControls() ]), 8);
	return Box;
}

TSharedRef<SWidget> SImpactPanel::ManyPage()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	AddTo(Box, Paragraph(TEXT("Missiles often carry several warheads, and a large city could be the target of dozens.")), 8);
	AddTo(Box, CountControl(), 10);
	const TSharedRef<SWrapBox> Counts = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(5, 5));
	for (const TPair<const TCHAR*, int32>& C : {TPair<const TCHAR*, int32>{TEXT("Just one"), 1}, {TEXT("A Yars missile, 3"), 3}, {TEXT("A Bulava missile, 6"), 6}, {TEXT("10"), 10}, {TEXT("50"), 50}, {TEXT("200"), 200}})
		Counts->AddSlot()[ Button(FText::FromString(C.Key), [this, N = C.Value] { ChangePlan([N](FImpactAttack::FPlan& P) { P.Count = N; }); }, [this, N = C.Value] { return IsNuclear() && Scene->Attack().Plan().Count == N; }) ];
	AddTo(Box, Counts, 2);
	AddTo(Box, SpacingControl(), 14);
	AddTo(Box, Paragraph(TEXT("They are laid out in a honeycomb around the place you chose, which is how studies do it. Real targets would be particular buildings, bases and factories.")), 8);
	return Box;
}

TSharedRef<SWidget> SImpactPanel::PlansPage()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	AddTo(Box, Paragraph(TEXT("None of these happened. They come from exercises, declassified studies and a report to the US Congress, all more than 40 years old. The people are those who live there today.")), 8);
	const std::vector<War>& All = FImpactAttack::Wars();
	for (int32 i = 0; i < static_cast<int32>(All.size()); ++i)
	{
		const War& W = All[i];
		double Megatons = 0;
		for (const impact::Burst& B : W.bursts)
			Megatons += B.weapon.yieldKt / 1000;
		const int32 Weapons = static_cast<int32>(W.bursts.size());
		AddTo(Box, Choice(FString::Printf(TEXT("%s, %d"), UTF8_TO_TCHAR(W.name.c_str()), W.year), FString::Printf(TEXT("%s weapon%s, %s. %s"), *Exact(Weapons, 0), Weapons == 1 ? TEXT("") : TEXT("s"), *Energy(Megatons), UTF8_TO_TCHAR(W.about.c_str())),
			[this, i] {
				ChangePlan([i](FImpactAttack::FPlan& P) { P.War = i; });
				if (Rig() && IsSettingUp())
					Rig()->ShowMap();
			}, [this, i] { return IsWar() && Scene->Attack().Plan().War == i; }), 8);
	}
	return Box;
}

TSharedRef<SWidget> SImpactPanel::ReadyAttackPage()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	const auto Own = [this](TFunction<FString(const FImpactAttack&)> Text) { return [this, Text] { return IsWar() ? FString() : Text(Scene->Attack()); }; };
	AddTo(Box, Row(TEXT("Plan"), [this] { return IsWar() ? Described(Scene->Attack()) : FString(); }), 10);
	AddTo(Box, Row(TEXT("Weapons"), Own([](const FImpactAttack& A) { return Described(A); })));
	AddTo(Box, Row(TEXT("Explode"), Own([](const FImpactAttack& A) { return Where(A.Plan().Weapon); })));
	AddTo(Box, Row(TEXT("Apart"), Own([](const FImpactAttack& A) { return A.Plan().Count > 1 ? Metres(A.SpacingM()) : FString(); })));
	AddTo(Box, Row(TEXT("Over"), Own([this](const FImpactAttack&) { return ImpactPlaceName(); })));
	AddTo(Box, Row(TEXT("Wind"), Own([](const FImpactAttack& A) { return A.HasFallout() ? Exact(A.Plan().Weapon.windMps * 3.6, 0) + TEXT(" km/h towards the ") + Compass(A.Plan().Weapon.windToDeg) : FString(); })));
	AddTo(Box, Row(TEXT("You"), [this] { return Scene->GetHome().Name.IsEmpty() ? FString(TEXT("not chosen")) : Scene->GetHome().Name + TEXT(", ") + Metres(Scene->ObserverM) + (IsWar() ? TEXT(" from the nearest") : TEXT(" away")); }));
	return Box;
}

TSharedRef<SWidget> SImpactPanel::ExpectAttack()
{
	const auto Counted = [this](TFunction<FString(const Toll&)> Which) {
		return [this, Which] {
			if (!IsNuclear())
				return FString();
			const FImpactAttack::FReach* Reach = Scene->Attack().Reach();
			return Reach && Reach->bPeople ? Which(Reach->Toll) : FString(TEXT("counting…"));
		};
	};
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[ Heading(TEXT("What to expect")) ]
		+ SVerticalBox::Slot().AutoHeight()[ Row(TEXT("Energy"), [this] {
			const double Kt = IsNuclear() ? 1000 * Scene->Attack().Strike().yieldMt() : 0;
			return Energy(Kt / 1000) + TEXT(" of TNT") + (Kt >= 1.5 * HiroshimaKt ? TEXT(", ") + Num(Kt / HiroshimaKt) + TEXT(" times Hiroshima") : FString());
		}) ]
		+ SVerticalBox::Slot().AutoHeight()[ Row(TEXT("Killed"), Counted(&Killed)) ]
		+ SVerticalBox::Slot().AutoHeight()[ Row(TEXT("Injured"), Counted([](const Toll& T) { return Dead(T.injured); })) ]
		+ SVerticalBox::Slot().AutoHeight()[ Note([] { return FString(TEXT("On the first day, without fallout and fires.")); }) ];
}

// ---- Results -------------------------------------------------------------------------------------------------

TSharedRef<SWidget> SImpactPanel::AttackPage()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	const auto A = [this]() -> const FImpactAttack& { return Scene->Attack(); };
	const auto S = [this]() -> const NuclearSummary& { return Scene->Attack().Bomb().summary(); };
	// Rows about one weapon mean little when they are all different.
	const auto Each = [this, S](TFunction<FString(const NuclearSummary&)> Text) { return [this, S, Text] { return IsNuclear() && !IsWar() ? Text(S()) : FString(); }; };

	AddTo(Box, Title([this, A] { return IsNuclear() ? Described(A()) + (IsWar() ? FString() : TEXT(", ") + Where(A().Plan().Weapon)) : FString(); }));
	AddTo(Box, When([this] { return IsWar(); }, SNew(STextBlock).Font(Font(9)).ColorAndOpacity(Ink).AutoWrapText(true).Text_Lambda([this, A] { return IsWar() ? FText::FromString(UTF8_TO_TCHAR(A().War()->about.c_str())) : FText(); })), 6);
	AddTo(Box, Row(TEXT("Energy"), [this, A] {
		const double Kt = IsNuclear() ? 1000 * A().Strike().yieldMt() : 0;
		return Kt <= 0 ? FString() : Energy(Kt / 1000) + TEXT(" of TNT") + (FMath::Abs(Kt / HiroshimaKt - 1) < 0.02 ? FString() : TEXT(", ") + Num(Kt / HiroshimaKt) + TEXT(" times Hiroshima"));
	}), 8);
	AddTo(Box, Row(TEXT("Weapons"), [this, A] {
		const int32 Count = IsNuclear() ? static_cast<int32>(A().Strike().bursts().size()) : 1;
		const double Last = IsNuclear() ? A().Strike().lastSeconds() : 0;
		return Count < 2 ? FString() : Exact(Count, 0) + (Last > 0 ? TEXT(", the last one after ") + Seconds(Last) : TEXT(", all at once"));
	}));
	AddTo(Box, Row(TEXT("Fireball"), Each([](const NuclearSummary& M) { return Metres(2 * M.fireballRadiusM) + TEXT(" wide, glows for ") + Seconds(M.fadedSeconds); })));
	AddTo(Box, Row(TEXT("Crater"), Each([](const NuclearSummary& M) { return M.craterRadiusM.best > 0 ? Metres(2 * M.craterRadiusM.best) + TEXT(" wide, ") + Metres(M.craterDepthM.best) + TEXT(" deep") : FString(TEXT("none")); })));
	AddTo(Box, Row(TEXT("Cloud"), Each([](const NuclearSummary& M) { return TEXT("rises ") + Metres(M.cloudTopM) + TEXT(" and spreads ") + Metres(2 * M.cloudRadiusM) + TEXT(" wide in ") + Seconds(M.cloudStableSeconds); })));
	AddTo(Box, Row(TEXT("Fallout"), Each([](const NuclearSummary& M) { return FString(!M.makesFallout ? TEXT("little, because the fireball stays clear of the ground") : M.nearFalloutLimit ? TEXT("some, perhaps heavy, downwind") : TEXT("heavy, downwind")); })));

	const auto Counted = [this, A](TFunction<FString(const Toll&)> Which) {
		return [this, A, Which] {
			const FImpactAttack::FReach* Reach = IsNuclear() ? A().Reach() : nullptr;
			return Reach && Reach->bPeople ? Which(Reach->Toll) : FString(TEXT("counting…"));
		};
	};
	AddTo(Box, Heading(TEXT("People")), 8);
	AddTo(Box, Row(TEXT("Killed"), Counted(&Killed)), 6);
	AddTo(Box, Row(TEXT("Injured"), Counted([](const Toll& T) { return Dead(T.injured); })));
	AddTo(Box, Note([] { return FString(TEXT("On the first day and without warning. The lower number is at night, with everybody at home. The higher one is on a sunny afternoon, with a quarter of them outdoors in sight of the fireball. Fallout and fires come on top.")); }));

	AddTo(Box, History(), 10);
	AddTo(Box, Heading(TEXT("How far it reaches")), 10);
	AddTo(Box, Note([] { return FString(TEXT("Click one to put it on the map or take it off.")); }), 4);
	AddTo(Box, RingList(), 4);

	const auto Told = [this, A](const TCHAR* Label, std::string War::*Field) {
		return When([this] { return IsWar(); }, SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ Heading(Label) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[ SNew(STextBlock).Font(Font(9)).ColorAndOpacity(Muted).AutoWrapText(true).Text_Lambda([this, A, Field] { return IsWar() ? FText::FromString(UTF8_TO_TCHAR((A().War()->*Field).c_str())) : FText(); }) ]);
	};
	AddTo(Box, Told(TEXT("From the source"), &War::documented), 10);
	AddTo(Box, Told(TEXT("Assumed here"), &War::assumed), 10);
	AddTo(Box, When([this] { return IsWar(); }, Note([] { return FString(TEXT("Where the source is silent, air bursts are at the height that flattens the most houses, and several weapons on one place are spread out so that their circles of destruction touch.")); })), 4);
	AddTo(Box, Told(TEXT("Source"), &War::source), 10);
	AddTo(Box, When([this] { return IsWar(); }, SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth()[ Button(FText::FromString(TEXT("Open the source")), [this, A] { if (IsWar()) FPlatformProcess::LaunchURL(UTF8_TO_TCHAR(A().War()->link.c_str()), nullptr, nullptr); }) ]), 6);
	AddTo(Box, Note([this, S] {
		FString Text;
		if (IsNuclear() && !IsWar())
			for (const std::string& Line : S().notes)
				Text += (Text.IsEmpty() ? TEXT("") : TEXT("\n")) + FString(UTF8_TO_TCHAR(Line.c_str()));
		return Text;
	}), 8);
	return Box;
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

// What reaches the observer.
void SImpactPanel::TellAttack(TFunctionRef<void(double Seconds, const TCHAR* Title, const FString& Detail)> Add) const
{
	const StrikeHere& H = HereAttacked();
	const std::vector<impact::Burst>& Bursts = Scene->Attack().Strike().bursts();
	const auto From = [&](int32 Index, double Metres) {
		if (Bursts.size() < 2)
			return FString();
		const FString Place = UTF8_TO_TCHAR(Bursts[Index].place.c_str());
		return FString::Printf(TEXT("\nFrom the one %s %s"), *ImpactText::Metres(Metres), Place.IsEmpty() ? TEXT("away") : *(TEXT("away, ") + Place));
	};
	if (H.heatFrom >= 0 && H.heat.exposureJm2 > 1000)
		Add(H.heatSeconds, TEXT("Flash of heat"), FString::Printf(TEXT("%s kJ/m² within %s\n%s%s"), *Num(H.heat.exposureJm2 / 1000), *Seconds(H.heat.seconds),
			H.heat.burn == NuclearBurn::None ? TEXT("Bare skin gets warm") : *(FString(UTF8_TO_TCHAR(toString(H.heat.burn))) + TEXT(" on bare skin in the open")), *From(H.heatFrom, H.heatDistanceM)));
	if (H.promptGy.best > 0.01)
		Add(H.heatSeconds + 1, TEXT("Radiation from the fireball"), FString::Printf(TEXT("%s in the first minute, in the open\n%s"), *Dose(H.promptGy.best), UTF8_TO_TCHAR(radiationEffect(H.promptGy.best))));
	if (H.blastFrom >= 0)
		Add(H.blastSeconds, TEXT("Air blast"), FString::Printf(TEXT("%s above normal, %s of wind\n%s%s"), *Pressure(H.blast.overpressurePa), *Wind(H.blast.windMps), UTF8_TO_TCHAR(H.blast.damage), *From(H.blastFrom, H.blastDistanceM)));
	if (const double Day = H.falloutGy(0, H.falloutSeconds + 86400); !H.fallout.empty() && Day > 0.001)
		Add(H.falloutSeconds, TEXT("Fallout arrives"), FString::Printf(TEXT("%s if you stay outdoors for the next 24 hours, %s in a basement\nOutdoors: %s"), *Dose(Day), *Dose(H.falloutGy(0, H.falloutSeconds + 86400, 10)), UTF8_TO_TCHAR(radiationEffect(Day))));
}

// How the dose from fallout adds up. [GD] Table 9.120 gives the basement of a wooden house a protection factor of 10 to 20.
TSharedRef<SWidget> SImpactPanel::DoseTable()
{
	const TSharedRef<SGridPanel> Grid = SNew(SGridPanel).FillColumn(0, 1.2f).FillColumn(1, 1).FillColumn(2, 1);
	const auto Cell = [&](int32 Column, int32 Line, TFunction<FString()> Text) {
		Grid->AddSlot(Column, Line).Padding(0, 0, 4, 4)
			[ SNew(STextBlock).Font(Font(9)).ColorAndOpacity(Line == 0 || Column == 0 ? Muted : Ink).Text_Lambda([this, Text] { return IsNuclear() ? FText::FromString(Text()) : FText(); }) ];
	};
	Cell(1, 0, [] { return FString(TEXT("Outdoors")); });
	Cell(2, 0, [] { return FString(TEXT("Basement")); });
	const TPair<const TCHAR*, double> Spans[] = {{TEXT("First hour"), 3600}, {TEXT("First day"), 86400}, {TEXT("First week"), 7 * 86400}, {TEXT("First month"), 30 * 86400}, {TEXT("First year"), 365 * 86400.0}};
	for (int32 i = 0; i < UE_ARRAY_COUNT(Spans); ++i)
	{
		Cell(0, i + 1, [Label = FString(Spans[i].Key)] { return Label; });
		for (const int32 Column : {1, 2})
			Cell(Column, i + 1, [this, Column, Span = Spans[i].Value] {
				const StrikeHere& H = HereAttacked();
				return Dose(H.falloutGy(0, H.falloutSeconds + Span, Column == 1 ? 1 : 10));
			});
	}
	return When([this] { return IsNuclear() && !HereAttacked().fallout.empty() && HereAttacked().falloutGy(0, 1e9) > 0.001; }, SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Heading(TEXT("Dose from the fallout, once it arrives")) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[ Grid ]
		+ SVerticalBox::Slot().AutoHeight()[ Note([] { return FString(TEXT("5 Gy kills most people without care, and 1 Gy makes some ill. Real winds change on the way, so fallout is patchy and can land elsewhere.")); }) ]);
}
