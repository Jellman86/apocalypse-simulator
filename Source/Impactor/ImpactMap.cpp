#include "ImpactMap.h"

#include "ImpactOcean.h"
#include "ImpactText.h"
#include "ImpactWork.h"

#include "ImpactCore/People.h"

#include "Async/ParallelFor.h"
#include "Engine/Texture2D.h"
#include "HAL/FileManager.h"
#include "HttpModule.h"
#include "IImageWrapperModule.h"
#include "ImageCore.h"
#include "Interfaces/IHttpResponse.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "Misc/Compression.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "TextureResource.h"

namespace
{
constexpr double R = impact::kEarthRadiusM;
TUniquePtr<FImpactPlaces> LoadedPlaces;
std::atomic<const FImpactPlaces*> ReadyPlaces{nullptr};
std::shared_ptr<const impact::People> LoadedPeople;
std::atomic<bool> bPeopleReady{false}, bSeasReady{false};
TArray<FString> SeaNames; // the first is that of land
TArray<uint8> SeaChart;   // which of them, from north to south and from west to east
FIntPoint SeaSize(0, 0);

FVector Direction(double LatitudeDeg, double LongitudeDeg) { return FRotator(LatitudeDeg, LongitudeDeg, 0).Vector(); }

// Lower case, without accents, so that "zurich" finds Zürich.
FString Plainly(const FString& Text)
{
	static const TMap<TCHAR, TCHAR> Bare = [] {
		TMap<TCHAR, TCHAR> Out;
		const TCHAR* Groups[] = {TEXT("aàáâãäåāăąǎạảấầẩẫậắằẳẵặ"), TEXT("cçćĉċč"), TEXT("dďđḑḍ"), TEXT("eèéêëēĕėęěẹẻẽếềểễệ"), TEXT("gĝğġģǧ"), TEXT("hĥħḩḥ"),
			TEXT("iìíîïĩīĭįıỉị"), TEXT("kķḳ"), TEXT("lĺļľŀł"), TEXT("nñńņňŉ"), TEXT("oòóôõöøōŏőọỏốồổỗộớờởỡợơ"), TEXT("rŕŗř"), TEXT("sśŝşšșṣ"), TEXT("tţťŧțṭ"),
			TEXT("uùúûüũūŭůűųụủứừửữựư"), TEXT("wŵ"), TEXT("yýÿŷỳỵỷỹ"), TEXT("zźżžẓ")};
		for (const TCHAR* Group : Groups)
			for (const TCHAR* C = Group + 1; *C; ++C)
				Out.Add(*C, *Group);
		for (const TCHAR* C = TEXT("'’‘ʻ`.-"); *C; ++C)
			Out.Add(*C, TEXT(' '));
		return Out;
	}();
	FString Out = Text.ToLower();
	for (TCHAR& C : Out)
		if (const TCHAR* Found = Bare.Find(C))
			C = *Found;
	return Out;
}

bool Unpack(const FString& Path, TArray<FString>& Lines)
{
	TArray<uint8> Packed, Raw;
	if (!FFileHelper::LoadFileToArray(Packed, *Path, FILEREAD_Silent) || Packed.Num() < 18)
		return false;
	// A gzip file ends with the size of what is in it.
	uint32 Size = 0;
	FMemory::Memcpy(&Size, Packed.GetData() + Packed.Num() - 4, 4);
	Raw.SetNumUninitialized(Size);
	if (!FCompression::UncompressMemory(NAME_Gzip, Raw.GetData(), Raw.Num(), Packed.GetData(), Packed.Num()))
		return false;
	FString(FUTF8ToTCHAR(reinterpret_cast<const char*>(Raw.GetData()), Raw.Num())).ParseIntoArrayLines(Lines);
	return true;
}
} // namespace

