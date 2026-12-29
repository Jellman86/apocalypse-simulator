// What happened: the headline, the pages beneath it, and first of them what it is like at the user's own place.
#include "ImpactPanel.h"

#include "ImpactBlast.h"
#include "ImpactChart.h"
#include "ImpactCloud.h"
#include "ImpactFigures.h"
#include "ImpactMode.h"
#include "ImpactOcean.h"
#include "ImpactOverlay.h"
#include "ImpactScene.h"

#include "HAL/PlatformProcess.h"
#include "Styling/SlateStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SGridPanel.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Text/SRichTextBlock.h"

using namespace impact;
using namespace ImpactText;
using namespace ImpactUi;

TSharedRef<SWidget> SImpactPanel::ResultsScreen()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	const auto On = [this](EPage Which) { return [this, Which] { return Page == Which || (Which == EPage::Damage && ((Page == EPage::World && !HasWorld()) || (Page == EPage::Real && !IsReal()))); }; };
	const auto To = [this](EPage Which) { return [this, Which] { Page = Which; }; };
	Put(Box, When(On(EPage::Place), PlacePage()));
	Put(Box, When(On(EPage::Damage), DamagePage()));
	Put(Box, When([this] { return Page == EPage::World && HasWorld(); }, WorldPage()));
	Put(Box, When([this] { return Page == EPage::Real && IsReal(); }, RealPage()));
	Put(Box, SNew(SBox), 20);

	// Working it out took a while, so one click is not enough to lose it.
	const TSharedRef<double> Asked = MakeShared<double>(0);
	const auto IsAsked = [](double When_) { return FPlatformTime::Seconds() - When_ < 5; };
	return SNew(SVerticalBox)
		// Room for two lines, so that what is below does not move about.
		+ SVerticalBox::Slot().AutoHeight()[ SNew(SBox).MinDesiredHeight(58)[ Words([this] { return Scene.IsValid() && Screen == EScreen::Results ? Headline() : FString(); }, 23, true) ] ]
		+ SVerticalBox::Slot().AutoHeight()[ When([this] { return IsComet(); }, PieceSteps()) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 16)
		[ Tabs({{Say(TEXT("Your place")), To(EPage::Place), On(EPage::Place)}, {Say(TEXT("Damage")), To(EPage::Damage), On(EPage::Damage)},
			{Say(TEXT("Whole world")), To(EPage::World), On(EPage::World), [this] { return HasWorld(); }}, {Say(TEXT("In reality")), To(EPage::Real), On(EPage::Real), [this] { return IsReal() && !IsForecast(); }}, {Say(TEXT("Forecast")), To(EPage::Real), On(EPage::Real), [this] { return IsForecast(); }}}) ]
		+ SVerticalBox::Slot().FillHeight(1)[ Scrolling(Box) ]
		+ SVerticalBox::Slot().AutoHeight()[ WorkList() ]
		+ SVerticalBox::Slot().AutoHeight()[ Rule() ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)
		[ SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(8, 8))
			+ SWrapBox::Slot()[ Small(Say(TEXT("Change settings")), [this] { GoTo(EScreen::Setup); }, "Change it") ]
			+ SWrapBox::Slot()[ Small([Asked, IsAsked] { return IsAsked(*Asked) ? Say(TEXT("Throw this away?")) : Say(TEXT("Start again")); }, [this, Asked, IsAsked] {
				const bool bSure = IsAsked(*Asked);
				*Asked = bSure ? 0 : FPlatformTime::Seconds();
				if (bSure)
					GoTo(EScreen::Start);
			}, "Start again") ]
			+ SWrapBox::Slot()[ Small(Say(TEXT("Save the numbers")), [this] {
				Saved = Scene.IsValid() ? Scene->Export() : FString();
				bSaved = !Saved.IsEmpty(), bPhoto = false;
				if (!bSaved)
					Saved = Say(TEXT("Could not save the files. Is the disk full?"));
			}, "Save") ]
			+ SWrapBox::Slot()[ Small(Say(TEXT("Save the picture")), [this] { TakePicture(); }, "Save picture") ] ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[ Words([this] { return bSaved && !Saved.IsEmpty() ? FString() : Saved; }, 14, false, Bad) ]
#if PLATFORM_IOS
		+ SVerticalBox::Slot().AutoHeight()[ Words([this] { return bSaved && !Saved.IsEmpty() ? Say(TEXT("Saved. They are in the Files app, on this iPad.")) : FString(); }, 14, false, Soft) ]
#else
		+ SVerticalBox::Slot().AutoHeight()[ Small([this] { return bSaved && !Saved.IsEmpty() ? Say(TEXT("Saved. Show the folder")) : FString(); }, [this] { FPlatformProcess::ExploreFolder(*Saved); }, "Show folder", 14) ]
#endif
		+ SVerticalBox::Slot().AutoHeight()[ Words([this] {
			if (!bSaved || Saved.IsEmpty() || !Scene.IsValid())
				return FString();
			const bool bEarly = !bPhoto && Scene->GetProgress().Tasks().ContainsByPredicate([](const FImpactProgress::FTask& T) { return T.Kind != "map"; });
			return Then(bEarly ? Say(TEXT("Some of it is still being worked out, so save again once that is done.")) : FString(), Scene->GetHome().Name.IsEmpty() ? FString() : Say(bPhoto ? TEXT("The picture may show where you are.") : TEXT("The files include your location.")));
		}, 14, false, Soft) ]
		+ SVerticalBox::Slot().AutoHeight()[ SNew(SBox).HeightOverride(16) ];
}

// ---- The headline --------------------------------------------------------------------------------------------

// "An 8 km", "an 11 m" and "an 18 kt", but "a 9 km".
static bool NeedsAn(const FString& Number)
{
	int32 Digits = 0;
	while (Digits < Number.Len() && FChar::IsDigit(Number[Digits]))
		++Digits;
	const FString Whole = Number.Left(Digits);
	return Whole.StartsWith(TEXT("8")) || Whole == TEXT("11") || Whole == TEXT("18");
}

namespace
{
// What it is really like then, for whom a few degrees say little. Empty when it is hardly different.
static FString WarmAndCold(const impact::Winter::Growing& G)
{
	if (G.usualWarmest - G.warmest < 1 && G.usualColdest - G.coldest < 1)
		return FString();
	return Say(TEXT("The warmest month averages {0} instead of {1}, and the coldest {2} instead of {3}."), {Celsius(G.warmest), Celsius(G.usualWarmest), Celsius(G.coldest), Celsius(G.usualColdest)});
}

// What is left of the months in which crops can grow, in the year after. Empty when it is all of them.
FString Harvest(const impact::Winter::Growing& G, bool bDark)
{
	if (G.months >= G.usual)
		return FString();
	if (G.months < 1)
		return bDark ? Say(TEXT("In the year after, no month is warm and light enough for crops to grow.")) : Say(TEXT("In the year after, no month is warm enough for crops to grow."));
	return bDark ? Say(TEXT("In the year after, only {0} of the {1} months that crops usually have are warm and light enough."), {Num(G.months), Num(G.usual)})
				 : Say(TEXT("In the year after, only {0} of the {1} months that crops usually have are warm enough."), {Num(G.months), Num(G.usual)});
}
} // namespace

