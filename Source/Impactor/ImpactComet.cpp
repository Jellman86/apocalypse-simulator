#include "ImpactComet.h"

#include "ImpactBake.h"
#include "ImpactMap.h"
#include "ImpactOcean.h"
#include "ImpactText.h"
#include "ImpactWork.h"
#include "ImpactCore/Bake.h"

FImpactComet::FImpactComet()
{
	const impact::CometScenario& First = impact::imaginedComets().front().scenario;
	Plan = {First.pieces, First.circling, First.seconds};
	Other = First.piece;
	Lay(First.piece, First.latitudeDeg, First.longitudeDeg, First.headingDeg);
}

impact::CometScenario FImpactComet::With(const impact::Scenario& Piece, double LatitudeDeg, double LongitudeDeg, double HeadingDeg) const
{
	impact::CometScenario Out;
	Out.piece = Piece;
	Out.latitudeDeg = LatitudeDeg, Out.longitudeDeg = LongitudeDeg, Out.headingDeg = HeadingDeg;
	Out.pieces = Plan.Pieces, Out.circling = Plan.bCircling, Out.seconds = Plan.Seconds;
	return Out;
}

FString FImpactComet::Problem(const impact::Scenario& Piece, double LatitudeDeg, double LongitudeDeg, double HeadingDeg) const
{
	return ImpactText::Say(impact::validate(With(Piece, LatitudeDeg, LongitudeDeg, HeadingDeg)).c_str());
}

void FImpactComet::Lay(const impact::Scenario& Piece, double LatitudeDeg, double LongitudeDeg, double HeadingDeg)
{
	const impact::CometScenario Next = With(Piece, LatitudeDeg, LongitudeDeg, HeadingDeg);
	if (!Places.empty() && (Next == Laid || !impact::validate(Next).empty()))
		return;
	std::vector<impact::CometPiece> Now = impact::cometPieces(Next);
	const bool bElsewhere = Now.size() != Places.size() || !std::equal(Now.begin(), Now.end(), Places.begin(), [](const impact::CometPiece& A, const impact::CometPiece& B) { return A.latitudeDeg == B.latitudeDeg && A.longitudeDeg == B.longitudeDeg; });
	Laid = Next;
	Places = MoveTemp(Now);
	++Changes;
	if (bElsewhere)
		Latest.Reset(); // never the rings of one place around another
	Stop();
}

void FImpactComet::Stop() const
{
	for (const std::shared_ptr<impact::Work>& Part : {Heating, Counting})
		if (Part)
			Part->stop = true;
}

void FImpactComet::Tick(bool bWhole)
{
	if (Work.IsValid() && Work.IsReady())
		if (TSharedPtr<const FKnown> Found = Work.Consume(); Found && Found->Of == Changes)
			Latest = MoveTemp(Found);
	const std::shared_ptr<const impact::Relief> Floor = UImpactOcean::Relief();
	const std::shared_ptr<const impact::People> People = FImpactPlaces::People();
	if (!bOn || !Floor || Work.IsValid())
		return;
	const bool bNew = !Latest || Latest->Of != Changes;
	if (!bNew && (Latest->bWhole || !bWhole || !People))
		return;
	const bool bHasBake = impact::BakeStore::global().has(impact::BakeStore::cometKey(Laid));
	WorkOf = Changes;
	bWorkWhole = !bNew || bHasBake;
	Heating = std::make_shared<impact::Work>(), Counting = std::make_shared<impact::Work>();
	Work = FImpactWork::Start([Of = Changes, Laid = Laid, Floor, People = bWorkWhole ? People : nullptr, bTryBake = bHasBake, Heat = Heating, Count = Counting]() -> TSharedPtr<const FKnown> {
		const auto Depth = [&Floor](double Latitude, double Longitude) { return UImpactOcean::DepthOn(*Floor, Latitude, Longitude); };
		if (bTryBake)
		{
			if (std::optional<impact::BakedComet> Loaded = impact::BakeStore::global().loadComet(Laid, Depth); Loaded && Loaded->comet)
			{
				const TSharedRef<FKnown> Out = MakeShared<FKnown>();
				for (const impact::Comet::Ring& Ring : Loaded->reach.rings)
				{
					Out->Radii.push_back(Ring.radiiM);
					const double Share = Ring.people > 0 ? Ring.killed / Ring.people : 0;
					Out->Edges.Add({Ring.zone, FImpactAttack::OnGlobe(Ring.edge), Ring.people, TOptional(FImpactShare{Share, Share, Ring.killed, Ring.killed, Ring.people})});
				}
				Out->Comet = MoveTemp(Loaded->comet);
				Out->Toll = MoveTemp(Loaded->reach.toll);
				Out->bWhole = true;
				Out->Of = Of;
				return Out;
			}
		}
		// The one at the chosen place brings its own depth.
		const std::shared_ptr<impact::Comet> Comet = std::make_shared<impact::Comet>(Laid, Depth);
		if (People)
			Comet->workOutSky(Heat.get());
		Heat->done = 1;
		const TSharedRef<FKnown> Out = MakeShared<FKnown>();
		impact::Comet::Reach Found = Comet->reach(People.get(), Count.get());
		if (Heat->stop || Count->stop)
			return nullptr;
		if (People && !FImpactWork::IsClosing() && ImpactBake::CanCache() && !impact::BakeStore::global().hasInReadOnly(impact::BakeStore::cometKey(Laid)))
		{
			impact::BakedComet Saved{Comet, Found};
			ImpactBake::SaveAsync([Saved = MoveTemp(Saved)] { impact::BakeStore::global().saveComet(Saved, 3); });
		}
		for (const impact::Comet::Ring& Ring : Found.rings)
		{
			Out->Radii.push_back(Ring.radiiM);
			const double Share = Ring.people > 0 ? Ring.killed / Ring.people : 0;
			Out->Edges.Add({Ring.zone, FImpactAttack::OnGlobe(Ring.edge), Ring.people, People ? TOptional(FImpactShare{Share, Share, Ring.killed, Ring.killed, Ring.people}) : TOptional<FImpactShare>()});
		}
		Out->Comet = Comet;
		Out->Toll = MoveTemp(Found.toll);
		Out->bWhole = People != nullptr;
		Out->Of = Of;
		return Out;
	});
}

double FImpactComet::GetProgress() const
{
	if (!Work.IsValid() || !bWorkWhole)
		return 0;
	constexpr double Sky = 0.4; // of both, for large pieces. For small ones there is nothing to heat it
	return Sky * Heating->done.load() + (1 - Sky) * Counting->done.load();
}
