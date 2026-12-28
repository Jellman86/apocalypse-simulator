#include "ImpactWork.h"

#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Misc/Paths.h"

std::atomic<int32> FImpactWork::Running = 0;
std::atomic<bool> FImpactWork::bClosing = false;

void FImpactWork::Close()
{
	bClosing = true;
	while (Running > 0)
		FPlatformProcess::Sleep(0.002f);
}

void FImpactWork::Log(const std::source_location& From, double Began)
{
	const double Seconds = FPlatformTime::Seconds() - Began;
	if (Seconds > 0.3)
		UE_LOG(LogTemp, Display, TEXT("Work from %s:%d took %.1f s"), *FPaths::GetCleanFilename(ANSI_TO_TCHAR(From.file_name())), static_cast<int32>(From.line()), Seconds);
}
