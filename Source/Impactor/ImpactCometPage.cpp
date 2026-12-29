// What the panel says about a comet in pieces, besides what it says about any asteroid.
#include "ImpactPanel.h"

#include "ImpactMode.h"
#include "ImpactScene.h"

#include "Widgets/Layout/SBox.h"

using namespace impact;
using namespace ImpactText;
using namespace ImpactUi;

bool SImpactPanel::IsComet() const { return Scene.IsValid() && Scene->IsComet(); }

// ---- The settings --------------------------------------------------------------------------------------------

void SImpactPanel::ChangeComet(TFunctionRef<void(FImpactComet::FPlan&)> Change)
{
	if (!Scene.IsValid())
		return;
	Mistake.Empty();
	FImpactComet::FPlan Next = Scene->Comet().Plan;
	Change(Next);
	Scene->SetCometPlan(Next);
}

TSharedRef<SWidget> SImpactPanel::CometSettings()
{
	const auto One = [this](FControl Settings, TFunction<double(const FImpactComet::FPlan&)> Read, TFunction<void(FImpactComet::FPlan&, double)> Write) {
		Settings.Read = [this, Read] { return Scene.IsValid() ? Read(Scene->Comet().Plan) : 1.0; };
		Settings.Write = [this, Write](double V) { ChangeComet([&Write, V](FImpactComet::FPlan& P) { Write(P, V); }); };
		Settings.Problem = [this, Write](double V) {
			FImpactComet Next;
			Next.Plan = Scene->Comet().Plan;
			Write(Next.Plan, V);
			return Next.Problem(Scene->GetScenario(), Scene->LatitudeDeg, Scene->LongitudeDeg, Scene->HeadingDeg);
		};
		return Control(MoveTemp(Settings));
	};
	const auto Goes = [this](bool bCircling) { return [this, bCircling] { return Scene.IsValid() && Scene->Comet().Plan.bCircling == bCircling; }; };
	const auto Go = [this](bool bCircling) { return [this, bCircling] { ChangeComet([bCircling](FImpactComet::FPlan& P) { P.bCircling = bCircling; }); }; };

	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Put(Box, One({.Label = Say(TEXT("Pieces")), .Tag = "Pieces", .Low = 2, .High = 60, .Step = 1, .Units = {{TEXT(""), 1}}, .Format = [](double V) { return Num(FMath::RoundToDouble(V)); },
		.Marks = {{Say(TEXT("Shoemaker-Levy 9")), 20}}}, [](const FImpactComet::FPlan& P) { return static_cast<double>(P.Pieces); }, [](FImpactComet::FPlan& P, double V) { P.Pieces = FMath::RoundToInt32(V); }));
	Put(Box, Words(Say(TEXT("How they come down")), 15, true), 10);
	Put(Box, Switch({{Say(TEXT("Over days")), Go(true), Goes(true)}, {Say(TEXT("Within minutes")), Go(false), Goes(false)}}), 8);
	Put(Box, Words([this, Goes] {
		return Goes(true)() ? Say(TEXT("The Earth has caught the comet and pulled it apart. Its pieces come back one by one, as they did to Jupiter in 1994, and find another side of the Earth each time."))
							: Say(TEXT("The comet comes straight from its way around the Sun and has only just broken up. Its pieces hit in a line across half the Earth."));
	}, 14, false, Soft), 6);
	Put(Box, When(Goes(true), One({.Label = Say(TEXT("From the first to the last")), .Tag = "Comet lasts", .Low = 3600, .High = 30 * 86400, .Units = {{TEXT("days"), 86400}, {TEXT("day"), 86400}, {TEXT("d"), 86400}, {TEXT("h"), 3600}, {TEXT("min"), 60}},
		.Format = [](double V) { return Seconds(V); }, .Marks = {{Seconds(3600), 3600}, {Seconds(86400), 86400}, {Say(TEXT("Shoemaker-Levy 9")), 5.5 * 86400}}},
		[](const FImpactComet::FPlan& P) { return P.Seconds; }, [](FImpactComet::FPlan& P, double V) { P.Seconds = V; })), 16);
	return Box;
}

