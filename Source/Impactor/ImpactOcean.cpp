#include "ImpactOcean.h"
#include "ImpactBake.h"
#include "ImpactCore/Bake.h"
#include "ImpactCore/Veil.h"

#include "ImpactPace.h"
#include "ImpactWork.h"

#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CoreDelegates.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
std::shared_ptr<const impact::Relief> LoadedRelief;
std::atomic<bool> bReliefReady{false};

// Large ports, spread around the oceans.
struct FPort
{
	const TCHAR* Name;
	double LatitudeDeg, LongitudeDeg;
};
constexpr FPort Ports[] = {{TEXT("New York"), 40.6, -74.0}, {TEXT("Miami"), 25.8, -80.1}, {TEXT("Rio de Janeiro"), -23.0, -43.2}, {TEXT("Lisbon"), 38.7, -9.4}, {TEXT("Reykjavik"), 64.2, -22.0}, {TEXT("Lagos"), 6.4, 3.4},
	{TEXT("Cape Town"), -33.9, 18.4}, {TEXT("Mumbai"), 19.0, 72.8}, {TEXT("Singapore"), 1.25, 103.8}, {TEXT("Hong Kong"), 22.2, 114.2}, {TEXT("Tokyo"), 35.5, 139.8}, {TEXT("Sydney"), -33.9, 151.3}, {TEXT("Honolulu"), 21.3, -157.9},
	{TEXT("San Francisco"), 37.8, -122.5}, {TEXT("Lima"), -12.1, -77.1}};
} // namespace

void UImpactOcean::Load()
{
	static bool bAsked = false;
	if (bAsked)
		return;
	bAsked = true;
	if (PLATFORM_IOS || FImpactPace::Size() < 2)
		impact::Sea::setChartCacheBytes(8 * 1024 * 1024);
	FCoreDelegates::GetMemoryTrimDelegate().AddStatic(&impact::Sea::clearChartCache);
	FImpactWork::Start([] {
		TArray<uint8> Raw;
		const FString Path = FPaths::ProjectContentDir() / TEXT("Data/Relief.bin");
		std::optional<impact::Relief> Read;
		if (FFileHelper::LoadFileToArray(Raw, *Path))
			Read = impact::Relief::read(Raw.GetData(), Raw.Num());
		if (!Read)
		{
			UE_LOG(LogTemp, Error, TEXT("Missing or damaged %s. Run Art/relief.py."), *Path);
			return;
		}
		LoadedRelief = std::make_shared<const impact::Relief>(std::move(*Read));
		bReliefReady = true;
	});
}

std::shared_ptr<const impact::Relief> UImpactOcean::Relief() { return bReliefReady ? LoadedRelief : nullptr; }

double UImpactOcean::DepthAt(double LatitudeDeg, double LongitudeDeg)
{
	const std::shared_ptr<const impact::Relief> Floor = Relief();
	return Floor ? DepthOn(*Floor, LatitudeDeg, LongitudeDeg) : 0;
}

double UImpactOcean::DepthOn(const impact::Relief& Floor, double LatitudeDeg, double LongitudeDeg)
{
	const impact::Place Here = Floor.at(LatitudeDeg, LongitudeDeg);
	return Here.ocean ? FMath::Clamp(FMath::RoundToDouble(-Here.heightM / 10) * 10, 10.0, 11000.0) : 0; // the map is no finer
}

// Anything that lands in the sea. From land, only a blast strong enough to move it: below some 10,000 megatons that
// comes to centimetres.
bool UImpactOcean::CanRaise(const impact::Simulation& Impact)
{
	const impact::Summary& S = Impact.summary();
	return !impact::seaBoilsAway(S.entryEnergyJ) && ((S.outcome == impact::Outcome::Crater && Impact.scenario().waterDepthM > 0) || S.entryEnergyMt > 1e4);
}

void UImpactOcean::Stop()
{
	// Ending it waits for the step under way, so leave that to another thread.
	if (Sea)
	{
		Sea->cancel();
		FImpactWork::Start([Old = MoveTemp(Sea)]() mutable { Old.reset(); });
	}
	Sea = nullptr;
	Loading = {};
	Known.Reset();
	AskedSeconds = -1;
	DrawnSeconds = -1;
	bShown = bHasPicture = false;
	CrestSeconds = 0;
	bStarted = bCheckedKey = bBakeHit = bSaved = false;
}

void UImpactOcean::BeginDestroy()
{
	if (Sea)
		Sea->cancel();
	Sea = nullptr;
	Loading = {};
	Super::BeginDestroy();
}

