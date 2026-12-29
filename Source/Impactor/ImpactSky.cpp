// The time of day and the clouds over the observer's place.
#include "ImpactSky.h"

#include "ImpactFluid.h"
#include "ImpactPace.h"
#include "ImpactPicture.h"
#include "ImpactScene.h"
#include "ImpactWork.h"
#include "ImpactCore/SolarStorm.h"
#include "ImpactCore/Tides.h"

#include "Async/ParallelFor.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/VolumeTexture.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include "ProceduralMeshComponent.h"

namespace
{
constexpr const TCHAR* Section = TEXT("CommonApocalypse.Sky");
bool IsTest() { return FParse::Param(FCommandLine::Get(), TEXT("ImpactShots")) || FParse::Param(FCommandLine::Get(), TEXT("ImpactControls")); }

// The full Moon against the Sun: 12% of the light that falls on it comes back (Allen 1976), from a disc of 1737 km 384,400 km away.
constexpr double FullMoon = 0.12 * (1737.4 / 384400) * (1737.4 / 384400);
constexpr double SunLit = 5; // what the scene takes for full sunlight

// What is left of sunlight, red, green and blue, below the air. For the Sun halfway up it is the colour that the scene has anyway.
FVector LeftOf(double HighDeg)
{
	const double High = FMath::Max(HighDeg, 0.0), Air = 1 / (FMath::Sin(FMath::DegreesToRadians(High)) + 0.50572 * FMath::Pow(High + 6.07995, -1.6364)); // Kasten & Young (1989), Applied Optics 28, 4735-4738
	return FVector(FMath::Exp(-0.042 * Air), FMath::Exp(-0.081 * Air), FMath::Exp(-0.178 * Air)) * FMath::SmoothStep(-0.8, 0.3, HighDeg);
}

// ---- Numbers in the shape of clouds, drawn: a block of them that fits on to itself on all sides. The first of each two is for the
// clouds, the second for what frays their edges.
constexpr int32 BillowSize = 128;

uint32 Shake(uint32 X)
{
	X ^= X >> 16, X *= 0x7feb352d, X ^= X >> 15, X *= 0x846ca68b;
	return X ^ (X >> 16);
}

float Roll(int32 X, int32 Y, int32 Z, int32 Cells, uint32 Which)
{
	const auto In = [Cells](int32 i) { return static_cast<uint32>((i % Cells + Cells) % Cells); };
	return static_cast<float>(Shake(In(X) + Shake(In(Y) + Shake(In(Z) + 977 * Cells + 7919 * Which))) & 0xffffff) / 16777216.f;
}

// 1 in the middle of a lump and 0 far from all of them, with one in each of so many cells a side: Worley (1996).
float Lumps(const FVector3f& P, int32 Cells)
{
	const FVector3f Q = P * static_cast<float>(Cells);
	const int32 X = FMath::FloorToInt32(Q.X), Y = FMath::FloorToInt32(Q.Y), Z = FMath::FloorToInt32(Q.Z);
	float Nearest = 1;
	for (int32 k = Z - 1; k <= Z + 1; ++k)
		for (int32 j = Y - 1; j <= Y + 1; ++j)
			for (int32 i = X - 1; i <= X + 1; ++i)
				Nearest = FMath::Min(Nearest, (FVector3f(static_cast<float>(i) + Roll(i, j, k, Cells, 1), static_cast<float>(j) + Roll(i, j, k, Cells, 2), static_cast<float>(k) + Roll(i, j, k, Cells, 3)) - Q).SizeSquared());
	return 1 - FMath::Sqrt(Nearest);
}

// Perlin's (1985), from about -1 to 1.
float Waves(const FVector3f& P, int32 Cells)
{
	const FVector3f Q = P * static_cast<float>(Cells);
	const int32 X = FMath::FloorToInt32(Q.X), Y = FMath::FloorToInt32(Q.Y), Z = FMath::FloorToInt32(Q.Z);
	const FVector3f In(Q.X - static_cast<float>(X), Q.Y - static_cast<float>(Y), Q.Z - static_cast<float>(Z));
	const auto Soft = [](float T, int32 End) { const float S = T * T * T * (T * (T * 6 - 15) + 10); return End ? S : 1 - S; };
	float All = 0;
	for (int32 i = 0; i < 8; ++i)
	{
		const int32 A = i & 1, B = i >> 1 & 1, C = i >> 2;
		const float High = 2 * Roll(X + A, Y + B, Z + C, Cells, 4) - 1, Turn = 2 * UE_PI * Roll(X + A, Y + B, Z + C, Cells, 5), Flat = FMath::Sqrt(1 - High * High);
		All += Soft(In.X, A) * Soft(In.Y, B) * Soft(In.Z, C) * FVector3f::DotProduct(FVector3f(Flat * FMath::Cos(Turn), Flat * FMath::Sin(Turn), High), In - FVector3f(static_cast<float>(A), static_cast<float>(B), static_cast<float>(C)));
	}
	return 1.5f * All;
}

TArray<uint8> Billow()
{
	TArray<uint8> Out;
	Out.SetNumUninitialized(2 * BillowSize * BillowSize * BillowSize);
	ParallelFor(BillowSize, [&Out](int32 Z) {
		for (int32 Y = 0; Y < BillowSize; ++Y)
			for (int32 X = 0; X < BillowSize; ++X)
			{
				const FVector3f P((static_cast<float>(X) + 0.5f) / BillowSize, (static_cast<float>(Y) + 0.5f) / BillowSize, (static_cast<float>(Z) + 0.5f) / BillowSize);
				const float Four = Lumps(P, 4), Eight = Lumps(P, 8), Sixteen = Lumps(P, 16);
				const float Round = 0.625f * Four + 0.25f * Eight + 0.125f * Sixteen, Fine = 0.625f * Eight + 0.25f * Sixteen + 0.125f * Lumps(P, 32);
				const float Smooth = FMath::Clamp(0.5f + 0.5f * (Waves(P, 4) + 0.5f * Waves(P, 8) + 0.25f * Waves(P, 16)), 0.f, 1.f);
				uint8* To = &Out[2 * ((Z * BillowSize + Y) * BillowSize + X)];
				To[0] = static_cast<uint8>(FMath::RoundToInt32(255 * FMath::Clamp(0.5f * Round + 0.75f * Smooth - 0.1f, 0.f, 1.f)));
				To[1] = static_cast<uint8>(FMath::RoundToInt32(255 * FMath::Clamp(Fine, 0.f, 1.f)));
			}
	});
	return Out;
}

constexpr double CloudBaseM = 1000; // of both kinds, about

constexpr double DayAt(int32 DayOfYear, int32 Hours, int32 Minutes) { return DayOfYear + (Hours + Minutes / 60.0) / 24; }
} // namespace