FString SImpactPanel::CometExpectation() const
{
	const FImpactComet& C = Scene->Comet();
	double Last = 0, First = 0;
	for (const CometPiece& P : C.Pieces())
		Last = FMath::Max(Last, P.seconds), First = FMath::Min(First, P.seconds);
	return Then(Say(TEXT("The whole comet was {0} wide."), {Metres(TwoFigures(wholeCometM(C.Scenario())))}), Say(TEXT("Its {0} pieces hit within {1}."), {Num(static_cast<double>(C.Pieces().size())), Seconds(Last - First)}));
}

// ---- The results ---------------------------------------------------------------------------------------------

FString SImpactPanel::CometHeadline() const
{
	const char* Id = Scene->WhichComet();
	for (const ImaginedComet& One : imaginedComets())
		if (Id && !FCStringAnsi::Strcmp(One.id, Id))
			return Say(One.name);
	return Say(TEXT("A comet hits in {0} pieces"), {Num(static_cast<double>(Scene->Comet().Pieces().size()))});
}

void SImpactPanel::ShowPiece(int32 Which)
{
	if (!IsComet())
		return;
	const int32 Count = static_cast<int32>(Scene->Comet().Pieces().size());
	Scene->SetPiece((Which % Count + Count) % Count);
	Scene->Begin();
	if (Rig() && Rig()->IsMap())
		Rig()->ShowMap(); // go there
	else if (Rig() && !Rig()->IsAtHome())
		Rig()->Follow();
}

static FString AfterFirst(double S) { return S < 0 ? Say(TEXT("{0} before piece 1"), {Seconds(-S)}) : S > 0 ? Say(TEXT("{0} after piece 1"), {Seconds(S)}) : FString(); }

TSharedRef<SWidget> SImpactPanel::PieceSteps()
{
	const auto Shown = [this] { return IsComet() ? Scene->Comet().Shown : 0; };
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[ SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[ Words([this, Shown] { return IsComet() ? Say(TEXT("Piece {0} of {1}"), {Shown() + 1, static_cast<int32>(Scene->Comet().Pieces().size())}) : FString(); }, 17, true) ]
			+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0, 0, 0)[ Small(Say(TEXT("Previous")), [this, Shown] { ShowPiece(Shown() - 1); }, "Piece before", 14) ]
			+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0, 0, 0)[ Small(Say(TEXT("Next")), [this, Shown] { ShowPiece(Shown() + 1); }, "Piece after", 14) ] ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 14)
		[ Words([this] {
			if (!IsComet())
				return FString();
			const FString When = AfterFirst(Scene->SinceFirst());
			return When.IsEmpty() ? ImpactPlace() : List(ImpactPlace(), When);
		}, 14, false, Soft) ];
}

FString SImpactPanel::CometVerdict() const
{
	const Comet::Here* H = Scene->PiecesAtHome();
	if (!H || !Scene->HasCounted())
		return Say(TEXT("Working out who lives and who dies here…"));
	const FString Count = Num(static_cast<double>(Scene->Comet().Pieces().size()));
	return H->killed >= 0.99 ? TEXT("<red>") + Say(TEXT("Nobody here lives through all this.")) + TEXT("</>") : H->killed >= 0.0005 ? Say(TEXT("All {0} pieces together kill about {1} people here."), {Count, TEXT("<red>") + OneIn(H->killed) + TEXT("</>")})
		: H->killed >= 1e-7 ? Say(TEXT("All {0} pieces together kill hardly anybody here."), {Count}) : H->heard > 0 || H->debris.much > 0 ? Say(TEXT("None of the {0} pieces kills anybody here."), {Count}) : Say(TEXT("None of the {0} pieces does anything here."), {Count});
}

// Which piece matters the most here, and the way to it.
TSharedRef<SWidget> SImpactPanel::WorstPiece()
{
	const auto Worst = [this] {
		const Comet::Here* H = IsComet() && Screen == EScreen::Results && Scene->HasCounted() ? Scene->PiecesAtHome() : nullptr;
		return H && (H->killed >= 1e-7 || H->heard > 0) ? H->worst : -1;
	};
	const auto IsShown = [this, Worst] { return Worst() == Scene->Comet().Shown; };
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Words([this, Worst, IsShown] {
			const int32 i = Worst();
			if (i < 0)
				return FString();
			const double After = Scene->Comet().Pieces()[i].seconds;
			return IsShown() ? Say(TEXT("For this place, this piece is the worst.")) : After < 0 ? Say(TEXT("For this place, piece {0} is the worst. It hits {1} before piece 1."), {i + 1, Seconds(-After)})
				: After > 0 ? Say(TEXT("For this place, piece {0} is the worst. It hits {1} after piece 1."), {i + 1, Seconds(After)}) : Say(TEXT("For this place, piece {0} is the worst."), {i + 1});
		}, 15) ]
		+ SVerticalBox::Slot().AutoHeight()[ When([Worst, IsShown] { return Worst() >= 0 && !IsShown(); }, SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[ Small([Worst] { return Say(TEXT("Go to piece {0}"), {Worst() + 1}); }, [this, Worst] { ShowPiece(Worst()); }, "Worst piece", 14) ]) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 16, 0, 0)[ Words([this] { return IsComet() ? Say(TEXT("What piece {0} does here"), {Scene->Comet().Shown + 1}) : FString(); }, 15, true) ];
}

