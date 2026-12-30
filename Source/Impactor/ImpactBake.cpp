#include "ImpactBake.h"

#include "ImpactCore/Bake.h"
#include "ImpactWork.h"

#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

#if PLATFORM_APPLE
#import <Foundation/NSArray.h>
#import <Foundation/NSFileManager.h>
#import <Foundation/NSPathUtilities.h>
#import <Foundation/NSString.h>
#import <Foundation/NSURL.h>
#endif

namespace
{
struct FInitialConfig
{
	bool bReady = false;
	std::string ReadOnlyDir;
	std::string CacheRoot;
	std::string Stamp;
	std::size_t CapBytes = 0;
};
FInitialConfig Initial;

bool IsAutomatedRun()
{
	return FParse::Param(FCommandLine::Get(), TEXT("ImpactShots")) || FParse::Param(FCommandLine::Get(), TEXT("ImpactControls"));
}

FString ResolveDir(const FString& LogicalDir)
{
	const FString Probe = LogicalDir / TEXT("stamp.txt");
	if (IFileManager::Get().FileExists(*Probe))
		return FPaths::GetPath(IFileManager::Get().ConvertToAbsolutePathForExternalAppForRead(*Probe));
	return IFileManager::Get().ConvertToAbsolutePathForExternalAppForRead(*LogicalDir);
}

FString PlatformCacheRoot()
{
#if PLATFORM_APPLE
	@autoreleasepool
	{
		NSArray<NSString*>* Paths = NSSearchPathForDirectoriesInDomains(NSCachesDirectory, NSUserDomainMask, YES);
		if (Paths.count > 0)
		{
			NSString* Base = [[Paths objectAtIndex:0] stringByAppendingPathComponent:@"CommonApocalypseSimulator"];
			NSString* Dir = [Base stringByAppendingPathComponent:@"Bake"];
			[[NSFileManager defaultManager] createDirectoryAtPath:Dir withIntermediateDirectories:YES attributes:nil error:nil];
			NSURL* Url = [NSURL fileURLWithPath:Dir isDirectory:YES];
			[Url setResourceValue:@YES forKey:NSURLIsExcludedFromBackupKey error:nil];
			return FString(UTF8_TO_TCHAR([Dir UTF8String]));
		}
	}
	return FString();
#elif PLATFORM_WINDOWS
	const FString Base = FPlatformProcess::UserSettingsDir();
	return Base.IsEmpty() ? FString() : Base / TEXT("CommonApocalypseSimulator/Cache/Bake");
#else
	return FPaths::ProjectSavedDir() / TEXT("Cache/Bake");
#endif
}

std::string ReadStampFile(const FString& Dir)
{
	if (Dir.IsEmpty())
		return {};
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *(Dir / TEXT("stamp.txt"))))
		return {};
	Text.TrimStartAndEndInline();
	return std::string(TCHAR_TO_UTF8(*Text));
}
} // namespace

namespace ImpactBake
{
void Init()
{
	if (Initial.bReady)
		return;
	Initial.bReady = true;

	const bool bNoBaked = FParse::Param(FCommandLine::Get(), TEXT("NoBaked"));
	FString ReadOnlyDir;
	if (!bNoBaked)
	{
		FString ExplicitRo;
		if (FParse::Value(FCommandLine::Get(), TEXT("BakedDir="), ExplicitRo) && !ExplicitRo.IsEmpty())
			ReadOnlyDir = FPaths::ConvertRelativePathToFull(ExplicitRo);
		else
			ReadOnlyDir = ResolveDir(FPaths::ProjectContentDir() / TEXT("Data/Baked"));
	}

	std::string Stamp = ReadStampFile(ReadOnlyDir);
	if (Stamp.empty())
	{
		const FString ProjectRoot = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir());
		if (IFileManager::Get().DirectoryExists(*(ProjectRoot / TEXT("Source/ImpactCore"))))
			Stamp = impact::bakeStamp(std::string(TCHAR_TO_UTF8(*ProjectRoot)));
	}

	FString CacheRoot;
	FString ExplicitCache;
	if (FParse::Value(FCommandLine::Get(), TEXT("BakeCacheDir="), ExplicitCache) && !ExplicitCache.IsEmpty())
		CacheRoot = FPaths::ConvertRelativePathToFull(ExplicitCache);
	else if (!IsAutomatedRun())
		CacheRoot = PlatformCacheRoot();

	const std::size_t Cap = PLATFORM_IOS ? impact::kBakeMobileCapBytes : impact::kBakeDesktopCapBytes;

	Initial.ReadOnlyDir = ReadOnlyDir.IsEmpty() ? std::string() : std::string(TCHAR_TO_UTF8(*ReadOnlyDir));
	Initial.CacheRoot = CacheRoot.IsEmpty() ? std::string() : std::string(TCHAR_TO_UTF8(*CacheRoot));
	Initial.Stamp = Stamp;
	Initial.CapBytes = Cap;

	impact::BakeStore::global().configure(Initial.ReadOnlyDir, Initial.CacheRoot, Initial.Stamp, Initial.CapBytes);
	UE_LOG(LogTemp, Display, TEXT("Bake store: ro='%s' cache='%s' stamp='%s'"),
		UTF8_TO_TCHAR(Initial.ReadOnlyDir.c_str()),
		UTF8_TO_TCHAR(impact::BakeStore::global().cacheDir().c_str()),
		UTF8_TO_TCHAR(Initial.Stamp.c_str()));
}

void Override(const FString& ReadOnlyDir, const FString& CacheRoot, const FString& Stamp, std::size_t CapBytes)
{
	impact::BakeStore::global().configure(
		ReadOnlyDir.IsEmpty() ? std::string() : std::string(TCHAR_TO_UTF8(*ReadOnlyDir)),
		CacheRoot.IsEmpty() ? std::string() : std::string(TCHAR_TO_UTF8(*CacheRoot)),
		Stamp.IsEmpty() ? std::string() : std::string(TCHAR_TO_UTF8(*Stamp)),
		CapBytes);
}

void Restore()
{
	if (Initial.bReady)
		impact::BakeStore::global().configure(Initial.ReadOnlyDir, Initial.CacheRoot, Initial.Stamp, Initial.CapBytes);
}

FString Shipped()
{
	return Initial.ReadOnlyDir.empty() || impact::readBakeStamp(Initial.ReadOnlyDir).empty() ? FString() : FString(UTF8_TO_TCHAR(Initial.ReadOnlyDir.c_str()));
}

bool CanCache()
{
	return !impact::BakeStore::global().cacheDir().empty();
}

void SaveAsync(TFunction<void()> Job)
{
	if (FImpactWork::IsClosing() || !CanCache())
		return;
	FImpactWork::Start([Work = MoveTemp(Job)]() mutable {
		if (!FImpactWork::IsClosing() && CanCache())
			Work();
	});
}

std::string CurrentStamp()
{
	return impact::BakeStore::global().stamp();
}
} // namespace ImpactBake