FImpactSky FImpactSky::Remembered()
{
	FImpactSky Out;
	int32 Clouds = 0;
	if (IsTest())
		return Out;
	GConfig->GetDouble(Section, TEXT("Hour"), Out.Hour, GGameUserSettingsIni);
	GConfig->GetInt(Section, TEXT("Clouds"), Clouds, GGameUserSettingsIni);
	Out.Hour = FMath::Clamp(Out.Hour, 0.0, 24.0), Out.Cover = static_cast<ECover>(FMath::Clamp(Clouds, 0, 2));
	return Out;
}

void FImpactSky::Remember() const
{
	if (IsTest())
		return;
	GConfig->SetDouble(Section, TEXT("Hour"), Hour, GGameUserSettingsIni);
	GConfig->SetInt(Section, TEXT("Clouds"), static_cast<int32>(Cover), GGameUserSettingsIni); // written when the app closes
}

// All in the time of Greenwich. Docs/SKY.md says where each of them comes from.
TOptional<double> FImpactSky::DayOf(const char* Id)
{
	static const TPair<const char*, double> Known[] = {
		{"chelyabinsk", DayAt(46, 3, 20)}, {"tunguska", DayAt(182, 0, 14)},
		{"hiroshima", DayAt(217, 23, 15)}, {"nagasaki", DayAt(221, 2, 2)}, {"castle_bravo", DayAt(59, 18, 45)}, {"tsar_bomba", DayAt(303, 8, 32)},
		// Invented: a summer morning, and the end of a summer's day.
		{"gnomon", DayAt(194, 15, 0)}, {"sundial", DayAt(195, 3, 0)},
		{"tohoku2011", DayAt(70, 5, 46)}, {"sumatra2004", DayAt(361, 0, 59)}, {"valdivia1960", DayAt(143, 19, 11)}, {"alaska1964", DayAt(88, 3, 36)}, {"sanfrancisco1906", DayAt(108, 13, 12)},
		{"turkey2023", DayAt(37, 1, 17)}, {"haiti2010", DayAt(12, 21, 53)}, {"nepal2015", DayAt(115, 6, 11)}, {"sichuan2008", DayAt(133, 6, 28)}, {"kobe1995", DayAt(16, 20, 47)},
		{"pinatubo", DayAt(166, 5, 42)},
	};
	if (Id)
		for (const TPair<const char*, double>& K : Known)
			if (!FCStringAnsi::Strcmp(K.Key, Id))
				return K.Value;
	return {};
}