FString SImpactPanel::Headline() const
{
	if (const War* W = IsWar() ? Scene->Attack().War() : nullptr)
		return List(Say(W->name.c_str()), FString::FromInt(W->year));
	FString Place;
	const EPlaceIs Is = PlaceIs(Place);
	const auto Suits = [Is](const TCHAR* In, const TCHAR* Near, const TCHAR* Land, const TCHAR* Sea) { return Is == EPlaceIs::In ? In : Is == EPlaceIs::Near ? Near : Is == EPlaceIs::Land ? Land : Sea; };
	if (IsQuake())
		return Say(Suits(TEXT("A magnitude {0} earthquake strikes {1}"), TEXT("A magnitude {0} earthquake strikes near {1}"), TEXT("A magnitude {0} earthquake strikes at {1}"), TEXT("A magnitude {0} earthquake strikes under the sea at {1}")), {Fixed(Scene->Tremor().Scenario().magnitude, 1), Place});
	if (IsStar())
	{
		const StarScenario& S = Scene->Shine().Scenario();
		const char* Id = Scene->Shine().Famous();
		const FString Away = LightYears(S.distanceLy);
		for (const FamousStar& F : famousStars())
			if (Id && !FCStringAnsi::Strcmp(F.id, Id))
				return Say(TEXT("{0}, {1} away"), {Say(F.name), Away});
		return Say(S.kind == StarKind::Burst ? TEXT("A gamma-ray burst {0} away") : S.kind == StarKind::Flare ? TEXT("A neutron star flares {0} away") : TEXT("A star explodes {0} away"), {Away});
	}
	if (IsSolar())
	{
		const char* Id = Scene->Solar().Famous();
		for (const FamousSolarStorm& F : famousSolarStorms())
			if (Id && !FCStringAnsi::Strcmp(F.id, Id))
			{
				const FString Name = Say(F.name), Year = FString::FromInt(F.year);
				return Name.Contains(Year) ? Name : List(Name, Year);
			}
		return Say(TEXT("A storm from the Sun"));
	}
	if (IsPass())
		return PassHeadline();
	if (IsStill())
		return StillHeadline();
	if (IsSunlight())
		return SunlightHeadline();
	if (IsMoon())
		return MoonHeadline();
	if (IsVolcano())
		return Scene->Vent().Famous() ? Say(TEXT("{0} erupts"), {Place}) : Say(Suits(TEXT("A volcano in {1} throws out {0} of rock"), TEXT("A volcano near {1} throws out {0} of rock"), TEXT("A volcano at {1} throws out {0} of rock"), TEXT("A volcano in the sea at {1} throws out {0} of rock")),
			{Num(Scene->Vent().Scenario().magmaKm3) + TEXT("\u00A0km³"), Place});
	if (IsNuclear())
	{
		const FImpactAttack::FPlan& Plan = Scene->Attack().Plan();
		const FString Size = Yield(Plan.Weapon.yieldKt);
		const bool bGround = Plan.Weapon.burstHeightM <= 0;
		if (Plan.Count == 1)
		{
			const FString What = Say(NeedsAn(Size) ? TEXT("An {0} nuclear bomb") : TEXT("A {0} nuclear bomb"), {Size});
			return Say(Suits(bGround ? TEXT("{0} explodes on the ground in {1}") : TEXT("{0} explodes over {1}"), TEXT("{0} explodes near {1}"), TEXT("{0} explodes at {1}"), TEXT("")), {What, Place});
		}
		const FString What = Say(TEXT("{0} nuclear bombs of {1} each"), {Num(Plan.Count), Size});
		return Say(Suits(bGround ? TEXT("{0} explode on the ground in {1}") : TEXT("{0} explode over {1}"), TEXT("{0} explode near {1}"), TEXT("{0} explode at {1}"), TEXT("")), {What, Place});
	}
	if (IsComet())
		return CometHeadline();
	const Scenario& C = Scene->GetScenario();
	const FString Size = Metres(IsReal() ? TwoFigures(C.diameterM) : C.diameterM); // nobody knows the real ones any better
	const bool bAn = NeedsAn(Size);
	const std::string Rock = madeOf(C.densityKgM3).id;
	const FString What = Rock == "iron" ? Say(bAn ? TEXT("An {0} iron asteroid") : TEXT("A {0} iron asteroid"), {Size}) : Rock == "stone" ? Say(bAn ? TEXT("An {0} stone asteroid") : TEXT("A {0} stone asteroid"), {Size})
		: Rock == "rubble" ? Say(bAn ? TEXT("An {0} rubble asteroid") : TEXT("A {0} rubble asteroid"), {Size}) : Say(bAn ? TEXT("An {0} comet") : TEXT("A {0} comet"), {Size});
	const Summary& S = Scene->Sim().summary();
	if (S.outcome == Outcome::Airburst)
		return Say(Suits(TEXT("{0} bursts {2} above {1}"), TEXT("{0} bursts {2} up, near {1}"), TEXT("{0} bursts {2} up, at {1}"), TEXT("{0} bursts {2} above the sea at {1}")), {What, Place, Rough(S.burstAltitudeM)});
	return Say(Suits(TEXT("{0} hits {1} at {2}"), TEXT("{0} hits near {1} at {2}"), TEXT("{0} hits {1} at {2}"), TEXT("{0} hits the sea at {1}, at {2}")), {What, Place, Num(C.speedMps / 1000) + TEXT("\u00A0km/s")});
}

using FTask = FImpactProgress::FTask;

// The pictures of the map count only when nothing else is going on.
static TArray<const FTask*> Going(const AImpactScene* Scene, bool bPictures)
{
	TArray<const FTask*> Out;
	if (!Scene)
		return Out;
	for (const bool bMaps : {false, true})
		if (Out.IsEmpty() && (!bMaps || bPictures))
			for (const FTask& T : Scene->GetProgress().Tasks())
				if ((T.Kind == "map") == bMaps)
					Out.Add(&T);
	return Out;
}

// All of it in one bar, or it would push everything else off the page.
static double ShareOf(const TArray<const FTask*>& All)
{
	double Sum = 0;
	for (const FTask* T : All)
		Sum += T->Share;
	return All.IsEmpty() ? 0 : Sum / All.Num();
}

static FString NameOfAll(const TArray<const FTask*>& All)
{
	return All.IsEmpty() ? FString() : All.Num() == 1 ? All[0]->Name : Say(TEXT("Working out {0} things"), {All.Num()});
}

static FString PercentOf(const TArray<const FTask*>& All) { return Percent(FMath::Min(99, FMath::FloorToInt32(100 * ShareOf(All)))); }

// Below the settings, and always as high, or what lies above it would move under the pointer whenever something starts or ends.
TSharedRef<SWidget> SImpactPanel::WorkLine()
{
	const auto Those = [this] { return Going(Scene.Get(), false); };
	const auto Busy = [Those] { return !Those().IsEmpty(); };
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[ SNew(SBox).HeightOverride(4)
			[ SNew(SOverlay)
				+ SOverlay::Slot().VAlign(VAlign_Top)[ Rule() ]
				+ SOverlay::Slot()[ When(Busy, SNew(SDone).Share([Those] { return ShareOf(Those()); })) ] ] ]
		+ SVerticalBox::Slot().AutoHeight()
		[ SNew(SBox).HeightOverride(27).Tag("Line of work")
			[ SNew(SOverlay) // which is always there. A box whose content has gone takes no room.
				+ SOverlay::Slot().VAlign(VAlign_Center)
				[ When(Busy, SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1)[ Aside([Those] { return NameOfAll(Those()); }, 13) ]
					+ SHorizontalBox::Slot().AutoWidth().Padding(12, 0, 0, 0)[ Aside([Those] { return PercentOf(Those()); }, 13) ]) ] ] ];
}

