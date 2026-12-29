// The part of the scene that shows volcanoes.
#include "ImpactScene.h"

#include "ImpactCloud.h"
#include "ImpactPicture.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

using impact::AshFall;

void AImpactScene::LayVolcano(const impact::VolcanoScenario& Next)
{
	Mountain.Set(Next, LatitudeDeg, LongitudeDeg);
	bZonesOld = true;
	SetTime(Time);
}

void AImpactScene::SetVolcano(const impact::VolcanoScenario& Next, bool bRestart)
{
	if (!FImpactVolcano::Problem(Next).IsEmpty())
		return;
	const bool bAtEnd = Time >= EndTime() - 0.01;
	LayVolcano(Next);
	if (bRestart)
		Restart();
	else if (bAtEnd)
		SetTime(EndTime());
}

void AImpactScene::LoadVolcano(const impact::FamousEruption& Famous)
{
	SetEvent(EEvent::Volcano);
	LatitudeDeg = Famous.latitudeDeg;
	LongitudeDeg = Famous.longitudeDeg;
	SetVolcano(Famous.scenario, true);
}

const impact::VolcanoHere* AImpactScene::VolcanoAtHome() const
{
	const FImpactVolcano::FKnown* Known = Mountain.Known();
	const std::shared_ptr<const impact::Weather> Air = FImpactVolcano::Weather();
	if (!Known || !Air)
		return nullptr;
	const FVector2D Here = ObserverPlace();
	if (AshBy != Known->Of || !Here.Equals(AshAt, 1e-7))
	{
		AshBy = Known->Of;
		AshAt = Here;
		AshHere = impact::volcanoAt(Known->Volcano->eruption, Known->Volcano->ash, *Air, Known->Volcano->latitudeDeg, Known->Volcano->longitudeDeg, Here.X, Here.Y);
	}
	return &AshHere;
}

void AImpactScene::TickVolcano()
{
	// The sliders change the place without asking.
	if (Mountain.Place() != FVector2D(LatitudeDeg, LongitudeDeg))
		LayVolcano(impact::VolcanoScenario(Mountain.Scenario()));
	Mountain.Tick();
}

// Until the cold is lost in the weather, or the ash is down.
double AImpactScene::VolcanoEnd() const
{
	const FImpactVolcano::FKnown* Known = Mountain.Known();
	const double Ash = Mountain.Scenario().hours * 3600 + 3 * 86400;
	return Known && Known->Volcano->eruption.coldestWorld().best >= 0.03 ? FMath::Max3(Ash, Known->Volcano->harmlessSeconds(), Known->Volcano->eruption.coldestSeconds() + 30 * 86400) : Ash;
}

// Each second takes it a third further, so that the first minutes and the last years get as much room.
double AImpactScene::VolcanoRate() const { return Time < 0 ? 1 : FMath::RoundToDouble(FMath::Clamp(Time / 3, 15.0, EndTime() / 25)); }

double AImpactScene::VolcanoLater() const { return FMath::SmoothStep(1.0, 12.0, Time / 86400 - Mountain.Scenario().hours / 24); }

// As far apart as the ash is worked out, but never so far that the sheet would cut through the ground between two of them.
const TArray<double>& AImpactScene::VeilRings()
{
	static const TArray<double> Rings = [] {
		constexpr double Longest = 400e3, Last = 0.999 * UE_DOUBLE_PI * impact::kEarthRadiusM;
		TArray<double> Out{0};
		for (int32 i = 0; i < AshFall::kRings && Out.Last() < Last; ++i)
		{
			const double From = Out.Last(), To = FMath::Min(AshFall::ringM(i), Last);
			const int32 Steps = FMath::Max(1, FMath::CeilToInt32((To - From) / Longest));
			for (int32 k = 1; k <= Steps; ++k)
				Out.Add(FMath::Lerp(From, To, static_cast<double>(k) / Steps));
		}
		return Out;
	}();
	return Rings;
}

double AImpactScene::AshOver(const FVector& Out) const
{
	if (Aloft.empty())
		return 0;
	const double Metres = FMath::Acos(FMath::Clamp(Out.Z, -1.0, 1.0)) * impact::kEarthRadiusM;
	const double Turned = (FMath::Atan2(Out.Y, Out.X) + FMath::DegreesToRadians(HeadingDeg)) / UE_DOUBLE_TWO_PI * AshFall::kWays;
	const int32 Ring = FMath::Clamp(FMath::RoundToInt32(AshFall::ringAt(Metres)), 0, AshFall::kRings - 1), Column = (FMath::RoundToInt32(Turned) % AshFall::kWays + AshFall::kWays) % AshFall::kWays;
	return Aloft[Ring * AshFall::kWays + Column];
}

