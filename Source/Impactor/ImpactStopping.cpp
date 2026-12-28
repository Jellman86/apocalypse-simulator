// The part of the scene that shows an Earth that turns more and more slowly.
#include "ImpactScene.h"

#include "ImpactOcean.h"
#include "ImpactPicture.h"

#include "Async/ParallelFor.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
constexpr double WholeS = 45; // that it takes to watch it all
constexpr double Turns = 4;	  // that are shown in that time if it goes on turning as today
} // namespace

void AImpactScene::SetStill(const impact::Slowing& Next, bool bRestart)
{
	if (!FImpactStill::Problem(Next).IsEmpty())
		return;
	Brake.Set(Next);
	if (bRestart)
		Restart();
	else
		SetTime(Time);
}

void AImpactScene::LoadStill(const impact::ImaginedStop& Stop)
{
	SetEvent(EEvent::Still);
	SetStill(Stop.slowing, true);
}

void AImpactScene::TickStill()
{
	if (WandererFor != FVector2D(Home.LatitudeDeg, Home.LongitudeDeg))
		LayPass();
	Brake.Tick();
}

double AImpactScene::Turning() const { return IsStill() ? Brake.Slowing().at(Time) : 1; }

double AImpactScene::StillEnd() const { return 1.05 * Brake.Slowing().years * impact::kYearS; }

// Evenly, but from the observer's place the days around the one on which the sea comes are the ones to see.
double AImpactScene::StillRate() const
{
	const double Usual = StillEnd() / WholeS;
	if (!bLookFromHome || !Brake.Known())
		return Usual;
	const FVector2D Here = ObserverPlace();
	const std::optional<double> When = Brake.Known()->Earth->changesAt(Here.X, Here.Y, true);
	const double Comes = When ? Brake.Slowing().secondsAt(*When) : -1;
	return Comes < 0 ? Usual : FMath::Clamp(FMath::Abs(Time - Comes) / 3, 86400.0, Usual);
}

double AImpactScene::StillDistance(FVector& Target) const
{
	Target = FVector(0, 0, -impact::kEarthRadiusM);
	return 2.6 * impact::kEarthRadiusM;
}

double AImpactScene::FloodM() const
{
	if (!IsStill() || Setup != ESetup::None || !Brake.Known())
		return 0;
	const FVector2D Here = ObserverPlace();
	const impact::StillEarth::Spot There = Brake.Known()->Earth->at(Here.X, Here.Y, Turning(), true);
	return There.water ? FMath::Max(0.0, -There.aboveSeaM) : 0;
}

void AImpactScene::UpdateStill()
{
	if (!IsStill())
	{
		if (bStilled)
			GroundMaterial->SetVectorParameterValue(TEXT("Dusty"), FLinearColor(0, 0, 0, 0));
		bStilled = false;
		return;
	}
	bStilled = true;
	const FImpactStill::FKnown* Known = Brake.Known();
	if (Known && !NewSea)
	{
		// When the sea comes to each piece of land, when it leaves each piece of its floor, how high both lie, and how far it rises in the
		// end. The last two are only for how deep it looks. Next to a shore each side takes over what its neighbours have, so that the line
		// between them can be drawn finer than the cells.
		const impact::StillEarth& E = *Known->Earth;
		const impact::Relief& Floor = *UImpactOcean::Relief();
		const int32 Columns = E.columns(), Rows = E.rows();
		constexpr float Never = 2;
		TArray<float> When;
		When.SetNumUninitialized(2 * Columns * Rows);
		ParallelFor(Rows, [&](int32 Row) {
			for (int32 Column = 0; Column < Columns; ++Column)
			{
				const bool bSea = Floor.cell(Column, Row).ocean;
				const float Changes = E.changes(Column, Row);
				float* Out = &When[2 * (Row * Columns + Column)];
				Out[0] = bSea ? -1 : Changes, Out[1] = bSea ? Changes : -1;
			}
		});
		TArray<FFloat16> Cells;
		Cells.SetNumUninitialized(4 * Columns * Rows);
		ParallelFor(Rows, [&](int32 Row) {
			for (int32 Column = 0; Column < Columns; ++Column)
			{
				const float* Own = &When[2 * (Row * Columns + Column)];
				FFloat16* Out = &Cells[4 * (Row * Columns + Column)];
				for (int32 Side = 0; Side < 2; ++Side)
				{
					float Sum = 0, Count = 0;
					if (Own[Side] < 0)
						for (int32 Y = FMath::Max(Row - 1, 0); Y <= FMath::Min(Row + 1, Rows - 1); ++Y)
							for (int32 X = Column - 1; X <= Column + 1; ++X)
								if (const float There = When[2 * (Y * Columns + (X + Columns) % Columns) + Side]; There >= 0)
									Sum += There, ++Count;
					Out[Side] = Own[Side] >= 0 ? Own[Side] : Count > 0 ? Sum / Count : Never;
				}
				const double Latitude = (Row + 0.5) / Rows * 180 - 90, Longitude = (Column + 0.5) / Columns * 360 - 180;
				Out[2] = static_cast<float>(Floor.cell(Column, Row).heightM / 1000);
				Out[3] = static_cast<float>(E.seaRiseM(Latitude, Longitude, 0) / 1000);
			}
		});
		NewSea = ImpactPicture::Make(Columns, Rows, PF_FloatRGBA, true);
		ImpactPicture::Send(NewSea, Cells);
	}
	const bool bShown = NewSea && Setup == ESetup::None;
	if (bShown)
		GroundMaterial->SetTextureParameterValue(TEXT("Buried"), NewSea);
	const double Turns1 = Turning();
	GroundMaterial->SetVectorParameterValue(TEXT("Dusty"), FLinearColor(0, 0, bShown ? static_cast<float>(FMath::Max(1 - Turns1 * Turns1, 1e-5)) : 0.f, bShown && bLookFromHome && FloodM() > 0 ? 1.f : 0.f));
	GroundMaterial->SetVectorParameterValue(TEXT("Zones"), FLinearColor(0, 0, 0, bShowClouds && !bFromAbove ? 1.f : 0.f));
}

// The Earth goes round thousands of times while one watches, far too fast to show. Each turn that is drawn stands for many, always the
// same number, so it can be seen to slow down. The view and the sunlight stay where they are and the Earth turns to the east.
double AImpactScene::StillSpin() const
{
	if (Setup != ESetup::None || bLookFromHome || bFromAbove)
		return 0;
	const double Today = Brake.Slowing().years * impact::kYearS / 86164.1; // in all the time, if nothing changed
	return -360 * FMath::Frac(Turns * Brake.Slowing().turned(Time) / Today);
}
