// The loading screen, until everything is worked out: what is about to happen, how far it has got, and a way out of it.
#include "ImpactPanel.h"

#include "ImpactDark.h"
#include "ImpactMode.h"
#include "ImpactScene.h"
#include "ImpactScroll.h"

#include "Algo/Count.h"
#include "Algo/RandomShuffle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SOverlay.h"

using namespace ImpactText;
using namespace ImpactUi;

// Real bombs, earthquakes and eruptions killed people, and the war plans were meant to.
bool SImpactPanel::IsSolemn() const { return IsWar() || (IsReal() && (IsNuclear() || IsQuake() || IsVolcano())); }

TArray<FString> SImpactPanel::Remarks() const
{
	TArray<FString> Tips = {Say(TEXT("You can pause at any moment and drag the timeline back.")), Say(TEXT("Pick a line in the list to go to that moment.")), Say(TEXT("Point at the map to read the value there.")),
		Say(TEXT("You can move your place afterwards and see what changes."))};
	if (IsSolemn())
	{
		if (const FString About = RealAbout(); !About.IsEmpty())
			Tips.Insert(About, 0);
		return Tips;
	}
	TArray<FString> All = {
		Say(TEXT("Carrying the one.")),
		Say(TEXT("Assuming a spherical cow. Removing the cow.")),
		Say(TEXT("Integrating from minus infinity to teatime.")),
		Say(TEXT("Rounding to the nearest catastrophe.")),
		Say(TEXT("Dividing by almost nothing. Stand back.")),
		Say(TEXT("Taking the derivative of a very bad day.")),
		Say(TEXT("Showing all the working, as the teacher always asked.")),
		Say(TEXT("Solving for x. It is always x.")),
		Say(TEXT("Most of these formulas are real. A few are not trying.")),
		Say(TEXT("Looking for the off switch. There is none.")),
		Say(TEXT("Asking the insurance company. They have stopped answering.")),
		Say(TEXT("Checking whether your fridge would do as a shelter. It would not.")),
		Say(TEXT("Nobody is harmed by this simulation, except the processor.")),
		Say(TEXT("Cancelling your dentist appointment.")),
		Say(TEXT("Briefing the cockroaches. They seem quietly confident.")),
		Say(TEXT("Checking the units. Metres and miles have caused enough trouble already.")),
		Say(TEXT("Adding a generous margin of error. Then adding another one.")),
		Say(TEXT("Checking the minus signs. One in the wrong place makes a very pleasant afternoon.")),
		Say(TEXT("The weather service has no colour for this.")),
		Say(TEXT("Counting the zeros. There are rather a lot of them.")),
	};
	const int32 Common = All.Num();
	const auto Own = [&](const TCHAR* Text) { All.Add(Say(Text)); };
	if (IsComet())
		Own(TEXT("One piece at a time, please."));
	if (IsRock())
	{
		Own(TEXT("The dinosaurs would like a word about this."));
		Own(TEXT("It has been on its way for millions of years. It can wait a minute."));
		Own(TEXT("Moving a lot of imaginary rock. Real rock would take longer."));
		Own(TEXT("Working out how far away you would still hear it. Rather far."));
	}
	else if (IsQuake())
		Own(TEXT("Asking the plates to settle down. They have been waiting for centuries."));
	else if (IsVolcano())
	{
		Own(TEXT("Do not bother with the washing today."));
		Own(TEXT("Checking which way the wind blows. Always towards the airport."));
	}
	else if (IsSolar())
		Own(TEXT("Your phone will be fine. The power station may not."));
	else if (IsPass())
	{
		Own(TEXT("The star did not look where it was going."));
		Own(TEXT("Working out who gets to keep the Moon."));
	}
	else if (IsSunlight())
	{
		Own(TEXT("Looking for the light switch."));
		Own(TEXT("Putting on another jumper. It will not be enough."));
	}
	else if (IsMoon())
	{
		Own(TEXT("Asking the Moon to keep its distance. It is not listening."));
		Own(TEXT("Checking the tide tables. They are out of date."));
	}
	else if (IsStill())
		Own(TEXT("Everybody please hold on to something."));
	else if (IsStar())
		Own(TEXT("In space, nobody can hear you do sums."));
	else if (IsNuclear())
	{
		Own(TEXT("Some games are best not played at all."));
		Own(TEXT("Reading the old civil defence leaflet. Hiding under a desk remains optimistic."));
	}
	const int32 Chosen = FMath::RandRange(FMath::Min(Common, All.Num() - 1), All.Num() - 1); // one about this very thing comes first
	const FString First = All[Chosen];
	All.RemoveAt(Chosen);
	Algo::RandomShuffle(All);
	All.Insert(First, 0);
	Algo::RandomShuffle(Tips);
	for (int32 i = 0; i < Tips.Num(); ++i)
		All.Insert(Tips[i], 3 + 4 * i);
	return All;
}

