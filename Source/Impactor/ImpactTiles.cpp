#include "ImpactTiles.h"

#include "ImpactWork.h"

#include "GenericPlatform/GenericPlatformHttp.h"
#include "HAL/FileManager.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"

namespace
{
constexpr int32 AtOnce = 4; // from one server, which is what OpenFreeMap allows for what an app keeps (openfreemap.org/tos)
constexpr int64 MostBytes = 500LL << 20;

struct FOrder
{
	FString Address, Path;
	TFunction<bool()> Wanted;
	FImpactTiles::FDone Done;
};
struct FLine
{
	TArray<FOrder> Waiting; // the next one last
	int32 Running = 0;
};
TMap<FString, FLine> Lines; // for each server. On the game thread only

void Next(const FString& Server)
{
	FLine& Line = Lines.FindOrAdd(Server);
	while (Line.Running < AtOnce && !Line.Waiting.IsEmpty() && !FImpactWork::IsClosing())
	{
		FOrder Order = Line.Waiting.Pop(EAllowShrinking::No);
		if (!Order.Wanted())
			continue;
		++Line.Running;
		const TSharedRef<IHttpRequest> Request = FImpactTiles::Ask(Order.Address);
		Request->OnProcessRequestComplete().BindLambda([Server, Order = MoveTemp(Order)](FHttpRequestPtr, FHttpResponsePtr Reply, bool bDone) {
			if (FImpactWork::IsClosing())
				return;
			--Lines.FindOrAdd(Server).Running;
			const int32 Code = bDone && Reply ? Reply->GetResponseCode() : 0;
			const bool bKnown = Code == 200 || Code == 204; // 204: nothing is there
			FImpactWork::Start([Order, bKnown, File = bKnown ? Reply->GetContent() : TArray<uint8>()]() mutable {
				if (bKnown)
				{
					// Under another name first, so that half a file never stands under the right one.
					const FString Part = Order.Path + TEXT(".") + FGuid::NewGuid().ToString() + TEXT(".part");
					if (!FFileHelper::SaveArrayToFile(File, *Part) || !IFileManager::Get().Move(*Order.Path, *Part, true, false, false, true))
						IFileManager::Get().Delete(*Part, false, false, true);
				}
				Order.Done(MoveTemp(File), bKnown);
			});
			Next(Server);
		});
		Request->ProcessRequest();
	}
}
} // namespace

FString FImpactTiles::Folder() { return FPaths::ProjectSavedDir() / TEXT("Map"); }

TSharedRef<IHttpRequest> FImpactTiles::Ask(const FString& Address)
{
	const TSharedRef<IHttpRequest> Request = FHttpModule::Get().CreateRequest();
	Request->SetURL(Address);
	Request->SetHeader(TEXT("User-Agent"), TEXT("CommonApocalypseSimulator/1.0"));
	Request->SetTimeout(20);
	return Request;
}

bool FImpactTiles::Read(TArray<uint8>& File, const FString& Path)
{
	IFileManager& Files = IFileManager::Get();
	if (!Files.FileExists(*Path) || !FFileHelper::LoadFileToArray(File, *Path))
		return false;
	if (const FDateTime Now = FDateTime::UtcNow(); Now - Files.GetTimeStamp(*Path) > FTimespan::FromDays(1))
		Files.SetTimeStamp(*Path, Now);
	return true;
}

void FImpactTiles::Fetch(const FString& Address, const FString& Path, TFunction<bool()> Wanted, FDone Done)
{
	check(IsInGameThread());
	const FString Server = FGenericPlatformHttp::GetUrlDomain(Address);
	Lines.FindOrAdd(Server).Waiting.Insert({Address, Path, MoveTemp(Wanted), MoveTemp(Done)}, 0);
	Next(Server);
}

void FImpactTiles::Trim()
{
	FImpactWork::Start([] {
		struct FOld
		{
			FString Path;
			int64 Bytes;
			FDateTime Used;
		};
		TArray<FOld> All;
		int64 Sum = 0;
		IFileManager::Get().IterateDirectoryStatRecursively(*Folder(), [&](const TCHAR* Path, const FFileStatData& Data) {
			if (!Data.bIsDirectory)
				All.Add({Path, Data.FileSize, Data.ModificationTime}), Sum += Data.FileSize;
			return !FImpactWork::IsClosing();
		});
		if (Sum <= MostBytes)
			return;
		All.Sort([](const FOld& A, const FOld& B) { return A.Used < B.Used; });
		for (const FOld& One : All)
			if (Sum <= MostBytes * 4 / 5 || FImpactWork::IsClosing())
				break;
			else if (IFileManager::Get().Delete(*One.Path, false, false, true))
				Sum -= One.Bytes;
	});
}