TSharedRef<SWidget> SImpactPanel::WorkList()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	const auto Those = [this] { return Going(Scene.Get(), true); };
	Put(Box, When([Those] { return !Those().IsEmpty(); }, SNew(SVerticalBox).Tag("Progress 1")
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 6)
		[ SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1)[ Words([Those] { return NameOfAll(Those()); }, 14, true) ]
			+ SHorizontalBox::Slot().AutoWidth().Padding(12, 0, 0, 0)[ Aside([Those] { return PercentOf(Those()); }) ] ]
		+ SVerticalBox::Slot().AutoHeight()[ SNew(SDone).Share([Those] { return ShareOf(Those()); }) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
		[ Words([Those] {
			const TArray<const FTask*> All = Those();
			if (All.IsEmpty())
				return FString();
			// As long as the longest of them, if that is known.
			double Longest = 0;
			FString Names;
			for (const FTask* T : All)
				Longest = T->LeftSeconds < 0 || Longest < 0 ? -1 : FMath::Max(Longest, T->LeftSeconds), Names += (Names.IsEmpty() ? FString() : FString(TEXT(" · "))) + T->Name;
			return Then(FImpactProgress::Left(Longest), All.Num() == 1 ? All[0]->Note : Names);
		}, 13, false, Soft) ]));
	Put(Box, When([this] { return Scene.IsValid() && Scene->CanStop() && !Scene->GetProgress().Tasks().IsEmpty(); }, SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[ Button(Say(TEXT("Stop here")), [this] { Scene->StopWorking(); }, "Stop working") ]), 12);
	Put(Box, When([this] { return Scene.IsValid() && Scene->WasCut(); }, SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[ Words(Say(TEXT("You stopped the simulation early, so some numbers are missing or less exact.")), 14, false, Soft) ]
		+ SVerticalBox::Slot().AutoHeight()[ Small(Say(TEXT("Work out the rest")), [this] { Simulate(); }, "Work out the rest") ]), 12);
	Put(Box, When([this] { return Scene.IsValid() && (Scene->WasCut() || !Scene->GetProgress().Tasks().IsEmpty()); }, SNew(SBox).HeightOverride(14)));
	return Box;
}

// ---- Your place ----------------------------------------------------------------------------------------------

FString SImpactPanel::Verdict() const
{
	const auto Red = [](const FString& Text) { return TEXT("<red>") + Text + TEXT("</>"); };
	if (IsStar())
	{
		const FImpactStar& Shine = Scene->Shine();
		if (!Shine.Harms())
			return Shine.Star().fullMoons() ? Say(TEXT("It does nobody any harm.")) : Say(TEXT("You would not notice a thing."));
		const Sunburn& Worst = Scene->StarAtHome().worst;
		return Worst.index < 3 ? Say(TEXT("The sun here stays too low to do much harm.")) : Say(TEXT("At its worst, the midday sun burns fair skin here in {0} instead of {1}."), {Seconds(burnSeconds(Worst.index)), Seconds(burnSeconds(FMath::Max(Worst.usualIndex, 0.1)))});
	}
	if (IsVolcano())
	{
		const VolcanoHere* H = Scene->VolcanoAtHome();
		return !H ? Say(TEXT("Working out who lives and who dies here…")) : H->flows ? Then(Red(Say(TEXT("You would die if you stayed."))), Say(TEXT("Nobody here survives.")))
			: H->killed.best >= 0.0005 ? Then(H->killed.best < 0.01 ? Say(TEXT("You would almost certainly survive.")) : H->killed.best < 0.4 ? Say(TEXT("You would probably survive.")) : Say(TEXT("Your chances are about even.")), Say(TEXT("If nobody leaves, about {0} people here die under collapsing roofs."), {Red(OneIn(H->killed.best))}))
			: H->ashKgM2.best >= 0.1 ? Then(Say(TEXT("You would survive.")), Say(TEXT("The ash does harm here, but hardly anybody dies of it."))) : H->colder.best >= 1 ? Say(TEXT("No ash falls here. All you notice is the cold.")) : H->colder.best >= 0.1 ? Say(TEXT("You would not notice it, but thermometers would.")) : Say(TEXT("You would not notice a thing."));
	}
	if (IsSolar())
	{
		const SolarHere& H = Scene->SolarAtHome();
		const bool bSouth = H.magneticDeg < 0;
		const FString Seen = H.seenDeg >= 89 ? Say(bSouth ? TEXT("If the sky is clear, the southern lights will stand right above you.") : TEXT("If the sky is clear, the northern lights will stand right above you."))
			: H.lightsSeconds > 0 ? Say(bSouth ? TEXT("If the sky is clear, you will see the southern lights.") : TEXT("If the sky is clear, you will see the northern lights."))
			: H.lightsDeg > 0 ? Say(bSouth ? TEXT("The southern lights get here, but only while it is too bright to see them.") : TEXT("The northern lights get here, but only while it is too bright to see them.")) : Say(bSouth ? TEXT("The southern lights do not get as far as here.") : TEXT("The northern lights do not get as far as here."));
		return Scene->PowerAgainstQuebec() >= 0.95 ? Then(Seen, Say(TEXT("The power could fail."))) : Seen;
	}
	if (IsPass())
		return PassVerdict();
	if (IsStill())
		return StillVerdict();
	if (IsSunlight())
		return SunlightVerdict();
	if (IsMoon())
		return MoonVerdict();
	if (IsComet())
		return CometVerdict();
	double Share = 0;
	if (IsNuclear())
		Share = HereAttacked().risk().all();
	else if (const TOptional<FImpactShare> Found = Scene->KilledHere())
		Share = Found->Night;
	else
		return Say(TEXT("Working out who lives and who dies here…"));
	if (const FString Sea = SeaVerdict(Share); !Sea.IsEmpty())
		return Sea;
	if (IsWaveToCome() && Share < 0.1) // nobody is told that they live before it is known
		return !IsQuake() ? Say(TEXT("Working out what happens here…")) : Share < 0.0005 ? Say(TEXT("Hardly anybody dies of the shaking.")) : Say(TEXT("About {0} die of the shaking."), {OneIn(Share)});
	if (Share < 1e-7 && Story().IsEmpty())
		return IsRock() && Scene->IsFluid() ? Say(TEXT("Working out what happens here…")) : Say(TEXT("None of it reaches this place."));
	const FString Dying = Red(OneIn(Share));
	if (const double Later = Share < 0.01 && IsNuclear() ? KilledByFallout() : 0; Later >= 0.01)
		return Then(Then(Red(Later >= 0.6 ? Say(TEXT("Staying outdoors would kill you.")) : Say(TEXT("Staying outdoors could kill you."))), Say(TEXT("The explosion itself kills hardly anybody here."))),
			Say(TEXT("But fallout comes down after {0}, and about {1} people who stay outdoors for a day die of it."), {Seconds(HereAttacked().falloutSeconds), Red(OneIn(Later))}));
	FString Text = Share < 1e-7 ? Then(Say(TEXT("You would survive.")), Say(TEXT("Nobody here dies on the first day."))) : Share < 0.0005 ? Then(Say(TEXT("You would survive.")), Say(TEXT("Hardly anybody here dies on the first day.")))
		: Share < 0.01 ? Then(Say(TEXT("You would almost certainly survive.")), Say(TEXT("About {0} people here die on the first day."), {Dying}))
		: Share < 0.4 ? Then(Say(TEXT("You would probably survive.")), Say(TEXT("About {0} people here die on the first day."), {Dying}))
		: Share < 0.6 ? Then(Say(TEXT("Your chances are about even.")), Say(TEXT("About {0} people here die on the first day."), {Dying}))
		: Share < 0.995 ? Then(Red(Say(TEXT("You would probably die."))), Say(TEXT("About {0} people here die on the first day."), {Dying}))
		: Then(Red(Say(TEXT("You would die."))), Say(TEXT("Nobody here lives through the first day.")));
	if (const double Later = Share < 0.6 && IsNuclear() ? KilledByFallout() : 0; Later >= 0.01)
		Text = Then(Text, Say(TEXT("But fallout comes down after {0}, and about {1} people who stay outdoors for a day die of it."), {Seconds(HereAttacked().falloutSeconds), Red(OneIn(Later))}));
	return Text;
}