// Whether the ash is between somebody who looks from here and a place on the ground, both from the centre of the Earth.
bool AImpactScene::IsUnderAsh(const FVector& From, const FVector& Place) const
{
	if (!Veil->IsVisible() || !Mountain.Known())
		return false;
	const impact::Volcano& V = *Mountain.Known()->Volcano;
	const impact::Umbrella Flat(V.eruption, V.latitudeDeg);
	const double High = impact::kEarthRadiusM + Flat.heightM;
	if (From.Size() < High)
		return false;
	const FVector Ray = Place - From;
	const double A = Ray.SizeSquared(), B = FVector::DotProduct(From, Ray), C = From.SizeSquared() - High * High;
	const FVector Out = (From + Ray * ((-B - FMath::Sqrt(FMath::Max(B * B - A * C, 0.0))) / A)).GetSafeNormal();
	const bool bFilm = Time < Mountain.Scenario().hours * 3600 && Out.Z > FMath::Cos(1.1 * Flat.radiusM(Time) / impact::kEarthRadiusM);
	return bFilm || AshOver(Out) > 1;
}

// Follows the cloud as it spreads, until there is only the haze around the whole Earth.
double AImpactScene::VolcanoDistance(FVector& Target) const
{
	const FImpactVolcano::FKnown* Known = Mountain.Known();
	constexpr double Whole = 2.9 * impact::kEarthRadiusM;
	double High = 25e3, Wide = 25e3;
	if (Known && Known->Film && !Known->Film->frames.empty())
	{
		const impact::CloudFilm::Frame Picture = Known->Film->between(Known->Film->frameAt(FMath::Max(Time, Known->ClimbSeconds)));
		High = Picture.cloudTopM, Wide = Picture.cloudRadiusM;
	}
	const double Later = VolcanoLater();
	const double Near = FMath::Min(FMath::Max(2.6 * High, 3 * Wide), Whole);
	Target = FMath::Lerp(FVector(0, 0, 0.45 * High), FVector(0, 0, -impact::kEarthRadiusM), FMath::Max(Later, FMath::SmoothStep(0.3, 1.0, Near / Whole)));
	return FMath::Lerp(Near, Whole, Later);
}