void FImpactPlaces::Load()
{
	if (LoadedPlaces)
		return;
	LoadedPlaces = MakeUnique<FImpactPlaces>();
	FImpactWork::Start([Out = LoadedPlaces.Get()] {
		TArray<FString> Lines, Cells;
		const FString Path = FPaths::ProjectContentDir() / TEXT("Data/Places.tsv.gz");
		if (!Unpack(Path, Lines))
		{
			UE_LOG(LogTemp, Error, TEXT("Missing or damaged %s. Run Art/map.py."), *Path);
			return;
		}
		const int32 Regions = FCString::Atoi(*Lines[0]);
		for (int32 i = 1; i <= Regions; ++i)
		{
			Out->Regions.Add(Lines[i]);
			Out->PlainRegions.Add(Plainly(Lines[i]));
		}
		Out->Places.Reserve(Lines.Num() - Regions);
		for (int32 i = Regions + 1; i < Lines.Num(); ++i)
		{
			Lines[i].ParseIntoArray(Cells, TEXT("\t"), false);
			if (Cells.Num() < 5)
				continue;
			FPlace& P = Out->Places.AddDefaulted_GetRef();
			P.Name = Cells[0];
			P.Plain = Plainly(Cells[0]);
			P.LatitudeDeg = FCString::Atof(*Cells[1]);
			P.LongitudeDeg = FCString::Atof(*Cells[2]);
			P.People = FCString::Atoi(*Cells[3]);
			P.Region = FCString::Atoi(*Cells[4]);
			P.Out = FVector3f(Direction(P.LatitudeDeg, P.LongitudeDeg));
		}
		ReadyPlaces = Out;
	});
	FImpactWork::Start([] {
		TArray<FString> Lines, Runs;
		const FString Path = FPaths::ProjectContentDir() / TEXT("Data/Seas.tsv.gz");
		int32 Many = 0;
		if (Unpack(Path, Lines) && Lines[0].ParseIntoArray(Runs, TEXT("\t")) == 3)
		{
			SeaSize = FIntPoint(FCString::Atoi(*Runs[0]), FCString::Atoi(*Runs[1])), Many = FCString::Atoi(*Runs[2]);
			SeaNames.Add(FString());
			for (int32 i = 1; i <= Many && i < Lines.Num(); ++i)
				SeaNames.Add(Lines[i]);
			for (int32 i = Many + 1; i < Lines.Num(); ++i)
			{
				Lines[i].ParseIntoArray(Runs, TEXT(" "));
				for (const FString& Run : Runs)
					if (FString Which, Times; Run.Split(TEXT("*"), &Which, &Times) && SeaNames.IsValidIndex(FCString::Atoi(*Which)))
						for (int32 k = FCString::Atoi(*Times); k > 0; --k)
							SeaChart.Add(static_cast<uint8>(FCString::Atoi(*Which)));
			}
		}
		if (SeaChart.Num() == SeaSize.X * SeaSize.Y && SeaSize.X > 0)
			bSeasReady = true;
		else
			UE_LOG(LogTemp, Error, TEXT("Missing or damaged %s. Run Art/seas.py."), *Path);
	});
	FImpactWork::Start([] {
		TArray<uint8> Raw;
		const FString Path = FPaths::ProjectContentDir() / TEXT("Data/People.bin");
		std::optional<impact::People> Read;
		if (FFileHelper::LoadFileToArray(Raw, *Path))
			Read = impact::People::read(Raw.GetData(), Raw.Num());
		if (!Read)
		{
			UE_LOG(LogTemp, Error, TEXT("Missing or damaged %s. Run Art/people.py."), *Path);
			return;
		}
		LoadedPeople = std::make_shared<const impact::People>(std::move(*Read));
		bPeopleReady = true;
	});
}

FString FImpactPlaces::Sea(double LatitudeDeg, double LongitudeDeg)
{
	// Where the coast is comes from the map of the depths, which is finer.
	if (!bSeasReady || UImpactOcean::DepthAt(LatitudeDeg, LongitudeDeg) <= 0)
		return FString();
	const int32 Down = FMath::Clamp(FMath::FloorToInt32((90 - LatitudeDeg) / 180 * SeaSize.Y), 0, SeaSize.Y - 1);
	const int32 Across = FMath::Clamp(FMath::FloorToInt32((FRotator::NormalizeAxis(LongitudeDeg) + 180) / 360 * SeaSize.X), 0, SeaSize.X - 1);
	return SeaNames[SeaChart[Down * SeaSize.X + Across]];
}

std::shared_ptr<const impact::People> FImpactPlaces::People() { return bPeopleReady ? LoadedPeople : nullptr; }