// The same as on the pages that follow, and where they will be. Nothing here is a guess: a line comes once the model has the number.
TSharedRef<SWidget> SImpactPanel::KnownSoFar()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	const auto bDone = [this] { return Scene.IsValid() && Scene->Readying().GetState() == FImpactReady::EState::Done; };
	Put(Box, Words([bDone] { return bDone() ? Say(TEXT("What we know")) : Say(TEXT("What we know so far")); }, 17, true));
	Put(Box, SNew(SBox).HeightOverride(12));
	for (const FFirst& One : Firsts)
		Put(Box, Fact(One.Label, [One] { return One.Kind() ? One.Value() : FString(); }));
	// How dark and cold the years after get, which has pages of its own later on.
	Put(Box, Fact(Say(TEXT("Cold")), [this] {
		const double Colder = IsDark() ? Scene->DarkYears()->Years.best->coldestWorld() : IsNuclear() && Scene->YearsAfter() ? Scene->YearsAfter()->Years->coldestWorld() : 0;
		const double After = IsDark() ? 86400 * Scene->DarkYears()->Years.best->coldestDays() : IsNuclear() && Scene->YearsAfter() ? Scene->YearsAfter()->Years->coldestSeconds() : 0;
		return Colder < 0.05 ? FString() : Say(TEXT("{0} colder all over the world on average, after {1}"), {Degrees(Colder, false), Seconds(After)});
	}));

	const TSharedRef<SVerticalBox> There = SNew(SVerticalBox);
	Put(There, Rule(), 11);
	Put(There, SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 1, 8, 0)[ SNew(SBox).WidthOverride(11).HeightOverride(11)[ SNew(SBorder).BorderImage(&FLook::Get().Round).BorderBackgroundColor(You) ] ]
		+ SHorizontalBox::Slot()[ Words([this] {
			FString Town = Scene.IsValid() ? SayPlace(Scene->GetHome().Name) : FString(), Rest;
			if (!Town.Contains(TEXT("°")))
				Town.Split(TEXT(", "), &Town, &Rest);
			return Town;
		}, 17, true) ], 18);
	Put(There, SNew(SBox).HeightOverride(12)); // Who lives and who dies stays for the end
	constexpr int32 MostEvents = 6;
	for (int32 i = 0; i < MostEvents; ++i)
	{
		const auto Event = [this, i]() -> const FEvent* { return Scene.IsValid() && Screen == EScreen::Results && Story().IsValidIndex(i) ? &Story()[i] : nullptr; };
		Put(There, When([Event] { return Event() != nullptr; }, SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[ SNew(SBox).WidthOverride(112).Padding(FMargin(0, 0, 10, 5))[ Words([Event] { return !Event() ? FString() : Event()->Seconds < 0 ? Say(TEXT("{0} before"), {Seconds(-Event()->Seconds)}) : Seconds(Event()->Seconds); }, 15, false, Soft) ] ]
			+ SHorizontalBox::Slot().Padding(0, 0, 0, 5)[ Words([Event] { return Event() ? Event()->Title : FString(); }) ]));
	}
	Put(Box, When([this] { return Scene.IsValid() && Screen == EScreen::Results && !Scene->GetHome().Name.IsEmpty() && !Story().IsEmpty(); }, There));
	return Scrolling(Box);
}