bool AImpactScene::HasHours() const { return IsRock() || IsNuclear() || IsQuake() || IsVolcano() || IsStar(); }

TOptional<double> AImpactScene::RealHour() const
{
	const TOptional<double> Day = HasHours() ? FImpactSky::DayOf(Famous()) : TOptional<double>();
	return Day ? 24 * FMath::Frac(*Day + ObserverPlace().Y / 360 + 1) : TOptional<double>();
}

// Whether the later pieces of a comet come at other times of the day. Without a place of their own the observer goes along with them.
bool AImpactScene::HasLater() const { return IsComet() && Swarm.Shown > 0 && !Home.Name.IsEmpty(); }

double AImpactScene::GetHour() const
{
	const TOptional<double> Real = bOwnHour ? TOptional<double>() : RealHour();
	return Real ? *Real : HasLater() ? 24 * FMath::Frac((Heavens.Hour + SinceFirst() / 3600) / 24) : Heavens.Hour;
}

void AImpactScene::SetHour(double Hour)
{
	Heavens.Hour = HasLater() ? 24 * FMath::Frac((Hour - SinceFirst() / 3600) / 24) : FMath::Clamp(Hour, 0.0, 24.0);
	bOwnHour = true;
	Heavens.Remember();
}

void AImpactScene::SetCover(FImpactSky::ECover Cover)
{
	Heavens.Cover = Cover;
	Heavens.Remember();
}

// The Sun goes on through the day with the event, unless that takes many days: nobody wants to watch it race round.
AImpactScene::FDaytime AImpactScene::DaytimeAtHome() const
{
	const FVector2D Here = ObserverPlace();
	const TOptional<double> Real = FImpactSky::DayOf(Famous());
	const double Date = Real ? FMath::FloorToDouble(*Real) : FImpactSky::Imagined, Passed = Setup == ESetup::None && EndTime() < 3 * 86400 ? FMath::Max(Time, -3600.0) / 86400 : 0;
	const double Day = Date + GetHour() / 24 - Here.Y / 360 + Passed;
	// The sine of its height over a place is the part of its direction that points straight up there.
	const FVector To = IsSolar() ? ToSun() : FromEarth(FVector(impact::sunHeight(0, 0, Day), impact::sunHeight(0, 90, Day), impact::sunHeight(90, 0, Day)).GetSafeNormal());
	const auto High = [Out = ObserverOut()](const FVector& One) { return FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(FVector::DotProduct(Out, One), -1.0, 1.0))); };
	FDaytime Now;
	Now.ToSun = To, Now.SunHighDeg = High(To);
	Now.Sun = impact::clearAir(Now.SunHighDeg);
	const double MoonHigh = High(-To); // always full, so that there is something to see by at night
	Now.Moon = MoonHigh > -1 && !IsSolar() ? FullMoon * impact::clearAir(MoonHigh) : 0;
	if (IsRock() && bLookFromHome && Setup == ESetup::None)
	{
		// The droplets sink within hours. Dust and smoke go round the world and stay for months: they are there once the droplets have come.
		const FDebris& Down = DebrisAtHome();
		const double Come = Down.AloftKgM2 + Down.DownKgM2, All = EffectsHere().ejectaThicknessM * 2700;
		Now.Veiled = Down.Through * (GetsDark() && DarkYears()->Years.best && Come > 0 ? FMath::Lerp(1.0, DarkYears()->Years.best->light(FMath::Max(Time + SinceFirst(), 0.0) / 86400), FMath::Clamp(Come / FMath::Max(All, 1e-3), 0.0, 1.0)) : 1);
	}
	const double Darker = -FMath::LogX(10, FMath::Max(Now.Sun * Now.Veiled * ((IsVolcano() || bShaded) && bLookFromHome ? UnderAsh : 1.0), 1e-9));
	// The first stars come out as civil twilight ends, at 3.4 lux, and the faint ones when 0.03 are left, with the Sun ten degrees down.
	Now.Night = FMath::SmoothStep(2.5, 4.0, Darker), Now.Starry = FMath::SmoothStep(4.3, 6.5, Darker);
	return Now;
}

