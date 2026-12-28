#pragma once

#include "CoreMinimal.h"
#include "Engine/DPICustomScalingRule.h"
#include "ImpactScale.generated.h"

// How large to draw the interface: Unreal's curve for the shorter side of the window, but in the units that the system counts in, of
// which each can be more than one pixel wide.
UCLASS()
class UImpactScale : public UDPICustomScalingRule
{
	GENERATED_BODY()

public:
	virtual float GetDPIScaleBasedOnSize(FIntPoint Size) const override;
};
