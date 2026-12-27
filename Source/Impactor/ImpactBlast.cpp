#include "ImpactBlast.h"

#include "ImpactWork.h"

#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
// Directions from ahead round to behind, and distances from ground zero to the far side of Earth, closer together near
// the middle. The ground's code in Art/materials.py has the same numbers.
constexpr int32 Columns = 64, Rows = 256;
constexpr double InnerM = 2000, FurthestM = 2.1e7, SoundMps = 340;

// Everything that has a say in how it bursts.
bool Same(const impact::Scenario& A, const impact::Scenario& B)
{
	return A.diameterM == B.diameterM && A.densityKgM3 == B.densityKgM3 && A.speedMps == B.speedMps && A.angleDeg == B.angleDeg && A.strengthPa == B.strengthPa;
}
} // namespace

void UImpactBlast::Stop()
{
	// Ending it waits for the step under way, so leave that to another thread.
	if (Run)
	{
		Run->cancel();
		FImpactWork::Start([Old = MoveTemp(Run)]() mutable { Old.reset(); });
	}
	Run = nullptr;
	bDone = false;
}

void UImpactBlast::BeginDestroy()
{
	if (Run)
		Run->cancel();
	Run = nullptr;
	Super::BeginDestroy();
}

bool UImpactBlast::Follow(impact::Simulation& Impact, uint32 Number, bool bMayStart)
{
	const double Clock = FPlatformTime::Seconds();
	if (Number != Now)
	{
		Now = Number;
		Since = Clock;
		Stop();
	}
	if (bDone || !impact::BlastRun::suits(Impact))
		return false;
	if (!Run)
	{
		if (const FResult* Known = Results.FindByPredicate([&](const FResult& R) { return Same(R.Of, Impact.scenario()); }))
		{
			Impact.use(Known->Map);
			bDone = true;
			return true;
		}
		if (bMayStart && Clock - Since > 0.5)
			Run = std::make_shared<impact::BlastRun>(Impact.scenario());
		return false;
	}
	const bool bFinished = Run->progress().finished;
	const std::shared_ptr<const impact::BlastMap> Map = Run->map();
	const bool bNew = Map && Map.get() != Impact.simulatedBlast();
	if (bNew)
		Impact.use(Map);
	if (bFinished)
	{
		constexpr int32 Most = 12;
		if (Results.Num() == Most)
			Results.RemoveAt(0);
		Results.Add({Impact.scenario(), Map});
		Stop();
		bDone = true;
	}
	return bNew;
}

void UImpactBlast::Apply(UMaterialInstanceDynamic* Material, const impact::Simulation& Impact, double Seconds, bool bOn)
{
	if (bOn && (!Picture || Drawn != Now || DrawnMap != Impact.simulatedBlast()))
	{
		Drawn = Now;
		DrawnMap = Impact.simulatedBlast();
		if (!Picture)
		{
			Picture = UTexture2D::CreateTransient(Columns, Rows, PF_G16R16F);
			Picture->SRGB = false;
			Picture->CompressionSettings = TC_HDR;
			Picture->Filter = TF_Bilinear;
			Picture->AddressX = TA_Clamp;
			Picture->AddressY = TA_Clamp;
			Picture->NeverStream = true;
			Picture->UpdateResource();
		}
		// The logarithm of the pressure, and how much later the blast comes than sound along the ground would.
		FFloat16* Copy = static_cast<FFloat16*>(FMemory::Malloc(Columns * Rows * 2 * sizeof(FFloat16)));
		for (int32 Row = 0; Row < Rows; ++Row)
		{
			const double Metres = InnerM * (FMath::Pow(1 + FurthestM / InnerM, static_cast<double>(Row) / (Rows - 1)) - 1);
			for (int32 Column = 0; Column < Columns; ++Column)
			{
				const double Bearing = UE_DOUBLE_PI * Column / (Columns - 1);
				Copy[2 * (Row * Columns + Column)] = static_cast<float>(FMath::Loge(FMath::Max(Impact.overpressureAt(Metres, Bearing), 1e-3)));
				Copy[2 * (Row * Columns + Column) + 1] = static_cast<float>(Impact.blastArrival(Metres, Bearing) - Metres / SoundMps);
			}
		}
		FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, Columns, Rows);
		Picture->UpdateTextureRegions(0, 1, Region, Columns * 2 * sizeof(FFloat16), 2 * sizeof(FFloat16), reinterpret_cast<uint8*>(Copy), [](uint8* Data, const FUpdateTextureRegion2D* Regions) {
			FMemory::Free(Data);
			delete Regions;
		});
	}
	if (Picture)
		Material->SetTextureParameterValue(TEXT("Blast"), Picture);
	Material->SetVectorParameterValue(TEXT("Since"), FLinearColor(bOn && Picture ? 1.f : 0.f, static_cast<float>(FMath::Max(Seconds, 0.0)), 0, 0));
}