// Light at home by the time of day. As in UpdateMoon, an eye or a camera makes up for most of what is missing at night, and by how
// much is our own. The light of a fireball keeps its strength against the others, so that it turns the night into day.
// The air is a little hazy even on a clear day, which is what makes hills blue and far houses pale. This is the clean air over land in
// Table 3 of Hess, Koepke & Schult (1998), Bulletin of the American Meteorological Society 79, 831: near the ground it takes 0.026 of green
// light away on every kilometre, in natural logarithms, and 0.064 on the way straight down. So one sees 79 km. It scatters red light less and
// blue light more, with the power 1.42 of the wavelength above 500 nm and 1.10 below. Unreal's sky has 680, 550 and 440 nm. From above there
// is less of it than there is in the world, so that what has happened can be made out through it.
void AImpactScene::UpdateAir()
{
	if (const bool bNow = bLookFromHome; bNow != bHazy)
	{
		bHazy = bNow;
		constexpr float PerKm = 0.026f, HighKm = 0.064f / PerKm, Sent = 0.972f, Onwards = 0.709f; // the share that it sends on, and how much of that forwards
		const float Red = FMath::Pow(550.f / 680, 1.42f), Blue = FMath::Pow(550.f / 500, 1.42f) * FMath::Pow(500.f / 440, 1.10f); // against green
		const FLinearColor Tint(Red / Blue, 1 / Blue, 1); // Unreal takes nothing above 1
		const USkyAtmosphereComponent* Usual = GetDefault<USkyAtmosphereComponent>();
		Sky->SetAerialPespectiveViewDistanceScale(bHazy ? 1 : 0.25f);
		Sky->SetMieExponentialDistribution(bHazy ? HighKm : Usual->MieExponentialDistribution);
		Sky->SetMieScattering(bHazy ? Tint : Usual->MieScattering);
		Sky->SetMieAbsorption(bHazy ? Tint : Usual->MieAbsorption);
		Sky->SetMieScatteringScale(bHazy ? Sent * PerKm * Blue : Usual->MieScatteringScale);
		Sky->SetMieAbsorptionScale(bHazy ? (1 - Sent) * PerKm * Blue : Usual->MieAbsorptionScale);
		Sky->SetMieAnisotropy(bHazy ? Onwards : Usual->MieAnisotropy);
	}
}

