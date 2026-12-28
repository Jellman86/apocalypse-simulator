#pragma once

#include "CoreMinimal.h"
#include "Async/Future.h"
#include "ImpactAttack.h"
#include "ImpactCore/Comet.h"

// A comet that has come apart and hits in pieces. The scene shows one of them at a time, just as it shows any asteroid. Here is the rest:
// where and when all of them hit, and what they do together.
class FImpactComet
{
public:
	// What there is to choose besides the piece that hits the chosen place.
	struct FPlan
	{
		int32 Pieces = 20;
		bool bCircling = true;
		double Seconds = 5.5 * 86400;
		bool operator==(const FPlan&) const = default;
	};
	FImpactComet();

	bool bOn = false;
	FPlan Plan;
	impact::Scenario Other; // of the comet as long as it is off, and of the asteroid while it is on

	// The piece that hits the chosen place. Costs nothing if all is as it was. Ignored when the others could not follow.
	void Lay(const impact::Scenario& Piece, double LatitudeDeg, double LongitudeDeg, double HeadingDeg);
	// Why this piece and what is planned do not go together. Empty when they do.
	FString Problem(const impact::Scenario& Piece, double LatitudeDeg, double LongitudeDeg, double HeadingDeg) const;
	const impact::CometScenario& Scenario() const { return Laid; }
	const std::vector<impact::CometPiece>& Pieces() const { return Places; } // the first is the one at the chosen place
	uint32 Version() const { return Changes; } // grows with every change

	int32 Shown = 0; // the piece that the scene shows
	const impact::CometPiece& Piece() const { return Places[Shown]; }

	struct FKnown
	{
		std::shared_ptr<const impact::Comet> Comet;
		TArray<FImpactAttack::FEdge> Edges; // around all pieces
		std::vector<std::vector<double>> Radii; // of each of those around each piece
		impact::Comet::Toll Toll;
		bool bWhole = false; // with the debris that heats the sky, and with the people counted
		uint32 Of = 0;		 // of which version
	};
	const FKnown* Known() const { return Latest.Get(); } // null until worked out. While a slider moves it can be a moment behind
	bool IsCurrent() const { return Latest && Latest->Of == Changes && Latest->bWhole; }
	double GetProgress() const; // the share that is done of the whole
	void Tick(bool bWhole); // collects what the other thread has done, and gives it more: at first only what is quick
	void Stop() const;

private:
	impact::CometScenario With(const impact::Scenario& Piece, double LatitudeDeg, double LongitudeDeg, double HeadingDeg) const;
	impact::CometScenario Laid;
	std::vector<impact::CometPiece> Places;
	uint32 Changes = 0;

	TSharedPtr<const FKnown> Latest;
	TFuture<TSharedPtr<const FKnown>> Work;
	std::shared_ptr<impact::Work> Heating, Counting; // the two parts of the work under way
	uint32 WorkOf = 0;
	bool bWorkWhole = false;
};
