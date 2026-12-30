#include "ImpactOverlay.h"

#include "ImpactMap.h"
#include "ImpactOcean.h"
#include "ImpactPicture.h"
#include "ImpactScene.h"
#include "ImpactWork.h"

#include "Async/ParallelFor.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"

using impact::Layer;

namespace
{
// Distances from ground zero to the far side of Earth, closer together near the middle. The ground's code in
// Art/materials.py has the same numbers.
constexpr int32 AroundRows = 256, AroundColumns = 128;
constexpr double InnerM = 2000, FurthestM = 2.1e7;
// The fluid simulation takes about a millisecond for each place.
constexpr int32 DayRows = 96, DayColumns = 48;
constexpr int32 SheetSize = 768;
constexpr int32 WorldRows = UImpactOcean::Rows, WorldColumns = UImpactOcean::Columns;

double DistanceOf(double Row, int32 Rows) { return InnerM * (FMath::Pow(1 + FurthestM / InnerM, Row / (Rows - 1)) - 1); }
double RowOf(double Metres, int32 Rows) { return FMath::Loge(1 + Metres / InnerM) / FMath::Loge(1 + FurthestM / InnerM) * (Rows - 1); }

// From dark to light, so that more always looks brighter, for colour-blind eyes too. One hue or two neighbouring ones
// for most, several where the steps in between matter, and different ones for each quantity. They lie evenly between the first stop of the scale and the last.
TConstArrayView<uint32> RampColours(Layer Of)
{
	static constexpr uint32 Pressure[] = {0x0b1f45, 0x174a8a, 0x2f7fd6, 0x6d8df0, 0xb08cf0, 0xe89ad6, 0xfdbfae, 0xfff1c9};
	static constexpr uint32 Wind[] = {0x12343b, 0x0f5257, 0x12756b, 0x2f9a6b, 0x74bd5a, 0xbfd84f, 0xf6ec7a, 0xfffde0};
	static constexpr uint32 Warming[] = {0x3b0f0a, 0x8f2f10, 0xe2571e, 0xf6a23f, 0xffe9a0};
	static constexpr uint32 Flash[] = {0x3a0b2e, 0x8a1c3f, 0xe0452c, 0xf69a55, 0xffd9a0};
	static constexpr uint32 SkyHeat[] = {0x35091c, 0x7d1230, 0xc92f36, 0xf07f4c, 0xffe0b0};
	static constexpr uint32 Shaking[] = {0x1b1038, 0x43207a, 0x7a2a8f, 0xb5367a, 0xe4566a, 0xf58a5a, 0xfbbf66, 0xfcf3b4};
	static constexpr uint32 Debris[] = {0x2d2013, 0x65472a, 0xa4743d, 0xd0ac7c, 0xf3e2c0};
	static constexpr uint32 Tsunami[] = {0x032b3a, 0x0b6272, 0x19a3b0, 0x7fd8dc, 0xeafffa};
	static constexpr uint32 Radiation[] = {0x1c2a05, 0x45610b, 0x7f9d16, 0xbcd24a, 0xf3f9b8};
	static constexpr uint32 Death[] = {0x2b1412, 0x5f1618, 0x9a1a1e, 0xd6262a, 0xff5a4c};
	static constexpr uint32 Moved[] = {0x2b1c12, 0x5f3b1c, 0x9c6a24, 0xcfa24a, 0xf2e3b0};
	static constexpr uint32 Ozone[] = {0x101a4a, 0x2f3f9e, 0x6a6fd8, 0xa9a6f0, 0xe6e2ff};
	static constexpr uint32 Sunburn[] = {0x3b1a06, 0x7a3b08, 0xc2700c, 0xf0ac2e, 0xfff0b0};
	static constexpr uint32 Ash[] = {0x26221f, 0x57504a, 0x8c837a, 0xc0b7ac, 0xf4efe8};
	static constexpr uint32 Cooling[] = {0x0c2036, 0x1c5078, 0x3e8fb0, 0x8fcbd9, 0xe6fbff};
	static constexpr uint32 Lights[] = {0x06251a, 0x0b4a31, 0x147a4c, 0x2fb571, 0x7eeaa6};
	static constexpr uint32 Radio[] = {0x1f1233, 0x3a2769, 0x5b429c, 0x8268cf, 0xb49bf5};
	static constexpr uint32 Power[] = {0x332204, 0x6b4708, 0xa87410, 0xd99f22, 0xffd36b};
	// Blue for frost and red for heat, palest between the two.
	static constexpr uint32 Celsius[] = {0x1b1140, 0x2f449c, 0x5c9bd6, 0xe4f1f6, 0xf6efc0, 0xf3c766, 0xe07a35, 0x8e1a1f};
	static constexpr uint32 Change[] = {0x1b1140, 0x2f449c, 0x6ea8dc, 0xdfe9ee, 0xf4e6d3, 0xeda25c, 0xcf4b2e, 0x7c1220};
	// Blue for the sea, and the usual colours of heights on a map.
	static constexpr uint32 Height[] = {0x0b2350, 0x1f5597, 0x7db7e0, 0xf0efd8, 0xb9cf8f, 0xe0c070, 0xb07a45, 0x6b4226};
	// Where the air is thin it glows. That leaves the sea and the plains dark.
	static constexpr uint32 Breath[] = {0xfff3d6, 0xfbd08a, 0xf29c55, 0xd9614f, 0xa63a5c, 0x6c2a62, 0x3d2158, 0x1c1a3c};
	// Red where the sea stands higher than today, blue where it stands lower.
	static constexpr uint32 Level[] = {0x1b1a5a, 0x2f56a8, 0x7db3de, 0xf1efe8, 0xf0a964, 0xcf4b32, 0x5f0f1e};
	static constexpr uint32 People[] = {0x5a5e62, 0xf7f7f4}; // as FImpactFolk has the living
	static constexpr uint32 Flood[] = {0x0c3a42, 0x11616a, 0x2a9095, 0x71c3bd, 0xd3f1e4};
	static constexpr uint32 Arrival[] = {0xf9b4e1, 0xe274bf, 0xb13f95, 0x6f2468, 0x2a0f33}; // the first is the brightest
	switch (Of)
	{
	case Layer::Pressure: return Pressure;
	case Layer::Wind: return Wind;
	case Layer::Warming: return Warming;
	case Layer::Flash: return Flash;
	case Layer::SkyHeat: return SkyHeat;
	case Layer::Shaking: return Shaking;
	case Layer::Debris: return Debris;
	case Layer::Tsunami: return Tsunami;
	case Layer::Radiation:
	case Layer::Fallout: return Radiation;
	case Layer::Death: return Death;
	case Layer::Moved: return Moved;
	case Layer::Ozone: return Ozone;
	case Layer::Sunburn: return Sunburn;
	case Layer::Ash: return Ash;
	case Layer::Cooling: return Cooling;
	case Layer::Lights: return Lights;
	case Layer::Radio: return Radio;
	case Layer::Power: return Power;
	case Layer::Celsius: return Celsius;
	case Layer::Change: return Change;
	case Layer::Height: return Height;
	case Layer::Breath: return Breath;
	case Layer::Level: return Level;
	case Layer::Flood: return Flood;
	case Layer::People: return People;
	default: return Arrival;
	}
}

// As the screen shows it, not as light.
FVector3f RampAt(Layer Of, double Place)
{
	const TConstArrayView<uint32> Colours = RampColours(Of);
	const double Stops = static_cast<double>(impact::scale(Of).stops.size());
	const double At = FMath::Clamp(Place * Stops / (Stops - 1), 0.0, 1.0) * (Colours.Num() - 1);
	const int32 First = FMath::Min(static_cast<int32>(At), Colours.Num() - 2);
	const auto Of3 = [](uint32 Hex) { return FVector3f(Hex >> 16 & 255, Hex >> 8 & 255, Hex & 255) / 255; };
	return FMath::Lerp(Of3(Colours[First]), Of3(Colours[First + 1]), static_cast<float>(At - First));
}

FVector Outward(double LatitudeDeg, double LongitudeDeg) { return FRotator(LatitudeDeg, LongitudeDeg, 0).Vector(); }
FVector EastOf(double LongitudeDeg) { return FRotator(0, LongitudeDeg + 90, 0).Vector(); }
FVector NorthOf(double LatitudeDeg, double LongitudeDeg) { return FRotator(LatitudeDeg + 90, LongitudeDeg, 0).Vector(); }

template <typename Type> uint64 Mix(uint64 Seed, const Type& Value) { return CityHash64WithSeed(reinterpret_cast<const char*>(&Value), sizeof(Value), Seed); }
} // namespace