void AImpactScene::UpdateHours()
{
	// What the sky sends down is caught where the viewer is. Elsewhere on Earth it can be night, and the horizon stands upright.
	const FVector Out = ObserverOut(), Spot = bLookFromHome ? (Out * (impact::kEarthRadiusM + 100) - FVector(0, 0, impact::kEarthRadiusM)) * 100 : FVector::ZeroVector;
	if (!SkyLight->GetComponentLocation().Equals(Spot, 1000))
		SkyLight->SetWorldLocation(Spot);

	const bool bOn = bLookFromHome && (HasHours() || IsSolar());
	if (!bOn)
	{
		if (bHours)
		{
			Sun->SetIntensity(SunLit);
			Daylight->SetLightColor(FLinearColor(0.92f, 0.85f, 0.70f)); // as in the constructor
			Daylight->SetShadowAmount(1);
			Flare->SetVisibility(false);
			Flare->SetAtmosphereSunLight(false);
			Flare->SetLightColor(FLinearColor(1, 0.93f, 0.82f));
			Flare->SetAtmosphereSunDiskColorScale(FLinearColor::White);
			Flare->SetShadowAmount(1);
			Falling->SetVisibility(false);
			for (UProceduralMeshComponent* Mesh : Clouds)
				Mesh->SetVisibility(false);
			if (AirLit < 1)
				Sky->SetSkyLuminanceFactor(FLinearColor::White);
			AirLit = 1;
		}
		bHours = false;
		return;
	}
	bHours = true;
	FDaytime Now = DaytimeAtHome();
	Now.Moon *= Now.Veiled;
	const double Dim = Sun->Intensity / SunLit * Now.Veiled, DimHere = Daylight->Intensity / SunLit * Now.Veiled; // by the ash of a volcano, or what a giant impact throws up
	const bool bCovered = HasHours() && bShowClouds;
	// Hot, dry air has no clouds in it.
	const double Clear = ClearedM(), Left = bCovered ? 1 - FMath::SmoothStep(0.9 * ObserverM, 1.1 * ObserverM + 1, Clear) : 0, Share = Heavens.Share() * Left;
	const bool bGrey = Heavens.Cover == FImpactSky::ECover::Overcast && Share > 0;
	// What clouds let through of the light of a clear sky: Kasten & Czeplak (1980), Solar Energy 24, 177-189. A quarter if all is grey.
	const double Through = 1 - 0.75 * FMath::Pow(Share, 3.4);

	// The three that can be brighter than the Sun or the lack of it.
	const double HighM = ObserverM * FMath::Max(FVector::DotProduct(Shone, Out), 0.0);
	const double Fire = FMath::Min(ShoneSuns, 150.0) * (HighM > CloudBaseM ? Through : 1);
	FLinearColor Glowing = FLinearColor::Black;
	if (const FDebris& Down = DebrisAtHome(); IsRock() && bShowSky && Down.CandelaM2 > 0)
	{
		// Pi times what comes from every direction, in lux. The Sun gives 100,000.
		const impact::Colour Hot = impact::glowColour(FMath::Max(Down.Kelvin, 1000.0));
		const FLinearColor Shade(Hot.r, Hot.g, Hot.b);
		Glowing = Shade * static_cast<float>(UE_DOUBLE_PI * Down.CandelaM2 / 1e5 * SunLit * Through / FMath::Max(Shade.GetLuminance(), 1e-3f));
	}
	if (IsSolar() && bShowSky)
	{
		// The northern lights light the ground too. A thousand rayleighs of green light (557.7 nm) over the whole sky give 1e13 / 4 photons on every
		// square metre in a second, which is 6.06e-4 lux. Bright ones have 100,000 rayleighs, class III of four. That this goes with the brightness
		// they are drawn with, and how it falls off over the 9 degrees from which they can still be seen low in the sky, is our own.
		const impact::SolarStorm& S = Gale.Storm();
		const double Strength = -S.strengthNt(Time), Magnetic = FMath::RadiansToDegrees(FMath::Asin(FMath::Min(FMath::Abs(FVector::DotProduct(FromEarth(FImpactSun::ToMagneticPole()), Out)), 1.0)));
		const double Lux = 6.06e-4 * 100 * FMath::Clamp(0.16 + Strength / 500, 0.16, 1.6) * FMath::SmoothStep(-9.0, 1.0, Magnetic - S.lightsEdge(-Strength));
		const FLinearColor Green(0.42f, 1, 0.40f);
		Glowing = Green * static_cast<float>(Lux * Now.Night / 1e5 * SunLit / Green.GetLuminance());
	}
	const double Embers = Glowing.GetLuminance() / SunLit;

	// Under the ash of a volcano the sky can be bright at the horizon only, and eyes make up for some of that.
	const double Open = IsVolcano() || bShaded ? FMath::Clamp(UnderAsh, 0.45 * Dim, Dim) : Dim;
	// Where lamps are lit, eyes never get used to the dark as they do out in the fields. A street sends out 0.2 cd/m2 on average, against 9,500 for
	// ground in the sunshine. That streets are a tenth of what one sees is our own.
	const double Lamplight = Streetlit * 0.2 / 9500 / 10;
	// Half of what one sees is the ground, and half is what stands upright and the sky. A low Sun in front lights that half far better.
	const double OnGround = Now.Sun * Open * Through, Upright = bGrey ? 0 : FLinearColor(LeftOf(Now.SunHighDeg)).GetLuminance() * Open * Through * FMath::Max(FVector::DotProduct(Watches, Now.ToSun), 0.0);
	const double Gain = FMath::Pow(FMath::Clamp(FMath::Max(OnGround, (OnGround + Upright) / 2) + Now.Moon * Through + Fire + Embers + Lamplight, 1e-6, 1.0), -0.78), SunGain = Gain * FMath::SmoothStep(-20.0, -16.0, Now.SunHighDeg);
	Opened = Gain;
	// It lights the air. Between the eye and the edge of the ash that is in the shade as well, and only the sky beyond is as bright as it was.
	const double Shaded = IsVolcano() || bShaded ? FMath::Clamp(UnderAsh / FMath::Max(Dim, 1e-6), 0.02, 1.0) : 1;
	Sun->SetIntensity(static_cast<float>(SunLit * Dim * SunGain * Shaded));
	if (const double Lit = Shaded * (Dust->IsVisible() ? DustClear : 1.0); Lit != AirLit)
	{
		Sky->SetSkyLuminanceFactor(FLinearColor::White * static_cast<float>(1 / Lit));
		AirLit = Lit;
	}
	FVector Beam = LeftOf(Now.SunHighDeg);
	const double Most = FMath::Max(Beam.GetMax(), 1e-6);
	if (bGrey)
	{
		// No shadows to speak of, and what comes down does so from the whole sky.
		Daylight->SetWorldRotation((-Out).Rotation());
		Daylight->SetLightColor(FLinearColor(0.95f, 0.98f, 1.f));
		Daylight->SetIntensity(static_cast<float>(SunLit * Through * (Now.Sun * DimHere + Now.Moon) * Gain));
		Daylight->SetShadowAmount(0.35f);
		SkyLight->SetIntensity(SkyLight->Intensity * 0.35f);
	}
	else
	{
		Daylight->SetLightColor(FLinearColor(Beam / Most));
		Daylight->SetIntensity(static_cast<float>(SunLit * DimHere * Most * SunGain));
		Daylight->SetShadowAmount(1);
	}

	const double Moonlit = bGrey || Now.Moon <= 0 ? 0 : SunLit * FullMoon * Gain, Fiery = SunLit * Fire * Gain, Skylit = SunLit * Embers * Gain, Best = FMath::Max3(Moonlit, Fiery, Skylit);
	if (Best == Fiery)
	{
		Flare->SetRelativeRotation((-Shone).Rotation());
		Flare->SetLightColor(FLinearColor(1, 0.93f, 0.82f));
	}
	else if (Best == Skylit)
	{
		Flare->SetWorldRotation((-Out).Rotation()); // it comes from the whole sky
		Flare->SetLightColor(Glowing / Glowing.GetMax());
		Flare->SetShadowAmount(0.4f);
	}
	else
	{
		Flare->SetRelativeRotation(Now.ToSun.Rotation());
		Flare->SetLightColor(FLinearColor(1, 0.96f, 0.88f));
		Flare->SetLightSourceAngle(0.52f);
	}
	// The Moon's face against the glare that its light would make of so small a disc, as an eye sees it. A fireball is there to be seen itself.
	Flare->SetAtmosphereSunDiskColorScale(Best == Moonlit ? FLinearColor(0.004f, 0.004f, 0.004f) : FLinearColor::Black);
	if (Best != Skylit)
		Flare->SetShadowAmount(1);
	Flare->SetIntensity(static_cast<float>(Best));
	Flare->SetDynamicShadowDistanceMovableLight(Sun->DynamicShadowDistanceMovableLight);
	Flare->SetVisibility(Best > 1e-4);
	if (const bool bAir = Best > 1e-4 && Best != Skylit && Now.Night > 0.3; bAir != Flare->IsUsedAsAtmosphereSunLight())
	{
		Flare->SetAtmosphereSunLightIndex(1);
		Flare->SetAtmosphereSunLight(bAir); // it makes the sky brighter too
	}
	// Smoke and dust are lit by whichever of the two there is.
	const double BySun = Dim * SunGain * Most * Through;
	// Not next to nothing, though: where a graphics card works with short numbers, the square of that is zero, and to divide by it leaves things black.
	Lamp = Moonlit / SunLit > BySun ? -Now.ToSun * FMath::Max(Moonlit / SunLit, 0.004) : Now.ToSun * FMath::Max(BySun, 0.004);
	Lessened = (IsVolcano() || bShaded || Dust->IsVisible()) && Lamp.SizeSquared() > 0.0041 * 0.0041 && Moonlit / SunLit <= BySun ? FMath::Clamp(Dim, 0.01, 1.0) : 1;
	UpdateFalling(SunLit * (Now.Sun * Dim / FMath::Max(Now.Veiled, 1e-30) + Now.Moon / FMath::Max(Now.Veiled, 1e-30)) * Gain, Gain);
	UpdateClouds(Now, Share, SunGain * Dim, Best == Skylit ? FVector::ZeroVector : Best == Fiery ? Shone : -Now.ToSun, Best == Skylit ? 0.0 : Best, Glowing, Gain);
}