static const ISlateStyle& VerdictStyle()
{
	static const TSharedRef<FSlateStyleSet> Style = [] {
		const TSharedRef<FSlateStyleSet> Out = MakeShared<FSlateStyleSet>("ImpactVerdict");
		Out->Set("plain", FTextBlockStyle().SetFont(Font(18, true)).SetColorAndOpacity(Ink));
		Out->Set("red", FTextBlockStyle().SetFont(Font(18, true)).SetColorAndOpacity(Bad));
		return Out;
	}();
	return *Style;
}

TSharedRef<SWidget> SImpactPanel::VerdictWords(FName Tag)
{
	return SNew(SRichTextBlock).TextStyle(&VerdictStyle().GetWidgetStyle<FTextBlockStyle>("plain")).AutoWrapText(true).DecoratorStyleSet(&VerdictStyle()).Visibility(EVisibility::HitTestInvisible).Tag(Tag)
		.Text_Lambda([this] { return Scene.IsValid() && Screen == EScreen::Results ? FText::FromString(Verdict()) : FText(); });
}

// Of the people here on the first day, as the verdict has it. Unset while nobody knows, and where the sea is what matters.
TOptional<double> SImpactPanel::DiesHere() const
{
	if (!Scene.IsValid() || Screen != EScreen::Results)
		return {};
	if (IsVolcano())
	{
		const VolcanoHere* H = Scene->VolcanoAtHome();
		return H ? H->flows ? 1 : H->killed.best : TOptional<double>();
	}
	const TOptional<FImpactShare> Found = IsNuclear() ? TOptional<FImpactShare>() : IsRock() || IsQuake() ? Scene->KilledHere() : TOptional<FImpactShare>();
	const TOptional<double> Share = IsNuclear() ? HereAttacked().risk().all() : Found ? Found->Night : TOptional<double>();
	return Share && (IsComet() || SeaVerdict(*Share).IsEmpty()) ? Share : TOptional<double>();
}

// Of the people who stay outdoors for the first day after it starts to come down, and who survived all before.
double SImpactPanel::KilledByFallout() const
{
	const StrikeHere& H = HereAttacked();
	return H.fallout.empty() ? 0 : killedByDose(H.falloutGy(0, H.falloutSeconds + 86400));
}

