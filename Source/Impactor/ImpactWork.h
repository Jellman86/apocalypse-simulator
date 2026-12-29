#pragma once

#include "Async/Async.h"
#include "CoreMinimal.h"
#include "Misc/ScopeExit.h"

#include <atomic>
#include <source_location>

// Work on other threads. The app waits for all of it before it closes, or the code would be gone from under it.
class FImpactWork
{
public:
	template <class FJob>
	static auto Start(FJob Job, EAsyncExecution Where = EAsyncExecution::ThreadPool, std::source_location From = std::source_location::current())
	{
		++Running;
		return Async(Where, [Job = MoveTemp(Job), From]() mutable {
			const double Began = FPlatformTime::Seconds();
			ON_SCOPE_EXIT
			{
				Log(From, Began);
				--Running;
			};
			return Job();
		});
	}
	static bool IsClosing() { return bClosing; } // so there is no point in going on
	static const std::atomic<bool>* Closing() { return &bClosing; }
	static void Close();
	static void Open() { bClosing = false; }

private:
	static void Log(const std::source_location& From, double Began); // what took long, for whoever looks for it
	static std::atomic<int32> Running;
	static std::atomic<bool> bClosing;
};
