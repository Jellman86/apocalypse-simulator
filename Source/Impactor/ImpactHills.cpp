#include "ImpactHills.h"

#include "ImpactOcean.h"
#include "ImpactPace.h"
#include "ImpactPicture.h"
#include "ImpactTiles.h"
#include "ImpactWork.h"

#include "ImpactCore/Relief.h"

#include "Async/ParallelFor.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TextureResource.h"

namespace
{
constexpr int32 kCells = impact::Terrain::kSize;
constexpr int32 kAcross = 2 * kCells; // four squares in one picture, the smallest first
constexpr int32 kMips = 6;

struct FSquareOfHeights : FImpactTiles::FSquare
{
	FSquareOfHeights(const FVector& Place, double HalfWidthM) : FSquare(Place, HalfWidthM, 2 * HalfWidthM / kCells, 15, 60) { Tiles.SetNum(Num()); }
	TArray<TArray64<uint8>> Tiles;
};

// Whether the sea is near. The depth of its floor is on those maps too, and there the ground of the picture is the water.
bool IsCoast(const impact::Relief& Relief, const FVector& Place)
{
	const double X = (FMath::Atan2(Place.Y, Place.X) / UE_DOUBLE_TWO_PI + 0.5) * Relief.columns() - 0.5, Y = (FMath::Asin(FMath::Clamp(Place.Z, -1.0, 1.0)) / UE_DOUBLE_PI + 0.5) * Relief.rows() - 0.5;
	for (int32 k = 0; k < 4; ++k)
		if (Relief.cell(FMath::FloorToInt32(X) + (k & 1), FMath::FloorToInt32(Y) + (k >> 1)).ocean)
			return true;
	return false;
}

impact::Terrain::Square Heights(const FSquareOfHeights& From, const impact::Relief* Relief)
{
	impact::Terrain::Square Out;
	if (From.Tiles.ContainsByPredicate([](const TArray64<uint8>& Tile) { return Tile.IsEmpty(); }))
		return Out; // a wider one takes its place
	Out.halfM = From.HalfM;
	Out.heights.resize(kCells * kCells);
	ParallelFor(kCells, [&](int32 Row) {
		for (int32 Column = 0; Column < kCells; ++Column)
		{
			const FVector Place = From.Out(2 * (Column + 0.5) / kCells - 1, 1 - 2 * (Row + 0.5) / kCells);
			const FImpactTiles::FSquare::FFour Four = From.Around(Place);
			double Metres = 0;
			for (int32 k = 0; k < 4; ++k)
			{
				const uint8* P = From.Tiles[Four.Tile[k]].GetData() + 4 * Four.Pixel[k];
				Metres += Four.Share[k] * (P[2] * 256.0 + P[1] + P[0] / 256.0 - 32768); // github.com/tilezen/joerd, "terrarium"
			}
			if (Metres < 0 && (!Relief || IsCoast(*Relief, Place)))
				Metres = 0;
			Out.heights[static_cast<size_t>(Row) * kCells + Column] = static_cast<float>(Metres);
		}
	});
	return Out;
}

// The square with that number, counted from the smallest, as part of the picture of all four.
template <int32 Bytes> void Lay(uint8* To, const std::vector<uint8>& From, int32 Level)
{
	for (int32 Row = 0; Row < kCells; ++Row)
		FMemory::Memcpy(To + Bytes * ((Row + Level / 2 * kCells) * static_cast<int64>(kAcross) + Level % 2 * kCells), From.data() + Bytes * Row * static_cast<int64>(kCells), Bytes * kCells);
}

int32 LevelOf(double HalfM)
{
	int32 Level = 0;
	while (Level < UImpactHills::Levels - 1 && UImpactHills::HalfWidthM[Level] < 0.99 * HalfM)
		++Level;
	return Level;
}
} // namespace

struct UImpactHills::FMaking
{
	FVector Place;
	TArray<TSharedPtr<FSquareOfHeights>> Squares;
	std::atomic<int32> Waiting{0};
	std::shared_ptr<const impact::Relief> Relief;
	std::shared_ptr<const impact::Terrain> Ground;
	TArray64<uint8> Pixels[kMips];
	void Make();
};