TSharedRef<SWidget> SImpactPanel::YearsHere()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Put(Box, When([this] { const VolcanoHere* H = IsVolcano() ? Scene->VolcanoAtHome() : nullptr; return H && H->colder.best >= 0.1; }, SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ ColdChart(false, "Cold here") ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[ Words(Say(TEXT("Compared with a usual year, month by month. Individual days can be much warmer or colder.")), 14, false, Soft) ]));

	const auto Years = [this](TFunction<FString(const FImpactWinter::FKnown&, const FVector2D&)> Text) { return [this, Text] { return IsNuclear() && Screen == EScreen::Results && HasWorld() ? Text(*Scene->YearsAfter(), Scene->ObserverPlace()) : FString(); }; };
	Put(Box, When([this] { return IsNuclear() && HasWorld(); }, SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Words(Years([](const FImpactWinter::FKnown& After, const FVector2D& Here) {
			const double Most = After.Years->coldest(Here.X, Here.Y);
			return Most < 0.1 ? Say(TEXT("It gets no colder here.")) : Say(TEXT("If all the smoke from the burning cities rises high, it gets up to {0} colder here."), {Degrees(Most, false)});
		}), 15) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[ Words(Years([](const FImpactWinter::FKnown& After, const FVector2D& Here) {
			const std::shared_ptr<const impact::Weather> Usual = FImpactVolcano::Weather();
			if (!Usual)
				return FString();
			const impact::Winter::Growing Next = After.Years->growing(*Usual, Here.X, Here.Y);
			return Then(WarmAndCold(Next), Harvest(Next, false));
		}), 15) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)[ ColdChart(false, "Years after here") ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[ Words(Say(TEXT("Some studies find that hardly any smoke gets that high. Then the climate stays as it is.")), 14, false, Soft) ]));

	const auto After = [this](TFunction<FString(const impact::DarkSpread&, const FVector2D&)> Text) { return [this, Text] { return IsDark() ? Text(Scene->DarkYears()->Years, Scene->ObserverPlace()) : FString(); }; };
	Put(Box, When([this] { return IsDark(); }, SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Words(After([](const impact::DarkSpread& Years, const FVector2D& Here) {
			const impact::Range Most = Years.over([&](const impact::DarkYears& Y) { return Y.coldest(Here.X, Here.Y); });
			const FString Best = Degrees(Most.best, false), Least = Degrees(Most.low, false), Greatest = Degrees(Most.high, false);
			return Least == Greatest ? Say(TEXT("It gets about {0} colder here than usual."), {Best}) : Say(TEXT("It gets about {0} colder here than usual. Other estimates go from {1} to {2}."), {Best, Least, Greatest});
		}), 15) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[ Words(After([](const impact::DarkSpread& Years, const FVector2D& Here) {
			struct FWorst
			{
				const void* Of = nullptr;
				FVector2D At;
				int32 Year;
			};
			static FWorst Kept;
			if (Kept.Of != Years.best.get() || Kept.At != Here)
				Kept = {Years.best.get(), Here, Years.best->worstYear(Here.X, Here.Y)};
			const impact::Winter::Growing First = Years.best->growing(Here.X, Here.Y), Worst = Years.best->growing(Here.X, Here.Y, Kept.Year);
			if (Kept.Year == 0 || First.months < 1)
				return Then(WarmAndCold(First), Harvest(First, true));
			return Then(WarmAndCold(Worst), Worst.months < 1 ? Say(TEXT("In year {0} after the impact, the worst, no month is warm and light enough for crops to grow."), {FString::FromInt(Kept.Year + 1)})
				: Worst.months < Worst.usual ? Say(TEXT("In year {0} after the impact, the worst, only {1} of the {2} months that crops usually have are warm and light enough."), {FString::FromInt(Kept.Year + 1), Num(Worst.months), Num(Worst.usual)}) : FString());
		}), 15) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)[ ColdChart(false, "Years after here") ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[ Words(Say(TEXT("Compared with a usual year, month by month. Individual days can be much warmer or colder.")), 14, false, Soft) ]));
	return Box;
}

TSharedRef<SWidget> SImpactPanel::PlacePage()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	const auto Known = [this] { return Scene.IsValid() && !Scene->GetHome().Name.IsEmpty(); };
	const TSharedRef<bool> bMoving = MakeShared<bool>(false);
	const TSharedRef<FString> MovingFrom = MakeShared<FString>();
	const auto Searching = [this, Known, bMoving, MovingFrom] { return !Known() || (*bMoving && Scene->GetHome().Name == *MovingFrom); };

	// "Zurich", and on the line below that "Zurich, Switzerland".
	const auto Home = [this](bool bTown) {
		FString Town = Scene.IsValid() ? SayPlace(Scene->GetHome().Name) : FString(), Rest;
		if (!Town.Contains(TEXT("°")))
			Town.Split(TEXT(", "), &Town, &Rest);
		return bTown ? Town : Rest;
	};
	Put(Box, When(Known, SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 1, 8, 0)[ SNew(SBox).WidthOverride(11).HeightOverride(11)[ SNew(SBorder).BorderImage(&FLook::Get().Round).BorderBackgroundColor(You) ] ]
		+ SHorizontalBox::Slot()[ Words([Home] { return Home(true); }, 17, true) ]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ Small([Searching] { return Searching() ? Say(TEXT("Cancel")) : Say(TEXT("Change")); }, [this, Searching, bMoving, MovingFrom] {
			*bMoving = !Searching();
			*MovingFrom = Scene.IsValid() ? Scene->GetHome().Name : FString();
			if (!*bMoving && Controller())
				Controller()->PickHome(false);
		}, "Move") ]));
	Put(Box, When([this] { return Scene.IsValid() && Scene->GetOwn(); }, SNew(SBox).HAlign(HAlign_Left).Padding(FMargin(0, 8, 0, 6))
		[ Small([this] {
			const AImpactScene::FHome* Own = Scene.IsValid() ? Scene->GetOwn() : nullptr;
			FString Town = Own ? SayPlace(Own->Name) : FString();
			if (!Town.Contains(TEXT("°")))
				Town.Split(TEXT(", "), &Town, nullptr);
			return Say(TEXT("Back to {0}"), {Town});
		}, [this] { Scene->GoHome(); ToTheTop(); }, "Back home") ]));
	Put(Box, When([Known] { return !Known(); }, Words(Say(TEXT("Where are you?")), 17, true)));
	Put(Box, When(Searching, SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[ HomeSearch(Say(TEXT("Your town"))) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 8)[ Small([this] { return Scene.IsValid() && Scene->bPickingHome ? Say(TEXT("Cancel")) : Say(TEXT("Or pick it on the map")); }, [this] { if (Controller()) Controller()->PickHome(!Scene->bPickingHome); }, "Point to you", 14) ]));
	Put(Box, When([this, Known] { return !Known() && !IsStar() && !IsSolar() && !IsEverywhere(); }, Control({.Label = Say(TEXT("Or just a distance")), .Tag = "Distance", .Low = 100, .High = 2e7, .Units = {{TEXT("m"), 1}, {TEXT("km"), 1000}, {TEXT("mi"), 1609.344}, {TEXT("miles"), 1609.344}}, .Format = Metres,
		.Read = [this] { return Scene.IsValid() ? Scene->ObserverM : 1000.0; }, .Write = [this](double V) { Scene->SetObserver(V); },
		.Problem = [](double V) { return V >= 1 && V <= 2.0015e7 ? FString() : Say(TEXT("Nowhere on Earth is further than 20,000 km away.")); }})), 8);
	Put(Box, Words([this, Known, Home] {
		if (IsStar() && Screen == EScreen::Results)
		{
			const double Up = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Scene->StarAtHome().height, -1.0, 1.0)));
			const FString Where = Scene->Shine().Scenario().seconds >= 86400 ? Scene->Shine().Star().everRises(Scene->ObserverPlace().X) ? FString() : Say(TEXT("The star never rises here."))
				: Up > 0 ? Say(TEXT("The star stands {0}° above your horizon when its rays arrive."), {Num(FMath::RoundToDouble(Up))}) : Say(TEXT("The star is below your horizon when its rays arrive."));
			return Known() ? Join(Home(false), Where) : Say(TEXT("Until you pick a place, this is right under the star."));
		}
		if (IsSolar())
			return Known() ? Join(Home(false), Screen == EScreen::Results ? Say(TEXT("{0}° from the magnetic equator. That decides how well you see the lights."), {FMath::RoundToInt32(FMath::Abs(Scene->SolarAtHome().magneticDeg))}) : FString())
				: Say(TEXT("Until you pick a place, this shows the far north at midnight during the peak of the storm."));
		if (const AImpactScene::FHome* Stand = Scene.IsValid() ? Scene->GetStand() : nullptr)
			return Say(TEXT("Until you pick a place, this is {0}."), {Say(*Stand->Name)});
		if (IsEverywhere())
			return Home(false);
		return !Known() ? FString() : Join(Home(false), Scene->ObserverM < 100 ? Say(TEXT("Right where it happens")) : Scene->ObserverM > 2e6 ? Say(TEXT("{0} away"), {Metres(Scene->ObserverM)}) : Say(IsWar() ? TEXT("{0} {1} of the nearest explosion") : IsNuclear() || (IsRock() && Scene->Sim().summary().outcome == Outcome::Airburst) ? TEXT("{0} {1} of the explosion") : IsQuake() ? TEXT("{0} {1} of where it starts") : IsVolcano() ? TEXT("{0} {1} of the volcano") : TEXT("{0} {1} of the impact"),
			{Metres(Scene->ObserverM), Compass(Scene->HeadingDeg + FMath::RadiansToDegrees(Scene->ObserverBearing()))}));
	}, 15, false, Soft), 3);
	// A long fault can break right under a town that is far from where it starts.
	Put(Box, Words([this, Known] {
		if (!Known() || !IsQuake() || Screen != EScreen::Results)
			return FString();
		const double FaultM = Scene->QuakeAtHome().faultM;
		return FaultM < 0.7 * Scene->ObserverM ? Say(TEXT("The nearest part that breaks is {0} away."), {Rough(FaultM)}) : FString();
	}, 15, false, Soft), 1);
	Put(Box, VerdictWords("Verdict"), 12);
	Put(Box, Hundred([this] { return DiesHere(); }, "Hundred"), 10);
	Put(Box, Words([this] {
		if (!Scene.IsValid() || Screen != EScreen::Results)
			return FString();
		if (IsWaveToCome())
			return Say(TEXT("The tsunami is still being worked out. Nobody can say yet what it does here."));
		if (IsRock())
		{
			const TOptional<FImpactShare> Found = Scene->KilledHere();
			// Lower waves than this only make the currents at the shore stronger.
			return !WaveHere() || WaveHere()->peakM.high < 0.3 ? FString() : Found && !IsComet() && !SeaVerdict(Found->Night).IsEmpty() ? Say(TEXT("How many it kills depends on who gets to high ground."))
				: WaveHere()->floodM >= dangers(Layer::Flood)[0].some ? Say(TEXT("That does not count the tsunami. It comes after {0}, and the water gets {1} deep here."), {ImpactText::Seconds(SeaComes(*WaveHere())), Rough(WaveHere()->floodM)})
				: Say(TEXT("That does not count people who drown in the tsunami."));
		}
		if (IsStar())
			return Scene->Shine().Harms() ? Say(TEXT("Nobody can say how many would die. For years the sun would harm people, crops and life in the sea, and hunger could follow.")) : FString();
		if (IsSolar())
			return Say(TEXT("Nobody dies of the storm itself. What a long power cut would do is not simulated."));
		if (IsWarmth())
		{
			const FWarmHere* H = WarmHere();
			return H && H->Most >= 3 && H->Dead < 0 && H->Scorched < 0 ? Say(TEXT("Harvests would fail. How many would die of hunger is not simulated.")) : FString();
		}
		if (IsRush())
			return Say(TEXT("A bunker does not help: it stops with the ground, and the people in it do not."));
		if (IsStill()) // three days
			return StillEarth::turning(72) > Scene->Slowed().Slowing().turning ? Say(TEXT("Such long days and nights would ruin harvests everywhere. How many would die of hunger is not simulated.")) : FString();
		if (IsMoon())
			return FString();
		if (IsVolcano())
		{
			const VolcanoHere* H = Scene->VolcanoAtHome();
			return !H || H->flows ? FString() : H->colder.best >= 1 ? Say(TEXT("Harvests would fail in the cold years that follow. How many would die of hunger is not simulated.")) : H->maybeFlows ? Say(TEXT("But you are close enough that glowing ash flows might get here.")) : FString();
		}
		if (IsQuake())
			return !WaveHere() ? FString() : SeaVerdict(0).IsEmpty() ? Say(TEXT("That counts only the shaking, not the tsunami.")) : Say(TEXT("How many it kills depends on who gets to high ground."));
		const StrikeHere& H = HereAttacked();
		return !H.fallout.empty() && H.falloutGy(0, H.falloutSeconds + 86400) > 0.1 && (KilledByFallout() < 0.01 || H.risk().all() >= 0.6) ? Say(TEXT("That does not count the fallout, which comes later and kills more slowly.")) : FString();
	}, 15, false, Soft), 4);
	Put(Box, When([this] { return IsComet(); }, WorstPiece()), 8);
	Put(Box, Questions(), 16);
	Put(Box, When([this] { return Scene.IsValid() && Screen == EScreen::Results && !Story().IsEmpty(); }, Words(Say(TEXT("What happens here, in order")), 17, true)), 24);
	Put(Box, EventList(), 10);
	Put(Box, When([this] { return IsStar() && Scene->Shine().Harms(); }, SunChart()), 24);
	Put(Box, When([this] { return IsSolar(); }, LightsChart()), 24);
	Put(Box, When([this] { return IsWarmth(); }, WarmthChart()), 24);
	Put(Box, When([this] { return IsStill(); }, ShoreChart()), 24);
	Put(Box, When([this] { return IsMoon(); }, TideChart()), 24);
	const auto Around = [this] { return Scene.IsValid() ? Scene->GetAir() : nullptr; };
	const auto Fluid = [this] { return Scene.IsValid() && Scene->IsFluid(); };
	// Until one is chosen, the temperature, or the pressure where the air gets no warmer.
	const auto Kind = [this, Around, Fluid] {
		if (HomeChart >= 0)
			return Fluid() || HomeChart == 3 ? HomeChart : 0;
		const std::shared_ptr<const impact::Air> A = Around();
		return A && Fluid() && Here(A).airK.value > 0 && Here(A).airK.value - kCalmAirK < 0.05 ? 2 : 0;
	};
	const TSharedRef<SVerticalBox> Air = SNew(SVerticalBox);
	Put(Air, Words([this, Kind] {
		const int32 Which = Kind();
		return Which == 0 ? Say(TEXT("Air temperature here")) : Which == 1 ? Say(TEXT("Wind here")) : Which == 2 ? Say(TEXT("Air pressure here")) : Say(TEXT("Heat from the sky here"));
	}, 15, true));
	Put(Air, Words([this, Around, Kind] {
		const std::shared_ptr<const impact::Air> A = Around();
		if (!A || Kind() != 0)
			return FString();
		const Outlook& O = Here(A);
		if (O.airK.value <= 0)
			return Say(TEXT("There is no air left to measure: the flying rock sweeps it away."));
		const double Warmer = O.airK.value - kCalmAirK;
		return Warmer < 0.05 ? Say(TEXT("No warmer than before")) : Say(TEXT("{0} warmer at its peak, {1} after the impact"), {Degrees(Warmer, false), Seconds(O.airK.seconds)});
	}, 15, false, Soft), 3);
	Put(Air, Switch({{Say(TEXT("Temperature")), [this] { HomeChart = 0; }, [Kind] { return Kind() == 0; }}, {Say(TEXT("Wind")), [this] { HomeChart = 1; }, [Kind] { return Kind() == 1; }, Fluid},
		{Say(TEXT("Pressure")), [this] { HomeChart = 2; }, [Kind] { return Kind() == 2; }, Fluid}, {Say(TEXT("Heat")), [this] { HomeChart = 3; }, [Kind] { return Kind() == 3; }}}, false), 10);
	Put(Air, SNew(SDayChart).Tag("Day here").Scene(Scene).Series([this, Kind]() -> SDayChart::FSeries {
		const int32 Which = Kind();
		const double Away = Scene->ObserverM, Bearing = Scene->ObserverBearing();
		const std::shared_ptr<const impact::Air> Of = Scene->GetAir();
		if (!Of)
			return {};
		return {HashCombine(HashCombine(GetTypeHash(Which), GetTypeHash(Of.get())), HashCombine(GetTypeHash(Away), GetTypeHash(Bearing))), Of->until(), [Which, Away, Bearing, Of](double At) {
			const std::optional<AirRing> A = Of->airAt(Away, At);
			if (!A)
				return std::numeric_limits<double>::quiet_NaN();
			const std::optional<Sky> Above = Which == 3 ? Of->skyAt(Away, Bearing, At) : std::nullopt;
			return Which == 0 ? A->temperatureK - kCalmAirK : Which == 1 ? FMath::Abs(A->windMps) * 3.6 : Which == 2 ? A->overpressurePa : A->groundFluxWm2 + (Above ? Above->groundFluxWm2 : 0);
		}, [Which](double V) { return Which == 0 ? (V == 0 ? Say(TEXT("before")) : Degrees(V)) : Which == 1 ? Num(V) + TEXT("\u00A0km/h") : Which == 2 ? (V < 0 ? TEXT("−") : TEXT("")) + Pressure(FMath::Abs(V)) : Heat(V); }, Which == 0 ? 0.1 : 1e-6, nullptr, false, nullptr,
			SDayChart::FSeries::MarksOf(Scene->DangersOf(Which == 0 ? Layer::Warming : Which == 1 ? Layer::Wind : Which == 2 ? Layer::Pressure : Layer::SkyHeat), Which == 1 ? 3.6 : 1)};
	}), 10);
	Put(Air, Words([this, Around] {
		// It is only as good as this for large impacts, and leaves out what the blast does nearby.
		return Around() && !Scene->IsFluid() ? Say(TEXT("From debris falling back into the atmosphere all over the world. The fireball and blast also warm the air near the impact, which this chart leaves out.")) : Around() ? Say(TEXT("Averaged through the full atmosphere, all around the ring at this distance.")) : FString();
	}, 14, false, Soft), 8);
	// A chart only where there is something to see: a twentieth of a degree, or a tenth of the sun's heat.
	const auto Changes = [this, Around, Fluid] {
		const std::shared_ptr<const impact::Air> A = Around();
		if (!A)
			return false;
		const Outlook& O = Here(A);
		return O.airK.value - kCalmAirK >= 0.05 || O.groundFluxWm2.value >= 100 || (Fluid() && (O.airK.value <= 0 || O.overpressurePa.value >= kHeardPa));
	};
	Put(Box, When(Changes, Air), 24);
	Put(Box, Words([this, Changes] {
		if (!IsRock() || Changes())
			return FString();
		if (Scene->GetAir())
			return IsDark() ? FString() : Say(TEXT("The air here gets no warmer.")); // not right after how cold the years get
		return Scene->IsFluid() ? Say(TEXT("Air temperature here will appear once the simulation gets that far.")) : FString();
	}, 14, false, Soft), 20);
	return Box;
}

