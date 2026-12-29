// The part of the scene that shows earthquakes.
#include "ImpactScene.h"

#include "ImpactOcean.h"

#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

void AImpactScene::LayFault(const impact::QuakeScenario& Next)
{
	Fault.Set(Next, LatitudeDeg, LongitudeDeg);
	FaultAt = FVector2D(LatitudeDeg, LongitudeDeg);
	bZonesOld = true;
	SetTime(Time);
}

bool AImpactScene::HasPlate() const
{
	const std::shared_ptr<const impact::Faults> Plates = FImpactQuake::Faults();
	const std::optional<impact::Faults::Point> Plate = Plates ? Plates->at(LatitudeDeg, LongitudeDeg) : std::nullopt;
	return Plate && Plate->depthM <= impact::Faults::kStuckM;
}

// Where two plates meet, for the direction of a fault near them. Nothing if that is far away or not known yet.
std::optional<impact::PlateEdges::Near> AImpactScene::NearestEdge() const
{
	const std::shared_ptr<const impact::PlateEdges> Edges = FImpactQuake::Edges();
	return Edges ? Edges->nearest(LatitudeDeg, LongitudeDeg, impact::PlateEdges::kReachM) : std::nullopt;
}

// Between plates where one is known to slide under the other. Elsewhere it has to be a fault in the crust. Near the edge of two plates
// it goes with them. Far from any nobody can tell which way it would slip, so it is the kind that needs no slope to be guessed.
impact::QuakeScenario AImpactScene::UsualFault(std::optional<impact::FaultKind> Kind, double Magnitude) const
{
	using impact::FaultKind;
	if (!Kind && HasPlate())
		Kind = FaultKind::Subduction;
	if (Kind == FaultKind::Subduction)
		return impact::typicalQuake(FaultKind::Subduction, Magnitude);
	if (const std::optional<impact::PlateEdges::Near> Edge = NearestEdge())
		return impact::usualQuake(*Edge, UImpactOcean::Relief().get(), LatitudeDeg, LongitudeDeg, Kind, Magnitude);
	const FaultKind Which = Kind.value_or(FaultKind::StrikeSlip);
	return impact::typicalQuake(Which, FMath::Min(Magnitude, impact::greatestMagnitude(Which)));
}

void AImpactScene::MoveFault()
{
	// Without the length and the start of a real earthquake somewhere else.
	LayFault(UsualFault({}, Fault.Scenario().magnitude));
}

void AImpactScene::SetQuake(const impact::QuakeScenario& Next, bool bRestart)
{
	if (!FImpactQuake::Problem(Next).IsEmpty())
		return;
	const bool bAtEnd = Time >= EndTime() - 0.01;
	LayFault(Next);
	if (bRestart)
		Restart();
	else if (bAtEnd)
		SetTime(EndTime());
}

void AImpactScene::LoadQuake(const impact::FamousQuake& Famous)
{
	SetEvent(EEvent::Quake);
	LatitudeDeg = Famous.latitudeDeg;
	LongitudeDeg = Famous.longitudeDeg;
	SetQuake(Famous.scenario, true);
	Stand = {UTF8_TO_TCHAR(Famous.city), Famous.cityLatitudeDeg, Famous.cityLongitudeDeg};
	StandsFor = FVector2D(LatitudeDeg, LongitudeDeg);
	FollowHome();
}

const impact::QuakeHere& AImpactScene::QuakeAtHome() const
{
	const FVector2D Here = ObserverPlace();
	if (FeltBy != Fault.Version() || !Here.Equals(FeltAt, 1e-7))
	{
		FeltBy = Fault.Version();
		FeltAt = Here;
		FeltHere = Fault.Quake().at(Here.X, Here.Y);
	}
	return FeltHere;
}

double AImpactScene::ShakenAtHome() const
{
	if (const impact::Comet::Here* Pieces = PiecesAtHome())
		return Pieces->shaking.much;
	return IsQuake() ? QuakeAtHome().intensity.best : IsRock() && !IsComet() ? EffectsHere().shakingIntensity : 0;
}

