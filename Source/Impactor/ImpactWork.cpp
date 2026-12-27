#include "ImpactWork.h"

#include "HAL/PlatformProcess.h"

std::atomic<int32> FImpactWork::Running = 0;
std::atomic<bool> FImpactWork::bClosing = false;

void FImpactWork::Close()
{
	bClosing = true;
	while (Running > 0)
		FPlatformProcess::Sleep(0.002f);
}