// How strong the midday sun is through the years, or how much of the ozone layer is gone, here and in the whole world.
TSharedRef<SWidget> SImpactPanel::SunChart()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Put(Box, Words([this] { return SunLine == 0 ? Say(TEXT("The midday sun here")) : SunLine == 1 ? Say(TEXT("Ozone lost here")) : Say(TEXT("Ozone lost in the whole world")); }, 15, true));
	Put(Box, Words([this] {
		if (!IsStar() || Screen != EScreen::Results)
			return FString();
		const StarHere& H = Scene->StarAtHome();
		return SunLine == 0 ? Say(TEXT("UV index of {0} or more on {1} days in ten years, instead of {2}"), {11, Num(FMath::RoundToDouble(H.daysOver)), Num(FMath::RoundToDouble(H.usualDaysOver))})
			: Say(TEXT("{0} of it at worst"), {Percent(FMath::RoundToInt32(100 * (SunLine == 1 ? H.mostLost : Scene->Shine().Star().worstOfWorld())))});
	}, 15, false, Soft), 3);
	Put(Box, Switch({{Say(TEXT("Sun")), [this] { SunLine = 0; }, [this] { return SunLine == 0; }}, {Say(TEXT("Ozone here")), [this] { SunLine = 1; }, [this] { return SunLine == 1; }}, {Say(TEXT("Whole world")), [this] { SunLine = 2; }, [this] { return SunLine == 2; }}}, false), 10);
	Put(Box, SNew(SDayChart).Tag("Years here").Scene(Scene).Series([this]() -> SDayChart::FSeries {
		if (!IsStar() || Screen != EScreen::Results)
			return {};
		const FVector2D At = Scene->ObserverPlace();
		const std::shared_ptr<const impact::Star> Star = Scene->Shine().Shared();
		return {HashCombine(HashCombine(GetTypeHash(SunLine), Scene->Shine().Version()), GetTypeHash(At)), Scene->EndTime(),
			[Star, At, Which = SunLine](double T) { return Which == 0 ? Star->sun(At.X, At.Y, T).index : 100 * (Which == 1 ? Star->lost(At.X, T) : Star->worldLost(T)); },
			[Which = SunLine](double V) { return Which == 0 ? FString::Printf(TEXT("%.0f"), V) : Percent(FMath::RoundToInt32(V)); }, 1,
			SunLine == 0 ? TFunction<double(double)>([Star, At](double T) { return Star->sun(At.X, At.Y, T).usualIndex; }) : nullptr};
	}), 10);
	Put(Box, Words([this] { return SunLine == 0 ? Say(TEXT("The UV index at noon under a clear sky. The fainter line is what it would have been.")) : Say(TEXT("The ozone layer blocks most of the Sun's ultraviolet light.")); }, 14, false, Soft), 8);
	return Box;
}