const FImpactPlaces* FImpactPlaces::Get() { return ReadyPlaces; }

FImpactPlaces::FNames& FImpactPlaces::Names() const
{
	const FString& Code = ImpactText::Language().Code;
	if (Spoken.Code == Code)
		return Spoken;
	Spoken = {};
	Spoken.Code = Code;
	Spoken.Towns.SetNum(Places.Num()), Spoken.PlainTowns.SetNum(Places.Num());
	Spoken.Regions.SetNum(Regions.Num()), Spoken.PlainRegions.SetNum(Regions.Num());
	TArray<FString> Lines;
	const FString Path = FPaths::ProjectContentDir() / TEXT("Data/Languages/Towns") / Code + TEXT(".tsv.gz");
	if (!Unpack(Path, Lines) || FCString::Atoi(*Lines[0]) != Places.Num())
	{
		UE_LOG(LogTemp, Error, TEXT("%s is missing or made for other places. Run Art/names.py."), *Path);
		return Spoken;
	}
	for (int32 i = 1; i < Lines.Num(); ++i)
	{
		FString At, Name;
		Lines[i].Split(TEXT("\t"), &At, &Name);
		const bool bRegion = At.RemoveFromStart(TEXT("r")), bUnusual = Name.RemoveFromStart(TEXT("?"));
		const int32 Index = FCString::Atoi(*At);
		if (!(bRegion ? Regions.IsValidIndex(Index) : Places.IsValidIndex(Index)))
			continue;
		if (bUnusual)
			Spoken.Unusual.Add(Index);
		(bRegion ? Spoken.PlainRegions : Spoken.PlainTowns)[Index] = Plainly(Name);
		(bRegion ? Spoken.Regions : Spoken.Towns)[Index] = MoveTemp(Name);
	}
	return Spoken;
}

FString FImpactPlaces::Shown(const FPlace& Place) const
{
	const FNames& Now = Names();
	const int32 Index = static_cast<int32>(&Place - Places.GetData());
	return Now.Towns[Index].IsEmpty() || Now.Unusual.Contains(Index) ? Place.Name : Now.Towns[Index];
}

FString FImpactPlaces::Shown(const FString& FullName) const
{
	FNames& Now = Names();
	if (const FString* Before = Now.Known.Find(FullName))
		return *Before;
	FString Out;
	const int32 Comma = FullName.Find(TEXT(", "), ESearchCase::CaseSensitive);
	const FString Town = Comma == INDEX_NONE ? FullName : FullName.Left(Comma), Rest = Comma == INDEX_NONE ? FString() : FullName.Mid(Comma + 2);
	const int32 Within = Regions.IndexOfByPredicate([&](const FString& Its) { return Its.Equals(Rest); }), Same = Regions.IndexOfByPredicate([&](const FString& Its) { return Its.Equals(FullName); });
	for (const FPlace& P : Places) // the largest come first
		if ((P.Region == Within || P.Region == Same) && P.Name.Equals(Town))
		{
			Out = Full(Shown(P), Now.Regions[P.Region].IsEmpty() ? Regions[P.Region] : Now.Regions[P.Region]);
			break;
		}
	return Now.Known.Add(FullName, Out);
}

TArray<const FImpactPlaces::FPlace*> FImpactPlaces::Find(const FString& Text, int32 Most) const
{
	FString Name = Plainly(Text), Region;
	Name.Split(TEXT(","), &Name, &Region);
	Name.TrimStartAndEndInline();
	Region.TrimStartAndEndInline();
	TArray<const FPlace*> Exact, Longer;
	if (Name.IsEmpty())
		return Exact;
	const FNames& Now = Names();
	for (int32 i = 0; i < Places.Num(); ++i)
	{
		const FPlace& P = Places[i];
		const FString& Theirs = Now.PlainTowns[i];
		const bool bPlain = P.Plain.StartsWith(Name, ESearchCase::CaseSensitive), bTheirs = Theirs.StartsWith(Name, ESearchCase::CaseSensitive);
		if (!(bPlain || bTheirs) || (!Region.IsEmpty() && !PlainRegions[P.Region].Contains(Region, ESearchCase::CaseSensitive) && !Now.PlainRegions[P.Region].Contains(Region, ESearchCase::CaseSensitive)))
			continue;
		((bPlain && P.Plain.Len() == Name.Len()) || (bTheirs && Theirs.Len() == Name.Len()) ? Exact : Longer).Add(&P);
		if (Exact.Num() >= Most)
			break;
	}
	Longer.SetNum(FMath::Min(Longer.Num(), Most - Exact.Num()));
	Exact.Append(Longer);
	return Exact;
}