TConstArrayView<Layer> UImpactOverlay::All(const AImpactScene& Scene)
{
	static constexpr Layer Asteroid[] = {Layer::People, Layer::Pressure, Layer::Wind, Layer::Warming, Layer::SkyHeat, Layer::Flash, Layer::Shaking, Layer::Debris, Layer::Tsunami, Layer::Cooling, Layer::Death, Layer::Arrival};
	static constexpr Layer Bombs[] = {Layer::People, Layer::Pressure, Layer::Wind, Layer::Flash, Layer::Radiation, Layer::Fallout, Layer::Cooling, Layer::Death, Layer::Arrival};
	static constexpr Layer Quake[] = {Layer::People, Layer::Shaking, Layer::Moved, Layer::Tsunami, Layer::Death, Layer::Arrival};
	static constexpr Layer Star[] = {Layer::People, Layer::Sunburn, Layer::Ozone};
	static constexpr Layer Volcano[] = {Layer::People, Layer::Ash, Layer::Cooling, Layer::Death, Layer::Arrival};
	static constexpr Layer Solar[] = {Layer::People, Layer::Lights, Layer::Power, Layer::Radio};
	static constexpr Layer Warmth[] = {Layer::People, Layer::Celsius, Layer::Change};
	static constexpr Layer Still[] = {Layer::People, Layer::Height, Layer::Breath}, Rushing[] = {Layer::People, Layer::Height, Layer::Wind}, Moon[] = {Layer::People, Layer::Level, Layer::Flood, Layer::Height};
	return Scene.IsNuclear() ? MakeArrayView(Bombs) : Scene.IsQuake() ? MakeArrayView(Quake) : Scene.IsStar() ? MakeArrayView(Star) : Scene.IsVolcano() ? MakeArrayView(Volcano) : Scene.IsSolar() ? MakeArrayView(Solar) : Scene.IsWarmth() ? MakeArrayView(Warmth) : Scene.IsStill() ? (Scene.Slowed().Slowing().sudden ? MakeArrayView(Rushing) : MakeArrayView(Still)) : Scene.IsMoon() ? MakeArrayView(Moon) : MakeArrayView(Asteroid);
}

// The map of a comet is of all pieces. Only the time until the blast arrives is that of the piece shown, like the clock.
static bool OfAll(const AImpactScene& Scene, Layer Of) { return Scene.IsComet() && Of != Layer::Arrival; }

bool UImpactOverlay::Happens(const AImpactScene& Scene, Layer Of)
{
	if (Of == Layer::People)
		return FImpactPlaces::People() != nullptr;
	if (Scene.IsNuclear())
		return Of == Layer::Cooling ? Scene.YearsAfter() && Scene.YearsAfter()->Matters() : impact::happens(Of, Scene.Attack().Strike());
	if (Scene.IsQuake())
		return Of == Layer::Tsunami ? Scene.Tremor().MovesSea() : impact::happens(Of, Scene.Tremor().Quake()) && FImpactQuake::Countries();
	if (Scene.IsStar())
		return Scene.Shine().Harms() && impact::happens(Of, Scene.Shine().Star());
	if (Scene.IsSolar())
		return impact::happens(Of, Scene.Solar().Storm());
	if (Scene.IsWarmth())
		return Scene.Warm() != nullptr;
	if (Scene.IsStill())
		return Scene.Slowed().Slowing().sudden ? Scene.Slowed().Rush() && Scene.Slowed().Rush()->extremes() : Scene.Slowed().Known() != nullptr;
	if (Scene.IsMoon())
		return Scene.Nearing().Sea() && Scene.Nearing().Sea()->extremes();
	if (Scene.IsVolcano())
		return Scene.Vent().Known() && impact::happens(Of, *Scene.Vent().Known()->Volcano);
	if (Of == Layer::Cooling)
		return Scene.GetsDark();
	if (Of == Layer::Tsunami)
		return UImpactOcean::CanRaise(Scene.Sim());
	if (OfAll(Scene, Of))
		return Scene.AllPieces() && impact::happens(Of, *Scene.AllPieces()->Comet);
	if (Scene.IsFluid())
		return Of != Layer::Flash;
	return Of == Layer::Warming || Of == Layer::SkyHeat ? impact::Reentry::suits(Scene.Sim()) : impact::happens(Of, Scene.Sim());
}

// Where the whole world gets 5 degrees colder on average, most of the land gets colder than the other scale goes.
bool AImpactScene::IsWide(Layer Of) const
{
	if (Of != Layer::Cooling || IsFluid())
		return IsFast();
	const double Colder = YearsAfter() ? YearsAfter()->Years->coldestWorld() : DarkYears() && DarkYears()->Years.best ? DarkYears()->Years.best->coldestWorld() : 0;
	return Colder > 5;
}

