#include "ImpactScale.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/UserInterfaceSettings.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Widgets/SWindow.h"

float UImpactScale::GetDPIScaleBasedOnSize(FIntPoint Size) const
{
	static const bool bNoScreen = PLATFORM_IOS || FParse::Param(FCommandLine::Get(), TEXT("RenderOffscreen"));
	const TSharedPtr<SWindow> Window = !bNoScreen && GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWindow() : nullptr;
	const float Unit = Window ? FMath::Max(1.f, Window->GetDPIScaleFactor()) : 1.f;
	return Unit * GetDefault<UUserInterfaceSettings>()->UIScaleCurve.GetRichCurveConst()->Eval(FMath::Min(Size.X, Size.Y) / Unit, 1);
}