const FImpactPlaces::FPlace& FImpactPlaces::Near(double LatitudeDeg, double LongitudeDeg, double WithinM) const
{
	const FVector3f Out(Direction(LatitudeDeg, LongitudeDeg));
	const float Close = static_cast<float>(FMath::Cos(WithinM / R));
	int32 Best = 0;
	float Nearest = -2;
	for (int32 i = 0; i < Places.Num(); ++i)
	{
		const float Cosine = FVector3f::DotProduct(Places[i].Out, Out);
		if (Cosine > Close)
			return Places[i]; // they are in order of size
		if (Cosine > Nearest)
			Nearest = Cosine, Best = i;
	}
	return Places[Best];
}

// One level while it is being put together.
struct UImpactImagery::FPicture
{
	static constexpr int32 Size = 2048, TileSize = 256;
	int32 Zoom = 0, Left = 0, Top = 0, Wide = 0, High = 0; // in tiles
	FVector Middle, East, North;
	double HalfM = 0;
	TArray<TArray64<uint8>> Tiles; // BGRA, or empty if missing
	std::atomic<int32> Waiting{0};
	TArray64<uint8> Pixels[7]; // with smaller copies for viewing from afar

	// Position on the map of the whole world, in tiles.
	FVector2D OnMap(const FVector& Out) const
	{
		const double Tiles1 = 1 << Zoom;
		const double Sine = FMath::Clamp(Out.Z, -0.9999, 0.9999);
		return FVector2D((FMath::Atan2(Out.Y, Out.X) / UE_DOUBLE_TWO_PI + 0.5) * Tiles1, (0.5 - FMath::Loge((1 + Sine) / (1 - Sine)) / (4 * UE_DOUBLE_PI)) * Tiles1);
	}
	// The direction from Earth's centre seen at a point of the picture, from -1 to 1 eastwards and northwards.
	FVector Out(double X, double Y) const
	{
		const double E = X * HalfM / R, N = Y * HalfM / R;
		return Middle * FMath::Sqrt(1 - E * E - N * N) + East * E + North * N;
	}
	std::shared_ptr<const impact::Relief> Relief;
	uint8 Shows(const uint8* Colour, const FVector& Place) const;
	void Draw();
};

// The satellites only looked at the sea near the coasts, and each strip has a brightness of its own. So where the sea is deep, and it
// looks like water, the picture gives way to the map of the whole world.
uint8 UImpactImagery::FPicture::Shows(const uint8* Colour, const FVector& Place) const
{
	if (!Relief || Colour[1] > Colour[0] + 10)
		return 255;
	// The map of the sea floor has cells of 9 km. Between their middles one gives way to the next, or they would show as squares.
	const double X = (FMath::Atan2(Place.Y, Place.X) / UE_DOUBLE_TWO_PI + 0.5) * Relief->columns() - 0.5, Y = (FMath::Asin(FMath::Clamp(Place.Z, -1.0, 1.0)) / UE_DOUBLE_PI + 0.5) * Relief->rows() - 0.5;
	const int32 West = FMath::FloorToInt32(X), South = FMath::FloorToInt32(Y);
	double Deep = 0;
	for (int32 k = 0; k < 4; ++k)
		if (const impact::Place Bed = Relief->cell(West + (k & 1), South + (k >> 1)); Bed.ocean)
			Deep += (k & 1 ? X - West : 1 - X + West) * (k >> 1 ? Y - South : 1 - Y + South) * FMath::SmoothStep(3.0, 15.0, -Bed.heightM);
	const double Blue = FMath::Clamp((Colour[0] - Colour[2] - 5) / 15.0, 0.0, 1.0);
	return static_cast<uint8>(FMath::RoundToInt32(255 * (1 - FMath::SmoothStep(0.0, 1.0, Deep) * Blue)));
}

