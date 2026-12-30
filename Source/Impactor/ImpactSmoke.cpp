#include "ImpactSmoke.h"

#include "ImpactPace.h"

#include "Engine/Texture.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RandomStream.h"
#include "ProceduralMeshComponent.h"

namespace
{
constexpr double kHouseWatts = 20e6;
constexpr double kFloorWattsM2 = 780e6 / 9000; // what there is to burn on a square metre of a home, EN 1991-1-2, Table E.4, over two to three hours: our own
constexpr double kSootShare = 0.02;	   // of what burns, as in a city: Toon et al. (2007), Table 13
constexpr double kStopsM2Kg = 8700;	   // light stopped by a kilogram of soot from flames: Mulholland & Croarkin (2000), Fire and Materials 24, 227
constexpr double kWoodJKg = 17e6;
constexpr double kSmokeM2S = kHouseWatts / kWoodJKg * kSootShare * kStopsM2Kg; // light that one house puts out of the way in a second
} // namespace

void UImpactSmoke::Build(AActor& Owner, const TCHAR* Name)
{
	Mesh = NewObject<UProceduralMeshComponent>(&Owner, Name);
	Mesh->SetupAttachment(Owner.GetRootComponent());
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCastShadow(false);
	Mesh->SetVisibility(false);
	Mesh->SetBoundsScale(3); // the strips are turned towards the eye by the graphics card
	Mesh->RegisterComponent();
	Material = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Smoke.M_Smoke")), this);
}

void UImpactSmoke::SetDice(UTexture* Dice) { Material->SetTextureParameterValue(TEXT("Dice"), Dice); }
bool UImpactSmoke::IsShown() const { return Mesh && Mesh->IsVisible(); }

void UImpactSmoke::Hide()
{
	if (Mesh)
		Mesh->SetVisibility(false);
}

// One strip along the middle of the smoke of each house that is drawn, and one for its flames.
void UImpactSmoke::Lay(const TArray<FImpactTown::FBlock>& Blocks, const FVector2D& To, double WindMps, const FVector2D& Look, const TFunction<double(double)>& Chance)
{
	static constexpr int32 Fires[] = {16, 28, 44, 90}; // for a phone, a tablet, a laptop and a large graphics card
	const int32 Most = Fires[FImpactPace::Size()];
	FRandomStream Dice(Blocks.Num() + 77);
	TArray<const FImpactTown::FBlock*> Burning;
	double Closest = 45;
	for (int32 Try = 0; Try < 60 * Most && Burning.Num() < Most && Blocks.Num(); ++Try)
	{
		const FImpactTown::FBlock& Block = Blocks[Dice.RandHelper(Blocks.Num())];
		const double Far = Block.Middle.Size();
		if (Chance ? Dice.FRand() > Chance(Far) : Far < Closest || Far > 1400)
			continue;
		// Two of three where one looks, and not all of them close together.
		if (!Chance && Try % 3 != 0 && FVector2D::DotProduct(Block.Middle, Look) < 0.6 * Far)
			continue;
		if (!Burning.ContainsByPredicate([&](const FImpactTown::FBlock* Other) { return (Other->Middle - Block.Middle).SizeSquared() < FMath::Square(Chance ? 60 : 0.12 * Far); }))
			Burning.Add(&Block);
	}

	TArray<FVector> Points, Normals;
	TArray<int32> Triangles;
	TArray<FVector2D> Across, Along, Own, Way;
	const FVector2D Out = To.IsNearlyZero() ? FVector2D(1, 0) : To.GetSafeNormal();
	const double Wind = FMath::Max(WindMps, 1.0);
	for (int32 i = 0; i < Burning.Num(); ++i)
	{
		const FImpactTown::FBlock& Block = *Burning[i];
		double Area = 0;
		for (int32 k = 0; k < Block.Corners.Num(); ++k)
			Area += 0.5 * FVector2D::CrossProduct(Block.Corners[k], Block.Corners[(k + 1) % Block.Corners.Num()]);
		Area = FMath::Abs(Area);
		// By how much floor there is, and each may stand for a neighbour too.
		const double Seed = Dice.FRand(), Rank = (i + 0.5) / Burning.Num(), Foot = Block.Foot + FMath::Max(0.8 * Block.Top, 2.0);
		const double Heat = FMath::Clamp(Area * FMath::Max(Block.Top / 2.9, 1.0) * kFloorWattsM2 / kHouseWatts, 0.5, 25.0) * Dice.FRandRange(0.7f, 2.0f), Flames = FMath::Pow(Heat, 0.4);
		// Briggs (1975): hot smoke in a wind rises 1.6 F^1/3 x^2/3 / u, with the flux of buoyancy F = g Q / (pi cp rho T). It gets
		// wider by 0.6 of what it rises, and about 0.4 of that looks solid.
		const double Flux = 9.81 * Heat * kHouseWatts / (UE_DOUBLE_PI * 1005 * 1.2 * 288), Lift = 1.6 * FMath::Pow(Flux, 1.0 / 3) / Wind;
		constexpr int32 Parts = 20;
		const auto Reached = [](double k) { return 900 * FMath::Pow(k / Parts, 2.2); };
		const auto MiddleAt = [&](double X) { return FVector(Block.Middle + Out * X, Foot + Lift * FMath::Pow(X, 2.0 / 3)); };
		// How long it looks from where the observer stands, 10 m up: a metre that points at them looks like next to nothing.
		TArray<double, TInlineAllocator<Parts + 1>> Looks = {0}, Shown = {1};
		double Whole = 0;
		for (int32 k = 1; k <= Parts; ++k)
		{
			const FVector A = MiddleAt(Reached(k - 1)), B = MiddleAt(Reached(k)), See = (0.5 * (A + B) - FVector(0, 0, 10)).GetSafeNormal();
			Shown.Add(Chance ? 1 : FMath::Max(FVector::CrossProduct((B - A).GetSafeNormal(), See).Size(), 0.18));
			Looks.Add(Looks.Last() + Shown.Last() * (B - A).Size()), Whole += (B - A).Size();
		}
		Shown[0] = Shown[1];
		const double Average = FMath::RoundToDouble(100 * Looks.Last() / Whole) / 100;
		const auto Strip = [&](bool bFlames) {
			const int32 Steps = bFlames ? 3 : Parts;
			const int32 First = Points.Num();
			for (int32 k = 0; k <= Steps; ++k)
			{
				const double X = bFlames ? 0.8 * k : Reached(k), Up = bFlames ? (5 + 7 * Flames) * k / Steps : Lift * FMath::Pow(X, 2.0 / 3);
				const double Wide = bFlames ? 2 + 2.4 * Flames : FMath::Clamp(0.3 * FMath::Sqrt(Area), 4.0, 15.0) + 0.6 * 0.7 * Up;
				const double Slope = bFlames ? 6 : Lift * 2 / 3 / FMath::Pow(FMath::Max(X, 1.0), 1.0 / 3);
				const double Stops = kSmokeM2S * Heat / (Wind * 2 * Wide) / Shown[bFlames ? 0 : k]; // through the middle, and further if one looks along it
				for (const double Side : {-1.0, 1.0})
				{
					Points.Add(FVector(Block.Middle + Out * X, Foot + Up) * 100);
					Normals.Add(FVector::UpVector);
					Across.Add(FVector2D(Side, Wide));
					Along.Add(FVector2D(bFlames ? 12.0 * k / Steps : FMath::Sqrt(X * X + Up * Up), bFlames ? -1 : Stops));
					Own.Add(FVector2D(100 * Average + FMath::Clamp(Seed, 0.02, 0.98), Rank));
					Way.Add(FVector2D(FMath::Atan(Slope), bFlames ? 0 : Looks[k] / Average));
				}
				if (k)
				{
					const int32 V = First + 2 * k;
					Triangles.Append({V - 2, V - 1, V + 1, V - 2, V + 1, V});
				}
			}
		};
		Strip(true);
		Strip(false);
	}
	Mesh->ClearAllMeshSections();
	if (!Triangles.IsEmpty())
	{
		Mesh->CreateMeshSection(0, Points, Triangles, Normals, Across, Along, Own, Way, {}, {}, false);
		Mesh->SetMaterial(0, Material);
	}
}