bool UImpactOverlay::HasNow(const AImpactScene& Scene, Layer Of)
{
	if (Of == Layer::People)
		return FImpactFolk::Knows(Scene);
	if (Scene.IsNuclear() || Scene.IsEverywhere()) // whose map is always of the moment shown
		return false;
	if (Of == Layer::Tsunami || Scene.IsStar())
		return true;
	if (OfAll(Scene, Of))
		return false;
	if (Scene.IsQuake())
		return Of == Layer::Shaking;
	if (Scene.IsVolcano())
		return Of == Layer::Ash || Of == Layer::Cooling;
	if (Scene.IsSolar())
		return Of != Layer::Power;
	if (Of == Layer::Warming || Of == Layer::SkyHeat)
		return Happens(Scene, Of);
	return Scene.IsFluid() && (Of == Layer::Pressure || Of == Layer::Wind || Of == Layer::Debris);
}

FLinearColor UImpactOverlay::Colour(Layer Of, double Place)
{
	const FVector3f C = RampAt(Of, Place) * 255;
	return FLinearColor::FromSRGBColor(FColor(static_cast<uint8>(FMath::RoundToInt32(C.X)), static_cast<uint8>(FMath::RoundToInt32(C.Y)), static_cast<uint8>(FMath::RoundToInt32(C.Z))));
}

void UImpactOverlay::BeginDestroy()
{
	if (Work.IsValid())
		Work.Wait();
	Super::BeginDestroy();
}

void UImpactOverlay::Write(FField& Field, int32 Index, std::optional<double> Value)
{
	const impact::LayerScale& Scale = impact::scale(Field.Layer, Field.bGiant, Field.bSlow);
	double Place = Value ? Scale.place(*Value) : -1;
	if (Scale.whole && Value)
		Place = FMath::Max(Place, 0.05); // the ground lets the colours fade out below this
	Field.Values[Index] = Place > -1 ? FVector2f(static_cast<float>(Place), 1) : FVector2f(-1, 0);
}

// The chance of dying goes in jumps. The colours show such an edge well, but a line along it would follow the cells of the sheet, so the ground is
// told where not to draw one: around cells that are half the way from one stop to the next apart from one of their neighbours.
void UImpactOverlay::MarkJumps(FField& Field)
{
	const float Stops = static_cast<float>(impact::scale(Field.Layer).stops.size());
	if (Field.Layer != Layer::Death)
		return;
	const int32 Size = Field.Columns;
	TArray<FVector2f> Range; // the lowest and the highest of three in a row
	Range.SetNumUninitialized(Field.Values.Num());
	const auto Of = [&](int32 Index) { return Field.Values[Index].Y > 0 ? FMath::Max(Field.Values[Index].X, -1 / Stops) : -1 / Stops; };
	for (int32 i = 0; i < Range.Num(); ++i)
	{
		const float Before = Of(i % Size ? i - 1 : i), Here = Of(i), After = Of((i + 1) % Size ? i + 1 : i);
		Range[i] = FVector2f(FMath::Min3(Before, Here, After), FMath::Max3(Before, Here, After));
	}
	for (int32 i = 0; i < Range.Num(); ++i)
	{
		const FVector2f &Over = Range[FMath::Max(i - Size, i % Size)], &Here = Range[i], &Under = Range[i + Size < Range.Num() ? i + Size : i];
		if (FMath::Max3(Over.Y, Here.Y, Under.Y) - FMath::Min3(Over.X, Here.X, Under.X) > 0.5f / Stops)
			Field.Values[i].Y += 4; // as Art/materials.py has it
	}
}

// Cells without a value get that of their neighbours, though still marked as having none. Otherwise the picture would run
// through all the colours of the scale at the edge between the two.
void UImpactOverlay::Mend(FField& Field)
{
	const TArray<FVector2f> Was = Field.Values;
	const bool bAround = Field.Kind != EKind::Sheet;
	for (int32 Row = 0; Row < Field.Rows; ++Row)
		for (int32 Column = 0; Column < Field.Columns; ++Column)
		{
			FVector2f& Here = Field.Values[Row * Field.Columns + Column];
			if (Here.Y > 0)
				continue;
			float Sum = 0, Count = 0;
			for (int32 Up = FMath::Max(Row - 1, 0); Up <= FMath::Min(Row + 1, Field.Rows - 1); ++Up)
				for (int32 Side = Column - 1; Side <= Column + 1; ++Side)
				{
					if (!bAround && (Side < 0 || Side >= Field.Columns))
						continue;
					const FVector2f& There = Was[Up * Field.Columns + (Side + Field.Columns) % Field.Columns];
					Sum += There.X * There.Y, Count += There.Y;
				}
			if (Count > 0)
				Here.X = Sum / Count;
		}
	if (!bAround || !Field.bGiant)
		return;
	// The fluid simulation has a value for every 7 degrees or so around ground zero. Averaging whether there is one with
	// the neighbours rounds off the corners that would leave along the edge of an area.
	TArray<FVector2f> Is = Field.Values;
	for (int32 Row = 1; Row + 1 < Field.Rows; ++Row)
		for (int32 Column = 0; Column < Field.Columns; ++Column)
		{
			float Sum = 0;
			for (int32 Up = -1; Up <= 1; ++Up)
				for (int32 Side = -1; Side <= 1; ++Side)
					Sum += Field.Values[(Row + Up) * Field.Columns + (Column + Side + Field.Columns) % Field.Columns].Y * (Up ? 0.25f : 0.5f) * (Side ? 0.25f : 0.5f);
			Is[Row * Field.Columns + Column].Y = Sum;
		}
	Field.Values = MoveTemp(Is);
}

