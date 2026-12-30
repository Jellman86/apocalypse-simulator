#include "ImpactTiles.h"

#include "ImpactWork.h"

#include "ImpactCore/Simulation.h"
#include "WebPReader.h"

#include "Async/Async.h"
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
	bool bGaps = false;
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
		if (IFileManager::Get().FileExists(*Order.Path)) // several that lie next to each other can ask for the same wider one
		{
			FImpactWork::Start([Order = MoveTemp(Order)] {
				TArray<uint8> File;
				const bool bRead = FImpactTiles::Read(File, Order.Path);
				Order.Done(MoveTemp(File), bRead);
			});
			continue;
		}
		++Line.Running;
		const TSharedRef<IHttpRequest> Request = FImpactTiles::Ask(Order.Address);
		Request->OnProcessRequestComplete().BindLambda([Server, Order = MoveTemp(Order)](FHttpRequestPtr, FHttpResponsePtr Reply, bool bDone) {
			if (FImpactWork::IsClosing())
				return;
			--Lines.FindOrAdd(Server).Running;
			const int32 Code = bDone && Reply ? Reply->GetResponseCode() : 0;
			const bool bKnown = Code == 200 || Code == 204 || (Code == 404 && Order.bGaps); // 204: nothing is there
			FImpactWork::Start([Order, bKnown, File = bKnown && Code == 200 ? Reply->GetContent() : TArray<uint8>()]() mutable {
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

FImpactTiles::FSquare::FSquare(const FVector& Place, double HalfWidthM, double PixelM, int32 Finest, int32 Most)
	: Middle(Place), East(FVector::CrossProduct(FVector::UpVector, Place).GetSafeNormal(1e-12, FVector::RightVector)), HalfM(HalfWidthM)
{
	North = FVector::CrossProduct(Middle, East);
	const double Shrink = FMath::Max(0.05, FMath::Sqrt(1 - Middle.Z * Middle.Z));
	Zoom = FMath::Clamp(FMath::CeilToInt32(FMath::Log2(UE_DOUBLE_TWO_PI * impact::kEarthRadiusM * Shrink / TileSize / PixelM) - 0.4), 0, Finest);
	// The part of the map it needs, going round its edge. Longitudes are taken relative to the middle.
	for (;; --Zoom)
	{
		const int32 Whole = 1 << Zoom;
		const FVector2D Centre = OnMap(Middle);
		FBox2D Box(ForceInit);
		for (int32 i = 0; i <= 16; ++i)
			for (int32 k = 0; k < 4; ++k)
			{
				const double Along = i / 8.0 - 1;
				FVector2D At = OnMap(k < 2 ? Out(Along, k ? 1 : -1) : Out(k == 2 ? 1 : -1, Along));
				At.X -= Whole * FMath::RoundToDouble((At.X - Centre.X) / Whole);
				Box += At;
			}
		Left = FMath::FloorToInt32(Box.Min.X);
		Wide = FMath::Min(Whole, FMath::FloorToInt32(Box.Max.X) - Left + 1);
		Top = FMath::Clamp(FMath::FloorToInt32(Box.Min.Y), 0, Whole - 1);
		High = FMath::Clamp(FMath::FloorToInt32(Box.Max.Y), 0, Whole - 1) - Top + 1;
		if (Wide * High <= Most || Zoom == 0)
			break;
	}
}

FVector2D FImpactTiles::FSquare::OnMap(const FVector& Direction) const
{
	const double Whole = 1 << Zoom, Sine = FMath::Clamp(Direction.Z, -0.9999, 0.9999);
	return FVector2D((FMath::Atan2(Direction.Y, Direction.X) / UE_DOUBLE_TWO_PI + 0.5) * Whole, (0.5 - FMath::Loge((1 + Sine) / (1 - Sine)) / (4 * UE_DOUBLE_PI)) * Whole);
}

FVector FImpactTiles::FSquare::Out(double X, double Y) const
{
	const double E = X * HalfM / impact::kEarthRadiusM, N = Y * HalfM / impact::kEarthRadiusM;
	return Middle * FMath::Sqrt(1 - E * E - N * N) + East * E + North * N;
}

FImpactTiles::FSquare::FFour FImpactTiles::FSquare::Around(const FVector& Direction) const
{
	const int32 Whole = 1 << Zoom;
	FVector2D At = OnMap(Direction) - FVector2D(Left, Top);
	At.X = FMath::Fmod(At.X + 2 * Whole, Whole); // across the date line
	At = At * TileSize - FVector2D(0.5);
	const int32 X = FMath::FloorToInt32(At.X), Y = FMath::FloorToInt32(At.Y);
	const float Fx = static_cast<float>(At.X - X), Fy = static_cast<float>(At.Y - Y);
	FFour Four;
	for (int32 k = 0; k < 4; ++k)
	{
		const int32 Px = FMath::Clamp(X + (k & 1), 0, Wide * TileSize - 1), Py = FMath::Clamp(Y + (k >> 1), 0, High * TileSize - 1);
		Four.Tile[k] = Py / TileSize * Wide + Px / TileSize;
		Four.Pixel[k] = Py % TileSize * TileSize + Px % TileSize;
		Four.Share[k] = (k & 1 ? Fx : 1 - Fx) * (k >> 1 ? Fy : 1 - Fy);
	}
	return Four;
}

namespace
{
struct FWish
{
	FImpactTiles::ELayer Layer;
	int32 Zoom, Column, Row;
	TFunction<bool()> Wanted;
	TFunction<void(TArray64<uint8>&&)> Done;
};

// The part of a tile `Up` steps wider that belongs to this one, enlarged to its size. Between its points it goes evenly, and the numbers of
// heights, which are spread over three bytes, are put together before.
TArray64<uint8> Enlarge(const TArray64<uint8>& From, const FWish& Wish, int32 Up)
{
	constexpr int32 Size = FImpactTiles::FSquare::TileSize;
	const int32 Parts = 1 << Up;
	const bool bHeights = Wish.Layer == FImpactTiles::ELayer::Heights;
	TArray64<uint8> Out;
	Out.SetNumUninitialized(4ll * Size * Size);
	uint8* To = Out.GetData();
	for (int32 Row = 0; Row < Size; ++Row)
		for (int32 Column = 0; Column < Size; ++Column, To += 4)
		{
			const double X = FMath::Clamp((Wish.Column % Parts * Size + Column + 0.5) / Parts - 0.5, 0.0, Size - 1.001), Y = FMath::Clamp((Wish.Row % Parts * Size + Row + 0.5) / Parts - 0.5, 0.0, Size - 1.001);
			const int32 Left = static_cast<int32>(X), Top = static_cast<int32>(Y);
			double Sum[3] = {}, Height = 0;
			for (int32 k = 0; k < 4; ++k)
			{
				const uint8* P = From.GetData() + 4ll * ((Top + (k >> 1)) * Size + Left + (k & 1));
				const double Share = (k & 1 ? X - Left : 1 - X + Left) * (k >> 1 ? Y - Top : 1 - Y + Top);
				for (int32 c = 0; c < 3; ++c)
					Sum[c] += Share * P[c];
				Height += Share * (P[2] * 65536.0 + P[1] * 256.0 + P[0]);
			}
			const int32 Whole = FMath::RoundToInt32(Height);
			for (int32 c = 0; c < 3; ++c)
				To[c] = bHeights ? static_cast<uint8>(Whole >> 8 * c & 255) : static_cast<uint8>(Sum[c] + 0.5);
			To[3] = 255;
		}
	return Out;
}

FString PathOf(const FWish& Wish, int32 Up)
{
	return FImpactTiles::Folder() / FString::Printf(TEXT("%s/%d_%d_%d.webp"), Wish.Layer == FImpactTiles::ELayer::Heights ? TEXT("Land") : TEXT("Pictures"), Wish.Zoom - Up, Wish.Column >> Up, Wish.Row >> Up);
}

void Seek(const FWish& Wish, int32 Up);

// On a thread of its own. An empty file says that there is nothing so sharp.
void Found(const FWish& Wish, int32 Up, const TArray<uint8>& File)
{
	if (File.IsEmpty() && Up < FMath::Min(Wish.Zoom, 7))
	{
		Seek(Wish, Up + 1);
		return;
	}
	TArray64<uint8> Pixels;
	if (!File.IsEmpty() && !WebPReader::Read(Pixels, FIntPoint(FImpactTiles::FSquare::TileSize), File))
	{
		Pixels.Empty();
		IFileManager::Get().Delete(*PathOf(Wish, Up), false, false, true); // like the page of a hotel that wants a login. Or it would never get better
	}
	Wish.Done(Up && Pixels.Num() ? Enlarge(Pixels, Wish, Up) : MoveTemp(Pixels));
}

void Seek(const FWish& Wish, int32 Up)
{
	const bool bHeights = Wish.Layer == FImpactTiles::ELayer::Heights;
	const int32 Zoom = Wish.Zoom - Up, Column = Wish.Column >> Up, Row = Wish.Row >> Up;
	const FString Path = PathOf(Wish, Up);
	if (TArray<uint8> File; FImpactTiles::Read(File, Path))
	{
		Found(Wish, Up, File);
		return;
	}
	// See Art/Source/CREDITS.md for whose maps these are.
	const FString Address = FString::Printf(TEXT("https://tiles.mapterhorn.com/%s%d/%d/%d.webp"), bHeights ? TEXT("") : TEXT("imagery/"), Zoom, Column, Row);
	AsyncTask(ENamedThreads::GameThread, [Wish, Up, Path, Address] {
		FImpactTiles::Fetch(Address, Path, Wish.Wanted, [Wish, Up](TArray<uint8>&& File, bool bKnown) {
			if (bKnown)
				Found(Wish, Up, File);
			else
				Wish.Done({});
		}, true);
	});
}
} // namespace

void FImpactTiles::Get(ELayer Layer, int32 Zoom, int32 Column, int32 Row, TFunction<bool()> Wanted, TFunction<void(TArray64<uint8>&&)> Done)
{
	FImpactWork::Start([Wish = FWish{Layer, Zoom, Column, Row, MoveTemp(Wanted), MoveTemp(Done)}] { Seek(Wish, 0); });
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

void FImpactTiles::Fetch(const FString& Address, const FString& Path, TFunction<bool()> Wanted, FDone Done, bool bGaps)
{
	check(IsInGameThread());
	const FString Server = FGenericPlatformHttp::GetUrlDomain(Address);
	Lines.FindOrAdd(Server).Waiting.Insert({Address, Path, MoveTemp(Wanted), MoveTemp(Done), bGaps}, 0);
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
