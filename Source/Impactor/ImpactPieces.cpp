// The part of the scene that shows a comet in pieces, one of them at a time.
#include "ImpactScene.h"

#include "ImpactOcean.h"

void AImpactScene::SetComet(bool bOn)
{
	if (Swarm.bOn == bOn)
		return;
	SetPiece(0);
	Swarm.bOn = bOn;
	impact::Scenario Next = Swarm.Other;
	Swarm.Other = Scenario;
	Next.waterDepthM = Scenario.waterDepthM; // of the place, which is the same
	bZonesOld = true;
	KnownShares.Reset();
	SetScenario(Next, false);
	TickComet();
}

void AImpactScene::SetCometPlan(const FImpactComet::FPlan& Plan)
{
	const FImpactComet::FPlan Before = Swarm.Plan;
	impact::Scenario Next = Scenario;
	if (Plan.bCircling != Before.bCircling) // each kind of way ends at a speed of its own
		Next.speedMps = impact::imaginedComets()[Plan.bCircling ? 0 : 1].scenario.piece.speedMps;
	Swarm.Plan = Plan;
	if (!Swarm.Problem(Next, LatitudeDeg, LongitudeDeg, HeadingDeg).IsEmpty())
	{
		Swarm.Plan = Before;
		return;
	}
	SetScenario(Next, false); // it tells everybody
	TickComet();
}

void AImpactScene::LoadComet(const impact::ImaginedComet& One)
{
	SetEvent(EEvent::Asteroid);
	SetComet(true);
	SetPiece(0);
	const impact::CometScenario& S = One.scenario;
	Swarm.Plan = {S.pieces, S.circling, S.seconds};
	LatitudeDeg = S.latitudeDeg, LongitudeDeg = S.longitudeDeg, HeadingDeg = S.headingDeg;
	impact::Scenario Next = S.piece;
	Next.waterDepthM = UImpactOcean::DepthAt(LatitudeDeg, LongitudeDeg);
	SetScenario(Next, true);
	TickComet();
}

const char* AImpactScene::WhichComet() const
{
	if (IsComet())
		for (const impact::ImaginedComet& One : impact::imaginedComets())
		{
			impact::CometScenario S = One.scenario;
			S.piece.waterDepthM = Swarm.Scenario().piece.waterDepthM;
			if (S == Swarm.Scenario())
				return One.id;
		}
	return nullptr;
}

void AImpactScene::SetPiece(int32 Which)
{
	if (!IsComet() || Which == Swarm.Shown || Which < 0 || Which >= static_cast<int32>(Swarm.Pieces().size()))
		return;
	Swarm.Shown = Which;
	const impact::CometPiece& Piece = Swarm.Piece();
	LatitudeDeg = Piece.latitudeDeg, LongitudeDeg = Piece.longitudeDeg, HeadingDeg = Piece.headingDeg;
	DepthOf = FVector2D(LatitudeDeg, LongitudeDeg);
	impact::Scenario Next = Swarm.Scenario().piece;
	if (Which > 0)
		Next.angleDeg = FMath::Clamp(Piece.angleDeg, 5.0, 90.0), Next.waterDepthM = UImpactOcean::DepthAt(LatitudeDeg, LongitudeDeg);
	SetScenario(Next, true);
}

void AImpactScene::TickComet()
{
	if (Swarm.bOn && Swarm.Shown == 0 && IsRock())
		Swarm.Lay(Scenario, LatitudeDeg, LongitudeDeg, HeadingDeg);
	const FImpactComet::FKnown* Before = Swarm.Known();
	Swarm.Tick(IsRock() && Setup == ESetup::None);
	bZonesOld |= Swarm.Known() != Before;
}

const impact::Comet::Here* AImpactScene::PiecesAtHome() const
{
	const FImpactComet::FKnown* All = AllPieces();
	if (!All)
		return nullptr;
	if (const FVector2D Place = ObserverPlace(); PelteredBy != All->Comet.get() || PelteredAt != Place)
	{
		PelteredBy = All->Comet.get();
		PelteredAt = Place;
		Peltered = All->Comet->at(Place.X, Place.Y);
	}
	return &Peltered;
}