void UImpactOverlay::Follow(const AImpactScene& Scene, const FVector2D& Middle, double ReachM)
{
	if (Work.IsValid() && Work.IsReady())
	{
		if (const TSharedPtr<const FField> Done = Work.Consume())
		{
			Shown = Done;
			bDrawn = false;
			Show();
		}
	}
	if (!Chosen || !Happens(Scene, *Chosen))
	{
		Wanted = 0;
		return;
	}
	const Layer Of = *Chosen;
	if (Of == Layer::People)
	{
		Wanted = 0;
		if (Folk.Follow(Scene, Middle, ReachM, bNow && HasNow(Scene, Of)))
		{
			const int32 Size = Folk.Picture()->Sheet->Size;
			if (!Crowds || Crowds->GetSizeX() != Size)
				Crowds = ImpactPicture::Make(Size, Size, PF_B8G8R8A8, false);
			ImpactPicture::Send(Crowds, Folk.Picture()->Colours);
		}
		return;
	}
	const bool bMoment = bNow && HasNow(Scene, Of);
	const std::shared_ptr<const impact::Air> Air = Scene.GetAir();
	const std::shared_ptr<const impact::Sea> Sea = Scene.GetOcean()->GetSea();

	// What the picture depends on. Moving pictures change with the time, but not before the last one is finished.
	uint64 Key = Mix(Mix(Mix(1, Of), bMoment), Scene.GetEvent());
	const bool bYears = (Scene.IsNuclear() || Scene.IsRock()) && Of == Layer::Cooling;
	const bool bSheet = (Scene.IsNuclear() && !bYears) || ((Scene.IsQuake() || OfAll(Scene, Of)) && Of != Layer::Tsunami && !bYears);
	uint64 Felt = 0;
	if (bSheet)
	{
		// Sharp enough for the view, and a little wider so that it can be dragged. It never needs to be finer than 20 m.
		const double Half = FMath::Clamp(1.6 * ReachM, 0.5 * 20 * SheetSize, UE_DOUBLE_PI * impact::kEarthRadiusM);
		const double Away = impact::kEarthRadiusM * FMath::Acos(FMath::Clamp(FVector::DotProduct(Outward(Middle.X, Middle.Y), Outward(SheetAt.X, SheetAt.Y)), -1.0, 1.0));
		if (SheetHalfM <= 0 || (Half / SheetHalfM < 0.6 || Half / SheetHalfM > 1.05) || Away > 0.35 * SheetHalfM)
		{
			SheetHalfM = Half;
			SheetAt = Middle;
		}
		Key = Mix(Mix(Mix(Key, Scene.IsNuclear() ? Scene.Attack().Version() : Scene.IsComet() ? 2 * Scene.AllPieces()->Of + Scene.AllPieces()->bWhole : Scene.Tremor().Version()), SheetHalfM), SheetAt);
		Felt = Key;
		if (bMoment)
			Key = Mix(Key, FMath::Max(Scene.GetTime(), 0.0));
	}
	else
	{
		const FVector Place(Scene.LatitudeDeg, Scene.LongitudeDeg, 0);
		Key = Mix(Mix(Key, Scene.IsQuake() ? Scene.Tremor().Version() : Scene.IsStar() ? Scene.Shine().Version() : Scene.IsVolcano() ? Scene.Vent().Version() / 2 : Scene.IsSolar() ? Scene.Solar().Version() : Scene.IsWarmth() ? Scene.WarmVersion() : Scene.IsStill() ? 0u : Scene.IsMoon() ? Scene.Nearing().Version() : bYears ? Scene.Attack().Version() : Scene.Number()), Scene.IsFluid());
		if (Scene.IsWarmth())
			Key = Mix(Mix(Key, Scene.IsPass()), FMath::RoundToDouble(Scene.WarmDays() / 5));
		if (Scene.IsStill())
			Key = Scene.Slowed().Rush() ? Mix(Mix(Key, Scene.Slowed().Rush()), Of == Layer::Wind ? FMath::RoundToDouble(Scene.Slowed().Rush()->progress().seconds / 7200) : FMath::RoundToDouble(Scene.GetTime() / 120)) : Mix(Key, FMath::RoundToDouble(200 * (1 - FMath::Square(Scene.Turning()))));
		if (Scene.IsMoon())
			Key = Mix(Mix(Key, Scene.Nearing().Sea()), Of == Layer::Flood ? FMath::RoundToDouble(Scene.Nearing().Sea()->progress().seconds / 7200) : FMath::RoundToDouble(Scene.GetTime() / 300));
		if (Of == Layer::Tsunami)
			Key = Mix(Mix(Mix(Key, Sea.get()), Sea ? FMath::FloorToInt32(Sea->progress().seconds / 600) : 0), Place);
		else
			Key = Mix(Mix(Key, Air.get()), Scene.Sim().simulatedBlast());
		if (bMoment)
			Key = Mix(Key, Of == Layer::Tsunami ? Scene.GetTime() : Scene.IsStar() ? FMath::RoundToDouble(Scene.GetTime() / 86400) : Scene.IsSolar() ? FMath::RoundToDouble(Scene.GetTime() / 300) : Scene.AirSeconds());
		if (Scene.IsFluid() && Of == Layer::Death)
			Key = Mix(Key, FMath::FloorToInt32(Scene.GetFluidProgress() * 50));
	}
	Wanted = Key;
	if (Work.IsValid() || (Shown && Shown->Of == Key))
		return;

	const TSharedRef<FField> Field = MakeShared<FField>();
	Field->Of = Key;
	Field->Layer = Of;
	Field->bGiant = Scene.IsWide(Of), Field->bSlow = Scene.IsVolcano();
	Field->Event = static_cast<uint8>(Scene.GetEvent());
	const auto Lay = [&Field](EKind Kind, int32 Columns, int32 Rows) {
		Field->Kind = Kind;
		Field->Columns = Columns;
		Field->Rows = Rows;
		Field->Values.Init(FVector2f(-1, 0), Columns * Rows);
	};
	// Every place around ground zero, by its distance and its direction from the way the asteroid travels.
	const auto Around = [](FField& F, TFunctionRef<std::optional<impact::Reading>(double DistanceM, double Bearing)> Read) {
		ParallelFor(F.Rows, [&](int32 Row) {
			for (int32 Column = 0; Column < F.Columns; ++Column)
			{
				const std::optional<impact::Reading> There = Read(DistanceOf(Row, F.Rows), UE_DOUBLE_TWO_PI * Column / F.Columns);
				Write(F, Row * F.Columns + Column, There ? std::optional(There->value) : std::nullopt);
			}
		}, EParallelForFlags::BackgroundPriority);
	};

	if (bYears)
	{
		Lay(EKind::World, 144, 72);
		// How much colder the coldest month gets at each place.
		TFunction<double(double, double)> Coldest;
		if (Scene.IsRock())
			Coldest = [Known = *Scene.DarkYears()](double Latitude, double Longitude) { return Known.Years.best->coldest(Latitude, Longitude); };
		else
			Coldest = [Years = Scene.YearsAfter()->Years](double Latitude, double Longitude) { return Years->coldest(Latitude, Longitude); };
		Work = FImpactWork::Start([Field, Coldest = MoveTemp(Coldest)]() -> TSharedPtr<const FField> {
			for (int32 i = 0; i < Field->Values.Num(); ++i)
				Write(*Field, i, FMath::Max(0.0, Coldest((i / Field->Columns + 0.5) / Field->Rows * 180 - 90, (i % Field->Columns + 0.5) / Field->Columns * 360 - 180)));
			Mend(*Field);
			return Field;
		});
	}
	else if (Scene.IsNuclear())
	{
		Lay(EKind::Sheet, SheetSize, SheetSize);
		Field->LatitudeDeg = SheetAt.X, Field->LongitudeDeg = SheetAt.Y, Field->HalfM = SheetHalfM;
		Work = FImpactWork::Start([Field, Attack = Scene.Attack().Shared()]() -> TSharedPtr<const FField> {
			const std::vector<float> Values = impact::strikeMap(*Attack, Field->Layer, Field->LatitudeDeg, Field->LongitudeDeg, Field->HalfM, Field->Columns);
			for (int32 i = 0; i < Field->Values.Num(); ++i)
				Write(*Field, i, Values[i]);
			Mend(*Field);
			MarkJumps(*Field);
			return Field;
		});
	}
	else if (bSheet && OfAll(Scene, Of))
	{
		Lay(EKind::Sheet, SheetSize, SheetSize);
		Field->LatitudeDeg = SheetAt.X, Field->LongitudeDeg = SheetAt.Y, Field->HalfM = SheetHalfM;
		Work = FImpactWork::Start([Field, Comet = Scene.AllPieces()->Comet]() -> TSharedPtr<const FField> {
			const std::vector<float> Values = impact::cometMap(*Comet, Field->Layer, Field->LatitudeDeg, Field->LongitudeDeg, Field->HalfM, Field->Columns);
			for (int32 i = 0; i < Field->Values.Num(); ++i)
				Write(*Field, i, Values[i]);
			Mend(*Field);
			MarkJumps(*Field);
			return Field;
		});
	}
	else if (bSheet)
	{
		Lay(EKind::Sheet, SheetSize, SheetSize);
		Field->LatitudeDeg = SheetAt.X, Field->LongitudeDeg = SheetAt.Y, Field->HalfM = SheetHalfM;
		if (!Shaken)
			Shaken = MakeShared<FShaken, ESPMode::ThreadSafe>();
		Work = FImpactWork::Start([Field, Quake = Scene.Tremor().Shared(), Lands = FImpactQuake::Countries(), Floor = UImpactOcean::Relief(), bMoment, Felt, Time = Scene.GetTime(), Kept = Shaken]() -> TSharedPtr<const FField> {
			const auto Map = [&](Layer Of) { return impact::quakeMap(*Quake, *Lands, Of, Field->LatitudeDeg, Field->LongitudeDeg, Field->HalfM, Field->Columns); };
			// Only one of these runs at a time, so nobody else touches what is kept.
			if (bMoment && Kept->Of != Felt)
				Kept->Strength = Map(Layer::Shaking), Kept->Seconds = Map(Layer::Arrival), Kept->Of = Felt;
			std::vector<float> Whole = bMoment ? std::vector<float>() : Map(Field->Layer);
			// Nobody lives at sea. The table of countries reaches some way out, so that small islands and harbours have one.
			if (Field->Layer == Layer::Death && !bMoment)
			{
				Field->Deadliest = 0;
				for (int32 i = 0; i < Field->Values.Num(); ++i)
				{
					if (Whole[i] < 1e-4f)
						continue;
					const FVector2D From((2 * (i % Field->Columns + 0.5) / Field->Columns - 1) * Field->HalfM, (2 * (i / Field->Columns + 0.5) / Field->Columns - 1) * Field->HalfM);
					const FVector2D Place = AImpactScene::PlaceFrom(Field->LatitudeDeg, Field->LongitudeDeg, From.Size(), FMath::RadiansToDegrees(FMath::Atan2(From.X, From.Y)));
					if (Floor && UImpactOcean::DepthOn(*Floor, Place.X, Place.Y) > 0)
						Whole[i] = 0;
					Field->Deadliest = FMath::Max(Field->Deadliest, Whole[i]);
				}
			}
			const std::vector<float>& Values = bMoment ? Kept->Strength : Whole;
			for (int32 i = 0; i < Field->Values.Num(); ++i)
				Write(*Field, i, bMoment && (Kept->Seconds[i] <= 0 || Kept->Seconds[i] > Time) ? std::nullopt : std::optional<double>(Values[i]));
			Mend(*Field);
			return Field;
		});
	}
	else if (Scene.IsStar())
	{
		Lay(EKind::World, 144, 72);
		Work = FImpactWork::Start([Field, Star = Scene.Shine().Shared(), Seconds = bMoment ? std::optional<double>(Scene.GetTime()) : std::nullopt]() -> TSharedPtr<const FField> {
			const std::vector<float> Values = impact::starMap(*Star, Field->Layer, Field->Columns, Field->Rows, Seconds);
			for (int32 i = 0; i < Field->Values.Num(); ++i)
				Write(*Field, i, Values[i]);
			Mend(*Field);
			return Field;
		});
	}
	else if (Scene.IsSolar())
	{
		Lay(EKind::World, 288, 144);
		Work = FImpactWork::Start([Field, Storm = Scene.Solar().Shared(), Seconds = bMoment ? std::optional<double>(Scene.GetTime()) : std::nullopt]() -> TSharedPtr<const FField> {
			const std::vector<float> Values = impact::solarMap(*Storm, Field->Layer, Field->Columns, Field->Rows, Seconds);
			for (int32 i = 0; i < Field->Values.Num(); ++i)
				Write(*Field, i, Values[i]);
			Mend(*Field);
			return Field;
		});
	}
	else if (Scene.IsWarmth())
	{
		Lay(EKind::World, 144, 72);
		Work = FImpactWork::Start([Field, Years = Scene.Warm(), Days = Scene.WarmDays()]() -> TSharedPtr<const FField> {
			for (int32 i = 0; i < Field->Values.Num(); ++i)
			{
				const std::optional<impact::Reading> There = impact::read(Field->Layer, *Years, (i / Field->Columns + 0.5) / Field->Rows * 180 - 90, (i % Field->Columns + 0.5) / Field->Columns * 360 - 180, Days);
				Write(*Field, i, There ? std::optional(There->value) : std::nullopt);
			}
			return Field;
		});
	}
	else if (Scene.IsStill())
	{
		Lay(EKind::World, 720, 360);
		Work = FImpactWork::Start([Field, Earth = Scene.Slowed().Known()->Earth, Turning = Scene.Turning(), Rush = Scene.Slowed().Slowing().sudden ? Scene.Slowed().SharedRush() : nullptr, Seconds = Scene.GetTime()]() -> TSharedPtr<const FField> {
			for (int32 i = 0; i < Field->Values.Num(); ++i)
			{
				const double Latitude = (i / Field->Columns + 0.5) / Field->Rows * 180 - 90, Longitude = (i % Field->Columns + 0.5) / Field->Columns * 360 - 180;
				const std::optional<impact::Reading> There = Rush ? impact::read(Field->Layer, *Rush, Latitude, Longitude, Seconds) : impact::read(Field->Layer, *Earth, Latitude, Longitude, Turning);
				Write(*Field, i, There ? std::optional(There->value) : std::nullopt);
			}
			return Field;
		});
	}
	else if (Scene.IsMoon())
	{
		Lay(EKind::World, 720, 360);
		Work = FImpactWork::Start([Field, Sea = Scene.Nearing().SharedSea(), Seconds = Scene.GetTime()]() -> TSharedPtr<const FField> {
			ParallelFor(Field->Rows, [&](int32 Row) {
				for (int32 Column = 0; Column < Field->Columns; ++Column)
				{
					const std::optional<impact::Reading> There = impact::read(Field->Layer, *Sea, (Row + 0.5) / Field->Rows * 180 - 90, (Column + 0.5) / Field->Columns * 360 - 180, Seconds);
					Write(*Field, Row * Field->Columns + Column, There ? std::optional(There->value) : std::nullopt);
				}
			}, EParallelForFlags::BackgroundPriority);
			return Field;
		});
	}
	else if (Scene.IsVolcano())
	{
		// The cold changes smoothly over the whole world, and the ash quickly near the volcano.
		Lay(Of == Layer::Cooling ? EKind::World : EKind::Around, Of == Layer::Cooling ? 144 : AroundColumns, Of == Layer::Cooling ? 72 : AroundRows);
		Work = FImpactWork::Start([Field, Around, Volcano = Scene.Vent().Known()->Volcano, Heading = FMath::DegreesToRadians(Scene.HeadingDeg), Seconds = bMoment ? std::optional<double>(FMath::Max(Scene.GetTime(), 0.0)) : std::nullopt]() -> TSharedPtr<const FField> {
			const FVector Up = Outward(Volcano->latitudeDeg, Volcano->longitudeDeg), East = EastOf(Volcano->longitudeDeg), North = NorthOf(Volcano->latitudeDeg, Volcano->longitudeDeg);
			const auto Read = [&](const FVector2D& Place) { return impact::read(Field->Layer, *Volcano, Place.X, Place.Y, Seconds); };
			if (Field->Kind == EKind::Around)
				Around(*Field, [&](double DistanceM, double Bearing) {
					const double Angle = FMath::Min(DistanceM / impact::kEarthRadiusM, UE_DOUBLE_PI);
					return Read(AImpactScene::PlaceOf(Up * FMath::Cos(Angle) + (North * FMath::Cos(Bearing + Heading) + East * FMath::Sin(Bearing + Heading)) * FMath::Sin(Angle)));
				});
			else ParallelFor(Field->Rows, [&](int32 Row) {
				for (int32 Column = 0; Column < Field->Columns; ++Column)
				{
					const std::optional<impact::Reading> There = Read(FVector2D((Row + 0.5) / Field->Rows * 180 - 90, (Column + 0.5) / Field->Columns * 360 - 180));
					Write(*Field, Row * Field->Columns + Column, There ? std::optional(There->value) : std::nullopt);
				}
			}, EParallelForFlags::BackgroundPriority);
			Mend(*Field);
			return Field;
		});
	}
	else if (Of == Layer::Tsunami)
	{
		if (!Sea || Sea->progress().seconds <= 0)
			return;
		Lay(EKind::World, WorldColumns, WorldRows);
		Work = FImpactWork::Start([Field, Sea, bMoment, Time = Scene.GetTime()]() -> TSharedPtr<const FField> {
			std::vector<float> Heights, Arrivals;
			if (bMoment)
				Sea->heights(FMath::Max(Time, 0.0), WorldColumns, WorldRows, Heights);
			else
				Sea->peaks(WorldColumns, WorldRows, Heights, Arrivals);
			const std::vector<float> Shores = Sea->shores(WorldColumns, WorldRows, Heights);
			Field->Shores.Append(Shores.data(), static_cast<int32>(Shores.size()));
			for (int32 i = 0; i < Field->Values.Num(); ++i)
				Write(*Field, i, Heights[i] > 0 ? std::optional<double>(Heights[i]) : std::nullopt);
			Mend(*Field);
			return Field;
		});
	}
	else if (bMoment)
	{
		if (!Air)
			return;
		Lay(EKind::Around, 64, 128);
		Work = FImpactWork::Start([Field, Air, Around, Seconds = Scene.AirSeconds()]() -> TSharedPtr<const FField> {
			Around(*Field, [&](double DistanceM, double Bearing) { return impact::readNow(Field->Layer, *Air, DistanceM, Bearing, Seconds); });
			Mend(*Field);
			return Field;
		});
	}
	else
	{
		if (Scene.IsFluid() && !Air)
			return;
		const std::shared_ptr<const impact::Simulation> Sim = std::make_shared<const impact::Simulation>(Scene.Sim());
		if (!Scene.IsFluid() || Of == Layer::Shaking)
		{
			Lay(EKind::Around, AroundColumns, AroundRows);
			Work = FImpactWork::Start([Field, Sim, Around]() -> TSharedPtr<const FField> {
				Around(*Field, [&](double DistanceM, double Bearing) { return impact::read(Field->Layer, *Sim, DistanceM, Bearing); });
				Mend(*Field);
				return Field;
			});
		}
		else if (Of == Layer::Death)
		{
			Lay(EKind::Around, 4, AroundRows);
			Work = FImpactWork::Start([Field, Sim, Air, Around, Risks = Scene.FluidRisks()]() -> TSharedPtr<const FField> {
				Around(*Field, [&](double DistanceM, double Bearing) { return impact::read(Layer::Death, *Sim, *Air, Risks, DistanceM, Bearing); });
				Mend(*Field);
				return Field;
			});
		}
		else
		{
			if (!Outlooks)
				Outlooks = MakeShared<FOutlooks, ESPMode::ThreadSafe>();
			Lay(EKind::Around, DayColumns, DayRows);
			Work = FImpactWork::Start([Field, Air, Days = Outlooks]() -> TSharedPtr<const FField> {
				// Only one of these runs at a time, so nobody else touches the table.
				if (Days->Of != Air)
				{
					Days->Values.SetNum(DayRows * DayColumns);
					ParallelFor(DayRows, [&](int32 Row) {
						const double Metres = FMath::Clamp(DistanceOf(Row, DayRows), 1.0, UE_DOUBLE_PI * impact::kEarthRadiusM * (1 - 1e-9));
						for (int32 Column = 0; Column < DayColumns; ++Column)
							Days->Values[Row * DayColumns + Column] = Air->outlookAt(Metres, UE_DOUBLE_TWO_PI * Column / DayColumns);
					}, EParallelForFlags::BackgroundPriority);
					Days->Of = Air;
				}
				for (int32 i = 0; i < Field->Values.Num(); ++i)
				{
					const std::optional<impact::Reading> There = impact::read(Field->Layer, Days->Values[i]);
					Write(*Field, i, There ? std::optional(There->value) : std::nullopt);
				}
				Mend(*Field);
				return Field;
			});
		}
	}
}

