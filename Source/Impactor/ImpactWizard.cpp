// The way in: one question at a time, with typical answers to choose from, and then Simulate.
#include "ImpactPanel.h"

#include "ImpactFluid.h"
#include "ImpactMap.h"
#include "ImpactMode.h"
#include "ImpactScene.h"
#include "ImpactText.h"

#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"

using namespace impact;
using namespace ImpactText;

static double Volume(double DiameterM) { return UE_DOUBLE_PI / 6 * FMath::Cube(DiameterM); }

static FString Weight(double Kg)
{
	const double Tonnes = Kg / 1000;
	return Tonnes >= 1e12 ? Num(Tonnes / 1e12) + TEXT(" trillion tonnes") : Tonnes >= 1e9 ? Num(Tonnes / 1e9) + TEXT(" billion tonnes") : Tonnes >= 1e6 ? Num(Tonnes / 1e6) + TEXT(" million tonnes") : Num(Tonnes) + TEXT(" tonnes");
}

TConstArrayView<SImpactPanel::EQuestion> SImpactPanel::Asked() const
{
	using enum EQuestion;
	static constexpr EQuestion Asteroid[] = {What, Made, Size, Path, Where, Ready}, OfWeapon[] = {What, Where, Weapon, Height, Many, ReadyAttack}, OfWar[] = {What, Plans, Where, ReadyAttack};
	return Way == EWay::War ? MakeArrayView(OfWar) : Way == EWay::Weapon ? MakeArrayView(OfWeapon) : MakeArrayView(Asteroid);
}

void SImpactPanel::Take(EWay Which)
{
	Way = Which;
	if (!Scene.IsValid())
		return;
	Scene->SetNuclear(Way != EWay::Asteroid);
	if (Way == EWay::Weapon)
	{
		// Leave the places of the past and of published plans to them.
		Scene->SetGroundZero(Scene->ChosenPlace.X, Scene->ChosenPlace.Y);
		ChangePlan([](FImpactAttack::FPlan& P) { P.War = -1; });
	}
	else if (Way == EWay::War)
		ChangePlan([](FImpactAttack::FPlan& P) { P.War = FMath::Max(P.War, 0); });
	GoTo(1);
}

void SImpactPanel::GoTo(int32 NewStep)
{
	Step = FMath::Clamp(NewStep, 0, Asked().Num() - 1);
	Mistake.Empty();
	if (!Scene.IsValid())
		return;
	if (Controller())
		Controller()->SetPicking(false);
	using enum EQuestion;
	const EQuestion Now = Asked()[Step];
	const bool bAttack = Now != What && Way != EWay::Asteroid;
	Scene->SetNuclear(bAttack);
	// Look at the asteroid while choosing what it is, and at the planet while choosing how and where it comes in.
	const bool bPath = Now == Path || Now == Where || Now == Ready;
	Scene->SetSetup(bAttack ? AImpactScene::ESetup::Weapon : bPath ? AImpactScene::ESetup::Path : AImpactScene::ESetup::Asteroid);
	if (!Rig())
		return;
	// Everything it reaches, on a map: all along for a weapon, and last of all for an asteroid. A simulated one has yet
	// to work that out.
	if (bAttack || (Now == Ready && !(Scene->WantsFluid() && FluidRun::suits(Scene->GetScenario()))))
		Rig()->ShowMap();
	else
		bPath ? Rig()->ShowWayIn(Now != Path) : Rig()->Follow();
}

void SImpactPanel::Simulate()
{
	if (Controller())
		Controller()->SetPicking(false);
	Scene->Begin();
	Page = 0;
	if (Rig())
		Rig()->Follow();
}

bool SImpactPanel::IsSettingUp() const { return Scene.IsValid() && Scene->GetSetup() != AImpactScene::ESetup::None; }