void UImpactImagery::FPicture::Draw()
{
	Pixels[0].SetNumZeroed(4ll * Size * Size);
	const int32 Around = 1 << Zoom;
	ParallelFor(Size, [&](int32 Row) {
		uint8* To = Pixels[0].GetData() + 4ll * Row * Size;
		for (int32 Column = 0; Column < Size; ++Column, To += 4)
		{
			const FVector Place = Out(2 * (Column + 0.5) / Size - 1, 1 - 2 * (Row + 0.5) / Size);
			FVector2D At = OnMap(Place) - FVector2D(Left, Top);
			At.X = FMath::Fmod(At.X + 2 * Around, Around); // across the date line
			At = At * TileSize - FVector2D(0.5);
			const int32 X = FMath::FloorToInt32(At.X), Y = FMath::FloorToInt32(At.Y);
			const float Fx = static_cast<float>(At.X - X), Fy = static_cast<float>(At.Y - Y);
			float Sum[3] = {}, Weight = 0;
			for (int32 k = 0; k < 4; ++k)
			{
				const int32 Px = FMath::Clamp(X + (k & 1), 0, Wide * TileSize - 1), Py = FMath::Clamp(Y + (k >> 1), 0, High * TileSize - 1);
				const TArray64<uint8>& Tile = Tiles[Py / TileSize * Wide + Px / TileSize];
				if (Tile.IsEmpty())
					continue;
				const uint8* From = Tile.GetData() + 4 * (static_cast<int64>(Py % TileSize) * TileSize + Px % TileSize);
				const float Share = (k & 1 ? Fx : 1 - Fx) * (k >> 1 ? Fy : 1 - Fy);
				for (int32 c = 0; c < 3; ++c)
					Sum[c] += Share * From[c];
				Weight += Share;
			}
			if (Weight < 0.5f)
				continue;
			for (int32 c = 0; c < 3; ++c)
				To[c] = static_cast<uint8>(Sum[c] / Weight + 0.5f);
			To[3] = Shows(To, Place);
		}
	});
	for (int32 Mip = 1; Mip < UE_ARRAY_COUNT(Pixels); ++Mip)
	{
		const int64 Small = Size >> Mip;
		Pixels[Mip].SetNumUninitialized(4 * Small * Small);
		for (int64 Y = 0; Y < Small; ++Y)
			for (int64 X = 0; X < Small; ++X)
				for (int64 c = 0; c < 4; ++c)
				{
					const uint8* From = Pixels[Mip - 1].GetData() + 4 * (2 * Y * 2 * Small + 2 * X) + c;
					Pixels[Mip][4 * (Y * Small + X) + c] = static_cast<uint8>((From[0] + From[4] + From[8 * Small] + From[8 * Small + 4] + 2) / 4);
				}
	}
}

void UImpactImagery::Show(const FVector& Out, bool bOn)
{
	const double Now = FPlatformTime::Seconds();
	if (!Next.Equals(Out, 1e-9))
	{
		Next = Out;
		NextSince = Now;
	}
	const bool bMoved = !Middle.Equals(Next, 1e-9);
	bWanted = bOn;
	if (bOn && bMoved && Now - NextSince > 0.7)
	{
		Middle = Next;
		Loaded = 0;
		Failure = false;
		++Generation;
		Load(Levels - 1);
	}
	for (int32 i = 0; i < Levels; ++i)
		Shown[i] = !bOn || i < Levels - Usable ? 0.f : FMath::Min(1.f, Shown[i] + static_cast<float>(FApp::GetDeltaTime()) * 2);
}

double UImpactImagery::GetProgress() const
{
	return !IsLoading() ? 1 : (Loaded + (Missing && Needed ? 1 - static_cast<double>(*Missing) / Needed : 0)) / Levels;
}