void UImpactOverlay::Show()
{
	if (!Shown || bDrawn)
		return;
	const bool bWrap = Shown->Kind != EKind::Sheet;
	if (!Picture || Picture->GetSizeX() != Shown->Columns || Picture->GetSizeY() != Shown->Rows || (Picture->AddressX == TA_Wrap) != bWrap)
		Picture = ImpactPicture::Make(Shown->Columns, Shown->Rows, PF_G32R32F, bWrap); // with half as many bits the lines at the stops get as wide as rivers
	TArray<FVector2f> Values = Shown->Values;
	if (!Shown->Shores.IsEmpty())
	{
		const impact::Danger Drowns = impact::dangers(Layer::Tsunami)[0];
		for (int32 i = 0; i < Shown->Shores.Num(); ++i)
			Values[i].Y += 4 * static_cast<uint8>(Drowns.of(Shown->Shores[i])); // as Art/materials.py has it
	}
	ImpactPicture::Send(Picture, MakeArrayView(reinterpret_cast<const float*>(Values.GetData()), 2 * Values.Num()));

	constexpr int32 Steps = 256;
	if (!Ramp)
		Ramp = ImpactPicture::Make(Steps, 1, PF_FloatRGBA, false);
	TArray<FFloat16> Colours;
	for (int32 i = 0; i < Steps; ++i)
	{
		const FVector3f C = RampAt(Shown->Layer, static_cast<double>(i) / (Steps - 1));
		Colours.Append({FFloat16(C.X), FFloat16(C.Y), FFloat16(C.Z), FFloat16(1.f)});
	}
	ImpactPicture::Send(Ramp, Colours);
	bDrawn = true;
}