// All of them together. What follows below it is about the one that is shown.
TSharedRef<SWidget> SImpactPanel::CometFacts()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	const auto Of = [this](TFunction<FString(const FImpactComet&)> Text) { return [this, Text] { return IsComet() ? Text(Scene->Comet()) : FString(); }; };
	const auto Whole = [this](TFunction<FString(const Comet::Toll&)> Text) { return [this, Text] { return !IsComet() ? FString() : Scene->HasCounted() ? Text(Scene->AllPieces()->Toll) : Say(TEXT("counting…")); }; };
	Put(Box, Words(Of([](const FImpactComet& C) { return Say(TEXT("All {0} pieces together"), {Num(static_cast<double>(C.Pieces().size()))}); }), 17, true));
	Put(Box, SNew(SBox), 8);
	Put(Box, Early([this] { return IsComet(); }, Say(TEXT("Killed")), Whole([](const Comet::Toll& T) { return About(T.killed); })));
	Put(Box, Fact(FString(), Whole([](const Comet::Toll& T) { return T.killed < 1 ? FString() : Say(TEXT("Tsunamis, fires, hunger and cold would kill more later.")); })));
	Put(Box, Early([this] { return IsComet(); }, Say(TEXT("Energy")), [this] { return IsComet() && Scene->AllPieces() ? Tnt(Scene->AllPieces()->Comet->energyJ() / 4.184e15) : FString(); }));
	Put(Box, EnergyLine([this] { return IsComet() && Page == EPage::Damage && Scene->AllPieces() ? Scene->AllPieces()->Comet->energyJ() / 4.184e15 : 0; }, "Energy of the comet"));
	Put(Box, Fact(Say(TEXT("Whole comet")), Of([](const FImpactComet& C) { return Say(TEXT("{0} wide"), {Metres(TwoFigures(wholeCometM(C.Scenario())))}); })));
	Put(Box, Fact(Say(TEXT("Pieces")), Of([](const FImpactComet& C) { return Say(TEXT("{0} wide each"), {Metres(C.Scenario().piece.diameterM)}); })));
	const auto Deadliest = [this] {
		if (!IsComet() || !Scene->HasCounted())
			return -1;
		const std::vector<double>& Alone = Scene->AllPieces()->Toll.alone;
		const auto Most = std::max_element(Alone.begin(), Alone.end());
		return Most == Alone.end() || *Most < 1 ? -1 : static_cast<int32>(Most - Alone.begin());
	};
	Put(Box, Early([this] { return IsComet(); }, Say(TEXT("Deadliest")), [this, Deadliest] {
		const int32 i = Deadliest();
		return i < 0 ? FString() : Say(TEXT("piece {0}, which alone would kill {1}"), {i + 1, About(Scene->AllPieces()->Toll.alone[i])});
	}));
	Put(Box, When([this, Deadliest] { return Deadliest() >= 0 && Deadliest() != Scene->Comet().Shown; }, Small([Deadliest] { return Say(TEXT("Go to piece {0}"), {Deadliest() + 1}); }, [this, Deadliest] { ShowPiece(Deadliest()); }, "Deadliest piece", 14)), 8);
	Put(Box, Words(Of([](const FImpactComet& C) { return Say(TEXT("Piece {0} alone"), {C.Shown + 1}); }), 17, true), 24);
	Put(Box, SNew(SBox), 8);
	Put(Box, Fact(Say(TEXT("Killed")), [this] { return IsComet() && Scene->HasCounted() ? About(Scene->AllPieces()->Toll.alone[Scene->Comet().Shown]) : FString(); }));
	return Box;
}