TSharedRef<SWidget> SImpactPanel::WaitingScreen()
{
	const auto Ready = [this]() -> const FImpactReady& { static const FImpactReady None; return Scene.IsValid() ? Scene->Readying() : None; };
	const auto IsDone = [Ready] { return !Ready().IsWorking(); };
	const auto At = [Ready] { return Ready().GetState(); };

	// What is worked out side by side.
	const auto Left = [Ready] { return Algo::CountIf(Ready().Parts(), [](const FImpactReady::FPart& P) { return !P.bDone; }); };
	const TSharedRef<SWrapBox> Parts = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(26, 4));
	for (int32 i = 0; i < 10; ++i)
	{
		const auto One = [Ready, i]() -> const FImpactReady::FPart* { return Ready().Parts().IsValidIndex(i) ? &Ready().Parts()[i] : nullptr; };
		const auto Colour = [One] { return FSlateColor(One() && !One()->bDone ? Ink : Soft); };
		Parts->AddSlot()
		[ When([One] { return One() != nullptr; }, SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ When([One] { return One() && One()->bDone; }, SNew(SBox).Padding(FMargin(0, 0, 7, 0))[ DoneMark() ]) ]
			+ SHorizontalBox::Slot().AutoWidth()[ SNew(STextBlock).Font(Font(14)).ColorAndOpacity_Lambda(Colour).Text_Lambda([One] { return FText::FromString(One() ? One()->Name : FString()); }) ]
			+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0, 0, 0)[ SNew(STextBlock).Font(Font(14, true)).ColorAndOpacity_Lambda(Colour)
				// The last one gets no share: next to that of the whole, which goes by the time, it would look like a mistake.
				.Text_Lambda([One, Left] { return FText::FromString(!One() ? FString() : One()->bDone ? FString() : Left() == 1 ? FString(TEXT("…")) : Percent(FMath::Min(99, FMath::FloorToInt32(100 * One()->Share)))); }) ]) ];
	}

	const TSharedRef<SWidget> Telling = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Words([this] { return Scene.IsValid() && Screen == EScreen::Results ? Headline() : FString(); }, 23, true) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
		[ Words([this, At, Ready] {
			if (At() == FImpactReady::EState::Done)
				return IsSolemn() ? Then(RealAbout(), Say(TEXT("Everything is worked out."))) : Say(TEXT("Everything is worked out. Simulate it, then look at the aftermath."));
			if (At() == FImpactReady::EState::Stopping)
				return Say(TEXT("Stopping here, and keeping what there is."));
			return Said.IsEmpty() ? FString() : Said[FMath::FloorToInt32(FMath::Max(0.0, Ready().Seconds()) / 7) % Said.Num()];
		}, 17, false, Soft) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 16, 0, 0)
		[ SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[ SNew(SBox).HeightOverride(6).Tag("Waiting share")[ SNew(SDone).Share([Ready] { return Ready().Share(); }) ] ]
			+ SHorizontalBox::Slot().AutoWidth().Padding(16, 0, 0, 0)[ SNew(SBox).MinDesiredWidth(44).HAlign(HAlign_Right)[ SNew(STextBlock).Font(Font(15, true)).ColorAndOpacity(Ink).Text_Lambda([Ready] { return FText::FromString(Percent(FMath::FloorToInt32(100 * Ready().Share()))); }) ] ] ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 9, 0, 0)[ SNew(SBox).MinDesiredHeight(19)[ Words([Ready, At] {
			// For so long everybody waits without asking.
			constexpr double Patient = 6;
			return At() != FImpactReady::EState::Working ? FString() : Ready().LeftSeconds() >= 0 ? FImpactProgress::Left(Ready().LeftSeconds()) : Ready().Seconds() > Patient ? Say(TEXT("Still working out how long this takes.")) : FString();
		}, 15) ] ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 7, 0, 0)[ SNew(SBox).MinDesiredHeight(18)[ Parts ] ];

	const TSharedRef<SVerticalBox> Doing = SNew(SVerticalBox);
	Put(Doing, When(IsDone, Button([this] { return IsSolemn() ? Say(TEXT("Show it")) : Say(TEXT("Simulate")); }, [this] { if (Scene.IsValid()) Scene->Play(); }, "Play it", true, [] { return true; })));
	// The rest of a simulation that the picture is made from can be done without. Everything else goes on while the user watches.
	Put(Doing, When([this, At] { return At() == FImpactReady::EState::Working && !Scene->IsGrowing(); }, SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Button(Say(TEXT("Start now")), [this] { if (Scene.IsValid()) Scene->Play(); }, "Start now") ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 12)[ Words(Say(TEXT("The rest is worked out while you watch.")), 14, false, Soft) ]));
	Put(Doing, When([this, At] { return At() == FImpactReady::EState::Working && Scene->IsGrowing(); },
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Button(Say(TEXT("Stop here and simulate")), [this] { if (Scene.IsValid()) Scene->StopWorking(); }, "Stop here") ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 12)[ Words(Say(TEXT("It ends where the simulation has got to.")), 14, false, Soft) ]));
	Put(Doing, When(IsDone, SNew(SBox).HeightOverride(10)));
	Put(Doing, Button(Say(TEXT("Cancel")), [this] { Cancel(); }, "Cancel waiting"));

	return SAssignNew(Waiting, SPane).BorderImage(&FLook::Get().Panel).Padding(0)
		.Visibility_Lambda([this, Ready] { return Ready().IsOn() ? EVisibility::Visible : GoneAt > 0 ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
		[ SNew(SVerticalBox)
			+ SVerticalBox::Slot().FillHeight(1)
			[ SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()
				[ SNew(SBox).WidthOverride(SideWidth).Tag("Known so far").Visibility_Lambda([this] { constexpr float Least = 900; return Waiting.IsValid() && Waiting->GetTickSpaceGeometry().GetLocalSize().X >= Least ? EVisibility::Visible : EVisibility::Collapsed; })
					[ SNew(SPane).BorderImage(&FLook::Get().Panel).Padding(FMargin(32, 24, 16, 8))[ KnownSoFar() ] ] ]
				+ SHorizontalBox::Slot().AutoWidth()[ SNew(SBox).WidthOverride(1)[ SNew(SImage).Image(&FLook::Get().White).ColorAndOpacity(Faint) ] ]
				+ SHorizontalBox::Slot().FillWidth(1)[ SAssignNew(Sheet, SImpactScroll).Clipping(EWidgetClipping::ClipToBounds) ] ]
			+ SVerticalBox::Slot().AutoHeight()[ Rule() ]
			+ SVerticalBox::Slot().AutoHeight()
			[ SNew(SBorder).BorderImage(&FLook::Get().Panel).Padding(FMargin(32, 20, 32, 20))
				[ SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[ SNew(SBox).MaxDesiredWidth(980)[ Telling ] ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(48, 0, 0, 0)[ SNew(SBox).MinDesiredWidth(230)[ Doing ] ] ] ] ];
}

void SImpactPanel::TickWaiting()
{
	using EState = FImpactReady::EState;
	constexpr double Fades = 0.35;
	const EState Is = Scene.IsValid() ? Scene->Readying().GetState() : EState::Off;
	const double Clock = FPlatformTime::Seconds();
	if (Is != Was)
	{
		if (Was == EState::Off || (Was == EState::Done && Is == EState::Working))
		{
			GoneAt = -1;
			Said = Remarks();
			Sheet->Begin(*Scene, IsSolemn());
		}
		if (Is == EState::Done)
			Sheet->Rest();
		if (Is == EState::Off)
			GoneAt = Screen == EScreen::Results ? Clock : Clock - Fades; // at once when it was called off
		Was = Is;
	}
	if (Is != EState::Off)
		Sheet->SetShare(Scene->Readying().Share());
	if (GoneAt > 0 && Clock - GoneAt >= Fades)
	{
		GoneAt = -1;
		Sheet->End();
	}
	Waiting->SetRenderOpacity(GoneAt > 0 ? static_cast<float>(1 - (Clock - GoneAt) / Fades) : 1.f);
}

void SImpactPanel::Cancel() { GoTo(bFromList ? EScreen::Start : EScreen::Setup); }
