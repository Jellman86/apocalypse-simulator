// What people ask first about the place where they are, each with the answer in a word or two beside it: how much time they
// would have, how far away is safe, what happens in the towns nearby, what if it happened right there, and whether it could.
#include "ImpactPanel.h"

#include "ImpactFigures.h"
#include "ImpactMode.h"
#include "ImpactOcean.h"
#include "ImpactScene.h"

#include "HAL/PlatformProcess.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWrapBox.h"

using namespace impact;
using namespace ImpactText;
using namespace ImpactUi;

namespace
{
constexpr double kMatters = Danger::kFew; // one in a thousand, as for the red marks on the scales
constexpr double DayS = 86400;

// "1 in 5 die", for a line in a list.
FString FateOf(double Dies)
{
	return Dies < 1e-7 ? Say(TEXT("nobody dies")) : Dies < 0.0005 ? Say(TEXT("hardly anybody dies")) : Dies >= 0.995 ? Say(TEXT("everybody dies")) : Say(TEXT("{0} die"), {OneIn(Dies)});
}
}

// Where the authorities say what to do in earnest, in the language of the app.
const TCHAR* SImpactPanel::OfficialAdvice()
{
	static const TPair<const TCHAR*, const TCHAR*> Pages[] = {{TEXT("de"), TEXT("https://www.bbk.bund.de")}, {TEXT("fr"), TEXT("https://www.info.gouv.fr/risques")}, {TEXT("es"), TEXT("https://www.proteccioncivil.es")},
		{TEXT("it"), TEXT("https://www.protezionecivile.gov.it")}, {TEXT("pl"), TEXT("https://www.gov.pl/web/rcb")}, {TEXT("pt"), TEXT("https://www.gov.br/midr/pt-br/assuntos/protecao-e-defesa-civil")},
		{TEXT("ja"), TEXT("https://www.bousai.go.jp")}, {TEXT("zh"), TEXT("https://www.mem.gov.cn")}};
	for (const TPair<const TCHAR*, const TCHAR*>& Page : Pages)
		if (Language().Code.StartsWith(Page.Key))
			return Page.Value;
	return TEXT("https://www.ready.gov");
}

// ---- What can kill, and when -------------------------------------------------------------------------------------

// The same curves as for the chance of dying, one by one, with the time at which each of them comes. In the order in which they do.
TArray<SImpactPanel::FThreat> SImpactPanel::Threats() const
{
	TArray<FThreat> Out;
	const auto Add = [&Out](EThreat What, double At, double Share, double Reached = -1) {
		if (Share >= kMatters)
			Out.Add({What, FMath::Max(0.0, At), Share, Reached < 0 ? Share : FMath::Min(Reached, 1.0)});
	};
	const auto Lit = [&Add](EThreat What, double At, double Share) { Add(What, At, Share, Share / kInTheLight); };
	const auto Either = [](double A, double B) { return 1 - (1 - A) * (1 - B); };
	if (IsNuclear())
	{
		const StrikeHere& H = HereAttacked();
		const Risk R = H.risk();
		Add(EThreat::Light, H.heatSeconds, R.heat, H.risk(1).heat);
		Add(EThreat::Blast, H.blastSeconds, R.pressure);
		Add(EThreat::Rays, H.heatSeconds, R.radiation);
	}
	else if (IsQuake())
		Add(EThreat::Shaking, Scene->QuakeAtHome().strongSeconds, Scene->DiesAt(Scene->ObserverPlace().X, Scene->ObserverPlace().Y).Get(0));
	else if (IsVolcano())
	{
		if (const VolcanoHere* H = Scene->VolcanoAtHome())
			Add(H->flows ? EThreat::Flows : EThreat::Roofs, H->begins, H->killed.best);
	}
	else if (const Comet::Here* P = IsComet() ? Scene->PiecesAtHome() : nullptr)
	{
		Add(EThreat::Buried, P->buried.seconds, P->buried.chance);
		Add(EThreat::Blast, P->blast.seconds, P->blast.chance);
		Lit(EThreat::Light, P->flash.seconds, P->flash.chance);
		Lit(EThreat::Sky, P->sky.seconds, P->sky.chance);
		Add(EThreat::Shaking, P->shook.seconds, P->shook.chance);
		Add(EThreat::Roofs, P->roofs.seconds, P->roofs.chance);
	}
	else if (IsRock())
	{
		const Summary& S = Scene->Sim().summary();
		const Effects E = Scene->Sim().effectsAt(Scene->ObserverM, Scene->ObserverBearing());
		if (S.hasSeismic)
			Add(EThreat::Shaking, E.seismicArrivalSeconds, killedByShaking(E.effectiveMagnitude));
		if (const std::shared_ptr<const Air> Around = Scene->IsFluid() ? Scene->GetAir() : nullptr)
		{
			const Outlook& O = Here(Around);
			const bool bGone = O.buriedSeconds > 0 || O.airK.value <= 0 || E.insideCrater;
			if (bGone)
				Add(EThreat::Buried, O.buriedSeconds, 1);
			else
			{
				Add(EThreat::Blast, O.blastSeconds, Either(killedByPressure(O.overpressurePa.value), killedByWind(O.windMps.value)));
				Lit(EThreat::Sky, O.groundFluxWm2.seconds, killedByGlow(O.groundFluxWm2.value, O.groundHeatJm2));
			}
		}
		else if (!Scene->IsFluid())
		{
			if (E.insideCrater)
				Add(EThreat::Buried, 0, 1);
			else
			{
				Lit(EThreat::Light, S.fireballPeakSeconds, killedByFlash(E.thermalExposureJm2.best, S.surfaceEnergyJ));
				Add(EThreat::Blast, E.blastArrivalSeconds, Either(killedByPressure(E.overpressurePa), killedByWind(E.windMps)));
				Lit(EThreat::Sky, E.skyFluxSeconds, killedByGlow(E.skyFluxWm2, E.skyHeatJm2));
				Add(EThreat::Roofs, E.ejectaArrivalSeconds + Scene->DebrisSinksFor(), killedByRoofs(E.ejectaThicknessM * kLooseDebris));
			}
		}
	}
	// Deep enough to be swept away. Who drowns depends on who gets away, and is not in the numbers of anything else.
	if (const SeaAt* Wave = IsRock() || IsQuake() ? WaveHere() : nullptr; Wave && Wave->floodM >= dangers(Layer::Flood)[0].some)
		Out.Add({EThreat::Wave, SeaRises(*Wave), drowned(Wave->floodM).unwarned});
	Out.StableSort([](const FThreat& A, const FThreat& B) { return A.Seconds < B.Seconds; });
	return Out;
}

