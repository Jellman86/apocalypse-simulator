#pragma once

#include "CoreMinimal.h"
#include "ImpactCore/Bake.h"
#include "ImpactCore/StillEarth.h"
#include "ImpactCore/SuddenStop.h"

#include "Async/Future.h"

#include <memory>

// An Earth that turns more and more slowly: what the user chose, and where the sea and the air go, which another thread works out once.
class FImpactStill
{
public:
	static FString Problem(const impact::Slowing& Slowing); // empty when it can be used

	void Set(const impact::Slowing& Next);
	const impact::Slowing& Slowing() const { return Chosen; }
	const char* Imagined() const; // the id of the example that this is, or null

	struct FKnown
	{
		std::shared_ptr<const impact::StillEarth> Earth;
		// At even steps of the turning that is lost, from today's to none.
		static constexpr int32 Steps = 32;
		impact::StillEarth::Whole Worlds[Steps + 1];
		TArray<impact::StillEarth::Lives> BakedLives;
		impact::StillEarth::Whole World(double Turning) const;
	};
	const FKnown* Known() const { return Latest.Get(); } // null until it has been worked out. It holds for every choice
	TOptional<impact::StillEarth::Lives> Lives(double Turning) const; // unset until they have been counted
	uint32 Version() const { return Changes; }
	double GetProgress() const { return Latest ? 0.8 + (bCounted ? 0.2 : 0.0) : 0.8 * Doing->done.load(); }
	void Tick(bool bShown); // a sudden stop is only worked out while it is shown
	void Stop() { Doing->stop = true, CountDoing->stop = true, RushLoading = {}, Rushing.reset(); } // for good

	// If it stops at once, what the sea and the air do. Null until it runs. It is still being worked out while one watches.
	const impact::SuddenStop* Rush() const { return Rushing.get(); }
	std::shared_ptr<const impact::SuddenStop> SharedRush() const { return Rushing; }
	void Finish(); // with what is known of that by now
	void Renew(); // to have all of it, if it was finished early
	const TOptional<impact::SuddenStop::Toll>& Toll() const { return Dead; } // unset until the end is known and they have been counted

private:
	impact::Slowing Chosen = impact::imaginedStops().front().slowing;
	uint32 Changes = 1;
	TSharedPtr<const FKnown> Latest;
	TFuture<TSharedPtr<const FKnown>> Work;
	TFuture<TArray<impact::StillEarth::Lives>> Count;
	TArray<impact::StillEarth::Lives> Counted;
	bool bCounted = false;
	std::shared_ptr<impact::SuddenStop> Rushing;
	TFuture<std::optional<impact::BakedSuddenStop>> RushLoading;
	impact::StopSettings RushSettings;
	double RushingTo = -1; // the speed that is left
	bool bRushSaved = false;
	TOptional<impact::SuddenStop::Toll> Dead;
	TFuture<impact::SuddenStop::Toll> Bury;
	std::shared_ptr<impact::Work> Doing = std::make_shared<impact::Work>();
	std::shared_ptr<impact::Work> CountDoing = std::make_shared<impact::Work>();
};
