#pragma once

#include "CoreMinimal.h"
#include "ImpactAttack.h"
#include "ImpactCore/Winter.h"

#include "Async/Future.h"

#include <memory>

// The smoke of the cities that burn in a nuclear attack, and the cold years after it. Worked out on another thread.
class FImpactWinter
{
public:
	struct FKnown
	{
		impact::Soot Soot;
		std::shared_ptr<const impact::Winter> Years; // if all of the smoke gets high up
		double Everybody = 0;						 // people in the world
		uint32 Of = 0;								 // which version of the attack
		bool Matters() const { return Years->coldestWorld() >= 0.1; }
	};
	// Null until it has been worked out for this attack.
	const FKnown* Known(const FImpactAttack& Attack) const { return Latest && Latest->Of == Attack.Version() ? Latest.Get() : nullptr; }
	bool IsPending(const FImpactAttack& Attack) const { return !bMissing && !Known(Attack); }
	void Tick(const FImpactAttack& Attack); // collects what the other thread has done, and gives it more

private:
	TSharedPtr<const FKnown> Latest;
	TFuture<TSharedPtr<const FKnown>> Work;
	uint32 WorkOf = 0;
	bool bMissing = false;
};