FString SImpactPanel::ComesAs(EThreat What) const
{
	switch (What)
	{
	case EThreat::Light: return Say(TEXT("heat of the flash"));
	case EThreat::Sky: return Say(TEXT("heat of the glowing sky"));
	case EThreat::Blast: return Say(TEXT("blast"));
	case EThreat::Shaking: return Say(TEXT("shaking"));
	case EThreat::Rays: return Say(TEXT("radiation of the first minute"));
	case EThreat::Roofs: return IsVolcano() ? Say(TEXT("ash on the roofs")) : Say(TEXT("falling debris"));
	case EThreat::Buried: return IsComet() ? Say(TEXT("the impact itself")) : !Scene->IsFluid() && Scene->Sim().effectsAt(Scene->ObserverM, Scene->ObserverBearing()).insideCrater ? Say(TEXT("the impact itself")) : Say(TEXT("flying rock"));
	case EThreat::Wave: return Say(TEXT("tsunami"));
	case EThreat::Flows: return Say(TEXT("glowing flows"));
	}
	return FString();
}

// When somebody who stays outdoors has had a dose of the fallout that kills some of the people who get it, in seconds from when it
// starts to come down. Less than zero if that never happens.
static double DeadlyAfter(const StrikeHere& H, double Shelter)
{
	const double Limit = dangers(Layer::Fallout)[0].some;
	if (H.fallout.empty() || H.falloutGy(0, H.falloutSeconds + kYearS, Shelter) < Limit)
		return -1;
	double Low = 1, High = kYearS;
	for (int32 i = 0; i < 40; ++i)
	{
		const double Middle = FMath::Sqrt(Low * High);
		(H.falloutGy(0, H.falloutSeconds + Middle, Shelter) < Limit ? Low : High) = Middle;
	}
	return High;
}

FVector2D SImpactPanel::DeadlyFallout() const
{
	const StrikeHere& H = HereAttacked();
	if (const FVector2D Now(H.falloutSeconds, H.fallout.empty() ? 0 : H.falloutGy(0, H.falloutSeconds + kYearS, 1)); Now != Ashes.Dose)
		Ashes = {Now, FVector2D(DeadlyAfter(H, 1), DeadlyAfter(H, 10))};
	return Ashes.Seconds;
}

FString SImpactPanel::FalloutTime() const
{
	if (!IsNuclear())
		return FString();
	const double Open = DeadlyFallout().X, Below = DeadlyFallout().Y;
	const StrikeHere& H = HereAttacked();
	return Open < 0 ? FString() : Then(Say(TEXT("Fallout starts to come down after {0}. Outdoors it adds up to a deadly dose within {1}."), {Seconds(H.falloutSeconds), Seconds(Open)}),
		Below < 0 ? Say(TEXT("In a basement it never gets that far.")) : Say(TEXT("In a basement that takes {0}."), {Seconds(Below)}));
}

// For what takes days or years: from when on nobody can live here, on the clock of the timeline.
TOptional<double> SImpactPanel::UninhabitableAfter(FString* Why) const
{
	if (IsWarmth())
	{
		const FWarmHere* H = WarmHere();
		const bool bHot = H && H->Scorched >= 0 && (H->Dead < 0 || H->Scorched < H->Dead);
		if (!H || (!bHot && H->Dead < 0))
			return {};
		if (Why)
			*Why = bHot ? Say(TEXT("It gets too hot here for anybody to live.")) : Say(TEXT("Nobody lives through the cold here without a shelter that makes its own heat."));
		return ((bHot ? H->Scorched : H->Dead) - H->Zero) * DayS;
	}
	const FVector2D At = Scene->ShorePlace();
	if (const Tides* Sea = IsMoon() ? Scene->Nearing().Sea() : nullptr; Sea && Sea->extremes())
	{
		const Tides::Story Here = Sea->story(At.X, At.Y);
		if (Here.comesS < 0 || Here.deepestM < dangers(Layer::Flood)[0].some)
			return {};
		if (Why)
			*Why = Say(TEXT("Then the sea comes here."));
		return Here.comesS;
	}
	if (IsStill() && Scene->Slowed().Slowing().sudden)
	{
		const SuddenStop* Rush = Scene->Slowed().Rush();
		if (!Rush || !Rush->extremes())
			return {};
		const SuddenStop::Story Here = Rush->story(At.X, At.Y);
		const bool bThrown = SuddenStop::groundSpeedMps(At.X, Scene->Slowed().Slowing().turning) > SuddenStop::kThrownMps || Here.strongestMps > SuddenStop::kStrongestTornadoMps;
		if (!bThrown && (Here.comesS < 0 || Here.deepestM < dangers(Layer::Flood)[0].some))
			return {};
		if (Why)
			*Why = bThrown ? Say(TEXT("Everything that is not part of the ground keeps moving, and so does the air.")) : Say(TEXT("Then the sea comes here."));
		return bThrown ? 0 : Here.comesS;
	}
	if (const FImpactStill::FKnown* Known = IsStill() ? Scene->Slowed().Known() : nullptr)
	{
		const Slowing& S = Scene->Slowed().Slowing();
		const std::optional<double> When = Known->Earth->changesAt(At.X, At.Y, true);
		if (const StillEarth::Spot Last = Known->Earth->at(At.X, At.Y, S.turning, true); !Last.water)
		{
			const auto Breathes = [&](double Turning) { return Known->Earth->at(At.X, At.Y, Turning, true).airKPa >= StillEarth::highestTownKPa; };
			if (Last.airKPa >= StillEarth::highestTownKPa || !Breathes(1))
				return {};
			if (Why)
				*Why = Then(Say(TEXT("It stays dry here.")), Say(TEXT("But the sea sinks so far that the air gets too thin to live in.")));
			double Low = 0, High = S.years * kYearS;
			for (int32 i = 0; i < 30; ++i)
			{
				const double Middle = 0.5 * (Low + High);
				(Breathes(S.at(Middle)) ? Low : High) = Middle;
			}
			return High;
		}
		if (!When)
			return {};
		if (Why)
			*Why = Say(TEXT("Then the sea comes here, and it stays."));
		return S.secondsAt(*When);
	}
	return {};
}

