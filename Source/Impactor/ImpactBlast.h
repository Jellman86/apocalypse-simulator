#pragma once

#include "CoreMinimal.h"
#include "Async/Future.h"
#include "ImpactCore/Blast.h"
#include "ImpactBlast.generated.h"

class UMaterialInstanceDynamic;
class UTexture2D;

// The air blast of an asteroid. Simulates those that burst in the air, in the background, and lays the blast out as a
// picture by direction and distance, from which the ground's material paints the front and the damage.
UCLASS()
class UImpactBlast : public UObject
{
	GENERATED_BODY()

public:
	// Call it every frame. The number is that of the scenario, and changes with it. Work starts once it has stayed the
	// same for a moment, and only if there is something to simulate. Returns true if this has just given the impact a
	// better blast than it had.
	bool Follow(impact::Simulation& Impact, uint32 Number, bool bMayStart, bool bImmediate = false);
	bool IsWorking() const { return Run != nullptr || Loading.IsValid(); }
	bool IsDone(uint32 Number) const { return bDone && Now == Number; }
	impact::BlastProgress Progress() const { return Run ? Run->progress() : impact::BlastProgress(); }

	// Shows it this long after the burst or impact.
	void Apply(UMaterialInstanceDynamic* Material, const impact::Simulation& Impact, double Seconds, bool bOn);
	virtual void BeginDestroy() override;

	void Stop();
	void ClearCache() { Results.Reset(); }
	void Settle(); // for what is known by now
	bool IsCut() const { return bCut; }
	void Renew(); // what was cut starts afresh

private:
	std::shared_ptr<impact::BlastRun> Run;
	TFuture<std::shared_ptr<const impact::BlastMap>> Loading;
	struct FResult
	{
		impact::Scenario Of;
		std::shared_ptr<const impact::BlastMap> Map;
	};
	TArray<FResult> Results; // the last few that were finished
	uint32 Now = 0;
	double Since = 0; // when that last changed
	bool bDone = false, bCut = false, bLoadFailed = false;

	uint32 Drawn = 0; // the scenario that is in the picture, and the blast it had
	const impact::BlastMap* DrawnMap = nullptr;
	UPROPERTY() TObjectPtr<UTexture2D> Picture;
};