void UImpactOcean::Follow(const FCause& Cause, bool bImmediate)
{
	const double Clock = FPlatformTime::Seconds();
	if ((Cause.Impact != nullptr) != (Now.Impact != nullptr) || Cause.Number != Now.Number || Cause.LatitudeDeg != Now.LatitudeDeg || Cause.LongitudeDeg != Now.LongitudeDeg || Cause.Air != Now.Air || Cause.Quake != Now.Quake || Cause.FluidDetail != Now.FluidDetail)
	{
		Now = Cause;
		Since = Clock;
		Stop();
	}
	const auto StartLive = [&] {
		bSaved = false;
		if (Cause.Quake)
			Sea = std::make_shared<impact::Sea>(impact::Scenario(), Now.LatitudeDeg, Now.LongitudeDeg, Relief(), Cause.Quake->sea(), ActiveSettings);
		else
		{
			const impact::SeaSource Source = impact::SeaSource::fromLaws(*Cause.Impact, Now.Air);
			Sea = std::make_shared<impact::Sea>(Cause.Impact->scenario(), Now.LatitudeDeg, Now.LongitudeDeg, Relief(), Source, ActiveSettings);
		}
	};
	if (!bStarted && (Cause.Impact || Cause.Quake) && Relief())
	{
		if (!bCheckedKey)
		{
			bCheckedKey = true;
			ActiveSettings = impact::SeaSettings{};
			if (Cause.Quake)
			{
				ActiveSettings.columns = PLATFORM_IOS ? 1152 : 2304; // the finer one agrees better with what was measured on coasts. See Docs/QUAKES.md
				ActiveKey = impact::BakeStore::seaQuakeKey(Cause.Quake->scenario(), Now.LatitudeDeg, Now.LongitudeDeg, Cause.Quake->onKnownPlate(), ActiveSettings.columns, ActiveSettings.hours);
			}
			else
			{
				const impact::SeaSource Source = impact::SeaSource::fromLaws(*Cause.Impact, Now.Air);
				ActiveSettings.columns = impact::SeaSettings::columnsFor(Source);
				ActiveKey = impact::BakeStore::seaRockKey(Cause.Impact->scenario(), Now.LatitudeDeg, Now.LongitudeDeg, ActiveSettings.columns, Now.Air ? Now.FluidDetail : 0.0, ActiveSettings.hours);
			}
			bBakeHit = impact::BakeStore::global().has(ActiveKey);
		}
		if (bBakeHit)
		{
			bStarted = true;
			const impact::Scenario Sc = Cause.Impact ? Cause.Impact->scenario() : impact::Scenario();
			Loading = FImpactWork::Start([Key = ActiveKey, Sc, Lat = Now.LatitudeDeg, Lon = Now.LongitudeDeg, Floor = Relief(), Settings = ActiveSettings] {
				return impact::BakeStore::global().loadSea(Key, Sc, Lat, Lon, Floor, Settings);
			});
		}
		else if (bImmediate || Clock - Since > 0.5)
		{
			bStarted = true;
			StartLive();
		}
	}
	if (Loading.IsValid() && Loading.IsReady())
	{
		std::shared_ptr<impact::Sea> Loaded = Loading.Consume();
		if (Loaded)
		{
			Sea = MoveTemp(Loaded);
			bSaved = true;
		}
		else if ((Cause.Impact || Cause.Quake) && Relief())
			StartLive();
	}

	if (Asking.IsValid() && Asking.IsReady())
	{
		TArray<FPlace> Answer = Asking.Consume();
		if (Sea && AskedSeconds >= 0)
			Known = MoveTemp(Answer);
	}
	if (!Sea)
		return;
	const impact::SeaProgress P = Sea->progress();
	if (P.finished && !bSaved)
	{
		bSaved = true;
		if (ImpactBake::CanCache() && !impact::BakeStore::global().hasInReadOnly(ActiveKey))
			ImpactBake::SaveAsync([Key = ActiveKey, Saved = Sea] { impact::BakeStore::global().saveSea(Key, *Saved, 3); });
	}
	if (Asking.IsValid())
		return;
	if (P.seconds > 0 && (HomeAt != AskedHome || TownsAt != AskedTowns || (P.seconds != AskedSeconds && (P.finished || Clock - AskedAt > 1))))
	{
		AskedHome = HomeAt;
		AskedTowns = TownsAt;
		AskedSeconds = P.seconds;
		AskedAt = Clock;
		Asking = FImpactWork::Start([Of = Sea, Mine = HomeAt, Others = TownsAt] {
			TArray<FPlace> Out;
			for (const FPort& Port : Ports)
				Out.Add({Port.Name, Port.LatitudeDeg, Port.LongitudeDeg, Of->at(Port.LatitudeDeg, Port.LongitudeDeg)});
			for (const FVector2D& Town : Others)
				Out.Add({FString(), Town.X, Town.Y, Of->at(Town.X, Town.Y)});
			Out.Add({FString(), Mine.X, Mine.Y, Of->at(Mine.X, Mine.Y)});
			return Out;
		});
	}
}

