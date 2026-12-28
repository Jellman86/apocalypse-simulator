#include "ImpactStreets.h"

#include "ImpactWork.h"

#include "HAL/FileManager.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/Compression.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
// https://openfreemap.org/quick_start: free for everyone, with their credit line. Every week's map has an address of its own.
constexpr const TCHAR* Server = TEXT("https://tiles.openfreemap.org/planet");
FString Pattern; // of the addresses, once it is known. On the game thread only

struct FJob
{
	FVector2D Place;
	std::vector<impact::MapSquare> Squares;
	TArray<TArray<uint8>> Files;
	TArray<bool> Known;
	std::atomic<int32> Missing{0};
	~FJob() { Give(nullptr); } // whoever waits is never left without an answer
	void Give(FImpactStreets::FMap Map)
	{
		if (!bGiven.exchange(true))
			Answer.SetValue(MoveTemp(Map));
	}
	TPromise<FImpactStreets::FMap> Answer;
	std::atomic<bool> bGiven{false};
	static FString Path(const impact::MapSquare& S) { return FPaths::ProjectSavedDir() / FString::Printf(TEXT("Map/streets/%d_%d.pbf"), S.column, S.row); }
};
using FJobRef = TSharedRef<FJob>;

// Some servers pack their answers whether one asks for it or not.
void Unpack(TArray<uint8>& File)
{
	constexpr int32 Most = 64 << 20;
	if (File.Num() < 18 || File[0] != 0x1f || File[1] != 0x8b)
		return;
	const uint8* End = File.GetData() + File.Num();
	const int64 Size = End[-4] | End[-3] << 8 | End[-2] << 16 | static_cast<int64>(End[-1]) << 24;
	TArray<uint8> Out;
	if (Size <= 0 || Size > Most)
		return;
	Out.SetNumUninitialized(static_cast<int32>(Size));
	if (FCompression::UncompressMemory(NAME_Gzip, Out.GetData(), Out.Num(), File.GetData(), File.Num()))
		File = MoveTemp(Out);
}

void Read(const FJobRef& Job)
{
	const TSharedRef<impact::StreetMap> Map = MakeShared<impact::StreetMap>();
	for (int32 i = 0; i < Job->Files.Num(); ++i)
		if (!Job->Known[i] || !Map->add(Job->Files[i].GetData(), static_cast<std::size_t>(Job->Files[i].Num()), Job->Squares[static_cast<std::size_t>(i)], Job->Place.X, Job->Place.Y))
		{
			IFileManager::Get().Delete(*FJob::Path(Job->Squares[static_cast<std::size_t>(i)]), false, false, true); // or it would never get better
			Job->Give(nullptr);
			return;
		}
	Job->Give(Map);
}

TSharedRef<IHttpRequest> Ask(const FString& Address)
{
	const TSharedRef<IHttpRequest> Request = FHttpModule::Get().CreateRequest();
	Request->SetURL(Address);
	Request->SetHeader(TEXT("User-Agent"), TEXT("CommonApocalypseSimulator/1.0"));
	Request->SetTimeout(15);
	return Request;
}

void Fetch(const FJobRef& Job)
{
	for (int32 i = 0; i < Job->Files.Num(); ++i)
	{
		if (Job->Known[i])
			continue;
		const impact::MapSquare Square = Job->Squares[static_cast<std::size_t>(i)];
		const TSharedRef<IHttpRequest> Request = Ask(Pattern.Replace(TEXT("{z}"), *FString::FromInt(impact::StreetMap::kZoom)).Replace(TEXT("{x}"), *FString::FromInt(Square.column)).Replace(TEXT("{y}"), *FString::FromInt(Square.row)));
		Request->OnProcessRequestComplete().BindLambda([Job, i](FHttpRequestPtr, FHttpResponsePtr Reply, bool bDone) {
			if (FImpactWork::IsClosing())
				return;
			if (bDone && Reply && (Reply->GetResponseCode() == 200 || Reply->GetResponseCode() == 204)) // 204: nothing is there
				Job->Files[i] = Reply->GetContent(), Job->Known[i] = true;
			if (--Job->Missing > 0)
				return;
			FImpactWork::Start([Job] {
				for (int32 k = 0; k < Job->Files.Num(); ++k)
				{
					Unpack(Job->Files[k]);
					if (Job->Known[k])
						FFileHelper::SaveArrayToFile(Job->Files[k], *FJob::Path(Job->Squares[static_cast<std::size_t>(k)]));
				}
				Read(Job);
			});
		});
		Request->ProcessRequest();
	}
}
} // namespace

TFuture<FImpactStreets::FMap> FImpactStreets::Load(const FVector2D& Place, double RadiusM)
{
	const FJobRef Job = MakeShared<FJob>();
	Job->Place = Place;
	Job->Squares = impact::StreetMap::around(Place.X, Place.Y, RadiusM);
	Job->Files.SetNum(static_cast<int32>(Job->Squares.size()));
	Job->Known.Init(false, Job->Files.Num());
	TFuture<FMap> Answer = Job->Answer.GetFuture();
	if (Job->Files.IsEmpty() || Job->Files.Num() > 64)
	{
		Job->Give(nullptr);
		return Answer;
	}
	FImpactWork::Start([Job] {
		for (int32 i = 0; i < Job->Files.Num(); ++i)
		{
			const FString Path = FJob::Path(Job->Squares[static_cast<std::size_t>(i)]);
			Job->Known[i] = IFileManager::Get().FileExists(*Path) && FFileHelper::LoadFileToArray(Job->Files[i], *Path);
			Job->Missing += Job->Known[i] ? 0 : 1;
		}
		if (!Job->Missing)
			return Read(Job);
		AsyncTask(ENamedThreads::GameThread, [Job] {
			if (FImpactWork::IsClosing())
				return;
			if (!Pattern.IsEmpty())
				return Fetch(Job);
			const TSharedRef<IHttpRequest> Request = Ask(Server);
			Request->OnProcessRequestComplete().BindLambda([Job](FHttpRequestPtr, FHttpResponsePtr Reply, bool bDone) {
				if (FImpactWork::IsClosing())
					return;
				// It lists them as {"tiles":["https://tiles.openfreemap.org/planet/WEEK/{z}/{x}/{y}.pbf"], ...}.
				const FString Text = bDone && Reply && Reply->GetResponseCode() == 200 ? Reply->GetContentAsString() : FString();
				const FString Start = FString(Server) + TEXT("/"), Finish = TEXT("/{z}/{x}/{y}.pbf");
				const int32 From = Text.Find(Start), To = From == INDEX_NONE ? INDEX_NONE : Text.Find(Finish, ESearchCase::CaseSensitive, ESearchDir::FromStart, From);
				if (To == INDEX_NONE || To - From > 200)
					Job->Give(nullptr);
				else
					Pattern = Text.Mid(From, To - From + Finish.Len()), Fetch(Job);
			});
			Request->ProcessRequest();
		});
	});
	return Answer;
}