void UImpactImagery::Load(int32 Level)
{
	const TSharedRef<FPicture> Picture = MakeShared<FPicture>();
	Picture->Relief = UImpactOcean::Relief();
	Picture->HalfM = HalfWidthM[Level];
	Picture->Middle = Middle;
	Picture->East = FVector::CrossProduct(FVector::UpVector, Middle).GetSafeNormal(1e-12, FVector::RightVector);
	Picture->North = FVector::CrossProduct(Middle, Picture->East);
	const double Shrink = FMath::Max(0.05, FMath::Sqrt(1 - Middle.Z * Middle.Z));
	const double Pixel = 2 * Picture->HalfM / FPicture::Size;
	Picture->Zoom = FMath::Clamp(FMath::CeilToInt32(FMath::Log2(UE_DOUBLE_TWO_PI * R * Shrink / 256 / Pixel) - 0.4), 0, 14);
	// The part of the map it needs, going round its edge. Longitudes are taken relative to the middle.
	for (;; --Picture->Zoom)
	{
		const int32 Around = 1 << Picture->Zoom;
		const FVector2D Centre = Picture->OnMap(Middle);
		FBox2D Box(ForceInit);
		for (int32 i = 0; i <= 16; ++i)
			for (int32 k = 0; k < 4; ++k)
			{
				const double Along = i / 8.0 - 1;
				FVector2D At = Picture->OnMap(k < 2 ? Picture->Out(Along, k ? 1 : -1) : Picture->Out(k == 2 ? 1 : -1, Along));
				At.X -= Around * FMath::RoundToDouble((At.X - Centre.X) / Around);
				Box += At;
			}
		Picture->Left = FMath::FloorToInt32(Box.Min.X);
		Picture->Wide = FMath::Min(Around, FMath::FloorToInt32(Box.Max.X) - Picture->Left + 1);
		Picture->Top = FMath::Clamp(FMath::FloorToInt32(Box.Min.Y), 0, Around - 1);
		Picture->High = FMath::Clamp(FMath::FloorToInt32(Box.Max.Y), 0, Around - 1) - Picture->Top + 1;
		if (Picture->Wide * Picture->High <= 170 || Picture->Zoom == 0)
			break;
	}
	Picture->Tiles.SetNum(Picture->Wide * Picture->High);
	Picture->Waiting = Picture->Tiles.Num();
	Needed = Picture->Tiles.Num();
	Missing = std::make_shared<std::atomic<int32>>(Needed);

	// Ready once the last tile is in: draw it on another thread and hand it back.
	const auto Arrived = [This = TWeakObjectPtr<UImpactImagery>(this), Picture, Level, Mine = Generation, Left = Missing](int32 Tile, const TArray<uint8>& File) {
		--*Left;
		if (FImpactWork::IsClosing())
			return;
		FImage Image;
		if (!File.IsEmpty() && FModuleManager::GetModuleChecked<IImageWrapperModule>("ImageWrapper").DecompressImage(File.GetData(), File.Num(), Image) &&
			Image.SizeX == FPicture::TileSize && Image.SizeY == FPicture::TileSize)
		{
			Image.ChangeFormat(ERawImageFormat::BGRA8, EGammaSpace::sRGB);
			Picture->Tiles[Tile] = MoveTemp(Image.RawData);
		}
		if (--Picture->Waiting > 0)
			return;
		Picture->Draw();
		AsyncTask(ENamedThreads::GameThread, [This, Picture, Level, Mine] {
			if (UImpactImagery* Imagery = This.Get(); Imagery && Imagery->Generation == Mine)
				Imagery->Finish(Level, Picture);
		});
	};
	const int32 Around = 1 << Picture->Zoom;
	FModuleManager::LoadModuleChecked<IImageWrapperModule>("ImageWrapper"); // on this thread, for the others
	for (int32 i = 0; i < Picture->Tiles.Num(); ++i)
	{
		const int32 X = (Picture->Left + i % Picture->Wide + 2 * Around) % Around, Y = Picture->Top + i / Picture->Wide;
		const FString Path = FPaths::ProjectSavedDir() / FString::Printf(TEXT("Map/%d/%d_%d.jpg"), Picture->Zoom, X, Y);
		const auto Fetch = [Arrived, Path, i, Zoom = Picture->Zoom, X, Y] {
			const TSharedRef<IHttpRequest> Request = FHttpModule::Get().CreateRequest();
			// Sentinel-2 cloudless 2016 by EOX, CC BY 4.0. See Art/Source/CREDITS.md.
			Request->SetURL(FString::Printf(TEXT("https://tiles.maps.eox.at/wmts/1.0.0/s2cloudless_3857/default/g/%d/%d/%d.jpg"), Zoom, Y, X));
			Request->SetHeader(TEXT("User-Agent"), TEXT("Impactor/1.0"));
			Request->SetTimeout(20);
			Request->OnProcessRequestComplete().BindLambda([Arrived, Path, i](FHttpRequestPtr, FHttpResponsePtr Reply, bool bDone) {
				if (FImpactWork::IsClosing())
					return;
				TArray<uint8> File;
				if (bDone && Reply && Reply->GetResponseCode() == 200)
					File = Reply->GetContent();
				FImpactWork::Start([Arrived, Path, i, File = MoveTemp(File)] {
					if (!File.IsEmpty())
						FFileHelper::SaveArrayToFile(File, *Path);
					Arrived(i, File);
				});
			});
			Request->ProcessRequest();
		};
		FImpactWork::Start([Arrived, Path, i, Fetch] {
			TArray<uint8> File;
			if (IFileManager::Get().FileExists(*Path) && FFileHelper::LoadFileToArray(File, *Path))
				Arrived(i, File);
			else
				AsyncTask(ENamedThreads::GameThread, Fetch);
		});
	}
}

