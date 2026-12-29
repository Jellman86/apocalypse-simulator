#include "ImpactScale.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/UserInterfaceSettings.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Widgets/SWindow.h"

#if PLATFORM_IOS
#include <UIKit/UIKit.h>
#endif

float UImpactScale::GetDPIScaleBasedOnSize(FIntPoint Size) const
{
#if PLATFORM_IOS
	static const float Unit = FMath::Max(1.f, static_cast<float>([UIScreen mainScreen].nativeScale)); // there is only the one window
#else
	static const bool bNoScreen = FParse::Param(FCommandLine::Get(), TEXT("RenderOffscreen"));
	const TSharedPtr<SWindow> Window = !bNoScreen && GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWindow() : nullptr;
	const float Unit = Window ? FMath::Max(1.f, Window->GetDPIScaleFactor()) : 1.f;
#endif
	return Unit * GetDefault<UUserInterfaceSettings>()->UIScaleCurve.GetRichCurveConst()->Eval(FMath::Min(Size.X, Size.Y) / Unit, 1);
}