void UImpactHills::FMaking::Make()
{
	std::vector<impact::Terrain::Square> All;
	for (const TSharedPtr<FSquareOfHeights>& Square : Squares)
		All.push_back(Heights(*Square, Relief.get()));
	Ground = std::make_shared<impact::Terrain>(std::move(All));
	if (Ground->squares() == 0 || FImpactWork::IsClosing())
		return;
	Pixels[0].SetNumZeroed(4ll * kAcross * kAcross);
	for (int64 i = 0; i < 1ll * kAcross * kAcross; ++i)
		Pixels[0][4 * i] = Pixels[0][4 * i + 1] = 128, Pixels[0][4 * i + 2] = 255;
	for (size_t i = 0; i < Ground->squares(); ++i)
	{
		const int32 Level = LevelOf(Ground->halfM(i));
		Lay<4>(Pixels[0].GetData(), Ground->shading(i), Level);
		for (int32 Row = 0; Row < kCells; ++Row) // which of the four are there
			for (int32 Column = 0; Column < kCells; ++Column)
				Pixels[0][4 * ((Row + Level / 2 * kCells) * static_cast<int64>(kAcross) + Level % 2 * kCells + Column) + 3] = 255;
	}
	for (int32 Mip = 1; Mip < kMips; ++Mip)
	{
		const int64 Small = kAcross >> Mip;
		Pixels[Mip].SetNumUninitialized(4 * Small * Small);
		ParallelFor(static_cast<int32>(Small), [&](int32 Y) {
			for (int64 X = 0; X < Small; ++X)
				for (int64 c = 0; c < 4; ++c)
				{
					const uint8* P = Pixels[Mip - 1].GetData() + 4 * (2ll * Y * 2 * Small + 2 * X) + c;
					Pixels[Mip][4 * (Y * Small + X) + c] = static_cast<uint8>((P[0] + P[4] + P[8 * Small] + P[8 * Small + 4] + 2) / 4);
				}
		});
	}
}

FVector2D UImpactHills::Along(const FVector& Out) const
{
	const FVector East = FVector::CrossProduct(FVector::UpVector, Middle).GetSafeNormal(1e-12, FVector::RightVector);
	if ((Out | Middle) < 0)
		return FVector2D(1e9); // on the far side
	return FVector2D(Out | East, Out | FVector::CrossProduct(Middle, East)) * impact::kEarthRadiusM;
}

void UImpactHills::Show(const FVector& Out, bool bOn, const FVector& ToSun)
{
	const double Now = FPlatformTime::Seconds();
	bOnNow = bOn;
	if (!Next.Equals(Out, 1e-9))
		Next = Out, NextSince = Now;
	if (bOn && !Middle.Equals(Next, 1e-9) && UImpactOcean::Relief())
	{
		const int32 Had = Kept.IndexOfByPredicate([this](const FKept& K) { return K.Place.Equals(Next, 1e-9); });
		if (Had != INDEX_NONE || Now - NextSince > 0.7)
		{
			Middle = Next;
			++Generation;
			Missing = nullptr;
			if (Had == INDEX_NONE)
				Load();
			else if (Had > 0)
				Kept.Swap(0, Had);
		}
	}
	if (Shading.IsValid() && Shading.IsReady())
	{
		const TArray<uint8> Pixels = Shading.Consume();
		if (Pixels.Num() && ShadedOf.get() == Get())
		{
			if (!Sunlit)
				Sunlit = ImpactPicture::Make(kAcross, kAcross, PF_G8, false);
			ImpactPicture::Send(Sunlit, Pixels);
			LitOf = ShadedOf;
		}
	}
	const impact::Terrain* Ground = Get();
	if (!Ground || Shading.IsValid() || (ShadedOf.get() == Ground && (ShadedFrom | ToSun) > 0.99995)) // 0.6 degrees, about as wide as it is
		return;
	const FVector East = FVector::CrossProduct(FVector::UpVector, Middle).GetSafeNormal(1e-12, FVector::RightVector), North = FVector::CrossProduct(Middle, East);
	ShadedOf = Share(), ShadedFrom = ToSun;
	Shading = FImpactWork::Start([Of = Share(), E = ToSun | East, N = ToSun | North, U = ToSun | Middle] {
		TArray<uint8> Pixels;
		Pixels.Init(255, kAcross * kAcross);
		for (size_t i = 0; i < Of->squares() && !FImpactWork::IsClosing(); ++i)
			Lay<1>(Pixels.GetData(), Of->sunlit(i, E, N, U), LevelOf(Of->halfM(i)));
		return Pixels;
	});
}