void UImpactImagery::Finish(int32 Level, TSharedRef<FPicture> Picture)
{
	if (!Picture->Tiles.ContainsByPredicate([](const TArray64<uint8>& Tile) { return !Tile.IsEmpty(); }))
	{
		Failure = true; // no connection, or no pictures of this place
		return;
	}
	UTexture2D* Texture = UTexture2D::CreateTransient(FPicture::Size, FPicture::Size, PF_B8G8R8A8);
	FTexturePlatformData* Data = Texture->GetPlatformData();
	for (int32 Mip = 1; Mip < UE_ARRAY_COUNT(Picture->Pixels); ++Mip)
	{
		FTexture2DMipMap* Smaller = new FTexture2DMipMap(FPicture::Size >> Mip, FPicture::Size >> Mip, 1);
		Data->Mips.Add(Smaller);
		Smaller->BulkData.Lock(LOCK_READ_WRITE);
		Smaller->BulkData.Realloc(Picture->Pixels[Mip].Num());
		Smaller->BulkData.Unlock();
	}
	for (int32 Mip = 0; Mip < UE_ARRAY_COUNT(Picture->Pixels); ++Mip)
	{
		FByteBulkData& Bulk = Data->Mips[Mip].BulkData;
		FMemory::Memcpy(Bulk.Lock(LOCK_READ_WRITE), Picture->Pixels[Mip].GetData(), Picture->Pixels[Mip].Num());
		Bulk.Unlock();
	}
	Texture->SRGB = true;
	Texture->AddressX = Texture->AddressY = TA_Clamp;
	Texture->Filter = TF_Trilinear;
	Texture->NeverStream = true;
	Texture->UpdateResource();
	Textures[Level] = Texture;
	if (Level == Levels - 1)
	{
		ShownAt = Middle;
		Usable = 0;
	}
	Shown[Level] = 0;
	++Usable;
	++Loaded;
	if (Level > 0)
		Load(Level - 1);
}

void UImpactImagery::Apply(UMaterialInstanceDynamic* Material, TFunctionRef<FVector(const FVector&)> FromEarth) const
{
	static const FName Names[Levels] = {TEXT("Near0"), TEXT("Near1"), TEXT("Near2")};
	for (int32 i = 0; i < Levels; ++i)
		if (Textures[i])
			Material->SetTextureParameterValue(Names[i], Textures[i]);
	const FVector East = FVector::CrossProduct(FVector::UpVector, ShownAt).GetSafeNormal(1e-12, FVector::RightVector);
	Material->SetVectorParameterValue(TEXT("Sharp"), FLinearColor(Shown[0], Shown[1], Shown[2], 0));
	Material->SetVectorParameterValue(TEXT("SharpAt"), FLinearColor(FromEarth(ShownAt) * R - FVector(0, 0, R)));
	Material->SetVectorParameterValue(TEXT("SharpEast"), FLinearColor(FromEarth(East)));
	Material->SetVectorParameterValue(TEXT("SharpNorth"), FLinearColor(FromEarth(FVector::CrossProduct(ShownAt, East))));
}