impact::Swing AImpactScene::SwingAtHome() const
{
	if (IsRock())
	{
		const impact::Comet::Here* Pieces = PiecesAtHome();
		const double Comes = Pieces ? Pieces->shaking.seconds : EffectsHere().seismicArrivalSeconds, FarM = Pieces ? Pieces->closestM : ObserverM;
		impact::Swing Now = impact::swing(ShakenAtHome());
		// The first waves run at 5 km/s, as in Collins et al. (2005), and the slowest strong ones along the ground at about 3. After them it dies
		// away. That it goes like this is our own.
		const double Since = Time - Comes, Lasts = FarM / 3000 - FarM / 5000 + Simulation->summary().excavationSeconds;
		Now.metres *= ShakenAtHome() < 1.5 || Since <= 0 ? 0 : Since < Lasts ? 1 - FMath::Exp(-Since) : FMath::Exp((Lasts - Since) / 8);
		return Now;
	}
	if (!IsQuake())
		return {};
	const impact::QuakeHere& Here = QuakeAtHome();
	impact::Swing Now = impact::swing(Here.intensity.best);
	// The first waves are weaker by the third power of how much faster they are (Aki & Richards 2002, Eq. 4.32). How the
	// strong ones start and die away is drawn.
	constexpr double First = 0.19;
	Now.metres *= Here.intensity.best < 1.5 || Time < Here.firstSeconds ? 0
		: Time < Here.strongSeconds ? First * (1 - FMath::Exp(Here.firstSeconds - Time))
		: Time < Here.endSeconds ? FMath::Lerp(1.0, First, FMath::Exp(Here.strongSeconds - Time))
								 : FMath::Exp((Here.endSeconds - Time) / 8);
	return Now;
}

void AImpactScene::TickQuake()
{
	// The sliders change the place without asking.
	if (FaultAt != FVector2D(LatitudeDeg, LongitudeDeg))
	{
		MoveFault();
	}
	Fault.Tick();
}

double AImpactScene::QuakeShown() const
{
	double Seconds = 10;
	for (const impact::Zone& Zone : Zones())
		if (Zone.main)
			Seconds = FMath::Max(Seconds, Zone.seconds);
	return Seconds + Fault.Quake().seconds();
}

double AImpactScene::QuakeEnd() const
{
	if (Fault.MovesSea())
		return 24 * 3600; // waves cross the oceans in a day
	const impact::QuakeHere& Here = QuakeAtHome();
	double Seen = FMath::Max(60.0, 1.3 * QuakeShown());
	for (const impact::Zone& Zone : Zones())
		Seen = FMath::Max(Seen, Zone.seconds + Fault.Quake().seconds());
	return Here.intensity.best >= 1.5 ? FMath::Max(Seen, 1.1 * Here.endSeconds) : Seen;
}

// The shaking takes about half a minute to spread, whatever its reach. After that only waves at sea are left to follow.
double AImpactScene::QuakeRate() const
{
	const double Shown = QuakeShown(), Whole = FMath::Max(1.0, FMath::RoundToDouble(Shown / 30));
	return Time < 0 ? 1 : Time < Shown ? Whole : FMath::RoundToDouble(FMath::Clamp((Time - Shown) / 6, Whole, 3000.0));
}

// All of what breaks, seen at a slant.
double AImpactScene::QuakeDistance(FVector& Target) const
{
	Target = FromEarth(Fault.Middle()) * impact::kEarthRadiusM - FVector(0, 0, impact::kEarthRadiusM);
	return FMath::Max(60e3, 3.2 * Fault.SpreadM());
}

// Nothing of an asteroid or a bomb. For stars too.
void AImpactScene::PaintQuake()
{
	GroundMaterial->SetVectorParameterValue(TEXT("Fronts"), FLinearColor(0, -1e6f, bFromAbove || IsStar() || IsSolar() || IsEverywhere() ? -1e6f : static_cast<float>(ObserverM), 0));
	GroundMaterial->SetVectorParameterValue(TEXT("Since"), FLinearColor(0, 0, 0, 0));
	GroundMaterial->SetVectorParameterValue(TEXT("Zones"), FLinearColor(0, 0, 0, bShowClouds && !bFromAbove ? 1.f : 0.f));
	GroundMaterial->SetVectorParameterValue(TEXT("Look"), FLinearColor(bShowPlaces ? 1.f : 0.f, 0, 0, 0));
	GroundMaterial->SetVectorParameterValue(TEXT("Melt"), FLinearColor(0, 0, 0, 0));
	for (UProceduralMeshComponent* Mesh : {Rock.Get(), Glow.Get(), Fireball.Get(), Blast.Get()})
		Mesh->SetVisibility(false);
}
