#include "ImpactFolk.h"

#include "Async/ParallelFor.h"
#include "ImpactCore/Layers.h"
#include "ImpactMap.h"
#include "ImpactPace.h"
#include "ImpactScene.h"
#include "ImpactWork.h"

namespace
{
template <typename Type> uint64 Mixed(uint64 Seed, const Type& Value) { return CityHash64WithSeed(reinterpret_cast<const char*>(&Value), sizeof(Value), Seed); }

FLinearColor Shade(uint32 Dark, uint32 Light, double Place)
{
	const auto Of = [](uint32 C, int32 Shift) { return static_cast<float>((C >> Shift) & 255) / 255.f; };
	const float Part = FMath::Clamp(static_cast<float>(Place), 0.f, 1.f);
	return FLinearColor(FMath::Lerp(Of(Dark, 16), Of(Light, 16), Part), FMath::Lerp(Of(Dark, 8), Of(Light, 8), Part), FMath::Lerp(Of(Dark, 0), Of(Light, 0), Part));
}

// The sphere around the middle of Earth, in Earth's own axes.
FVector OutOf(double Latitude, double Longitude) { return FRotator(Latitude, Longitude, 0).Vector(); }
} // namespace

// The blue and the red are told apart by people who cannot see red or green, too, and by how bright they are.
FLinearColor FImpactFolk::Alive(double Place) { return Shade(0x5a5e62, 0xf7f7f4, Place); }
FLinearColor FImpactFolk::Killed(double Place) { return Shade(0x8a201c, 0xff5a4c, Place); }
FLinearColor FImpactFolk::Hurt(double Place) { return Shade(0x2b5f86, 0x74c8f4, Place); }

bool FImpactFolk::Knows(const AImpactScene& Scene) { return Scene.DeathsOf() != 0; }

uint64 FImpactFolk::EventOf(const AImpactScene& Scene)
{
	const uint64 Of = Scene.DeathsOf();
	if (!Of || !Scene.IsRock() || Scene.IsComet() || !Scene.IsFluid())
		return Of;
	return Mixed(Of, FMath::FloorToInt32(Scene.GetFluidProgress() * 20)); // which gets to know more on its way
}

// The seconds that the event has been going on for, as impact::Course counts them.
double FImpactFolk::Clock(const AImpactScene& Scene, bool bNow)
{
	return !bNow ? 1e12 : Scene.IsComet() ? Scene.GetTime() + Scene.SinceFirst() : Scene.IsRock() ? Scene.AirSeconds() : Scene.GetTime();
}

const impact::Course* FImpactFolk::Course(const AImpactScene& Scene) const
{
	return Sum && Sum->Of && Sum->Of == EventOf(Scene) ? &Sum->Course : nullptr;
}

int32 FImpactFolk::FSheet::CellAt(double Latitude, double Longitude) const
{
	const impact::Bearing Way = impact::bearingTo(LatitudeDeg, LongitudeDeg, Latitude, Longitude);
	const double Turn = FMath::DegreesToRadians(Way.degrees);
	const int32 Column = FMath::FloorToInt32((Way.distanceM * FMath::Sin(Turn) / HalfM + 1) / 2 * Size), Row = FMath::FloorToInt32((Way.distanceM * FMath::Cos(Turn) / HalfM + 1) / 2 * Size);
	return Column < 0 || Row < 0 || Column >= Size || Row >= Size ? -1 : Row * Size + Column;
}

TOptional<FImpactFolk::FHere> FImpactFolk::At(const AImpactScene& Scene, double Latitude, double Longitude, bool bNow) const
{
	const FSheet* On = Shown ? Shown->Sheet.Get() : nullptr;
	const int32 Cell = On ? On->CellAt(Latitude, Longitude) : -1;
	if (Cell < 0)
		return {};
	FHere Out;
	const double Area = impact::cellAreaM2(On->HalfM, On->Size, Cell % On->Size, Cell / On->Size);
	Out.PerKm2 = Area > 0 ? On->Living[Cell] / (Area / 1e6) : 0;
	if (!On->Lots.empty() && On->Lots[Cell].seconds <= Clock(Scene, bNow))
		Out.Killed = On->Lots[Cell].killed, Out.Hurt = On->Lots[Cell].hurt;
	return Out;
}