FString SImpactPanel::TimeLeft(bool bShort) const
{
	FString Why;
	if (const TOptional<double> Last = UninhabitableAfter(&Why))
		return *Last < 1 ? (bShort ? Say(TEXT("none")) : Then(Say(TEXT("You would have no time at all.")), Why)) : bShort ? Seconds(*Last) : Then(Say(TEXT("You would have {0}."), {Seconds(*Last)}), Why);
	const TArray<FThreat> All = Threats();
	const SeaAt* Wave = IsQuake() || IsRock() ? WaveHere() : nullptr;
	if (Wave && IsSeaWorst(*Wave) && (All.IsEmpty() || All[0].Seconds > SeaRises(*Wave)))
		return bShort ? Seconds(SeaRises(*Wave)) : Then(Say(TEXT("You would have {0} until the sea at the nearest coast is half a metre higher than usual. That is enough to sweep people away."), {Seconds(SeaRises(*Wave))}),
			Say(TEXT("The highest wave comes after {0}."), {Seconds(FMath::Max(Wave->peakSeconds, Wave->arrivalSeconds + 1))}));
	if (All.IsEmpty())
	{
		if (IsWaveToCome())
			return WaveComes(bShort);
		if (!FalloutTime().IsEmpty())
			return bShort ? Seconds(HereAttacked().falloutSeconds) : FString();
		const VolcanoHere* Ash = IsVolcano() ? Scene->VolcanoAtHome() : nullptr; // a decimetre can be too much for a weak roof
		if (DiesHere().Get(0) >= 1e-5 || (Ash && Ash->ashKgM2.best >= 0.1 * AshFall::kDensity))
			return bShort ? Say(TEXT("little danger")) : Say(TEXT("What gets here kills fewer than 1 in 1,000 people."));
		return bShort ? Say(TEXT("no danger")) : IsVolcano() ? Say(TEXT("Nothing deadly gets here from this eruption.")) : Say(TEXT("Nothing deadly gets here on the first day."));
	}
	const FThreat& First = All[0];
	if (bShort)
		return First.Seconds < 1 ? Say(TEXT("none")) : Seconds(First.Seconds);
	FString Text = First.Seconds < 1 ? Say(TEXT("You would have no time at all. The first deadly thing comes at once: {0}."), {ComesAs(First.What)})
									 : Say(TEXT("You would have {0} until the first deadly thing gets here: {1}."), {Seconds(First.Seconds), ComesAs(First.What)});
	if (First.What == EThreat::Flows)
		Text = Then(Text, Say(TEXT("They can come at any time of the eruption, faster than anybody can run.")));
	else if (IsQuake() && First.What == EThreat::Shaking)
	{
		if (const double Warning = Scene->QuakeAtHome().strongSeconds - Scene->QuakeAtHome().firstSeconds; Warning >= 2)
			Text = Then(Text, Say(TEXT("The first weak tremors arrive {0} before it."), {Seconds(Warning)}));
	}
	else if (First.What == EThreat::Blast && First.Seconds >= 2 && (IsNuclear() || Scene->Sim().summary().fireballRadiusM > 0) && Scene->ObserverM < 5e5)
		Text = Then(Text, Say(TEXT("You would see the flash before that.")));
	return Text;
}

// Which effect kills how many, and when it gets here.
TSharedRef<SWidget> SImpactPanel::Killers()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	for (int32 i = 0; i < 6; ++i)
	{
		const auto One = [this, i]() -> TOptional<FThreat> {
			if (!Scene.IsValid() || Screen != EScreen::Results || !Perils.IsValidIndex(i))
				return {};
			return Perils[i];
		};
		const TSharedRef<STextBlock> Kills = Words([One] { return One() ? FateOf(One()->Reached) : FString(); }, 15, true, Bad);
		Kills->SetAutoWrapText(false); // or it takes less room than there is
		Put(Box, When([One] { return One().IsSet(); }, SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1)
			[ SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[ Words([this, One] { return One() ? Upper(ComesAs(One()->What)) : FString(); }) ]
				+ SVerticalBox::Slot().AutoHeight()[ Words([One] {
					if (!One())
						return FString();
					const FString At = One()->Seconds < 1 ? Say(TEXT("at once")) : Say(TEXT("after {0}"), {Seconds(One()->Seconds)});
					return One()->What == EThreat::Light || One()->What == EThreat::Sky ? List(At, Say(TEXT("outdoors or at a window"))) : At;
				}, 13, false, Soft) ] ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0, 0, 0)[ Kills ]), i ? 8 : 0);
	}
	Put(Box, Words([this] {
		return !Scene.IsValid() || Screen != EScreen::Results || Perils.IsEmpty() ? FString()
			: Perils.ContainsByPredicate([](const FThreat& T) { return T.What == EThreat::Wave; }) ? Say(TEXT("Each as if it were the only one. The tsunami as if nobody got away.")) : Perils.Num() > 1 ? Say(TEXT("Each as if it were the only one.")) : FString();
	}, 13, false, Soft), 8);
	Put(Box, Words([this] { return Scene.IsValid() && Screen == EScreen::Results ? FalloutTime() : FString(); }), 8);
	return Box;
}