FVector AImpactScene::ToLight(bool bAsh) const { return bHours ? Lamp / (bAsh ? Lessened : 1) : -Sun->GetForwardVector(); }

// The clouds of the weather, seen from below: as a layer that the material looks through step by step, on a ball around the viewer. What
// is nearer than the event hides it, and what is farther away does not.
void AImpactScene::UpdateClouds(const FDaytime& Now, double Share, double SunGain, const FVector& ToLamp, double LampLit, const FLinearColor& Glowing, double Gain)
{
	const bool bOn = Share > 0.02 && Setup == ESetup::None;
	if (bOn && !Billowing && !Carving.IsValid())
		Carving = FImpactWork::Start([] { return Billow(); });
	if (Carving.IsValid() && Carving.IsReady())
	{
		const TArray<uint8> Made = Carving.Consume();
		Billowing = ImpactPicture::MakeVolume(FIntVector(BillowSize), PF_R8G8, Made.GetData(), Made.Num(), TA_Wrap);
		for (UMaterialInstanceDynamic* Material : CloudMaterials)
			Material->SetTextureParameterValue(TEXT("Billows"), Billowing);
	}
	// They drift along with the wind, but never so fast that they flicker.
	Drifted += (Time > DriftedAt && bPlaying ? FMath::Min(Time - DriftedAt, 300.0 * FApp::GetDeltaTime()) : 0.0) * 10;
	DriftedAt = Time;

	const FVector Out = ObserverOut(), North = FVector::VectorPlaneProject(FromEarth(FVector::UpVector), Out).GetSafeNormal(1e-9, FVector::ForwardVector), Eye = ObserverEye() - FVector(0, 0, impact::kEarthRadiusM);
	const auto Pack = [](const FVector& V, double A) { FLinearColor C(V); C.A = static_cast<float>(A); return C; };
	const bool bAt = !IsStar() && ObserverM < 140e3; // beyond that, all of the clouds that can be seen are nearer
	// Up there the Sun sets later. A cloud stands upright in its light when it is low, while the ground gets next to nothing, so an eye that
	// looks at the clouds is not opened as wide.
	const FVector Late = LeftOf(Now.SunHighDeg + 1);
	const double Upright = FLinearColor(Late).GetLuminance();
	const FVector Beam = Late * (SunLit * FMath::Min(SunGain, FMath::Max(1.1, 0.54 * FMath::Pow(FMath::Max(Upright, 1e-6), -0.78))));
	// The blue of the sky, or what is left of it at dusk, and the full Moon's at night.
	const FVector Blue = FVector(0.55, 0.78, 1.15) * (SunLit * SunGain * FMath::Min(0.35 * Now.Sun, 0.16)) + FVector(0.55, 0.75, 1.1) * (SunLit * 0.1 * Now.Moon * Gain) + FVector(Glowing) * Gain;
	for (int32 i = 0; i < 2; ++i)
	{
		const bool bFar = i == 1;
		Clouds[i]->SetVisibility(bOn && Billowing && (!bFar || bAt));
		if (!Clouds[i]->IsVisible())
			continue;
		Clouds[i]->SetWorldLocation(Eye * 100);
		Clouds[i]->SetWorldScale3D(FVector((bFar ? FMath::Max(ObserverM * 1.5, 14e3) : 12e3) * 100)); // farther than any ground that can be seen
		UMaterialInstanceDynamic* M = CloudMaterials[i];
		M->SetVectorParameterValue(TEXT("Up"), Pack(Out, ObserverEyeM()));
		M->SetVectorParameterValue(TEXT("North"), Pack(North, Share));
		M->SetVectorParameterValue(TEXT("Sunwards"), Pack(Now.ToSun, bFar ? ObserverM : 0));
		M->SetVectorParameterValue(TEXT("Sunlight"), Pack(Beam, bFar || !bAt ? 1e7 : ObserverM));
		M->SetVectorParameterValue(TEXT("Lampwards"), Pack(ToLamp, Heavens.Cover == FImpactSky::ECover::Overcast ? 1 : 0));
		M->SetVectorParameterValue(TEXT("Lamplight"), Pack(FVector(1, 0.93, 0.84) * LampLit, Drifted));
		M->SetVectorParameterValue(TEXT("Skylight"), Pack(Blue, FImpactPace::Strides()));
	}
}

