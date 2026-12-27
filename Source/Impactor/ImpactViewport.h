#pragma once

#include "CoreMinimal.h"
#include "Engine/GameViewportClient.h"
#include "ImpactViewport.generated.h"

// Draws the world only where no panel is in the way, so that the middle of the picture is the middle of what can be seen.
UCLASS()
class UImpactViewport : public UGameViewportClient
{
	GENERATED_BODY()

public:
	FMargin Covered; // by panels along the edges, in the units that they are laid out in
	virtual void LayoutPlayers() override;
};