void UImpactOverlay::Apply(UMaterialInstanceDynamic* Material, const AImpactScene& Scene, bool bOn) const
{
	if (bOn && Chosen == Layer::People && Folk.Picture() && Crowds)
	{
		const FImpactFolk::FSheet& On = *Folk.Picture()->Sheet;
		Material->SetTextureParameterValue(TEXT("Field"), Crowds);
		Material->SetVectorParameterValue(TEXT("Paint"), FLinearColor(4, static_cast<float>(On.HalfM), 1, static_cast<float>(On.Size)));
		Material->SetVectorParameterValue(TEXT("SheetUp"), FLinearColor(Scene.FromEarth(Outward(On.LatitudeDeg, On.LongitudeDeg))));
		Material->SetVectorParameterValue(TEXT("SheetEast"), FLinearColor(Scene.FromEarth(EastOf(On.LongitudeDeg))));
		Material->SetVectorParameterValue(TEXT("SheetNorth"), FLinearColor(Scene.FromEarth(NorthOf(On.LatitudeDeg, On.LongitudeDeg))));
		return;
	}
	// While another quantity is being worked out the last one is no use, because the key already belongs to the next.
	const bool bFits = bOn && Chosen && Shown && bDrawn && Shown->Layer == *Chosen && Shown->Event == static_cast<uint8>(Scene.GetEvent());
	if (!bFits)
	{
		// Dimmed all the same, so that the map does not flash.
		Material->SetVectorParameterValue(TEXT("Paint"), FLinearColor(bOn && Chosen ? 2.f : 0.f, 1e-3f, 1, 0));
		return;
	}
	Material->SetTextureParameterValue(TEXT("Field"), Picture);
	Material->SetTextureParameterValue(TEXT("Ramp"), Ramp);
	Material->SetVectorParameterValue(TEXT("Paint"), FLinearColor(static_cast<float>(Shown->Kind), Shown->Kind == EKind::Sheet ? static_cast<float>(Shown->HalfM) : static_cast<float>(Shown->Columns),
		static_cast<float>(impact::scale(Shown->Layer).stops.size()), static_cast<float>(Shown->Rows)));
	// On the scale that the picture was made with.
	FVector4f Limits(-9, -9, -9, -9);
	const impact::Dangers& Kills = Scene.DangersOf(Shown->Layer);
	for (int32 i = 0; i < 4 && !IsAshore(Shown->Layer); ++i)
		if (const double Limit = i % 2 ? Kills[i / 2].most : Kills[i / 2].some; FMath::IsFinite(Limit))
			Limits[i] = static_cast<float>(impact::scale(Shown->Layer, Shown->bGiant, Shown->bSlow).place(Limit));
	Material->SetVectorParameterValue(TEXT("Danger"), FLinearColor(Limits.X, Limits.Y, Limits.Z, Limits.W));
	Material->SetVectorParameterValue(TEXT("SheetUp"), FLinearColor(Scene.FromEarth(Outward(Shown->LatitudeDeg, Shown->LongitudeDeg))));
	Material->SetVectorParameterValue(TEXT("SheetEast"), FLinearColor(Scene.FromEarth(EastOf(Shown->LongitudeDeg))));
	Material->SetVectorParameterValue(TEXT("SheetNorth"), FLinearColor(Scene.FromEarth(NorthOf(Shown->LatitudeDeg, Shown->LongitudeDeg))));
}

