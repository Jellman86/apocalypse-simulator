#include "ImpactViewport.h"

#include "Engine/LocalPlayer.h"
#include "Engine/UserInterfaceSettings.h"

void UImpactViewport::LayoutPlayers()
{
	Super::LayoutPlayers();
	FVector2D Whole;
	GetViewportSize(Whole);
	ULocalPlayer* User = GetGameInstance() ? GetGameInstance()->GetFirstGamePlayer() : nullptr;
	if (!User || Whole.X < 1 || Whole.Y < 1)
		return;
	const FMargin Edge = Covered * GetDefault<UUserInterfaceSettings>()->GetDPIScaleBasedOnSize(Whole.IntPoint());
	const FVector2D From(FMath::RoundToDouble(Edge.Left), FMath::RoundToDouble(Edge.Top));
	const FVector2D To(Whole.X - FMath::RoundToDouble(Edge.Right), Whole.Y - FMath::RoundToDouble(Edge.Bottom));
	if (To.X - From.X < 50 || To.Y - From.Y < 50)
		return; // a window too small to bother
	User->Origin = From / Whole;
	User->Size = (To - From) / Whole;
}
