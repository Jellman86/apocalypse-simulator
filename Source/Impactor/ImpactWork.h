#pragma once

#include "Async/Async.h"
#include "CoreMinimal.h"
#include "Misc/ScopeExit.h"

#include <atomic>

// Work on other threads. The app waits for all of it before it closes, or the code would be gone from under it.
class FImpactWork
{
public:
	template <class FJob>
	static auto Start(FJob Job, EAsyncExecution Where = EAsyncExecution::ThreadPool)
	{
		++Running;
		return Async(Where, [Job = MoveTemp(Job)]() mutable {
			ON_SCOPE_EXIT { --Running; };
			return Job();
		});
	}
	static bool IsClosing() { return bClosing; } // so there is no point in going on
	static void Close();
	static void Open() { bClosing = false; }

private:
	static std::atomic<int32> Running;
	static std::atomic<bool> bClosing;
};
