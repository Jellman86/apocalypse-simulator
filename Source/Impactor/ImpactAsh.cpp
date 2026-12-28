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

// Until the world is as warm as before, or the ash is down.
double AImpactScene::VolcanoEnd() const
{
	const FImpactVolcano::FKnown* Known = Mountain.Known();
	const double Ash = Mountain.Scenario().hours * 3600 + 3 * 86400;
	return Known && Known->Volcano->eruption.coldestWorld().best >= 0.03 ? FMath::Max(Ash, Known->Volcano->harmlessSeconds()) : Ash;
}

// Each second takes it a third further, so that the first minutes and the last years get as much room.
double AImpactScene::VolcanoRate() const { return Time < 0 ? 1 : FMath::RoundToDouble(FMath::Clamp(Time / 3, 15.0, EndTime() / 25)); }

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
	const double Later = FMath::SmoothStep(1.0, 12.0, Time / 86400 - Mountain.Scenario().hours / 24);
	const double Near = FMath::Min(FMath::Max(2.6 * High, 2.4 * Wide), Whole);
	Target = FMath::Lerp(FVector(0, 0, 0.45 * High), FVector(0, 0, -impact::kEarthRadiusM), FMath::Max(Later, FMath::SmoothStep(0.3, 1.0, Near / Whole)));
	return FMath::Lerp(Near, Whole, Later);
}

// The cloud over the volcano comes from its film. Further out, where the winds take it, the ash is a sheet, and what has
// fallen covers the ground.
void AImpactScene::UpdateVolcano(const FVector& Eye)
{
	const FImpactVolcano::FKnown* Known = Mountain.Known();
	const bool bRuns = Known && Setup == ESetup::None && Time > 0, bSeen = bRuns && !bFromAbove && !IsOverlayOn();
	Cloud->Use(Known ? Known->Film : nullptr);
	TArray<UImpactCloud::FStand, TInlineAllocator<1>> Stands;
	if (bSeen && bShowMushroom && Cloud->IsReady() && Time < Cloud->GetFilm()->frames.back().seconds)
	{
		UImpactCloud::FStand& S = Stands.AddDefaulted_GetRef();
		S.Seconds = Time;
		S.SkinK = impact::AshColumn::kMagmaK;
		S.bLasting = true;
	}
	Cloud->Show(Stands, -Sun->GetForwardVector(), GroundMaterial);

	constexpr int32 Rows = AshFall::kRings + 1, Columns = AshFall::kWays + 1, Texels = 96;
	Veil->SetVisibility(bSeen && bShowMushroom);
	if (bRuns)
	{
		const impact::Volcano& V = *Known->Volcano;
		const double Since = Time - 0.7 * Known->ClimbSeconds;
		const impact::Umbrella Flat(V.eruption, V.latitudeDeg);
		V.ash.veil(Since, Aloft);
		VeilPoints.SetNumUninitialized(Rows * Columns);
		VeilCover.SetNumUninitialized(Rows * Columns);
		TArray<uint8, TInlineAllocator<64>> Haze; // by latitude
		for (int32 i = 0; i <= 36; ++i)
			Haze.Add(static_cast<uint8>(FMath::RoundToInt32(255 * (1 - FMath::Exp(-V.eruption.hazeDepth(5 * i - 90, Time))))));
		for (int32 Row = 0; Row < Rows; ++Row)
			for (int32 Column = 0; Column < Columns; ++Column)
			{
				const double Metres = Row ? FMath::Min(AshFall::ringM(Row - 1), 0.999 * UE_DOUBLE_PI * impact::kEarthRadiusM) : 0;
				const double Bearing = UE_DOUBLE_TWO_PI * (Column % AshFall::kWays) / AshFall::kWays - FMath::DegreesToRadians(HeadingDeg);
				const double Angle = Metres / impact::kEarthRadiusM, Radius = impact::kEarthRadiusM + Flat.heightM;
				const FVector Out(FMath::Sin(Angle) * FMath::Cos(Bearing), FMath::Sin(Angle) * FMath::Sin(Bearing), FMath::Cos(Angle));
				float Deep = 0;
				if (Row)
					Deep = Aloft[(Row - 1) * AshFall::kWays + Column % AshFall::kWays];
				else for (int32 i = 0; i < AshFall::kWays; ++i)
					Deep += Aloft[i] / AshFall::kWays;
				const int32 At = Row * Columns + Column;
				VeilPoints[At] = (Out * Radius - FVector(0, 0, impact::kEarthRadiusM)) * 100;
				const double Latitude = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(ToEarth(Out).Z, -1.0, 1.0)));
				VeilCover[At] = FColor(Haze[FMath::RoundToInt32((Latitude + 90) / 5)], static_cast<uint8>(FMath::RoundToInt32(255 * FMath::Min(FMath::Log2(1 + Deep) / 16, 1.f))), 0, static_cast<uint8>(FMath::RoundToInt32(255 * (1 - FMath::Exp(-Deep)))));
			}
		Veil->UpdateMeshSection(0, VeilPoints, {}, {}, VeilCover, {});
		VeilMaterial->SetScalarParameterValue(TEXT("Spread"), static_cast<float>(FMath::Max(Flat.radiusM(Since), 20e3)));
		VeilMaterial->SetScalarParameterValue(TEXT("Below"), (Eye / 100 + FVector(0, 0, impact::kEarthRadiusM)).Size() < impact::kEarthRadiusM + Flat.heightM ? 1 : 0);
		VeilMaterial->SetVectorParameterValue(TEXT("SunDirection"), FLinearColor(-Sun->GetForwardVector()));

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
	// Somebody under it is in the dark. How much light a cloud lets through that swallows a little at every bounce: see M_Cloud.
	double Above = 0;
	if (bSeen && bLookFromHome)
	{
		const FVector2D Here = ObserverPlace();
		const double Ring = AshFall::ringAt(Known->Volcano->distanceM(Here.X, Here.Y));
		const FVector Out = ObserverOut();
		const double Turned = (FMath::Atan2(Out.Y, Out.X) + FMath::DegreesToRadians(HeadingDeg)) / UE_DOUBLE_TWO_PI * AshFall::kWays;
		Above = Aloft[FMath::Clamp(FMath::RoundToInt32(Ring), 0, AshFall::kRings - 1) * AshFall::kWays + (FMath::RoundToInt32(Turned) % AshFall::kWays + AshFall::kWays) % AshFall::kWays];
	}
	const double Through = 2 / (2 + 0.2 * Above) * FMath::Exp(-0.21 * Above);
	Sun->SetIntensity(static_cast<float>(5 * Through));
	if (bLookFromHome)
		SkyLight->SetIntensity(static_cast<float>(FMath::Max(Through, 0.002)));
}