// What it would be like for people indoors, where neither light nor heat gets to them, and for those in the open. Unset where the
// model makes no difference between the two.
TOptional<FVector2D> SImpactPanel::InAndOut() const
{
	const auto Apart = [](Risk R, double Glow, double Flash) {
		R.heat = 0;
		const double In = R.all();
		R.heat = 1 - (1 - Glow) * (1 - Flash);
		return FVector2D(In, R.all());
	};
	FVector2D Both;
	if (IsNuclear())
		Both = FVector2D(HereAttacked().risk(0).all(), HereAttacked().risk(1).all());
	else if (const Comet::Here* P = IsComet() ? Scene->PiecesAtHome() : nullptr)
		Both = FVector2D(P->indoors, P->outdoors);
	else if (IsRock() && !IsComet() && Scene->DeathsOf())
	{
		const double Away = FMath::Max(1.0, Scene->ObserverM), Way = Scene->ObserverBearing();
		if (const std::shared_ptr<const Air> Around = Scene->IsFluid() ? Scene->GetAir() : nullptr)
		{
			const Outlook& O = Here(Around);
			Both = Apart(riskAt(Scene->Sim(), *Around, 0, Away, Way), killedInTheOpen(O.groundFluxWm2.value, O.groundHeatJm2), 0);
		}
		else if (!Scene->IsFluid())
		{
			const Effects E = Scene->Sim().effectsAt(Away, Way);
			Both = Apart(riskAt(Scene->Sim(), Away, Way), killedInTheOpen(E.skyFluxWm2, E.skyHeatJm2), killedByFlash(E.thermalExposureJm2.best, Scene->Sim().summary().surfaceEnergyJ) / kInTheLight);
		}
		else
			return {};
	}
	else
		return {};
	return Both.Y >= kMatters ? Both : TOptional<FVector2D>();
}

FString SImpactPanel::Indoors(bool bShort) const
{
	if (IsStar())
		return bShort ? Say(TEXT("yes")) : Say(TEXT("Yes. Any shade keeps the harsh light off your skin. It does not help the crops, or the life in the sea."));
	if (IsVolcano())
	{
		const VolcanoHere* H = Scene->VolcanoAtHome();
		if (!H || (H->ashKgM2.best < 0.1 && !H->flows))
			return FString();
		if (H->flows)
			return bShort ? Say(TEXT("no")) : Say(TEXT("No. Glowing ash flows burn and bury the houses as well."));
		return H->ashKgM2.best < 0.1 * AshFall::kDensity ? (bShort ? Say(TEXT("yes")) : Say(TEXT("Yes. It keeps the ash out of eyes and lungs, and there is too little of it to break roofs.")))
										 : bShort ? Say(TEXT("not under a weak roof")) : Say(TEXT("It keeps the ash out of eyes and lungs. But {0} of ash is enough to bring weak roofs down."), {Rough(H->ashKgM2.best / AshFall::kDensity)});
	}
	const bool bFallout = IsNuclear() && DeadlyFallout().X >= 0;
	const TOptional<FVector2D> Both = InAndOut();
	if (!Both)
		return !bFallout ? FString() : bShort ? Say(TEXT("yes")) : Say(TEXT("Yes. In an ordinary house you get a half to a fifth of the radiation of the fallout, and in a basement about a tenth."));
	const bool bHelps = Both->Y > 1.3 * Both->X && Both->X < 0.9;
	if (bShort)
		return bHelps || (bFallout && Both->X < 0.9) ? Say(TEXT("yes")) : Say(TEXT("hardly"));
	return bHelps ? Say(TEXT("Behind a wall, the light and the heat do not reach you.")) : Both->X >= 0.9 ? Say(TEXT("Hardly. The houses here do not stand.")) : Say(TEXT("Hardly. It is not the heat that kills here."));
}

// Whether something like it could happen, in the words of the Damage page. Short is a word or two.
bool SImpactPanel::IsGiant() const { return IsNuclear() && !IsWar() && Scene->Attack().Plan().Weapon.yieldKt > kNuclearGiantKt; }

FString SImpactPanel::CouldHappen(bool bShort) const
{
	const auto Whole = [](const FString& Text) { return Say(TEXT("{0}. {1}"), {Upper(Text), FString()}).TrimEnd(); }; // a sentence of its own
	const auto Every = [bShort, Whole](double Years_, const FString& Long) {
		return !bShort ? Whole(Long) : Years_ <= 0 ? Say(TEXT("nobody knows")) : Years_ <= 2000 ? Say(TEXT("yes")) : Years_ < 4.5e9 ? Say(TEXT("yes, but rarely")) : Say(TEXT("hardly"));
	};
	if (IsGiant())
		return bShort ? Say(TEXT("no")) : Say(TEXT("Nobody has ever built a bomb this large. The strongest in service today have a few megatons."));
	if (IsNuclear())
		return bShort ? Say(TEXT("yes")) : Say(TEXT("The world has about 12,000 nuclear weapons. None of them has been used in a war since 1945."));
	if (IsComet())
		return bShort ? Say(TEXT("yes, but rarely")) : Say(TEXT("In 1994 a comet in some twenty pieces hit Jupiter. Nobody knows how often that happens to the Earth."));
	if (IsRock())
	{
		const double Years_ = Scene->Sim().summary().recurrenceYears;
		return Every(Years_, Years_ > 4.5e9 ? Say(TEXT("not once since the Earth was young")) : Say(TEXT("an impact this big or bigger about every {0}, somewhere on Earth"), {Years(Years_)}));
	}
	if (IsQuake())
	{
		const double Yearly = quakesPerYear(Scene->Tremor().Scenario().magnitude);
		const FString Where = bShort || Scene->Tremor().Scenario().magnitude < 6.5 ? FString() : Say(TEXT("Most strong ones happen along plate boundaries."));
		return Then(Every(1 / Yearly, Yearly > 1.5 ? Say(TEXT("one this strong or stronger about {0} times a year, somewhere on Earth"), {Num(TwoFigures(Yearly))}) : Say(TEXT("one this strong or stronger about every {0}, somewhere on Earth"), {Years(1 / Yearly)})), Where);
	}
	if (IsStar())
	{
		const double Years_ = Scene->Shine().Star().yearsBetween();
		return Every(Years_, Years_ <= 0 ? Say(TEXT("nobody knows")) : Say(TEXT("one this near about every {0}"), {Years(Years_)}));
	}
	if (IsSolar())
	{
		const double Years_ = Scene->Solar().Storm().yearsBetween();
		return Every(FMath::Max(1.0, Years_), Years_ <= 0 ? Say(TEXT("every few years")) : Say(TEXT("one this strong about every {0}"), {Years(Years_)}));
	}
	if (IsVolcano())
	{
		if (!Scene->Vent().Known())
			return FString();
		const Eruption& E = Scene->Vent().Known()->Volcano->eruption;
		const double Years_ = E.yearsBetween();
		return Every(FMath::Max(0.1, Years_), Years_ <= 0 ? Say(TEXT("several every year, somewhere on Earth")) : Say(E.scenario().magmaKm3 > Eruption::kCountedKm3 ? TEXT("less than once in {0}, somewhere on Earth") : TEXT("an eruption this big or bigger about every {0}, somewhere on Earth"), {Years(Years_)}));
	}
	if (IsPass())
		return bShort ? Say(TEXT("hardly")) : Whole(PassOften());
	if (IsSunlight())
		return bShort ? Say(TEXT("no")) : Scene->Sunlight().Change().share <= 0 ? Say(TEXT("No. The Sun has fuel for about another five billion years.")) : Then(Say(TEXT("No. The Sun changes far too slowly.")), SunlightOften());
	return bShort ? Say(TEXT("no")) : IsMoon() ? Say(TEXT("No. Nothing we know of could move the Moon like this.")) : Say(TEXT("No. Nothing we know of could stop the Earth like this."));
}