// How high the lights stand here, hour by hour while it is dark, or how strong the storm is.
TSharedRef<SWidget> SImpactPanel::LightsChart()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	const auto Seen = [this] { return IsSolar() && Scene->SolarAtHome().lightsSeconds > 0; }; // else there is only the storm to draw
	const auto Line = [this, Seen] { return Seen() ? LightsLine : 1; };
	Put(Box, Words([Line] { return Line() == 0 ? Say(TEXT("The lights in the sky here")) : Say(TEXT("Strength of the storm")); }, 15, true));
	Put(Box, When(Seen, Switch({{Say(TEXT("Lights here")), [this] { LightsLine = 0; }, [this] { return LightsLine == 0; }}, {Say(TEXT("The storm")), [this] { LightsLine = 1; }, [this] { return LightsLine == 1; }}}, false)), 10);
	Put(Box, SNew(SDayChart).Tag("Hours here").Scene(Scene).Series([this, Line]() -> SDayChart::FSeries {
		if (!IsSolar() || Screen != EScreen::Results)
			return {};
		const FVector2D At = Scene->ObserverPlace();
		const std::shared_ptr<const SolarStorm> Storm = Scene->Solar().Shared();
		return {HashCombine(HashCombine(GetTypeHash(Line()), Scene->Solar().Version()), GetTypeHash(At)), Scene->EndTime(),
			[Storm, At, Which = Line()](double T) { return Which == 1 ? -Storm->strengthNt(T) : Storm->darkEnough(At.X, At.Y, T) ? FMath::Max(0.0, Storm->lightsDeg(At.X, At.Y, Storm->strengthNt(T))) : std::numeric_limits<double>::quiet_NaN(); },
			[Which = Line()](double V) { return Which == 1 ? Num(TwoFigures(V)) + TEXT("\u00A0nT") : FString::Printf(TEXT("%.0f°"), V); }, 1};
	}), 10);
	Put(Box, Words([Line] { return Line() == 0 ? Say(TEXT("How high they reach, from 0° at the horizon to 90° overhead. The gaps are daylight hours.")) : Say(TEXT("How much weaker the Earth's magnetic field gets at the equator. It is usually about 30,000 nT there.")); }, 14, false, Soft), 8);
	return Box;
}