bool FImpactFolk::Follow(const AImpactScene& Scene, const FVector2D& Middle, double ReachM, bool bNow)
{
	bool bNew = false;
	if (Work.IsValid() && Work.IsReady())
	{
		const FDone Done = Work.Consume();
		Sum = Done.Sum, Sheet = Done.Sheet;
		if (Done.Picture)
			Shown = Done.Picture, bNew = true;
	}
	const std::shared_ptr<const impact::People> People = FImpactPlaces::People();
	if (!People)
		return bNew;
	const uint64 Event = EventOf(Scene);
	// Sharp enough for the view, and a little wider so that it can be dragged. The people are only known by squares of 900 m.
	const int32 Size = FImpactPace::Size() >= 2 ? 1536 : 768;
	const double Half = FMath::Clamp(1.6 * ReachM, 200.0 * Size / 2, UE_DOUBLE_PI * impact::kEarthRadiusM);
	const double Away = impact::kEarthRadiusM * FMath::Acos(FMath::Clamp(FVector::DotProduct(OutOf(Middle.X, Middle.Y), OutOf(Around.X, Around.Y)), -1.0, 1.0));
	if (HalfM <= 0 || Half / HalfM < 0.6 || Half / HalfM > 1.05 || Away > 0.35 * HalfM)
		HalfM = Half, Around = Middle;
	const uint64 Square = Mixed(Mixed(Mixed(Mixed(1, Event), HalfM), Around), Size);
	const double Seconds = Clock(Scene, bNow);
	const impact::Course* Known = Course(Scene);
	// A new picture for every four hundredth of the people who are killed or hurt.
	const auto Step = [](double Part, double Whole) { return Whole > 0 ? FMath::FloorToInt32(400 * Part / Whole) : 0; };
	Wanted = Mixed(Mixed(Square, Known ? Step(Known->killedBy(Seconds), Known->killed()) : -1), Known ? Step(Known->hurtBy(Seconds), Known->hurt()) : -1);
	if (Work.IsValid() || (Shown && Shown->Of == Wanted))
		return bNew;

	// What the numbers are made from, copied here because the scene goes on without them.
	TFunction<TSharedRef<const FSum>()> Count;
	if (Event && (!Sum || Sum->Of != Event))
	{
		const TSharedRef<FSum> Next = MakeShared<FSum>();
		Next->Of = Event;
		const std::shared_ptr<const impact::Countries> Lands = FImpactQuake::Countries();
		const FVector2D Zero(Scene.LatitudeDeg, Scene.LongitudeDeg);
		constexpr double Everywhere = 2.1e7;
		if (Scene.IsNuclear())
			Count = [Next, People, Lands, Strike = Scene.Attack().Shared()] {
				Next->Strike = Strike;
				Next->Course = impact::Course::of(*Strike, *People, Lands.get());
				return Next;
			};
		else if (Scene.IsQuake())
			Count = [Next, People, Lands, Quake = Scene.Tremor().Shared()] {
				Next->Lots = [Quake, Lands, Of = impact::lotsOf(*Quake, *Lands)](double Latitude, double Longitude) { return Of(Latitude, Longitude); }; // which looks at both
				Next->Course = impact::Course::of(Next->Lots, *People, Lands.get(), Quake->latitudeDeg(), Quake->longitudeDeg(), Everywhere);
				return Next;
			};
		else if (Scene.IsVolcano())
			Count = [Next, People, Lands, Volcano = Scene.Vent().Known()->Volcano] {
				Next->Lots = impact::lotsOf(*Volcano);
				Next->Course = impact::Course::of(Next->Lots, *People, Lands.get(), Volcano->latitudeDeg, Volcano->longitudeDeg, Everywhere);
				return Next;
			};
		else if (Scene.IsComet())
			Count = [Next, People, Lands, Comet = Scene.AllPieces()->Comet, Zero] {
				Next->Lots = impact::lotsOf(*Comet);
				Next->Course = impact::Course::of(Next->Lots, *People, Lands.get(), Zero.X, Zero.Y, Everywhere);
				return Next;
			};
		else
			Count = [Next, People, Lands, Sim = std::make_shared<const impact::Simulation>(Scene.Sim()), Air = Scene.IsFluid() ? Scene.GetAir() : nullptr, Risks = Scene.IsFluid() ? Scene.FluidRisks() : std::vector<impact::RiskRing>(), Zero, Heading = Scene.HeadingDeg] {
				Next->Lots = Air ? impact::lotsOf(*Sim, *Air, Risks, Zero.X, Zero.Y) : impact::lotsOf(*Sim, Zero.X, Zero.Y, Heading);
				Next->Course = impact::Course::of(Next->Lots, *People, Lands.get(), Zero.X, Zero.Y, Everywhere);
				return Next;
			};
	}
	Work = FImpactWork::Start([Count = MoveTemp(Count), Before = Event ? Sum : nullptr, Old = Sheet, People, Square, Size, Place = Around, Wide = HalfM, Seconds, Of = Wanted]() -> FDone {
		FDone Out;
		Out.Sum = Count ? TSharedPtr<const FSum>(Count()) : Before;
		Out.Sheet = Old;
		if (!Old || Old->Of != Square)
		{
			const TSharedRef<FSheet> Next = MakeShared<FSheet>();
			Next->Of = Square, Next->LatitudeDeg = Place.X, Next->LongitudeDeg = Place.Y, Next->HalfM = Wide, Next->Size = Size;
			Next->Living = impact::peopleMap(*People, Place.X, Place.Y, Wide, Size);
			if (Out.Sum)
				Next->Lots = Out.Sum->Strike ? impact::lotMap(*Out.Sum->Strike, Place.X, Place.Y, Wide, Size) : impact::lotMap(Out.Sum->Lots, Place.X, Place.Y, Wide, Size);
			Out.Sheet = Next;
		}
		const FSheet& From = *Out.Sheet;
		const TSharedRef<FPicture> Next = MakeShared<FPicture>();
		Next->Of = Of, Next->Sheet = Out.Sheet;
		Next->Colours.SetNumZeroed(4 * Size * Size);
		const impact::LayerScale& Scale = impact::scale(impact::Layer::People);
		const double Length = (Scale.stops.size() - 1.0) / Scale.stops.size();
		ParallelFor(Size, [&](int32 Row) {
			for (int32 Column = 0; Column < Size; ++Column)
			{
				const int32 Cell = Row * Size + Column;
				if (From.Living[Cell] <= 0)
					continue;
				const double Area = impact::cellAreaM2(From.HalfM, Size, Column, Row), Each = Area > 0 ? From.Living[Cell] / (Area / 1e6) : 0;
				const double Along = Scale.place(Each) / Length;
				const impact::Lot Lot = From.Lots.empty() || From.Lots[Cell].seconds > Seconds ? impact::Lot() : From.Lots[Cell];
				const FLinearColor C = Alive(Along) * FMath::Max(0.f, 1 - Lot.killed - Lot.hurt) + Killed(Along) * Lot.killed + Hurt(Along) * Lot.hurt;
				// Where hardly anybody lives the ground shows. Multiplied in, so that nothing dark creeps in between two cells.
				const float Cover = 0.96f * FMath::SmoothStep(0.f, 1.f, static_cast<float>(FMath::LogX(10.0, FMath::Max(Each, 1e-9)) + 1) / 2.f);
				uint8* To = &Next->Colours[4 * Cell];
				const auto Byte = [](float X) { return static_cast<uint8>(FMath::Clamp(FMath::RoundToInt32(255 * X), 0, 255)); };
				To[0] = Byte(C.B * Cover), To[1] = Byte(C.G * Cover), To[2] = Byte(C.R * Cover), To[3] = Byte(Cover);
			}
		}, EParallelForFlags::BackgroundPriority);
		Out.Picture = Next;
		return Out;
	});
	return bNew;
}
