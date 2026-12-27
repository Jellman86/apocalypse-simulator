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

static constexpr int32 LastStep = 5;

static double Volume(double DiameterM) { return UE_DOUBLE_PI / 6 * FMath::Cube(DiameterM); }

static FString Weight(double Kg)
{
	const double Tonnes = Kg / 1000;
	return Tonnes >= 1e12 ? Num(Tonnes / 1e12) + TEXT(" trillion tonnes") : Tonnes >= 1e9 ? Num(Tonnes / 1e9) + TEXT(" billion tonnes") : Tonnes >= 1e6 ? Num(Tonnes / 1e6) + TEXT(" million tonnes") : Num(Tonnes) + TEXT(" tonnes");
}

void SImpactPanel::GoTo(int32 NewStep)
{
	Step = FMath::Clamp(NewStep, 0, LastStep);
	Mistake.Empty();
	if (!Scene.IsValid())
		return;
	if (Controller())
		Controller()->SetPicking(false);
	// Look at the asteroid while choosing what it is, and at the planet while choosing how and where it comes in.
	const bool bPath = Step >= 3;
	Scene->SetSetup(bPath ? AImpactScene::ESetup::Path : AImpactScene::ESetup::Asteroid);
	if (!Rig())
		return;
	// Last of all, everything it reaches. A simulated one has yet to work that out.
	if (Step == LastStep && !(Scene->WantsFluid() && FluidRun::suits(Scene->GetScenario())))
		Rig()->ShowMap();
	else
		bPath ? Rig()->ShowWayIn(Step > 3) : Rig()->Follow();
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
			+ SVerticalBox::Slot().AutoHeight()[ SNew(STextBlock).Text(FText::FromString(Name)).Font(Font(11, true)).ColorAndOpacity_Lambda([Active] { return FSlateColor(Active && Active() ? Accent : Ink); }) ]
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
	const auto Paragraph = [](const TCHAR* Text) { return SNew(STextBlock).Font(Font(9)).ColorAndOpacity(Muted).AutoWrapText(true).Text(FText::FromString(Text)); };

	Add(Box, SNew(STextBlock).Text(FText::FromString(TEXT("Apocalypse Simulator"))).Font(Font(18, true)).ColorAndOpacity(Ink));
	Add(Box, SNew(STextBlock).Font(Font(9)).ColorAndOpacity(Muted).Text_Lambda([this] { return FText::FromString(FString::Printf(TEXT("Step %d of %d"), Step + 1, LastStep + 1)); }), 4);

	TSharedRef<SVerticalBox> Pages[LastStep + 1] = {SNew(SVerticalBox), SNew(SVerticalBox), SNew(SVerticalBox), SNew(SVerticalBox), SNew(SVerticalBox), SNew(SVerticalBox)};
	const TCHAR* Titles[] = {TEXT("What hits the Earth?"), TEXT("What is it made of?"), TEXT("How big is it?"), TEXT("How does it come in?"), TEXT("Where does it hit?"), TEXT("Ready")};
	for (int32 i = 0; i <= LastStep; ++i)
	{
		Add(Pages[i], SNew(STextBlock).Text(FText::FromString(Titles[i])).Font(Font(15, true)).ColorAndOpacity(Ink));
		Add(Box, SNew(SBox).Visibility_Lambda([this, i] { return Step == i ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })[ Pages[i] ], 12);
	}

	// What
	Add(Pages[0], Choice(TEXT("An asteroid or comet"), TEXT("Rock, iron or ice from space, from the size of a car to a small moon"), [this] { GoTo(1); }, [] { return true; }), 10);
	Add(Pages[0], Choice(TEXT("A nuclear weapon"), TEXT("Coming next"), nullptr, nullptr), 8);
	Add(Pages[0], Heading(TEXT("Or start from one that happened")), 16);
	const TSharedRef<SWrapBox> Real = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(5, 5));
	for (const Preset& P : presets())
		Real->AddSlot()[ Button(FText::FromString(UTF8_TO_TCHAR(P.name)), [this, &P] {
			Scene->LoadPreset(P);
			GoTo(LastStep);
		}) ];
	Add(Pages[0], Real, 6);
	Add(Pages[0], Paragraph(TEXT("The 500 km giant is made up, to see what one of that size would do.")), 6);

	// Made of
	for (const Material& M : materials())
		Add(Pages[1], Choice(UTF8_TO_TCHAR(M.name), UTF8_TO_TCHAR(M.about) + FString::Printf(TEXT(". %s kg/m³, typically %s km/s"), *Num(M.densityKgM3), *Num(M.speedMps / 1000)),
			Set([&M](Scenario& S) { S.densityKgM3 = M.densityKgM3; S.speedMps = M.speedMps; S.strengthPa = 0; }),
			[this, &M] { return Scene.IsValid() && Scene->GetScenario().densityKgM3 == M.densityKgM3; }), 8);
	Add(Pages[1], DensityControl(), 14);

	// Size
	Add(Pages[2], DiameterControl(), 10);
	Add(Pages[2], Control({.Label = TEXT("Mass"), .Low = 500 * Volume(1), .High = 10000 * Volume(500000), .Units = {{TEXT("tonnes"), 1e3}, {TEXT("t"), 1e3}, {TEXT("kg"), 1}, {TEXT("milliontonnes"), 1e9}, {TEXT("billiontonnes"), 1e12}, {TEXT("trilliontonnes"), 1e15}},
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
	Add(Pages[2], Heading(TEXT("As big as")), 8);
	Add(Pages[2], Chips({{TEXT("Chelyabinsk, 20 m"), 20}, {TEXT("Meteor Crater, 40 m"), 40}, {TEXT("Tunguska, 60 m"), 60}, {TEXT("Apophis, 340 m"), 340}, {TEXT("Ries, 1.75 km"), 1750}, {TEXT("Dinosaur killer, 18 km"), 18000}, {TEXT("100 km"), 100000}, {TEXT("500 km"), 500000}}, &Scenario::diameterM), 6);

	// Path
	Add(Pages[3], SpeedControl(), 10);
	Add(Pages[3], Chips({{TEXT("Slowest, 11.2"), 11200}, {TEXT("Typical asteroid, 17"), 17000}, {TEXT("Typical comet, 51"), 51000}, {TEXT("Fastest, 72"), 72000}}, &Scenario::speedMps), 2);
	Add(Pages[3], AngleControl(), 14);
	Add(Pages[3], Chips({{TEXT("Grazing, 10°"), 10}, {TEXT("Most likely, 45°"), 45}, {TEXT("Straight down, 90°"), 90}}, &Scenario::angleDeg), 2);
	Add(Pages[3], HeadingControl(), 14);
	Add(Pages[3], Paragraph(TEXT("The dotted line is its real path down to the ground, bent by Earth's gravity. Drag the picture to look around it.")), 8);

	// Place
	Add(Pages[4], Search(TEXT("Impact place"), TEXT("Town or coordinates"), [this](const FString&, double Latitude, double Longitude) { SetImpactPlace(Latitude, Longitude); }), 10);
	Add(Pages[4], PickButton(false, TEXT("Point to it on the globe")), 6);
	Add(Pages[4], SNew(STextBlock).Font(Font(11, true)).ColorAndOpacity(Ink).AutoWrapText(true).Text_Lambda([this] { return Scene.IsValid() ? FText::FromString(ImpactPlaceName()) : FText(); }), 8);
	Add(Pages[4], SNew(STextBlock).Text(FText::FromString(TEXT("And where are you?"))).Font(Font(15, true)).ColorAndOpacity(Ink), 22);
	Add(Pages[4], Paragraph(TEXT("To find out what you would feel. Remembered on this computer only.")), 4);
	Add(Pages[4], Search(TEXT("Your place"), TEXT("Your town, or coordinates"), [this](const FString& Name, double Latitude, double Longitude) { Scene->SetHome({Name, Latitude, Longitude}); }), 10);
	Add(Pages[4], PickButton(true, TEXT("Point to where you are")), 6);
	Add(Pages[4], SNew(STextBlock).Font(Font(11, true)).ColorAndOpacity(Ink).AutoWrapText(true).Text_Lambda([this] {
		return !Scene.IsValid() || Scene->GetHome().Name.IsEmpty() ? FText::FromString(TEXT("Not chosen")) : FText::FromString(Scene->GetHome().Name + TEXT(", ") + Metres(Scene->ObserverM) + TEXT(" away"));
	}), 8);

	// Ready
	const auto S = [this]() -> const Scenario& { return Scene->GetScenario(); };
	Add(Pages[5], Row(TEXT("Made of"), [S] {
		for (const Material& M : materials())
			if (S().densityKgM3 == M.densityKgM3)
				return FString(UTF8_TO_TCHAR(M.name));
		return Num(S().densityKgM3) + TEXT(" kg/m³");
	}), 10);
	Add(Pages[5], Row(TEXT("Size"), [this, S] { return Metres(S().diameterM) + TEXT(", ") + Weight(Scene->Sim().summary().massKg); }));
	Add(Pages[5], Row(TEXT("Comes in"), [this, S] { return FString::Printf(TEXT("at %s km/s and %s°, heading %s"), *Num(S().speedMps / 1000), *Num(S().angleDeg), *Compass(Scene->HeadingDeg)); }));
	Add(Pages[5], Row(TEXT("Hits"), [this] { return ImpactPlaceName(); }));
	Add(Pages[5], Row(TEXT("You"), [this] { return Scene->GetHome().Name.IsEmpty() ? FString(TEXT("not chosen")) : Scene->GetHome().Name; }));
	Add(Pages[5], SNew(SBox).Visibility_Lambda([this] { return Scene.IsValid() && FluidRun::suits(Scene->GetScenario()) ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
		[ SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ Heading(TEXT("How finely to simulate it")) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[ FluidButtons() ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[ Paragraph(TEXT("Finer shows more, but takes longer to work out.")) ] ], 10);

	// What it would do, at every step once there is something to say.
	Add(Box, SNew(SVerticalBox).Visibility_Lambda([this] { return Step > 1 ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[ Heading(TEXT("What to expect")) ]
		+ SVerticalBox::Slot().AutoHeight()[ Row(TEXT("Energy"), [this] { return Energy(Scene->Sim().summary().entryEnergyMt) + TEXT(" of TNT"); }) ]
		+ SVerticalBox::Slot().AutoHeight()[ Row(TEXT("Happens"), [this] {
			const double Every = Scene->Sim().summary().recurrenceYears;
			return Every > 4.5e9 ? FString(TEXT("less than once in Earth's lifetime")) : TEXT("about every ") + Years(Every);
		}) ]
		+ SVerticalBox::Slot().AutoHeight()[ Row(TEXT("Leaves"), [this] {
			const Summary& Out = Scene->Sim().summary();
			return Out.outcome == Outcome::Airburst ? TEXT("no crater. It bursts ") + Metres(Out.burstAltitudeM) + TEXT(" up") : Out.craterDiameterM.best > 0 ? TEXT("a crater ") + Metres(Out.craterDiameterM.best) + TEXT(" wide") : FString();
		}) ], 16);

	Add(Box, SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[ SNew(SBox).Visibility_Lambda([this] { return Step > 0 ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })[ Button(FText::FromString(TEXT("Back")), [this] { GoTo(Step - 1); }) ] ]
		+ SHorizontalBox::Slot().AutoWidth().Padding(6, 0, 0, 0)[ Button(FText::FromString(TEXT("Skip to all settings")), [this] { Simulate(); }) ]
		+ SHorizontalBox::Slot().HAlign(HAlign_Right)
		[ SNew(SButton).ButtonStyle(&MainStyle).IsFocusable(false)
			.OnClicked_Lambda([this] {
				if (Step < LastStep)
					GoTo(Step + 1);
				else
					Simulate();
				return FReply::Handled();
			})
			[ SNew(STextBlock).Font(Font(11, true)).ColorAndOpacity(FLinearColor(0.02f, 0.02f, 0.02f)).Text_Lambda([this] { return FText::FromString(Step < LastStep ? TEXT("Next") : TEXT("Simulate")); }) ] ], 18);
	return Box;
}