TSharedRef<SWidget> SImpactPanel::ColdChart(bool bWorld, FName Tag)
{
	return SNew(SDayChart).Tag(Tag).Scene(Scene).Series([this, bWorld]() -> SDayChart::FSeries {
		const auto Cold = [](double V) { return FMath::Abs(V) < 0.005 ? Say(TEXT("as usual")) : FMath::Abs(V) < 0.1 ? TEXT("−") + Fixed(FMath::Abs(V), 2) + TEXT("\u00A0°C") : Degrees(V); };
		if (const FImpactWinter::FKnown* After = IsNuclear() && Screen == EScreen::Results ? Scene->YearsAfter() : nullptr)
		{
			const FVector2D There = Scene->ObserverPlace();
			return {HashCombine(GetTypeHash(After->Of), GetTypeHash(There)), impact::Winter::kYears * impact::kYearS,
				[Of = After->Years, There, bWorld](double T) { return -(bWorld ? Of->colderWorld(T) : Of->colder(There.X, There.Y, T)); }, Cold, 0.01, nullptr, true};
		}
		if (IsDark())
		{
			const FVector2D There = Scene->ObserverPlace();
			const FImpactDark::FKnown& After = *Scene->DarkYears();
			return {HashCombine(GetTypeHash(After.Of), GetTypeHash(There)), 15 * impact::kYearS,
				[Of = After, There, bWorld](double T) { const double Days = T / 86400; return -(bWorld ? Of.Years.best->colderWorld(Days) : Of.Years.best->colder(There.X, There.Y, Days)); }, Cold, 0.01, nullptr, true};
		}
		const FImpactVolcano::FKnown* Known = IsVolcano() && Screen == EScreen::Results ? Scene->Vent().Known() : nullptr;
		if (!Known)
			return {};
		const FVector2D At = Scene->ObserverPlace();
		return {HashCombine(GetTypeHash(Known->Of), GetTypeHash(At)), Scene->EndTime(),
			[Of = Known->Volcano, At, bWorld](double T) { return -(bWorld ? Of->eruption.colderWorld(T) : Of->eruption.colder(At.X, At.Y, T)).best; },
			Cold, 0.01};
	});
}

TSharedRef<SWidget> SImpactPanel::EventList()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	for (int32 i = 0; i < 12; ++i)
	{
		const auto Event = [this, i]() -> const FEvent* { return Scene.IsValid() && Screen == EScreen::Results && Story().IsValidIndex(i) ? &Story()[i] : nullptr; };
		Put(Box, When([Event] { return Event() != nullptr; }, SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ Rule() ]
			+ SVerticalBox::Slot().AutoHeight()
			[ SNew(SButton).ButtonStyle(&FLook::Get().Row).IsFocusable(false).ContentPadding(FMargin(0, 9)).HAlign(HAlign_Fill).Cursor(EMouseCursor::Hand).Tag(FName(FString::Printf(TEXT("Event %d"), i + 1)))
				.OnClicked_Lambda([this, Event] {
					// Its times are on the clock of the air, which starts at first contact.
					if (Event())
						Scene->SetTime(FMath::Clamp(Event()->Seconds + StoryStart(), IsPass() ? Scene->StartTime() : 0.0, Scene->EndTime()));
					return FReply::Handled();
				})
				[ SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()[ SNew(SBox).WidthOverride(84).Padding(FMargin(0, 0, 8, 0))[ Words([Event] { return !Event() ? FString() : Event()->Seconds < 0 ? Say(TEXT("{0} before"), {Seconds(-Event()->Seconds)}) : Seconds(Event()->Seconds); }, 15, false, Soft) ] ]
					+ SHorizontalBox::Slot()
					[ SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[ Words([Event] { return Event() ? Event()->Title : FString(); }, 15, true) ]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 1, 0, 0)[ Words([Event] { return Event() ? Event()->Detail : FString(); }, 14, false, Soft) ] ] ] ]));
	}
	Put(Box, When([this] { return Scene.IsValid() && Screen == EScreen::Results && !Story().IsEmpty(); }, Rule()));
	Put(Box, Words([this] { return Scene.IsValid() && Screen == EScreen::Results && !Story().IsEmpty() ? Say(TEXT("Pick a line to go to that moment.")) : FString(); }, 14, false, Soft), 8);
	Put(Box, Words([this] {
		return !Scene.IsValid() || Screen != EScreen::Results || !Story().IsEmpty() || IsRock() || IsNuclear() || IsQuake() ? FString() : Say(TEXT("You would not notice a thing.")); // for those the verdict says so
	}, 15), 10);
	return Box;
}

// How the dose from fallout adds up. [GD] Table 9.120 gives the basement of a wooden house a protection factor of 10 to 20.
TSharedRef<SWidget> SImpactPanel::DoseTable()
{
	const TSharedRef<SGridPanel> Grid = SNew(SGridPanel).FillColumn(0, 1.2f).FillColumn(1, 1).FillColumn(2, 1);
	const auto Cell = [&](int32 Column, int32 Line, FWords Text, TFunction<double()> Dosed = nullptr) {
		const TSharedRef<STextBlock> Here = Words([this, Text] { return IsNuclear() && Screen == EScreen::Results ? Text() : FString(); }, 14, false, Line == 0 || Column == 0 ? Soft : Ink);
		if (Dosed)
			RedIf([this, Dosed] { return IsNuclear() && Screen == EScreen::Results && IsDeadly(Layer::Fallout, Dosed()); }, Here);
		Grid->AddSlot(Column, Line).Padding(0, 0, 4, 6)[ Here ];
	};
	Cell(1, 0, [] { return Say(TEXT("Outdoors")); });
	Cell(2, 0, [] { return Say(TEXT("In a basement")); });
	const TPair<FString, double> Spans[] = {{Say(TEXT("First hour")), 3600}, {Say(TEXT("First day")), 86400}, {Say(TEXT("First week")), 7 * 86400}, {Say(TEXT("First month")), 30 * 86400}, {Say(TEXT("First year")), 365 * 86400.0}};
	for (int32 i = 0; i < UE_ARRAY_COUNT(Spans); ++i)
	{
		Cell(0, i + 1, [Label = Spans[i].Key] { return Label; });
		for (const int32 Column : {1, 2})
		{
			const auto Much = [this, Column, Span = Spans[i].Value] { const StrikeHere& H = HereAttacked(); return H.falloutGy(0, H.falloutSeconds + Span, Column == 1 ? 1 : 10); };
			Cell(Column, i + 1, [Much] { return Dose(Much()); }, Much);
		}
	}
	return When([this] { return IsNuclear() && Screen == EScreen::Results && !HereAttacked().fallout.empty() && HereAttacked().falloutGy(0, 1e9) > 0.001; }, SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Words(Say(TEXT("Radiation from the fallout")), 15, true) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[ Grid ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[ Words(Say(TEXT("Red: people start to die. Without medical care, 4.5 Gy (grays) kills most people and 1 Gy makes some ill. Real winds change direction, so fallout is patchy and can land elsewhere.")), 14, false, Soft) ]);
}

TSharedRef<SWidget> SImpactPanel::Early(FTest Kind, const FString& Label, FWords Value)
{
	Firsts.Add({MoveTemp(Kind), Label, Value});
	return Fact(Label, MoveTemp(Value));
}

TSharedRef<SWidget> SImpactPanel::Fact(const FString& Label, FWords Value)
{
	const auto Text = [this, Value] { return Scene.IsValid() && Screen == EScreen::Results ? Value() : FString(); };
	return When([Text] { return !Text().IsEmpty(); }, SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[ SNew(SBox).WidthOverride(112).Padding(FMargin(0, 0, 10, 7))[ Words(Label, 15, false, Soft) ] ]
		+ SHorizontalBox::Slot().Padding(0, 0, 0, 7)[ Words(Text) ]);
}