void UImpactOcean::SetHome(double LatitudeDeg, double LongitudeDeg) { HomeAt = FVector2D(LatitudeDeg, LongitudeDeg); }

void UImpactOcean::SetTowns(const TArray<FVector2D>& At) { TownsAt = At; }

const impact::SeaAt* UImpactOcean::At(double LatitudeDeg, double LongitudeDeg) const
{
	const FPlace* One = Known.FindByPredicate([=](const FPlace& P) { return P.LatitudeDeg == LatitudeDeg && P.LongitudeDeg == LongitudeDeg; });
	return One ? &One->Sea : nullptr;
}

void UImpactOcean::Show(double Seconds, bool bOn)
{
	bShown = bOn && Sea && Seconds > 0 && bHasPicture;
	WantedSeconds = Seconds;
	if (Drawing.IsValid() && Drawing.IsReady())
	{
		const FPicture Picture = Drawing.Consume();
		if (DrawingOf == Sea && Sea)
		{
			const auto Fill = [](TObjectPtr<UTexture2D>& Texture, const auto& Pixels, EPixelFormat Format, TextureCompressionSettings Kind, TextureFilter Filter) {
				if (!Texture)
				{
					Texture = UTexture2D::CreateTransient(Columns, Rows, Format);
					Texture->SRGB = false;
					Texture->CompressionSettings = Kind;
					Texture->Filter = Filter;
					Texture->AddressX = TA_Wrap;
					Texture->AddressY = TA_Clamp;
					Texture->NeverStream = true;
					Texture->UpdateResource();
				}
				const uint32 Each = Pixels.GetTypeSize();
				uint8* Copy = static_cast<uint8*>(FMemory::Malloc(Pixels.Num() * Each));
				FMemory::Memcpy(Copy, Pixels.GetData(), Pixels.Num() * Each);
				Texture->UpdateTextureRegions(0, 1, new FUpdateTextureRegion2D(0, 0, 0, 0, Columns, Rows), Columns * Each, Each, Copy, [](uint8* Data, const FUpdateTextureRegion2D* Regions) {
					FMemory::Free(Data);
					delete Regions;
				});
			};
			Fill(Heights, Picture.Heights, PF_R16F, TC_HalfFloat, TF_Bilinear);
			if (!Picture.Crest.IsEmpty())
			{
				Fill(Crests, Picture.Crest, PF_G32R32F, TC_HDR_F32, TF_Nearest);
				CrestSeconds = Picture.CrestSeconds;
			}
			DrawnSeconds = DrawnKnownTo;
			bHasPicture = true;
		}
		DrawingOf = nullptr;
	}
	if (!bOn || !Sea || Seconds <= 0 || Drawing.IsValid() || Seconds == DrawnSeconds || Sea->progress().seconds <= 0)
		return;
	DrawingOf = Sea;
	DrawnKnownTo = Seconds <= Sea->progress().seconds || Sea->progress().finished ? Seconds : -0.5; // to be drawn again when it has got further
	const bool bCrest = CrestSeconds <= 0 && Sea->progress().craterWave == impact::CraterWave::Estimated;
	Drawing = FImpactWork::Start([Of = Sea, Seconds, bCrest] {
		std::vector<float> Metres;
		Of->heights(Seconds, Columns, Rows, Metres, false);
		FPicture Out;
		Out.Heights.SetNumUninitialized(static_cast<int32>(Metres.size()));
		for (int32 i = 0; i < Out.Heights.Num(); ++i)
			Out.Heights[i] = Metres[i];
		if (bCrest)
		{
			const impact::Sea::Crest Wave = Of->crest(Columns, Rows);
			Out.CrestSeconds = Wave.periodSeconds;
			Out.Crest.SetNumUninitialized(static_cast<int32>(Wave.seconds.size()));
			for (int32 i = 0; i < Out.Crest.Num(); ++i)
				Out.Crest[i] = FVector2f(Wave.seconds[i], Wave.metres[i]);
		}
		return Out;
	});
}

void UImpactOcean::Apply(UMaterialInstanceDynamic* Material) const
{
	if (Heights)
		Material->SetTextureParameterValue(TEXT("Waves"), Heights);
	if (Crests)
		Material->SetTextureParameterValue(TEXT("Crest"), Crests);
	Material->SetVectorParameterValue(TEXT("Tide"), FLinearColor(bShown ? 1.f : 0.f, static_cast<float>(CrestSeconds), static_cast<float>(WantedSeconds), 0));
}