FString SImpactPanel::WaveComes(bool bShort) const
{
	if (IsWaveToCome())
		return bShort ? FString(TEXT("…")) : Say(TEXT("The tsunami is still being worked out. Nobody can say yet what it does here."));
	const SeaAt* At = WaveHere();
	if (!At)
		return bShort ? Say(TEXT("no")) : Say(TEXT("No. No wave worth the name gets near you."));
	const bool bWet = At->floodM > 0.1;
	if (bShort)
		return bWet ? Seconds(SeaRises(*At)) : Say(TEXT("only the coast"));
	const FString Comes = At->coastKm <= 0 ? Say(TEXT("The first wave gets here after {0}."), {Seconds(SeaComes(*At))}) : Say(TEXT("The first wave gets to the nearest coast after {0}, {1} from you."), {Seconds(SeaComes(*At)), Metres(1000 * At->coastKm)});
	return Then(Comes, bWet ? Say(TEXT("Where you are, the water gets {0} deep."), {Rough(At->floodM)}) : Say(TEXT("In this simulation it stays dry where you are. The highest wave runs about {0} up the beach."), {Rough(At->shoreM.best)}));
}

// How many the water kills where it stands this deep. Suppasri et al. (2016), Frontiers in Built Environment 2, 32, who also give
// two numbers of Koshimura et al. (2009) for Banda Aceh.
FString SImpactPanel::Drown() const
{
	const SeaAt* At = Scene.IsValid() ? WaveHere() : nullptr;
	const double Deep = At && At->floodM >= 0.5 ? At->floodM : 2;
	const Drowned Of = drowned(Deep);
	const auto Share = [](double V) { return Percent(FMath::Max(1, FMath::RoundToInt32(TwoFigures(100 * V)))); };
	return Say(TEXT("Where water stands {0} deep, about {1} of the people died in Japan in 2011, where many had left in time, and {2} in Banda Aceh in 2004, where nobody had been warned."), {Rough(Deep), Share(Of.warned), Share(Of.unwarned)});
}

// ---- The questions ---------------------------------------------------------------------------------------------------

// One line with the answer in a word or two. A click opens the whole of it, and closes the one that was open.
TSharedRef<SWidget> SImpactPanel::Question(const FString& Ask, FWords Short, TSharedRef<SWidget> Answer, FName Tag, FTest Fits)
{
	const auto IsOpen = [this, Tag] { return OpenQuestion == Tag; };
	return When(MoveTemp(Fits), SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Rule() ]
		+ SVerticalBox::Slot().AutoHeight()
		[ SNew(SButton).ButtonStyle(&FLook::Get().Row).IsFocusable(false).ContentPadding(FMargin(0, ForFingers() ? 12 : 8)).HAlign(HAlign_Fill).Cursor(EMouseCursor::Hand).Tag(Tag).AccessibleText(FText::FromString(Ask))
			.OnClicked_Lambda([this, Tag, IsOpen] { OpenQuestion = IsOpen() ? FName() : Tag; return FReply::Handled(); })
			[ SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[ Words(Ask, 15, true) ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0, 0, 0)[ Aside([IsOpen, Short] { return IsOpen() ? FString() : Short(); }) ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0, 2, 0)[ SNew(SBox).WidthOverride(11)[ Words([IsOpen] { return FString(IsOpen() ? TEXT("−") : TEXT("+")); }, 16, false, Soft) ] ] ] ]
		+ SVerticalBox::Slot().AutoHeight()[ When(IsOpen, SNew(SBox).Padding(FMargin(0, 0, 0, 14))[ Answer ]) ]);
}

// What to say below everything that somebody could take for advice.
TSharedRef<SWidget> SImpactPanel::NoAdvice()
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Words(Say(TEXT("This is a rough model, and not advice for an emergency.")), 13, false, Soft) ]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0, 2, 0, 0)[ Link(Say(TEXT("Official advice")), [] { FPlatformProcess::LaunchURL(OfficialAdvice(), nullptr, nullptr); }, "Official advice", 13) ];
}