// A large button with a line of explanation. Without an action it is something still to come.
TSharedRef<SWidget> SImpactPanel::Choice(const FString& Name, const FString& About, TFunction<void()> Action, TFunction<bool()> Active)
{
	return SNew(SButton).ButtonStyle(&ButtonStyle).IsFocusable(false).IsEnabled(static_cast<bool>(Action)).ContentPadding(FMargin(6, 5))
		.OnClicked_Lambda([Action] { Action(); return FReply::Handled(); })
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ SNew(STextBlock).Text(FText::FromString(Name)).AutoWrapText(true).Font(Font(11, true)).ColorAndOpacity_Lambda([Active] { return FSlateColor(Active && Active() ? Accent : Ink); }) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[ SNew(STextBlock).Text(FText::FromString(About)).Font(Font(9)).ColorAndOpacity(Muted).AutoWrapText(true) ]
		];
}

TSharedRef<SWidget> SImpactPanel::Wizard()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	const auto Add = [](const TSharedRef<SVerticalBox>& To, TSharedRef<SWidget> Widget, float Top = 0) { To->AddSlot().AutoHeight().Padding(0, Top, 0, 0)[ Widget ]; };
	const auto Set = [this](TFunction<void(Scenario&)> Change) {
		return [this, Change] {
			Scenario Next = Scene->GetScenario();
			Change(Next);
			Mistake.Empty();
			Scene->SetScenario(Next, false);
		};
	};
	// Typical values to choose from. One is lit while it is the value in use.
	const auto Chips = [&](std::initializer_list<TPair<const TCHAR*, double>> Values, double Scenario::*Field) {
		const TSharedRef<SWrapBox> Wrap = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(5, 5));
		for (const TPair<const TCHAR*, double>& V : Values)
			Wrap->AddSlot()[ Button(FText::FromString(V.Key), Set([Field, Value = V.Value](Scenario& S) { S.*Field = Value; }),
				[this, Field, Value = V.Value] { return Scene.IsValid() && Scene->GetScenario().*Field == Value; }) ];
		return Wrap;
	};

	Add(Box, SNew(STextBlock).Text(FText::FromString(TEXT("Apocalypse Simulator"))).Font(Font(18, true)).ColorAndOpacity(Ink));
	Add(Box, SNew(STextBlock).Font(Font(9)).ColorAndOpacity(Muted).Text_Lambda([this] { return FText::FromString(FString::Printf(TEXT("Step %d of %d"), Step + 1, Asked().Num())); }), 4);

	using enum EQuestion;
	const TPair<EQuestion, const TCHAR*> Titles[] = {{What, TEXT("What happens?")}, {Made, TEXT("What is it made of?")}, {Size, TEXT("How big is it?")}, {Path, TEXT("How does it come in?")}, {Where, nullptr}, {Ready, TEXT("Ready")},
		{Weapon, TEXT("Which weapon?")}, {Height, TEXT("Where does it explode?")}, {Many, TEXT("How many?")}, {Plans, TEXT("Which plan?")}, {ReadyAttack, TEXT("Ready")}};
	TMap<EQuestion, TSharedRef<SVerticalBox>> Pages;
	for (const TPair<EQuestion, const TCHAR*>& Title : Titles)
	{
		const TSharedRef<SVerticalBox> Of = Pages.Add(Title.Key, SNew(SVerticalBox));
		if (Title.Value)
			Add(Of, SNew(STextBlock).Text(FText::FromString(Title.Value)).Font(Font(15, true)).ColorAndOpacity(Ink));
		Add(Box, When([this, Question = Title.Key] { return Asked()[Step] == Question; }, Of), 12);
	}

	// What
	Add(Pages[What], Choice(TEXT("An asteroid or comet hits"), TEXT("Rock, iron or ice from space, from the size of a car to a small moon"), [this] { Take(EWay::Asteroid); }, [this] { return Way == EWay::Asteroid; }), 10);
	Add(Pages[What], Choice(TEXT("Nuclear weapons explode"), TEXT("One or hundreds, of any size, over any place"), [this] { Take(EWay::Weapon); }, [this] { return Way == EWay::Weapon; }), 8);
	Add(Pages[What], Choice(TEXT("A nuclear war plan is carried out"), TEXT("Real plans, exercises and studies from the Cold War that have been made public"), [this] { Take(EWay::War); }, [this] { return Way == EWay::War; }), 8);
	Add(Pages[What], Heading(TEXT("Or replay an impact that happened")), 16);
	const TSharedRef<SWrapBox> Impacts = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(5, 5));
	for (const Preset& P : presets())
		Impacts->AddSlot()[ Button(FText::FromString(UTF8_TO_TCHAR(P.name)), [this, &P] {
			Way = EWay::Asteroid;
			Scene->LoadPreset(P);
			GoTo(Asked().Num() - 1);
		}) ];
	Add(Pages[What], Impacts, 6);
	Add(Pages[What], Paragraph(TEXT("Two of these did not. 2024 YR4 will miss, although for some weeks in 2025 it looked as if it might hit in 2032. The 500 km giant is made up.")), 6);
	Add(Pages[What], Heading(TEXT("Or an explosion that happened")), 12);
	const TSharedRef<SWrapBox> Explosions = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(5, 5));
	for (const NuclearPreset& P : nuclearPresets())
		if (P.latitudeDeg)
			Explosions->AddSlot()[ Button(FText::FromString(UTF8_TO_TCHAR(P.name)), [this, &P] {
				Way = EWay::Weapon;
				Scene->LoadExplosion(P);
				GoTo(Asked().Num() - 1);
			}) ];
	Add(Pages[What], Explosions, 6);

	// Made of
	for (const Material& M : materials())
		Add(Pages[Made], Choice(UTF8_TO_TCHAR(M.name), UTF8_TO_TCHAR(M.about) + FString::Printf(TEXT(". %s kg/m³, typically %s km/s"), *Num(M.densityKgM3), *Num(M.speedMps / 1000)),
			Set([&M](Scenario& S) { S.densityKgM3 = M.densityKgM3; S.speedMps = M.speedMps; S.strengthPa = 0; }),
			[this, &M] { return Scene.IsValid() && Scene->GetScenario().densityKgM3 == M.densityKgM3; }), 8);
	Add(Pages[Made], DensityControl(), 14);

	// Size
	Add(Pages[Size], DiameterControl(), 10);
	Add(Pages[Size], Control({.Label = TEXT("Mass"), .Low = 500 * Volume(1), .High = 10000 * Volume(500000), .Units = {{TEXT("tonnes"), 1e3}, {TEXT("t"), 1e3}, {TEXT("kg"), 1}, {TEXT("milliontonnes"), 1e9}, {TEXT("billiontonnes"), 1e12}, {TEXT("trilliontonnes"), 1e15}},
		.Format = Weight,
		.Read = [this] { return Scene.IsValid() ? Scene->Sim().summary().massKg : 1.0; },
		.Write = [this](double Kg) {
			Scenario Next = Scene->GetScenario();
			Next.diameterM = FMath::Clamp(ThreeFigures(FMath::Pow(Kg / Next.densityKgM3 * 6 / UE_DOUBLE_PI, 1.0 / 3)), 1.0, 500000.0);
			Scene->SetScenario(Next, false);
		},
		.Problem = [this](double Kg) {
			Scenario Next = Scene->GetScenario();
			Next.diameterM = FMath::Pow(FMath::Max(Kg, 0.0) / Next.densityKgM3 * 6 / UE_DOUBLE_PI, 1.0 / 3);
			return FString(UTF8_TO_TCHAR(validate(Next).c_str()));
		}}));
	Add(Pages[Size], Heading(TEXT("As big as")), 8);
	Add(Pages[Size], Chips({{TEXT("Chelyabinsk, 20 m"), 20}, {TEXT("Meteor Crater, 40 m"), 40}, {TEXT("Tunguska, 60 m"), 60}, {TEXT("Apophis, 340 m"), 340}, {TEXT("Ries, 1.75 km"), 1750}, {TEXT("Dinosaur killer, 18 km"), 18000}, {TEXT("100 km"), 100000}, {TEXT("500 km"), 500000}}, &Scenario::diameterM), 6);

	// Path
	Add(Pages[Path], SpeedControl(), 10);
	Add(Pages[Path], Chips({{TEXT("Slowest, 11.2"), 11200}, {TEXT("Typical asteroid, 17"), 17000}, {TEXT("Typical comet, 51"), 51000}, {TEXT("Fastest, 72"), 72000}}, &Scenario::speedMps), 2);
	Add(Pages[Path], AngleControl(), 14);
	Add(Pages[Path], Chips({{TEXT("Grazing, 10°"), 10}, {TEXT("Most likely, 45°"), 45}, {TEXT("Straight down, 90°"), 90}}, &Scenario::angleDeg), 2);
	Add(Pages[Path], HeadingControl(), 14);
	Add(Pages[Path], Paragraph(TEXT("The dotted line is its real path down to the ground, bent by Earth's gravity. Drag the picture to look around it.")), 8);

	// Place. The places of a published plan are fixed.
	Add(Pages[Where], When([this] { return Way != EWay::War; }, SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ SNew(STextBlock).Font(Font(15, true)).ColorAndOpacity(Ink).Text_Lambda([this] { return FText::FromString(Way == EWay::Asteroid ? TEXT("Where does it hit?") : TEXT("Over which place?")); }) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[ Search(TEXT("Impact place"), TEXT("Town or coordinates"), [this](const FString&, double Latitude, double Longitude) { SetImpactPlace(Latitude, Longitude); }) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[ PickButton(false, TEXT("Point to it on the globe")) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 22)[ SNew(STextBlock).Font(Font(11, true)).ColorAndOpacity(Ink).AutoWrapText(true).Text_Lambda([this] { return Scene.IsValid() ? FText::FromString(ImpactPlaceName()) : FText(); }) ]));
	Add(Pages[Where], SNew(STextBlock).Font(Font(15, true)).ColorAndOpacity(Ink).Text_Lambda([this] { return FText::FromString(Way == EWay::War ? TEXT("Where are you?") : TEXT("And where are you?")); }));
	Add(Pages[Where], Paragraph(TEXT("To find out what you would feel. Remembered on this computer only.")), 4);
	Add(Pages[Where], Search(TEXT("Your place"), TEXT("Your town, or coordinates"), [this](const FString& Name, double Latitude, double Longitude) {
		Scene->SetHome({Name, Latitude, Longitude});
		if (IsWar())
			Scene->SetGroundZero(Latitude, Longitude); // look at the explosion nearest to it
	}), 10);
	Add(Pages[Where], PickButton(true, TEXT("Point to where you are")), 6);
	Add(Pages[Where], SNew(STextBlock).Font(Font(11, true)).ColorAndOpacity(Ink).AutoWrapText(true).Text_Lambda([this] {
		return !Scene.IsValid() || Scene->GetHome().Name.IsEmpty() ? FText::FromString(TEXT("Not chosen")) : FText::FromString(Scene->GetHome().Name + TEXT(", ") + Metres(Scene->ObserverM) + (IsWar() ? TEXT(" from the nearest explosion") : TEXT(" away")));
	}), 8);

	Add(Pages[Weapon], WeaponPage());
	Add(Pages[Height], HeightPage());
	Add(Pages[Many], ManyPage());
	Add(Pages[Plans], PlansPage());
	Add(Pages[ReadyAttack], ReadyAttackPage());

	// Ready
	const auto S = [this]() -> const Scenario& { return Scene->GetScenario(); };
	Add(Pages[Ready], Row(TEXT("Made of"), [S] {
		for (const Material& M : materials())
			if (S().densityKgM3 == M.densityKgM3)
				return FString(UTF8_TO_TCHAR(M.name));
		return Num(S().densityKgM3) + TEXT(" kg/m³");
	}), 10);
	Add(Pages[Ready], Row(TEXT("Size"), [this, S] { return Metres(S().diameterM) + TEXT(", ") + Weight(Scene->Sim().summary().massKg); }));
	Add(Pages[Ready], Row(TEXT("Comes in"), [this, S] { return FString::Printf(TEXT("at %s km/s and %s°, heading %s"), *Num(S().speedMps / 1000), *Num(S().angleDeg), *Compass(Scene->HeadingDeg)); }));
	Add(Pages[Ready], Row(TEXT("Hits"), [this, S] { return ImpactPlaceName() + (S().waterDepthM > 0 ? TEXT(", in water ") + Metres(S().waterDepthM) + TEXT(" deep") : FString()); }));
	Add(Pages[Ready], Row(TEXT("You"), [this] { return Scene->GetHome().Name.IsEmpty() ? FString(TEXT("not chosen")) : Scene->GetHome().Name; }));
	Add(Pages[Ready], SNew(SBox).Visibility_Lambda([this] { return Scene.IsValid() && FluidRun::suits(Scene->GetScenario()) ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
		[ SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ Heading(TEXT("How finely to simulate it")) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[ FluidButtons() ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[ Paragraph(TEXT("Finer shows more, but takes longer to work out.")) ] ], 10);

	// What it would do, at every step once there is something to say.
	Add(Box, When([this] { return Step > 0 && IsNuclear(); }, ExpectAttack()), 16);
	Add(Box, When([this] { return Step > 1 && Way == EWay::Asteroid; }, SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[ Heading(TEXT("What to expect")) ]
		+ SVerticalBox::Slot().AutoHeight()[ Row(TEXT("Energy"), [this] { return Energy(Scene->Sim().summary().entryEnergyMt) + TEXT(" of TNT"); }) ]
		+ SVerticalBox::Slot().AutoHeight()[ Row(TEXT("Happens"), [this] {
			const double Every = Scene->Sim().summary().recurrenceYears;
			return Every > 4.5e9 ? FString(TEXT("less than once in Earth's lifetime")) : TEXT("one this big or bigger about every ") + Years(Every) + TEXT(", somewhere on Earth");
		}) ]
		+ SVerticalBox::Slot().AutoHeight()[ Row(TEXT("Leaves"), [this] {
			const Summary& Out = Scene->Sim().summary();
			const double Depth = Scene->GetScenario().waterDepthM;
			if (Depth > 0 && Out.waterCraterDiameterM > 0)
				return TEXT("a hole ") + Metres(Out.waterCraterDiameterM) + TEXT(" wide in the sea, and tsunamis");
			return Out.outcome == Outcome::Airburst ? TEXT("no crater. It bursts ") + Metres(Out.burstAltitudeM) + TEXT(" up") : Out.craterDiameterM.best > 0 ? TEXT("a crater ") + Metres(Out.craterDiameterM.best) + TEXT(" wide") : FString();
		}) ]
		+ SVerticalBox::Slot().AutoHeight()[ Row(TEXT("Kills"), [this] {
			const TOptional<FImpactShare> All = Scene->KilledInAll();
			return !All ? FString() : All->Killed < 1 ? FString(TEXT("nobody")) : TEXT("about ") + ImpactText::Many(ThreeFigures(All->Killed)) + TEXT(" people on the first day");
		}) ]), 16);

	return Box;
}

TSharedRef<SWidget> SImpactPanel::WizardButtons()
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[ SNew(SBox).Padding(FMargin(0, 0, 6, 0)).Visibility_Lambda([this] { return Step > 0 ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })[ Button(FText::FromString(TEXT("Back")), [this] { GoTo(Step - 1); }) ] ]
		+ SHorizontalBox::Slot().AutoWidth()[ Button(FText::FromString(TEXT("Skip to all settings")), [this] { Simulate(); }) ]
		+ SHorizontalBox::Slot().HAlign(HAlign_Right)
		[ SNew(SButton).ButtonStyle(&MainStyle).IsFocusable(false)
			.OnClicked_Lambda([this] {
				if (Step == 0)
					Take(Way);
				else if (Step < Asked().Num() - 1)
					GoTo(Step + 1);
				else
					Simulate();
				return FReply::Handled();
			})
			[ SNew(STextBlock).Font(Font(11, true)).ColorAndOpacity(FLinearColor(0.02f, 0.02f, 0.02f)).Text_Lambda([this] { return FText::FromString(Step < Asked().Num() - 1 ? TEXT("Next") : TEXT("Simulate")); }) ] ];
}
