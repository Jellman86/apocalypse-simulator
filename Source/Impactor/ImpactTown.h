#pragma once

#include "CoreMinimal.h"
#include "ImpactCore/StreetMap.h"
#include "ImpactCore/Terrain.h"

struct FRandomStream;

// The points and triangles of a town, a village or a wood, on flat ground around the observer. X is north, Y is east and Z is up.
// Real outlines of buildings, streets, woods and water where there is a map of them, and an invented town otherwise.
class FImpactTown
{
public:
	static constexpr double ReachM = 2200; // from the observer
	static double FarM(double LatitudeDeg); // and that of the outskirts, which only have what can be seen from there. The same as ReachM where there are none
	enum EKind
	{
		Wall,
		Roof,
		Street = 4,
		Field,
		Car,
		Water
	};
	// One entry for each point. `Off` is where it is from the middle of its house or tree in metres, `High` its height and that of the
	// whole thing, `Luck` two numbers from 0 to 1 for each thing, `What` its kind, and which piece of the thing it is on. That has 100 more
	// for buildings that take more than an ordinary house.
	TArray<FVector> Points, Normals;
	TArray<int32> Triangles;
	TArray<FVector2D> Off, High, Luck, What;
	TArray<FColor> Colours;
	// Trees are not made of these points. Each is a copy of one that has grown in Art/forest.py.
	enum class EPlant : uint8
	{
		Round,
		Tall,
		Spreading,
		Spruce,
		Pine,
		Palm,
		Count
	};
	struct FPlant
	{
		FVector At; // in metres
		double Tall = 0, Turned = 0;
		FVector2D Dice; // as `Luck`
		EPlant Kind;
	};
	TArray<FPlant> Trees;
	int32 Houses = 0;
	bool bReal = false;
	double BuiltM = ReachM; // how far every building is there
	double WoodPerM2 = 0;	// trees in a wood, close by
	struct FBlock
	{
		TArray<FVector2D, TInlineAllocator<4>> Corners;
		FVector2D Middle = FVector2D::ZeroVector;
		double Top = 0, Foot = 0; // metres above its own ground, and how high that lies
	};
	TArray<FBlock> Blocks; // every building again, for where one can see from
	// The eyes of somebody who wants to look that way: 30 m above the place itself, or on a roof nearby if houses stand in front of it.
	static FVector Lookout(const TArray<FBlock>& Blocks, const FVector2D& Toward);

	static FImpactTown Invent(double PeopleKm2, double Wooded, double LatitudeDeg, uint32 Seed);
	static FImpactTown Of(const impact::StreetMap& Map, double Wooded, double LatitudeDeg, uint32 Seed);
	// What lies around that, out to FarM(): plainer, and thinning out with the distance instead of ending somewhere.
	struct FCore
	{
		double BuiltM = 0, WoodPerM2 = 0;
	};
	static FImpactTown Outskirts(const impact::StreetMap& Map, const FCore& Core, double Wooded, double LatitudeDeg, uint32 Seed);
	// Cut like a cake, so that the card can leave out the slices that are out of sight.
	TArray<FImpactTown> Slices(int32 Many) const;
	// From level ground to how it really lies: things stand upright on it, and streets and fields follow it.
	// Around ground zero the scene has level ground, and out to twice as far it turns into the real one.
	struct FLevel
	{
		FVector2D Middle = FVector2D::ZeroVector; // north and east of the middle of the town
		double FromM = 0; // or 0 for none
		bool operator==(const FLevel& Other) const { return FMath::IsNearlyEqual(FromM, Other.FromM, 0.5) && Middle.Equals(Other.Middle, 0.5); }
	};
	void Settle(const impact::Terrain& Land, const FLevel& Level);
	// Whether so many people could live in the buildings on the map. In some countries most are missing.
	static bool Fits(const impact::StreetMap& Map, double PeopleKm2);

private:
	struct FThing
	{
		FVector2D Middle = FVector2D::ZeroVector, Dice = FVector2D::ZeroVector;
		double Tall = 0;
		bool bStrong = false;
	};
	int32 Put(const FThing& Of, const FVector2D& Place, double Z, EKind Kind, int32 Piece, const FVector& Normal, const FColor& Colour);
	void Quad(int32 A, int32 B, int32 C, int32 D) { Triangles.Append({A, B, C, A, C, D}); }
	void Box(const FThing& Of, const FVector2D& At, const FVector2D& Along, const FVector2D& Half, double Low, double Up, int32 Piece, const FColor& Colour); // on a roof
	// A standing building. The outline runs anticlockwise on a map, then come yards.
	void Build(const std::vector<impact::MapRing>& Rings, double Foot, double Top, bool bFine, FRandomStream& Dice);
	void Plant(const FVector2D& At, bool bNeedles, double Tall, double Palms, FRandomStream& Dice);
	void Park(const FVector2D& At, const FVector2D& Along, FRandomStream& Dice);
	void Pave(const TArray<FVector2D>& Line, double Wide, int32 Type, double Z);
	void Spread(const std::vector<impact::MapRing>& Rings, EKind Kind, double Z, const FColor& Colour);
};
