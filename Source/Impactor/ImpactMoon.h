#pragma once

#include "CoreMinimal.h"
#include "ImpactCore/Bake.h"
#include "ImpactCore/Tides.h"

#include "Async/Future.h"

#include <memory>

// A Moon that comes closer: what the user chose, and what the sea does then, which other threads work out while one watches.
class FImpactMoon
{
public:
	static FString Problem(const impact::NearMoon& Moon); // empty when it can be used

	void Set(const impact::NearMoon& Next); // it goes on for some days after the Moon has come, however long that takes
	const impact::NearMoon& Moon() const { return Chosen; }
	const char* Imagined() const; // the id of the example that this is, or null
	uint32 Version() const { return Changes; }

	void Tick(bool bShown); // only worked out while it is shown
	const impact::Tides* Sea() const { return Running.get(); } // null until it runs. It is still being worked out while one watches
	std::shared_ptr<const impact::Tides> SharedSea() const { return Running; }
	void Finish(); // with what is known by now
	void Stop() { Loading = {}, Running.reset(); } // for good
	void Renew(); // to have all of it, if it was finished early
	const TOptional<impact::Tides::Toll>& Toll() const { return Wet; } // unset until the end is known and they have been counted

private:
	impact::NearMoon Chosen = Lasting(impact::NearMoon());
	uint32 Changes = 1, RunningFor = 0;
	std::shared_ptr<impact::Tides> Running;
	TFuture<std::optional<impact::BakedTides>> Loading;
	bool bSaved = false;
	TOptional<impact::Tides::Toll> Wet;
	TFuture<impact::Tides::Toll> Count;

	static impact::NearMoon Lasting(impact::NearMoon Moon);
};