TSharedRef<SWidget> SImpactPanel::Towns()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	for (int32 i = 0; i < 5; ++i)
	{
		const auto Town = [this, i]() -> const FImpactFate::FTown* { return Fate.Towns().IsValidIndex(i) ? &Fate.Towns()[i] : nullptr; };
		// Where the sea does the harm, nobody can say how many get away.
		const auto Drowns = [this, Town] {
			const SeaAt* At = Town() && (IsQuake() || IsRock()) && Town()->Dies < 0.1 ? Scene->GetOcean()->At(Town()->Place->LatitudeDeg, Town()->Place->LongitudeDeg) : nullptr;
			return At && IsSeaWorst(*At);
		};
		Put(Box, When([Town] { return Town() != nullptr; }, SNew(SButton).ButtonStyle(&FLook::Get().Row).IsFocusable(false).ContentPadding(FMargin(0, ForFingers() ? 9 : 5)).HAlign(HAlign_Fill).Cursor(EMouseCursor::Hand).Tag(FName(FString::Printf(TEXT("Town %d"), i + 1)))
			.OnClicked_Lambda([this, Town] { if (Town()) GoAndSee(FImpactFate::FTown(*Town())); return FReply::Handled(); })
			[ SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1)
				[ SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[ Words([Town] { return Town() ? FImpactPlaces::Get()->Shown(*Town()->Place) : FString(); }) ]
					+ SVerticalBox::Slot().AutoHeight()[ Words([Town] { return Town() ? Say(TEXT("{0} {1} of you"), {Rough(Town()->Metres), Compass(Town()->Degrees)}) : FString(); }, 13, false, Soft) ] ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0, 0, 0)
				[ SNew(STextBlock).Font(Font(15, true)).Visibility(EVisibility::HitTestInvisible).ColorAndOpacity_Lambda([Town, Drowns] { return FSlateColor(Town() && (!Town()->IsSafe() || Drowns()) ? Bad : Ink); })
					.Text_Lambda([Town, Drowns] { return FText::FromString(!Town() ? FString() : Drowns() ? Say(TEXT("tsunami")) : Town()->Dies < 0.0005 && Town()->bFallout ? Say(TEXT("deadly fallout")) : FateOf(Town()->Dies)); }) ] ]));
	}
	Put(Box, Words([this] { return Fate.IsKnown() ? Say(TEXT("Pick a town to see what happens there.")) : Say(TEXT("Looking through the towns around you…")); }, 14, false, Soft), 6);
	return Box;
}

void SImpactPanel::GoAndSee(const FImpactFate::FTown& Town)
{
	Scene->Visit({FImpactPlaces::Get()->FullName(*Town.Place), Town.Place->LatitudeDeg, Town.Place->LongitudeDeg});
	OpenQuestion = FName();
	ToTheTop();
}

// So far away from the user, on the side where it is now. Then it is worked out again.
void SImpactPanel::MoveTo(double Metres_)
{
	const FVector Mine = FRotator(Scene->GetHome().LatitudeDeg, Scene->GetHome().LongitudeDeg, 0).Vector(), To = FRotator(Scene->LatitudeDeg, Scene->LongitudeDeg, 0).Vector();
	const FVector East = FVector(-Mine.Y, Mine.X, 0).GetSafeNormal(1e-12, FVector::RightVector), North = FVector::CrossProduct(Mine, East);
	const double Way = Scene->ObserverM < 30 ? 90 : FMath::RadiansToDegrees(FMath::Atan2(To | East, To | North));
	const FVector2D Next = AImpactScene::PlaceFrom(Scene->GetHome().LatitudeDeg, Scene->GetHome().LongitudeDeg, Metres_, Way);
	OpenQuestion = FName();
	SetImpactPlace(Next.X, Next.Y);
	Simulate();
	ToTheTop();
}

void SImpactPanel::TickQuestions()
{
	if (!Scene.IsValid() || Screen != EScreen::Results || Page != EPage::Place)
		return;
	Perils = Threats();
	if (!Scene->DeathsOf())
		return;
	Fate.Follow(*Scene);
	TArray<FVector2D> Look;
	if (IsQuake() || IsRock())
		for (const FImpactFate::FTown& Town : Fate.Towns())
			Look.Add({Town.Place->LatitudeDeg, Town.Place->LongitudeDeg});
	Scene->GetOcean()->SetTowns(Look);
}