double UImpactOverlay::PlaceAt(const AImpactScene& Scene, double LatitudeDeg, double LongitudeDeg) const
{
	if (Chosen == Layer::People)
	{
		const TOptional<FImpactFolk::FHere> There = Folk.At(Scene, LatitudeDeg, LongitudeDeg, true);
		return There ? impact::scale(Layer::People).place(There->PerKm2) : -1;
	}
	if (!Chosen || !Shown || Shown->Layer != *Chosen)
		return -1;
	const FField& F = *Shown;
	const FVector Out = Outward(LatitudeDeg, LongitudeDeg);
	double Column, Row;
	if (F.Kind == EKind::Sheet)
	{
		const FVector Up = Outward(F.LatitudeDeg, F.LongitudeDeg);
		const double East = FVector::DotProduct(Out, EastOf(F.LongitudeDeg)), North = FVector::DotProduct(Out, NorthOf(F.LatitudeDeg, F.LongitudeDeg));
		const double Flat = FMath::Sqrt(East * East + North * North), Part = Flat > 0 ? FMath::Atan2(Flat, FVector::DotProduct(Out, Up)) * impact::kEarthRadiusM / Flat / F.HalfM : 0;
		Column = (East * Part + 1) / 2 * F.Columns - 0.5, Row = (North * Part + 1) / 2 * F.Rows - 0.5;
	}
	else if (F.Kind == EKind::World)
		Column = (LongitudeDeg + 180) / 360 * F.Columns - 0.5, Row = (LatitudeDeg + 90) / 180 * F.Rows - 0.5;
	else
	{
		const FVector There = Scene.FromEarth(Out);
		Column = FMath::Atan2(There.Y, There.X) / UE_DOUBLE_TWO_PI * F.Columns;
		Row = RowOf(impact::kEarthRadiusM * FMath::Atan2(FVector2D(There.X, There.Y).Size(), There.Z), F.Rows);
	}
	if (F.Kind == EKind::Sheet && (Column < 0 || Row < 0 || Column > F.Columns - 1 || Row > F.Rows - 1))
		return -1;
	const int32 C = FMath::FloorToInt32(Column), R = FMath::Clamp(FMath::FloorToInt32(Row), 0, F.Rows - 2);
	const auto Value = [&F](int32 X, int32 Y) {
		const FVector2f& There = F.Values[Y * F.Columns + ((X % F.Columns) + F.Columns) % F.Columns];
		return FVector2f(There.X, FMath::Fmod(There.Y, 4.f));
	};
	const float X = static_cast<float>(Column - C), Y = static_cast<float>(FMath::Clamp(Row - R, 0.0, 1.0));
	const FVector2f At = FMath::Lerp(FMath::Lerp(Value(C, R), Value(C + 1, R), X), FMath::Lerp(Value(C, R + 1), Value(C + 1, R + 1), X), Y);
	return At.Y > 0.5f ? At.X : -1;
}