void UImpactSmoke::Show(const TArray<FImpactTown::FBlock>& Blocks, const UProceduralMeshComponent& At, const FVector2D& To, double WindMps, const FVector2D& Look, double Ablaze, double Seconds, const FVector& ToSun, const TFunction<double(double)>& Chance, uint32 Version)
{
	if (Ablaze <= 0 || Blocks.IsEmpty())
	{
		Hide();
		return;
	}
	if (const FVector4 Now(To.X, To.Y, WindMps, Blocks.Num() + Blocks[0].Middle.X); Version != LaidFor || !(Now - Laid).IsNearlyZero3(1e-3) || !FMath::IsNearlyEqual(Now.W, Laid.W, 1e-3) || FVector2D::DotProduct(Look, Looked) < 0.9)
	{
		LaidFor = Version, Laid = Now, WindHere = WindMps, Looked = Look;
		Lay(Blocks, To, WindMps, Look, Chance);
	}
	Clock = FMath::Fmod(Clock + Mesh->GetWorld()->GetDeltaSeconds(), 3600.0); // on the clock of whoever watches, or it would be a blur
	if (!Mesh->GetComponentTransform().Equals(At.GetComponentTransform(), 1e-7))
		Mesh->SetWorldTransform(At.GetComponentTransform());
	Mesh->SetVisibility(true);
	const FVector Along = At.GetComponentTransform().TransformVectorNoScale(FVector(To.IsNearlyZero() ? FVector2D(1, 0) : To.GetSafeNormal(), 0));
	const FVector Up = At.GetComponentTransform().GetUnitAxis(EAxis::Z);
	Material->SetVectorParameterValue(TEXT("Along"), FLinearColor(Along.X, Along.Y, Along.Z, WindHere));
	Material->SetVectorParameterValue(TEXT("Up"), FLinearColor(Up.X, Up.Y, Up.Z, Clock));
	Material->SetVectorParameterValue(TEXT("SunDirection"), FLinearColor(ToSun.X, ToSun.Y, ToSun.Z, Ablaze));
	Material->SetScalarParameterValue(TEXT("Reach"), static_cast<float>(FMath::Max(1.2 * WindHere * Seconds, 1.0))); // it has only got so far by then
}