void AImpactScene::BuildClouds(TFunctionRef<UMaterialInstanceDynamic*(const TCHAR*)> Instance)
{
	for (UProceduralMeshComponent* Mesh : Clouds)
	{
		CloudMaterials.Add(Instance(TEXT("/Game/Materials/M_Weather.M_Weather")));
		Mesh->SetMaterial(0, CloudMaterials.Last());
		Mesh->SetVisibility(false);
	}
	Clouds[0]->SetTranslucentSortPriority(10); // in front of all that stands behind them
	Clouds[1]->SetTranslucentSortPriority(-5); // but these are in front of the stars and the Moon only
}

// ---- Setting it ----------------------------------------------------------------------------------------------

// "14:30", "14.30", "14h30", "2:30 pm" or just "14".
TOptional<double> FImpactSky::ReadHour(const FString& Text)
{
	FString Left = Text.ToLower().Replace(TEXT(" "), TEXT("")).Replace(TEXT("\u00A0"), TEXT("")).Replace(TEXT("."), TEXT(":")).Replace(TEXT("h"), TEXT(":"));
	const bool bLate = Left.RemoveFromEnd(TEXT("pm")) || Left.RemoveFromEnd(TEXT("p:m:")), bEarly = !bLate && (Left.RemoveFromEnd(TEXT("am")) || Left.RemoveFromEnd(TEXT("a:m:")));
	Left.RemoveFromEnd(TEXT(":"));
	FString Hours = Left, Minutes = TEXT("0");
	Left.Split(TEXT(":"), &Hours, &Minutes);
	const auto Digits = [](const FString& S) { return S.Len() >= 1 && S.Len() <= 2 && FChar::IsDigit(S[0]) && FChar::IsDigit(S[S.Len() - 1]); };
	if (!Digits(Hours) || !Digits(Minutes))
		return {};
	int32 Whole = FCString::Atoi(*Hours);
	const int32 Past = FCString::Atoi(*Minutes);
	if ((bLate || bEarly) && (Whole < 1 || Whole > 12))
		return {};
	if (bLate || bEarly)
		Whole = Whole % 12 + (bLate ? 12 : 0);
	const double Out = Whole + Past / 60.0;
	return Past < 60 && Out <= 24 ? TOptional<double>(Out) : TOptional<double>();
}

FString FImpactSky::WriteHour(double Hour)
{
	const int32 Minutes = FMath::RoundToInt32(Hour * 60);
	return FString::Printf(TEXT("%d:%02d"), Minutes / 60, Minutes % 60);
}