impact::Harm UImpactOverlay::HarmAt(const AImpactScene& Scene, double LatitudeDeg, double LongitudeDeg) const
{
	if (!Chosen)
		return impact::Harm::None;
	if (!IsAshore(*Chosen))
	{
		const std::optional<impact::Reading> There = At(Scene, LatitudeDeg, LongitudeDeg);
		return There ? impact::worst(Scene.DangersOf(*Chosen), There->value) : impact::Harm::None;
	}
	return impact::dangers(Layer::Tsunami)[0].of(ShoreAt(LatitudeDeg, LongitudeDeg));
}

double UImpactOverlay::ShoreAt(double LatitudeDeg, double LongitudeDeg) const
{
	if (!Chosen || !IsAshore(*Chosen) || !IsReady() || Shown->Shores.IsEmpty())
		return -1;
	// The worst of the cells around it, as the red line has it.
	const double Column = (LongitudeDeg + 180) / 360 * Shown->Columns - 0.5, Row = (LatitudeDeg + 90) / 180 * Shown->Rows - 0.5;
	double Worst = -1;
	for (const int32 Up : {0, 1})
		for (const int32 Side : {0, 1})
		{
			const int32 C = FMath::FloorToInt32(Column) + Side, R = FMath::Clamp(FMath::FloorToInt32(Row) + Up, 0, Shown->Rows - 1);
			Worst = FMath::Max<double>(Worst, Shown->Shores[R * Shown->Columns + (C % Shown->Columns + Shown->Columns) % Shown->Columns]);
		}
	return Worst;
}

std::optional<impact::Reading> UImpactOverlay::At(const AImpactScene& Scene, double LatitudeDeg, double LongitudeDeg) const
{
	if (!Chosen || !Happens(Scene, *Chosen))
		return std::nullopt;
	const Layer Of = *Chosen;
	const bool bMoment = bNow && HasNow(Scene, Of);
	if (Of == Layer::People)
	{
		const TOptional<FImpactFolk::FHere> There = Folk.At(Scene, LatitudeDeg, LongitudeDeg, bMoment);
		if (!There || There->PerKm2 < 0.05)
			return std::nullopt;
		const bool bHurt = There->Killed < 0.005 && There->Hurt >= 0.005;
		return impact::Reading{There->PerKm2, There->Killed >= 0.005 ? "{0}% killed" : bHurt ? "{0}% hurt" : "", 100 * (bHurt ? There->Hurt : There->Killed)};
	}
	if (Scene.IsNuclear() && Of == Layer::Cooling)
		return impact::Reading{FMath::Max(0.0, Scene.YearsAfter()->Years->coldest(LatitudeDeg, LongitudeDeg))};
	if (Scene.IsRock() && Of == Layer::Cooling)
		return impact::Reading{Scene.DarkYears()->Years.best->coldest(LatitudeDeg, LongitudeDeg)};
	if (Scene.IsNuclear())
		return impact::read(Of, Scene.Attack().Strike().at(LatitudeDeg, LongitudeDeg));
	if (Of == Layer::Tsunami)
	{
		// From the picture, because the sea keeps no numbers for single places at a moment.
		const double Place = PlaceAt(Scene, LatitudeDeg, LongitudeDeg);
		return Place >= 0 ? std::optional(impact::Reading{Scene.ScaleOf(Of).value(Place)}) : std::nullopt;
	}
	if (OfAll(Scene, Of))
		return impact::read(Of, *Scene.AllPieces()->Comet, LatitudeDeg, LongitudeDeg);
	if (Scene.IsQuake())
	{
		const impact::Quake& Quake = Scene.Tremor().Quake();
		impact::QuakeHere Here = Quake.shaking(LatitudeDeg, LongitudeDeg);
		if (Of == Layer::Moved)
			Here.moved = Quake.moved(LatitudeDeg, LongitudeDeg);
		return (bMoment && Here.strongSeconds > Scene.GetTime()) || (Of == Layer::Death && UImpactOcean::DepthAt(LatitudeDeg, LongitudeDeg) > 0) ? std::nullopt : impact::read(Of, Quake, Here, FImpactQuake::Countries()->at(LatitudeDeg, LongitudeDeg));
	}
	if (Scene.IsVolcano())
		return !Happens(Scene, Of) ? std::nullopt : impact::read(Of, *Scene.Vent().Known()->Volcano, LatitudeDeg, LongitudeDeg, bMoment ? std::optional<double>(Scene.GetTime()) : std::nullopt);
	if (Scene.IsStar())
		return impact::read(Of, Scene.Shine().Star(), LatitudeDeg, LongitudeDeg, bMoment ? std::optional<double>(Scene.GetTime()) : std::nullopt);
	if (Scene.IsWarmth())
		return Scene.Warm() ? impact::read(Of, *Scene.Warm(), LatitudeDeg, LongitudeDeg, Scene.WarmDays()) : std::nullopt;
	if (Scene.IsStill() && Scene.Slowed().Slowing().sudden)
		return Scene.Slowed().Rush() ? impact::read(Of, *Scene.Slowed().Rush(), LatitudeDeg, LongitudeDeg, Scene.GetTime()) : std::nullopt;
	if (Scene.IsStill())
		return Scene.Slowed().Known() ? impact::read(Of, *Scene.Slowed().Known()->Earth, LatitudeDeg, LongitudeDeg, Scene.Turning()) : std::nullopt;
	if (Scene.IsMoon())
		return Scene.Nearing().Sea() ? impact::read(Of, *Scene.Nearing().Sea(), LatitudeDeg, LongitudeDeg, Scene.GetTime()) : std::nullopt;
	if (Scene.IsSolar())
		return impact::read(Of, Scene.Solar().Storm(), LatitudeDeg, LongitudeDeg, bMoment ? std::optional<double>(Scene.GetTime()) : std::nullopt);
	const FVector There = Scene.FromEarth(Outward(LatitudeDeg, LongitudeDeg));
	const double Metres = impact::kEarthRadiusM * FMath::Atan2(FVector2D(There.X, There.Y).Size(), There.Z), Bearing = FMath::Atan2(There.Y, There.X);
	const std::shared_ptr<const impact::Air> Air = Scene.GetAir();
	if (bMoment)
		return Air ? impact::readNow(Of, *Air, Metres, Bearing, Scene.AirSeconds()) : std::nullopt;
	if (!Scene.IsFluid())
		return impact::read(Of, Scene.Sim(), Metres, Bearing);
	return Air ? impact::read(Of, Scene.Sim(), *Air, Scene.FluidRisks(), Metres, Bearing) : std::nullopt;
}
