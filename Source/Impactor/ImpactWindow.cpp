// The app's own window. Unreal opens it full screen, and on a Mac it then waits until the system has finished that change. The
// system does not finish it while another program is in front, so an app opened behind another one never got past its start. Here it
// opens as an ordinary window that fills the free part of the screen, and goes full screen as soon as it is in front, the way the
// green button does it: nothing waits for that. The next start keeps what the user has chosen since.
#include "Modules/ModuleManager.h"

#if PLATFORM_MAC
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Mac/CocoaWindow.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include "UnrealEngine.h"
#include "Widgets/SWindow.h"

static const TCHAR* const WindowSection = TEXT("ImpactorWindow");
#endif

class FImpactorModule : public FDefaultGameModuleImpl
{
#if PLATFORM_MAC
public:
	virtual void StartupModule() override
	{
		if (GIsEditor || IsRunningCommandlet() || FParse::Param(FCommandLine::Get(), TEXT("RenderOffscreen")) || GSystemResolution.WindowMode == EWindowMode::Windowed)
			return;
		GConfig->GetBool(WindowSection, TEXT("FullScreen"), bWantsFull, GGameUserSettingsIni);

		FDisplayMetrics Screens;
		FDisplayMetrics::RebuildDisplayMetrics(Screens);
		const FPlatformRect& Free = Screens.PrimaryDisplayWorkAreaRect;
		const NSRect Inside = NSMakeRect(0, 0, 100, 100);
		const double Title = [NSWindow frameRectForContentRect:Inside styleMask:NSWindowStyleMaskTitled].size.height - Inside.size.height;
		const double Dots = FPlatformApplicationMisc::GetDPIScaleFactorAtPoint(Free.Left, Free.Top); // pixels to a point
		FSystemResolution::RequestResolutionChange(Free.Right - Free.Left, Free.Bottom - Free.Top - FMath::CeilToInt(Title * Dots), EWindowMode::Windowed);
		IConsoleManager::Get().CallAllConsoleVariableSinks();
		Watching = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FImpactorModule::Watch), 0.1f);
	}

	virtual void ShutdownModule() override { FTSTicker::GetCoreTicker().RemoveTicker(Watching); }

private:
	bool Watch(float Seconds)
	{
		const TSharedPtr<SWindow> Window = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWindow() : nullptr;
		if (!Window || !Window->GetNativeWindow())
			return true;
		FCocoaWindow* const Cocoa = static_cast<FCocoaWindow*>(Window->GetNativeWindow()->GetOSWindowHandle());
		const bool bFull = Window->GetWindowMode() != EWindowMode::Windowed;
		InFront = FPlatformApplicationMisc::IsThisApplicationForeground() ? InFront + Seconds : 0;
		if (!bAsked)
		{
			// A full screen without taking the display away from other programs, for the green button too.
			IConsoleManager::Get().FindConsoleVariable(TEXT("r.FullScreenMode"))->Set(1);
			if (bWantsFull && !bFull)
			{
				if (InFront < 0.3)
					return true;
				InFront = 0;
				dispatch_async(dispatch_get_main_queue(), ^{ [Cocoa toggleFullScreen:nil]; });
			}
			bAsked = true;
			bSettled = !bWantsFull || bFull;
		}
		else if (!bSettled)
		{
			// Unreal waits for ever in its next change of the window if the system has refused this one.
			if (!bFull && InFront > 5)
				Cocoa.TargetWindowMode = EWindowMode::Windowed;
			bSettled = bFull || InFront > 5;
		}
		else if (bFull != bWantsFull)
		{
			bWantsFull = bFull;
			GConfig->SetBool(WindowSection, TEXT("FullScreen"), bFull, GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
		return true;
	}

	FTSTicker::FDelegateHandle Watching;
	double InFront = 0; // seconds that the app has been the one in front
	bool bWantsFull = true;
	bool bAsked = false;
	bool bSettled = false;
#endif
};

IMPLEMENT_PRIMARY_GAME_MODULE(FImpactorModule, Impactor, "Impactor");