void UImpactHills::Load()
{
	const TSharedRef<FMaking> Making = MakeShared<FMaking>();
	Making->Place = Middle;
	Making->Relief = UImpactOcean::Relief();
	Needed = 0;
	for (const double Half : HalfWidthM)
		Needed += Making->Squares.Add_GetRef(MakeShared<FSquareOfHeights>(Middle, Half))->Num();
	Making->Waiting = Needed;
	Missing = std::make_shared<std::atomic<int32>>(Needed);
	FImpactTiles::Ready();
	const auto Arrived = [This = TWeakObjectPtr<UImpactHills>(this), Making, Mine = Generation, Left = Missing](int32 Square, int32 Tile, const TArray<uint8>& File) {
		--*Left;
		if (FImpactWork::IsClosing())
			return;
		FImpactTiles::Decode(Making->Squares[Square]->Tiles[Tile], File);
		if (--Making->Waiting > 0)
			return;
		Making->Make();
		AsyncTask(ENamedThreads::GameThread, [This, Making, Mine] {
			if (UImpactHills* Hills = This.Get(); Hills && Hills->Generation == Mine)
				Hills->Finish(Making);
		});
	};
	for (int32 Square = 0; Square < Levels; ++Square)
		for (int32 i = 0; i < Making->Squares[Square]->Num(); ++i)
		{
			const FSquareOfHeights& Of = *Making->Squares[Square];
			const FString Name = FString::Printf(TEXT("%d/%d/%d.png"), Of.Zoom, Of.Column(i), Of.Row(i));
			const FString Path = FImpactTiles::Folder() / TEXT("Heights") / Name.Replace(TEXT("/"), TEXT("_"));
			const auto Fetch = [This = TWeakObjectPtr<UImpactHills>(this), Mine = Generation, Arrived, Path, Name, Square, i] {
				// Terrain Tiles by Mapzen, from many open maps of heights. See Art/Source/CREDITS.md.
				FImpactTiles::Fetch(TEXT("https://s3.amazonaws.com/elevation-tiles-prod/terrarium/") + Name, Path,
					[This, Mine] { return This.IsValid() && This->Generation == Mine; }, [Arrived, Square, i](TArray<uint8>&& File, bool) { Arrived(Square, i, File); });
			};
			FImpactWork::Start([Arrived, Path, Square, i, Fetch] {
				TArray<uint8> File;
				if (FImpactTiles::Read(File, Path))
					Arrived(Square, i, File);
				else
					AsyncTask(ENamedThreads::GameThread, Fetch);
			});
		}
}

void UImpactHills::Finish(TSharedRef<FMaking> Of)
{
	Missing = nullptr;
	if (Of->Ground->squares() == 0)
		return; // no connection. The ground stays level
	UTexture2D* Texture = UTexture2D::CreateTransient(kAcross, kAcross, PF_B8G8R8A8);
	FTexturePlatformData* Data = Texture->GetPlatformData();
	for (int32 Mip = 0; Mip < kMips; ++Mip)
	{
		if (Mip)
			Data->Mips.Add(new FTexture2DMipMap(kAcross >> Mip, kAcross >> Mip, 1));
		FByteBulkData& Bulk = Data->Mips[Mip].BulkData;
		Bulk.Lock(LOCK_READ_WRITE);
		FMemory::Memcpy(Bulk.Realloc(Of->Pixels[Mip].Num()), Of->Pixels[Mip].GetData(), Of->Pixels[Mip].Num());
		Bulk.Unlock();
	}
	Texture->SRGB = false;
	Texture->CompressionSettings = TC_VectorDisplacementmap;
	Texture->AddressX = Texture->AddressY = TA_Clamp;
	Texture->Filter = TF_Trilinear;
	Texture->NeverStream = true;
	Texture->UpdateResource();

	const int32 Most = FImpactPace::Size() > 1 ? 2 : 1;
	FKept New{Of->Place, Of->Ground, 0};
	if (Kept.Num() < Most)
		New.Picture = Slopes.Add(Texture);
	else
		New.Picture = Kept.Pop().Picture, Slopes[New.Picture] = Texture;
	Kept.Insert(New, 0);
}

void UImpactHills::Apply(UMaterialInstanceDynamic* Material, TFunctionRef<FVector(const FVector&)> FromEarth, bool bRaised) const
{
	const impact::Terrain* Ground = bRaised ? Get() : nullptr;
	Material->SetVectorParameterValue(TEXT("Hills"), FLinearColor(Ground ? 1.f : 0.f, Ground && Sunlit && LitOf.get() == Ground ? 1.f : 0.f, 0, 0));
	if (!Ground)
		return;
	const FVector East = FVector::CrossProduct(FVector::UpVector, Middle).GetSafeNormal(1e-12, FVector::RightVector);
	Material->SetTextureParameterValue(TEXT("Slopes"), Slopes[Kept[0].Picture]);
	if (Sunlit)
		Material->SetTextureParameterValue(TEXT("Sunlit"), Sunlit);
	Material->SetVectorParameterValue(TEXT("HillsAt"), FLinearColor(FromEarth(Middle)));
	Material->SetVectorParameterValue(TEXT("HillsEast"), FLinearColor(FromEarth(East)));
	Material->SetVectorParameterValue(TEXT("HillsNorth"), FLinearColor(FromEarth(FVector::CrossProduct(Middle, East))));
}