// The cloud over the volcano comes from its film. Further out, where the winds take it, the ash is a sheet, and what has
// fallen covers the ground.
void AImpactScene::UpdateVolcano(const FVector& Eye)
{
	const FImpactVolcano::FKnown* Known = Mountain.Known();
	const bool bRuns = Known && Setup == ESetup::None && Time > 0, bSeen = bRuns && !bFromAbove && !IsOverlayOn();
	// Somebody under it is in the dark, but for what comes from the open sky beyond its edge.
	impact::AshFall::Daylight Light;
	if (bSeen && bLookFromHome)
	{
		const FVector2D Here = ObserverPlace();
		Light = Known->Volcano->ash.daylight(Here.X, Here.Y, Time - 0.7 * Known->ClimbSeconds);
	}
	// How bright the whole sky is there. Without sunshine that is all there is.
	const double Around = FMath::Clamp(Light.all() / 0.15, 0.0, 1.0), Aside = Around * (bHours ? FMath::Min(DaytimeAtHome().Sun * Opened, 30.0) : 1.0);
	UnderAsh = bSeen && bLookFromHome ? Light.all() : 1;
	Cloud->Use(Known ? Known->Film : nullptr);
	TArray<UImpactCloud::FStand, TInlineAllocator<1>> Stands;
	if (bSeen && bShowMushroom && Cloud->IsReady() && Time < Cloud->GetFilm()->frames.back().seconds)
	{
		UImpactCloud::FStand& S = Stands.AddDefaulted_GetRef();
		S.Seconds = Time;
		S.SkinK = impact::AshColumn::kMagmaK;
		S.bLasting = true;
		// Once nothing new comes up, the winds pull it apart: from then on it is the sheet that drifts with them. How fast one takes over is drawn.
		const double Feeds = Mountain.Scenario().hours * 3600;
		S.Share = 1 - FMath::SmoothStep(Feeds, 1.2 * Feeds, Time);
		if (bLookFromHome)
			S.Aside = Aside;
		// Grains of ash that rub against each other make lightning for as long as the eruption lasts. When and where it strikes is drawn. In
		// the dark it dazzles, but not by all that the eyes have got used to.
		if (bPlaying && Time > 15 && Time < Mountain.Scenario().hours * 3600)
		{
			constexpr double Every = 0.45, Lasts = 0.28;
			const double Clock = FMath::Fmod(FPlatformTime::Seconds(), 1e5), Since = FMath::Fmod(Clock, Every);
			const FRandomStream Dice(static_cast<int32>(Clock / Every) * 7919);
			const float Chance = Dice.FRand(), Toward = Dice.FRandRange(0.f, UE_TWO_PI), Start = Dice.FRandRange(0.3f, 0.62f), Long = Dice.FRandRange(0.12f, 0.28f);
			if (Chance < 0.6 && Since < Lasts)
			{
				S.Bolt = FVector4(Toward, Start, FMath::Min(Long, Start - 0.04f), FMath::Pow(2, -0.8 * FMath::Max(EyeStops, 0.0)) * (Since < 0.06 || (Since > 0.11 && Since < 0.17) ? 1 : 0.45));
				S.BoltSeed = 10 * Chance + 3 * Toward;
			}
		}
		bFlashing = S.Bolt.W > 0;
	}
	Cloud->Show(Stands, ToLight(true), GroundMaterial);

	constexpr int32 Columns = AshFall::kWays + 1, Texels = 96;
	const int32 Rows = VeilRings().Num();
	Veil->SetVisibility(bSeen && bShowMushroom);
	if (bRuns)
	{
		const impact::Volcano& V = *Known->Volcano;
		const double Since = Time - 0.7 * Known->ClimbSeconds;
		const impact::Umbrella Flat(V.eruption, V.latitudeDeg);
		V.ash.veil(Since, Aloft);
		VeilPoints.SetNumUninitialized(Rows * Columns);
		VeilCover.SetNumUninitialized(Rows * Columns);
		// At first the cloud spreads faster than any wind and hides the sheet. All that would show is how coarse that is still.
		const float Drifts = static_cast<float>(FMath::SmoothStep(0.1, 0.6, Time / (Mountain.Scenario().hours * 3600)));
		TArray<uint8, TInlineAllocator<64>> Dimmed; // by latitude
		for (int32 i = 0; i <= 36; ++i)
			Dimmed.Add(static_cast<uint8>(FMath::RoundToInt32(255 * (1 - FMath::Exp(-V.eruption.hazeDepth(5 * i - 90, Time))))));
		for (int32 Row = 0; Row < Rows; ++Row)
		{
			const double Metres = VeilRings()[Row], Ring = FMath::Clamp(AshFall::ringAt(FMath::Max(Metres, 1.0)), 0.0, AshFall::kRings - 1.001);
			const int32 Inner = FMath::FloorToInt32(Ring);
			for (int32 Column = 0; Column < Columns; ++Column)
			{
				const double Bearing = UE_DOUBLE_TWO_PI * (Column % AshFall::kWays) / AshFall::kWays - FMath::DegreesToRadians(HeadingDeg);
				const double Angle = Metres / impact::kEarthRadiusM, Radius = impact::kEarthRadiusM + Flat.heightM;
				const FVector Out(FMath::Sin(Angle) * FMath::Cos(Bearing), FMath::Sin(Angle) * FMath::Sin(Bearing), FMath::Cos(Angle));
				float Deep = 0;
				if (Row)
					Deep = FMath::Lerp(Aloft[Inner * AshFall::kWays + Column % AshFall::kWays], Aloft[(Inner + 1) * AshFall::kWays + Column % AshFall::kWays], static_cast<float>(Ring - Inner));
				else for (int32 i = 0; i < AshFall::kWays; ++i)
					Deep += Aloft[i] / AshFall::kWays;
				Deep *= Drifts;
				const int32 At = Row * Columns + Column;
				VeilPoints[At] = (Out * Radius - FVector(0, 0, impact::kEarthRadiusM)) * 100;
				const double Latitude = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(ToEarth(Out).Z, -1.0, 1.0)));
				VeilCover[At] = FColor(Dimmed[FMath::RoundToInt32((Latitude + 90) / 5)], static_cast<uint8>(FMath::RoundToInt32(255 * FMath::Min(FMath::Log2(1 + Deep) / 16, 1.f))), 0, static_cast<uint8>(FMath::RoundToInt32(255 * (1 - FMath::Exp(-Deep)))));
			}
		}
		Veil->UpdateMeshSection(0, VeilPoints, {}, {}, VeilCover, {});
		VeilMaterial->SetScalarParameterValue(TEXT("Spread"), static_cast<float>(FMath::Max(Flat.radiusM(Since), 20e3)));
		// From above it hides what is left of the cloud that the film shows, but for the top of the column. From below it is the other way round.
		const bool bBelow = (Eye / 100 + FVector(0, 0, impact::kEarthRadiusM)).Size() < impact::kEarthRadiusM + Flat.heightM;
		VeilMaterial->SetScalarParameterValue(TEXT("Below"), bBelow ? 1 : 0);
		VeilMaterial->SetScalarParameterValue(TEXT("Hole"), Stands.IsEmpty() ? 0.f : static_cast<float>(0.8 * Stands[0].Share * Cloud->GetFilm()->between(Cloud->GetFilm()->frameAt(Time)).smokeRadiusM));
		if (Veil->TranslucencySortPriority != (bBelow ? -1 : 1))
			Veil->SetTranslucentSortPriority(bBelow ? -1 : 1);
		VeilMaterial->SetScalarParameterValue(TEXT("Aside"), static_cast<float>(bLookFromHome ? Aside : 0.0));
		VeilMaterial->SetVectorParameterValue(TEXT("SunDirection"), FLinearColor(ToLight(true)));

		// How much of the ground it hides: a layer as deep as one of its grains is wide leaves a third of it to be seen.
		if (LaidBy != Known->Of || FMath::Abs(FMath::Loge(FMath::Max(Time, 1.0) / FMath::Max(LaidAt, 1.0))) > 0.02)
		{
			LaidBy = Known->Of, LaidAt = Time;
			constexpr double Grain = 2e-4 * AshFall::kDensity; // kg/m2
			TArray<FFloat16> Cover;
			Cover.SetNumUninitialized(2 * Texels * AshFall::kWays);
			const double FlowsM = V.flowsM() * FMath::Min(1.0, FMath::Sqrt(FMath::Max(Since, 0.0) / (0.5 * V.eruption.scenario().hours * 3600)));
			for (int32 Row = 0; Row < Texels; ++Row)
				for (int32 Column = 0; Column < AshFall::kWays; ++Column)
				{
					const double Metres = 2000 * (FMath::Pow(1 + 2.1e7 / 2000, static_cast<double>(Row) / (Texels - 1)) - 1);
					const double Angle = FMath::Min(Metres / impact::kEarthRadiusM, UE_DOUBLE_PI), Turn = UE_DOUBLE_TWO_PI * Column / AshFall::kWays;
					const FVector2D Place = PlaceOf(ToEarth(FVector(FMath::Sin(Angle) * FMath::Cos(Turn), FMath::Sin(Angle) * FMath::Sin(Turn), FMath::Cos(Angle))));
					const double Land = Metres < FlowsM ? 1 : 1 - FMath::Exp(-V.ash.kgPerM2(Place.X, Place.Y, FMath::Max(Since, 0.0)).best / Grain);
					Cover[2 * (Row * AshFall::kWays + Column)] = static_cast<float>(Land), Cover[2 * (Row * AshFall::kWays + Column) + 1] = 0.f; // it sinks in the sea
				}
			ImpactPicture::Send(Laid, Cover);
		}
	}
	GroundMaterial->SetTextureParameterValue(TEXT("Buried"), Laid);
	GroundMaterial->SetVectorParameterValue(TEXT("Dusty"), FLinearColor(1, 0, 0, 0));
	if (bSeen)
		GroundMaterial->SetVectorParameterValue(TEXT("Look"), FLinearColor(bShowPlaces ? 1.f : 0.f, 0, 0, AshFall::kWays));
	Sun->SetIntensity(static_cast<float>(5 * FMath::Max(Light.horizon, Light.through)));
	Daylight->SetIntensity(static_cast<float>(5 * Light.through));
	Cloud->Sunlit = bLookFromHome ? Light.through : 1;
	if (bLookFromHome)
	{
		SkyLight->SetIntensity(static_cast<float>(FMath::Clamp(Around / FMath::Max3(Light.horizon, Light.through, 1e-6), 1e-4, 1.0))); // of a sky that is dimmer already
		// Eyes get used to the dark, but not all the way. The square root is our own.
		if (!HasHours()) // or UpdateHours does it
			EyeStops = FMath::Log2(FMath::Clamp(1 / FMath::Sqrt(FMath::Max3(Light.all(), 0.1 * Light.horizon, 1e-9)), 1.0, 30.0));
	}
}