TSharedRef<SWidget> SImpactPanel::Questions()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	const auto Over = [this] { return Scene.IsValid() && Screen == EScreen::Results; };
	const auto Kills = [this, Over] { return Over() && Scene->DeathsOf() != 0; };
	const auto If = [](FTest Test, FWords Text) -> FWords { return [Test, Text] { return Test() ? Text() : FString(); }; };

	const FTest HasTime = [this, Over, Kills] { return Kills() || (Over() && UninhabitableAfter().IsSet()); };
	Put(Box, Question(Say(TEXT("How much time would I have?")), If(HasTime, [this] { return TimeLeft(true); }), SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Words(If(HasTime, [this] { return TimeLeft(false); })) ]
		+ SVerticalBox::Slot().AutoHeight()[ Words(If(HasTime, [this] { return Perils.IsEmpty() ? FalloutTime() : FString(); })) ], "Ask time", HasTime));

	const FTest HasKillers = [this, Kills] { return Kills() && (!Perils.IsEmpty() || !FalloutTime().IsEmpty()); };
	Put(Box, Question(Say(TEXT("What would kill people here?")), If(HasKillers, [this] {
		if (Perils.IsEmpty())
			return Say(TEXT("fallout"));
		// Where several of them kill nearly everybody, the first of them. Radiation takes days, so it only counts where the rest kills fewer.
		const auto Counts = [](const FThreat& T) { return T.What == EThreat::Rays ? 0.7 * T.Share : T.Share; };
		const FThreat* Worst = &Perils[0];
		for (const FThreat& T : Perils)
			Worst = Counts(T) > 1.05 * Counts(*Worst) ? &T : Worst;
		return Worst->What == EThreat::Rays ? Say(TEXT("radiation")) : Worst->What == EThreat::Light || Worst->What == EThreat::Sky ? Say(TEXT("heat")) : ComesAs(Worst->What);
	}), Killers(), "Ask killers", HasKillers));

	const FTest HasWave = [this, Over] { return Over() && (IsQuake() || IsRock()) && (IsWaveToCome() || WaveHere()); };
	Put(Box, Question(Say(TEXT("Does a tsunami get here?")), If(HasWave, [this] { return WaveComes(true); }), SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Words(If(HasWave, [this] { return WaveComes(false); })) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[ Words(If(HasWave, [this] { return WaveHere() ? Drown() : FString(); }), 14, false, Soft) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[ NoAdvice() ], "Ask wave", HasWave));

	const FTest HasRoof = [this, Over] { return Over() && (IsStar() ? Scene->Shine().Harms() : !Indoors(true).IsEmpty()); };
	const auto Both = [this, HasRoof](bool bOut) -> FWords { return [this, HasRoof, bOut] { const TOptional<FVector2D> B = HasRoof() ? InAndOut() : TOptional<FVector2D>(); return B ? FateOf(bOut ? B->Y : B->X) : FString(); }; };
	const auto Pair = [](const FString& Name, FWords Value) {
		return SNew(SHorizontalBox) + SHorizontalBox::Slot().FillWidth(1)[ Words(Name) ] + SHorizontalBox::Slot().AutoWidth().Padding(12, 0, 0, 0)[ Words(MoveTemp(Value), 15, true) ];
	};
	Put(Box, Question(Say(TEXT("Does going indoors help?")), If(HasRoof, [this] { return Indoors(true); }), SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Words(If(HasRoof, [this] { return Indoors(false); })) ]
		+ SVerticalBox::Slot().AutoHeight()[ When([this, HasRoof] { return HasRoof() && InAndOut().IsSet(); }, SNew(SBox).Padding(FMargin(0, 8, 0, 0))
			[ SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[ Pair(Say(TEXT("Indoors, away from windows")), Both(false)) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[ Pair(Say(TEXT("Outdoors, in the light")), Both(true)) ] ]) ]
		+ SVerticalBox::Slot().AutoHeight()[ Words(If(HasRoof, [this] { return FalloutTime(); })) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[ NoAdvice() ], "Ask indoors", HasRoof));

	const auto Name = [](const FImpactFate::FTown& T) { return FImpactPlaces::Get()->Shown(*T.Place); };
	const auto Safe = [this] { return Fate.IsSafeHere(); };
	const auto Shore = [this, Kills]() -> const SeaAt* { const SeaAt* At = Kills() && (IsQuake() || IsRock()) ? WaveHere() : nullptr; return At && !DiesHere() && IsSeaWorst(*At) ? At : nullptr; };
	const auto Unsure = [this] { return Perils.IsEmpty() && IsWaveToCome(); };
	Put(Box, Question(Say(TEXT("How far away is safe?")), If(Kills, [this, Safe, Shore, Unsure] {
		return Shore() ? Say(TEXT("away from the coast")) : Unsure() ? WaveComes(true) : Fate.IsSearching() ? FString(TEXT("…")) : Safe() ? Say(TEXT("right here")) : Fate.Other() ? Say(TEXT("{0} from you"), {Rough(Fate.Other()->Metres)}) : Say(TEXT("nowhere"));
	}), SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Words(If(Kills, [this, Safe, Name, Shore, Unsure] {
			if (const SeaAt* At = Shore())
				return Say(TEXT("On flat ground the tsunami could run {0} inland. It should not reach ground more than {1} above the sea."), {Rough(1000 * At->inlandKm), Rough(At->shoreM.high)});
			if (Unsure())
				return WaveComes(false);
			if (Fate.IsSearching())
				return Say(TEXT("Looking through the towns around you…"));
			const TOptional<FImpactFate::FTown>& T = Fate.Other();
			const std::initializer_list<FStringFormatArg> There = {T ? Name(*T) : FString(), T ? Rough(T->Metres) : FString(), T ? Compass(T->Degrees) : FString()};
			if (Safe())
				return T ? Say(TEXT("Hardly anybody dies where you are. The nearest town where more people do is {0}, {1} {2} of you."), There) : Say(TEXT("Hardly anybody dies where you are, or in any other town."));
			return T ? Say(TEXT("The nearest town where hardly anybody dies is {0}, {1} {2} of you."), There) : Say(TEXT("Nowhere. People die in every town on Earth."));
		})) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[ Words(If(Kills, [this, Shore, Unsure] { return Shore() || Unsure() ? FString() : IsVolcano() ? Say(TEXT("This is about the eruption itself, and not the years after.")) : WaveHere() ? Say(TEXT("This is about the first day, and leaves out the tsunami.")) : Say(TEXT("This is about the first day.")); }), 14, false, Soft) ]
		+ SVerticalBox::Slot().AutoHeight()[ When([this, Shore, Unsure] { return Fate.Other().IsSet() && !Shore() && !Unsure(); }, SNew(SBox).Padding(FMargin(0, 10, 0, 0)).HAlign(HAlign_Left)[ Small(Say(TEXT("See what happens there")), [this] { if (Fate.Other()) GoAndSee(FImpactFate::FTown(*Fate.Other())); }, "Go there") ]) ],
		"Ask safe", Kills));

	Put(Box, Question(Say(TEXT("What happens to nearby towns?")), [] { return FString(); }, Towns(), "Ask towns", Kills));

	const FTest HasFallout = [this, Over] { return Over() && IsNuclear() && !HereAttacked().fallout.empty() && HereAttacked().falloutGy(0, 1e9) > 0.001; };
	Put(Box, Question(Say(TEXT("When does the fallout fade?")), If(HasFallout, [] { return Say(TEXT("within weeks")); }), SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Words(Say(TEXT("After two days it gives off about a hundredth of what it did an hour after the explosion, and after two weeks a thousandth."))) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 0)[ DoseTable() ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[ NoAdvice() ], "Ask fallout", HasFallout));

	const auto YearsToCome = [this] { return !IsDark() && Scene->GetProgress().Tasks().ContainsByPredicate([](const FImpactProgress::FTask& T) { return T.Kind == "dark"; }); };
	const FTest HasYears = [this, Over, YearsToCome] { const VolcanoHere* H = Over() && IsVolcano() ? Scene->VolcanoAtHome() : nullptr; return Over() && (IsDark() || YearsToCome() || (IsNuclear() && HasWorld()) || (H && H->colder.best >= 0.1)); };
	Put(Box, Question(Say(TEXT("What about the years after?")), If(HasYears, [this, YearsToCome] {
		if (YearsToCome())
			return FString(TEXT("…"));
		const FVector2D At = Scene->ObserverPlace();
		const double Colder = IsDark() ? Scene->DarkYears()->Years.best->coldest(At.X, At.Y) : IsNuclear() ? Scene->YearsAfter()->Years->coldest(At.X, At.Y) : Scene->VolcanoAtHome()->colder.best;
		return Colder < 0.1 ? Say(TEXT("no colder")) : Say(TEXT("{0} colder"), {Degrees(Colder, false)});
	}), SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Words(If(HasYears, [YearsToCome] { return YearsToCome() ? Say(TEXT("Cooling appears once the simulation finishes.")) : FString(); })) ]
		+ SVerticalBox::Slot().AutoHeight()[ YearsHere() ], "Ask years", HasYears));

	const FTest HasStorm = [this, Over] { return Over() && IsSolar(); };
	const auto Pull = [this] { return Scene->PowerAgainstQuebec(); };
	Put(Box, Question(Say(TEXT("Would the power go out here?")), If(HasStorm, [Pull] { return Pull() >= 0.95 ? Say(TEXT("it could")) : Say(TEXT("no")); }), Words(If(HasStorm, [Pull] {
		return Pull() >= 0.95 ? Say(TEXT("It could, for hours or longer. The storm pulls on power lines here {0} times as hard as it did in Quebec in 1989, when the grid went down. How long repairs would take is not simulated."), {Num(TwoFigures(Pull()))})
			: Pull() >= 0.2 ? Say(TEXT("Probably not. The storm pulls on power lines here {0} as hard as it did in Quebec in 1989, when the grid went down."), {Percent(FMath::RoundToInt32(100 * Pull()))}) : Say(TEXT("No. Power lines here hardly notice."));
	})), "Ask power", HasStorm));
	const auto Silent = [this] { const SolarHere& H = Scene->SolarAtHome(); return H.radioMHz >= 3 ? H.radioSeconds : 0; }; // short waves begin at 3 MHz
	Put(Box, Question(Say(TEXT("Would phones and radio work?")), If(HasStorm, [Silent] { return Silent() >= 600 ? Say(TEXT("not all")) : Say(TEXT("yes")); }), Words(If(HasStorm, [Silent] {
		return Then(Silent() >= 600 ? Say(TEXT("Short-wave radio falls silent here for {0}."), {Seconds(Silent())}) : Say(TEXT("Short-wave radio keeps working here.")), Say(TEXT("Mobile phones need power, and maps on them need satellites. What the storm does to those is not simulated.")));
	})), "Ask radio", HasStorm));

	const auto Recovers = [this]() -> double {
		if (IsStar())
			return Scene->Shine().Harms() ? Scene->Shine().Star().recoveredSeconds() : -1;
		const FImpactVolcano::FKnown* V = IsVolcano() ? Scene->Vent().Known() : nullptr;
		return V && V->Volcano->eruption.coldestWorld().best >= 0.1 ? V->Volcano->harmlessSeconds() : -1;
	};
	const FTest Heals = [Over, Recovers] { return Over() && Recovers() > 0; };
	Put(Box, Question(Say(TEXT("When would it be normal again?")), If(Heals, [Recovers] { return Say(TEXT("after {0}"), {Seconds(Recovers())}); }), Words(If(Heals, [this] {
		return IsStar() ? Say(TEXT("By then 99% of the ozone layer is back, averaged over the whole world.")) : Say(TEXT("By then the world is less than 0.2 °C colder than usual. One year differs from the next by as much."));
	})), "Ask normal", Heals));

	// Nobody should play with the place of what really killed people.
	const FTest CanMove = [this, Over] { return Over() && HasPlace() && !IsStar() && HasHome() && !IsSolemn(); };
	const auto IsNear = [this] { return Scene->ObserverM < 1000; };
	const TSharedRef<SWrapBox> Nearer = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(8, 8));
	Nearer->AddSlot()[ When([CanMove, IsNear] { return CanMove() && !IsNear(); }, Small(Say(TEXT("Right here")), [this] { MoveTo(0); }, "Move here")) ];
	for (const double Away : {1e4, 5e4, 2e5, 1e6})
		Nearer->AddSlot()[ When([this, CanMove, Away] { return CanMove() && FMath::Abs(FMath::Loge(FMath::Max(1.0, Scene->ObserverM) / Away)) > 0.2; }, Small(Say(TEXT("{0} away"), {Metres(Away)}), [this, Away] { MoveTo(Away); }, FName(FString::Printf(TEXT("Move %.0f"), Away / 1000)))) ];
	const TSharedRef<SWidget> Moves = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Words(If(CanMove, [this, IsNear, Kills] { return IsNear() || !Kills() || UImpactOcean::DepthAt(Scene->LatitudeDeg, Scene->LongitudeDeg) > 0 ? FString() : Say(TEXT("Right where it happens, this is what it does: {0}."), {FateOf(Scene->DiesAt(Scene->LatitudeDeg, Scene->LongitudeDeg).Get(0))}); })) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 10)[ Words(Say(TEXT("Choose how far away it should happen. Then it is worked out again."))) ]
		+ SVerticalBox::Slot().AutoHeight()[ Nearer ];
	Put(Box, Question(Say(TEXT("What if it were nearer, or further away?")), [] { return FString(); }, Moves, "Ask closer", CanMove));

	Put(Box, Question(Say(TEXT("Could this really happen?")), If(Over, [this] { return CouldHappen(true); }), Words(If(Over, [this] { return CouldHappen(false); })), "Ask really",
		[this, Over] { return Over() && (!IsReal() || IsForecast() || IsGiant()) && !IsWar(); }));
	Put(Box, When(Over, Rule()));
	return Box;
}
