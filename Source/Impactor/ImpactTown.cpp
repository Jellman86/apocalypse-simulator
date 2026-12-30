#include "ImpactTown.h"

#include "ImpactPace.h"

#include "Algo/BinarySearch.h"
#include "Math/RandomStream.h"

#include <algorithm>

using impact::AreaKind;
using impact::MapPoint;
using impact::MapRing;
using impact::RoadKind;

namespace
{
FVector2D Flat(const MapPoint& P) { return FVector2D(P.northM, P.eastM); }
MapPoint Mapped(const FVector2D& P) { return {P.Y, P.X}; }
// To the right of the way from A to B on a map: outwards, if the outline runs anticlockwise.
FVector2D Outwards(const FVector2D& A, const FVector2D& B) { return FVector2D(-(B.Y - A.Y), B.X - A.X).GetSafeNormal(); }

const FColor Walls[] = {{214, 205, 188}, {196, 178, 150}, {166, 110, 84}, {186, 160, 134}, {222, 220, 214}, {150, 92, 72}, {176, 168, 156}};
const FColor Tops[] = {{122, 62, 44}, {92, 58, 46}, {74, 74, 78}, {104, 98, 92}, {138, 78, 56}, {62, 60, 62}};
const FColor Slabs[] = {{186, 182, 174}, {160, 158, 154}, {204, 196, 182}, {142, 148, 154}, {176, 160, 142}};
const FColor Flats[] = {{120, 118, 114}, {98, 96, 94}, {138, 132, 124}, {112, 84, 70}};
template <typename T, std::size_t N>
const T& Any(const T (&From)[N], FRandomStream& Dice) { return From[Dice.RandHelper(static_cast<int32>(N))]; }

FColor Shaded(const FColor& C, double By)
{
	const auto One = [By](uint8 V) { return static_cast<uint8>(FMath::Clamp(FMath::RoundToInt32(V * By), 0, 255)); };
	return FColor(One(C.R), One(C.G), One(C.B));
}

// Where something is already: cells of three metres.
class FTaken
{
public:
	bool At(const FVector2D& P) const
	{
		const int32 i = Index(P);
		return i < 0 || Cells[i];
	}
	void Mark(const FVector2D& P)
	{
		if (const int32 i = Index(P); i >= 0)
			Cells[i] = true;
	}
	void MarkTriangle(const FVector2D& A, const FVector2D& B, const FVector2D& C)
	{
		const FVector2D Low = FVector2D::Min(A, FVector2D::Min(B, C)), Top = FVector2D::Max(A, FVector2D::Max(B, C));
		// Of a lake or a sea only what is near enough.
		constexpr double Edge = FImpactTown::ReachM;
		if (Low.X > Edge || Low.Y > Edge || Top.X < -Edge || Top.Y < -Edge)
			return;
		const double Whole = FVector2D::CrossProduct(B - A, C - A);
		for (double X = FMath::Max(Low.X, -Edge); X <= FMath::Min(Top.X, Edge) + Cell; X += Cell)
			for (double Y = FMath::Max(Low.Y, -Edge); Y <= FMath::Min(Top.Y, Edge) + Cell; Y += Cell)
			{
				const FVector2D P(FMath::Min(X, Top.X), FMath::Min(Y, Top.Y));
				const double U = FVector2D::CrossProduct(B - P, C - P), V = FVector2D::CrossProduct(C - P, A - P), W = FVector2D::CrossProduct(A - P, B - P);
				if (Whole > 0 ? FMath::Min3(U, V, W) >= 0 : FMath::Max3(U, V, W) <= 0)
					Mark(P);
			}
		for (const FVector2D& P : {A, B, C, (A + B) / 2, (B + C) / 2, (C + A) / 2})
			Mark(P);
	}

private:
	static constexpr double Cell = 3;
	static constexpr int32 Side = static_cast<int32>(2 * FImpactTown::ReachM / Cell) + 2;
	static int32 Index(const FVector2D& P)
	{
		const int32 X = FMath::FloorToInt32((P.X + FImpactTown::ReachM) / Cell), Y = FMath::FloorToInt32((P.Y + FImpactTown::ReachM) / Cell);
		return X < 0 || Y < 0 || X >= Side || Y >= Side ? -1 : X * Side + Y;
	}
	TBitArray<> Cells = TBitArray<>(false, Side * Side);
};

// A ball of triangles: an icosahedron, or one with each triangle cut in four.
struct FBall
{
	TArray<FVector> Ways;
	TArray<int32> Faces;

	explicit FBall(bool bCut)
	{
		const double Golden = (1 + FMath::Sqrt(5.0)) / 2;
		for (const double A : {-1.0, 1.0})
			for (const double B : {-Golden, Golden})
				Ways.Append({FVector(0, A, B).GetSafeNormal(), FVector(A, B, 0).GetSafeNormal(), FVector(B, 0, A).GetSafeNormal()});
		const auto Edge = [this](int32 A, int32 B) { return FVector::DistSquared(Ways[A], Ways[B]) < 1.5; }; // 1.05 apart, or 1.70
		for (int32 A = 0; A < 12; ++A)
			for (int32 B = A + 1; B < 12; ++B)
				for (int32 C = B + 1; C < 12; ++C)
					if (Edge(A, B) && Edge(B, C) && Edge(C, A))
						Faces.Append({A, B, C});
		if (!bCut)
			return;
		TMap<FIntPoint, int32> Middles;
		const auto Middle = [&](int32 A, int32 B) {
			int32& Which = Middles.FindOrAdd(FIntPoint(FMath::Min(A, B), FMath::Max(A, B)), -1);
			if (Which < 0)
				Which = Ways.Add((Ways[A] + Ways[B]).GetSafeNormal());
			return Which;
		};
		TArray<int32> Cut;
		for (int32 i = 0; i < Faces.Num(); i += 3)
		{
			const int32 A = Faces[i], B = Faces[i + 1], C = Faces[i + 2], AB = Middle(A, B), BC = Middle(B, C), CA = Middle(C, A);
			Cut.Append({A, AB, CA, B, BC, AB, C, CA, BC, AB, BC, CA});
		}
		Faces = MoveTemp(Cut);
	}
};

// How far trees, cars and all the small things on a house go, for a phone, a tablet, a laptop and a large graphics card.
constexpr double Reaches[] = {260, 340, 420, 750};

double Thins(double Metres, double Reach) { return 1 - FMath::SmoothStep(0.55 * Reach, Reach, Metres); }
double NeedlesAt(double LatitudeDeg) { return FMath::SmoothStep(48.0, 62.0, FMath::Abs(LatitudeDeg)); }
double TreeHeight(bool bNeedles, FRandomStream& Dice) { return Dice.FRandRange(6.f, 13.f) * (bNeedles ? 1.25 : 1); }

// The corners of an outline that matter: not those where it runs straight on.
MapRing Corners(const MapRing& Ring)
{
	MapRing Out;
	for (std::size_t i = 0; i < Ring.size(); ++i)
	{
		const FVector2D Before = Flat(Ring[(i + Ring.size() - 1) % Ring.size()]), Here = Flat(Ring[i]), After = Flat(Ring[(i + 1) % Ring.size()]);
		if (FMath::Abs(FVector2D::CrossProduct((Here - Before).GetSafeNormal(), (After - Here).GetSafeNormal())) > 0.16)
			Out.push_back(Ring[i]);
	}
	return Out;
}
} // namespace

int32 FImpactTown::Put(const FThing& Of, const FVector2D& Place, double Z, EKind Kind, int32 Piece, const FVector& Normal, const FColor& Colour)
{
	Points.Add(FVector(Place, Z) * 100);
	Normals.Add(Normal);
	Off.Add(Place - Of.Middle);
	High.Add(FVector2D(Z, Of.Tall));
	Luck.Add(Of.Dice);
	What.Add(FVector2D(Kind, Piece % 90 + (Of.bStrong ? 100 : 0)));
	Colours.Add(Colour);
	return Points.Num() - 1;
}

void FImpactTown::Box(const FThing& Of, const FVector2D& At, const FVector2D& Along, const FVector2D& Half, double Low, double Up, int32 Piece, const FColor& Colour)
{
	const FVector2D Across(-Along.Y, Along.X);
	FVector2D P[4];
	for (int32 i = 0; i < 4; ++i)
		P[i] = At + Along * (i == 1 || i == 2 ? Half.X : -Half.X) + Across * (i < 2 ? -Half.Y : Half.Y);
	int32 Lid[4];
	for (int32 i = 0; i < 4; ++i)
	{
		const FVector2D &A = P[i], &B = P[(i + 1) % 4];
		const FVector Out(((A + B) / 2 - At).GetSafeNormal(), 0);
		Quad(Put(Of, A, Low, Roof, Piece, Out, Colour), Put(Of, B, Low, Roof, Piece, Out, Colour), Put(Of, B, Up, Roof, Piece, Out, Colour), Put(Of, A, Up, Roof, Piece, Out, Colour));
		Lid[i] = Put(Of, A, Up, Roof, Piece, FVector::UpVector, Colour);
	}
	Quad(Lid[0], Lid[1], Lid[2], Lid[3]);
}

void FImpactTown::Build(const std::vector<MapRing>& Rings, double Foot, double Top, bool bFine, FRandomStream& Dice)
{
	const MapRing Outline = Corners(Rings[0]);
	if (Outline.size() < 3)
		return;
	const int32 Count = static_cast<int32>(Outline.size());
	const auto Corner = [&](int32 i) { return Flat(Outline[static_cast<std::size_t>((i + Count) % Count)]); };
	FThing Of;
	for (int32 i = 0; i < Count; ++i)
		Of.Middle += Corner(i) / Count;
	Of.Dice = FVector2D(Dice.FRand(), Dice.FRand());
	Of.Tall = Top;
	FBlock& Block = Blocks.AddDefaulted_GetRef();
	for (int32 i = 0; i < Count; ++i)
		Block.Corners.Add(Corner(i));
	Block.Middle = Of.Middle, Block.Top = Top;
	const double Area = impact::ringAreaM2(Outline);
	Of.bStrong = Top > 12 || Area > 900;
	const FColor Paint = Shaded(Of.bStrong && Dice.FRand() < 0.7 ? Any(Slabs, Dice) : Any(Walls, Dice), Dice.FRandRange(0.9f, 1.06f)), Tile = Any(Tops, Dice);
	int32 Piece = Dice.RandHelper(90);

	// What kind of roof: over four corners that are about square a ridge, over other small houses one that slopes to all sides, or none.
	bool bSquare = Count == 4 && Area < 1200, bAround = Rings.size() == 1 && Area < 700 && Top < 14;
	for (int32 i = 0; i < Count; ++i)
	{
		const FVector2D A = Corner(i), B = Corner(i + 1), C = Corner(i + 2);
		bSquare &= FMath::Abs(FVector2D::DotProduct((B - A).GetSafeNormal(), (C - B).GetSafeNormal())) < 0.3;
		bAround &= FVector2D::DotProduct(Outwards(A, B), A - Of.Middle) > 0.8; // the middle sees every side
	}
	const double Long = FMath::Max((Corner(1) - Corner(0)).Size(), (Corner(2) - Corner(1)).Size()), Short = bSquare ? FMath::Min((Corner(1) - Corner(0)).Size(), (Corner(2) - Corner(1)).Size()) : FMath::Sqrt(Area);
	const bool bRidge = Rings.size() == 1 && bSquare && Top < 16 && Short < 17 && Long < 12 * Short;
	const double Rise = bRidge ? 0.42 * Short : 0.26 * Short, Eaves = bRidge || bAround ? FMath::Max3(Foot + 2.3, Top - Rise, 0.55 * Top) : Top;

	const auto Side = [&](const FVector2D& A, const FVector2D& B, double Low, double Up) {
		const FVector2D Out = Outwards(A, B);
		const int32 Parts = bFine ? FMath::Clamp(FMath::RoundToInt32((B - A).Size() / 4.5), 1, 12) : 1;
		for (int32 i = 0; i < Parts; ++i, ++Piece)
		{
			const FVector2D From = FMath::Lerp(A, B, static_cast<double>(i) / Parts), To = FMath::Lerp(A, B, (i + 1.0) / Parts);
			const auto Add = [&](const FVector2D& P, double Z) { return Put(Of, P, Z, Wall, Piece, FVector(Out, 0), Paint); };
			Quad(Add(From, Low), Add(To, Low), Add(To, Up), Add(From, Up));
		}
	};
	for (int32 i = 0; i < Count; ++i)
		Side(Corner(i), Corner(i + 1), Foot, Eaves);
	for (std::size_t r = 1; r < Rings.size(); ++r)
		for (std::size_t i = 0; i < Rings[r].size(); ++i)
			Side(Flat(Rings[r][i]), Flat(Rings[r][(i + 1) % Rings[r].size()]), Foot, Eaves);

	const auto Slope = [&](const FVector2D& A, const FVector2D& B, const FVector2D& BTop, const FVector2D& ATop) {
		const FVector N(Outwards(A, B), 1);
		const int32 Parts = bFine ? FMath::Clamp(FMath::RoundToInt32((B - A).Size() / 4), 1, 12) : 1;
		for (int32 i = 0; i < Parts; ++i, ++Piece)
		{
			const double From = static_cast<double>(i) / Parts, To = (i + 1.0) / Parts;
			const auto Add = [&](const FVector2D& P, double Z) { return Put(Of, P, Z, Roof, Piece, N, Tile); };
			Quad(Add(FMath::Lerp(A, B, From), Eaves - 0.12), Add(FMath::Lerp(A, B, To), Eaves - 0.12), Add(FMath::Lerp(ATop, BTop, To), Top), Add(FMath::Lerp(ATop, BTop, From), Top));
		}
	};
	if (bRidge)
	{
		// Along the longer sides, with the roof standing out a little.
		const int32 S = (Corner(1) - Corner(0)).Size() >= (Corner(2) - Corner(1)).Size() ? 0 : 1;
		const FVector2D Way = (Corner(S + 1) - Corner(S)).GetSafeNormal(), Over = Outwards(Corner(S), Corner(S + 1));
		const FVector2D End = (Corner(S + 1) + Corner(S + 2)) / 2, Start = (Corner(S + 3) + Corner(S)) / 2;
		Slope(Corner(S) - Way * 0.3 + Over * 0.35, Corner(S + 1) + Way * 0.3 + Over * 0.35, End + Way * 0.3, Start - Way * 0.3);
		Slope(Corner(S + 2) + Way * 0.3 - Over * 0.35, Corner(S + 3) - Way * 0.3 - Over * 0.35, Start - Way * 0.3, End + Way * 0.3);
		for (const int32 At : {S + 1, S + 3})
		{
			const auto Add = [&](const FVector2D& P, double Z) { return Put(Of, P, Z, Wall, Piece, FVector(Outwards(Corner(At), Corner(At + 1)), 0), Paint); };
			Triangles.Append({Add(Corner(At), Eaves), Add(Corner(At + 1), Eaves), Add((Corner(At) + Corner(At + 1)) / 2, Top - 0.08)});
			++Piece;
		}
		// Chimneys, close to the ends of the ridge.
		if (bFine && Top - Foot > 4)
			for (const double Share : {0.16, 0.84})
				if (Dice.FRand() < 0.6)
					Box(Of, FMath::Lerp(Start, End, Share) + Over * Dice.FRandRange(-0.5f, 0.5f), Over, FVector2D(0.45, 0.32), Top - 0.6, Top + Dice.FRandRange(0.6f, 1.1f), Piece++, Dice.FRand() < 0.6 ? FColor(134, 84, 66) : Paint);
	}
	else
	{
		std::vector<MapRing> Lid = Rings;
		Lid[0] = Outline;
		if (bAround)
			for (int32 i = 0; i < Count; ++i)
			{
				const auto In = [&](int32 k) { return FMath::Lerp(Corner(k), Of.Middle, 0.62); };
				Slope(Corner(i) + (Corner(i) - Of.Middle).GetSafeNormal() * 0.4, Corner(i + 1) + (Corner(i + 1) - Of.Middle).GetSafeNormal() * 0.4, In(i + 1), In(i));
				Lid[0][static_cast<std::size_t>(i)] = Mapped(In(i));
			}
		const FColor Cover = bAround ? Tile : Any(Flats, Dice);
		// The walls stand up a little around a flat roof.
		const double Floor = bAround || Top - Foot < 5 ? Top : Top - (Of.bStrong ? 0.9 : 0.45);
		if (bFine && !bAround && Area > 120 && Top > 7)
			for (int32 i = FMath::Min(FMath::RoundToInt32(Dice.FRand() * Area / 260 + 0.6), 5); i > 0; --i)
			{
				// Stairs, lifts and what cools the rooms below, not too near the edge.
				const int32 At = Dice.RandHelper(Count);
				const FVector2D Way = (Corner(At + 1) - Corner(At)).GetSafeNormal(), Spot = FMath::Lerp((Corner(At) + Corner(At + 1)) / 2, Of.Middle, Dice.FRandRange(0.45f, 0.95f));
				Box(Of, Spot, Way, FVector2D(Dice.FRandRange(0.7f, 2.2f), Dice.FRandRange(0.6f, 1.5f)), Floor, Floor + Dice.FRandRange(1.f, 2.6f), Piece++, Shaded(Dice.FRand() < 0.5 ? Paint : FColor(150, 152, 154), Dice.FRandRange(0.8f, 1.f)));
			}
		const int32 First = Points.Num();
		for (const MapRing& Ring : Lid)
			for (const MapPoint& P : Ring)
				Put(Of, Flat(P), Floor, Roof, Piece, FVector::UpVector, Cover);
		for (const int i : impact::triangles(Lid))
			Triangles.Add(First + i);
	}
	++Houses;
}

void FImpactTown::Plant(const FVector2D& At, bool bNeedles, double Tall, bool bFine, FRandomStream& Dice)
{
	// Trees with leaves are round, tall or spreading.
	struct FShape
	{
		double Wide, Foot;
	};
	static constexpr FShape Shapes[] = {{0.31, 0.25}, {0.31, 0.25}, {0.22, 0.17}, {0.38, 0.32}};
	const FShape& Shape = Any(Shapes, Dice);
	const double Crown = Tall * (bNeedles ? 0.17 : Shape.Wide * Dice.FRandRange(0.88f, 1.12f)), Foot = Tall * (bNeedles ? 0.10 : Shape.Foot), Shade = Dice.FRandRange(0.8f, 1.15f);
	const FColor Leaf = Shaded(bNeedles ? FColor(40, 54, 38) : FColor(64, 83, 48), Shade), Bark(84, 72, 60);
	FThing Of;
	Of.Middle = At, Of.Dice = FVector2D(Dice.FRand(), Dice.FRand()), Of.Tall = Tall;
	const FVector Heart(At, 0.5 * (Foot + Tall)), Half(Crown, Crown, 0.5 * (Tall - Foot));
	const auto Set = [&](const FVector& P, const FVector& Normal, double Light) { return Put(Of, FVector2D(P), P.Z, Leaves, 0, Normal, Shaded(Leaf, Light)); };
	// A stem or a bough, thinner towards its end.
	const auto Stem = [&](const FVector& From, const FVector& To, double Thick, double Thin, int32 Sides) {
		const FVector Way = (To - From).GetSafeNormal(), Side = FVector::CrossProduct(Way, FMath::Abs(Way.Z) > 0.9 ? FVector::ForwardVector : FVector::UpVector).GetSafeNormal(), Over = FVector::CrossProduct(Way, Side);
		const int32 First = Points.Num();
		for (int32 k = 0; k < Sides; ++k)
		{
			const double Angle = k * UE_TWO_PI / Sides;
			const FVector Out = Side * FMath::Cos(Angle) + Over * FMath::Sin(Angle), Low = From + Out * Thick, Top = To + Out * Thin;
			Put(Of, FVector2D(Low), FMath::Max(Low.Z, 0.0), Trunk, 0, Out, Bark), Put(Of, FVector2D(Top), Top.Z, Trunk, 0, Out, Bark);
		}
		for (int32 k = 0; k < Sides; ++k)
			Quad(First + 2 * k, First + 2 * ((k + 1) % Sides), First + 2 * ((k + 1) % Sides) + 1, First + 2 * k + 1);
	};
	const bool bClose = bFine && At.Size() < 0.4 * Reaches[FImpactPace::Size()];
	const double Spin = Dice.FRandRange(0.f, UE_TWO_PI), Thick = 0.02 * Tall;
	Stem(FVector(At, 0), FVector(At, bNeedles ? 0.9 * Tall : bClose ? Heart.Z : 1.5 * Foot), Thick, Thick * (bNeedles ? 0.2 : 0.6), bClose ? 6 : 3);
	++Trees;
	if (bFine && bNeedles)
	{
		// Boughs in tiers, each a skirt with a ragged edge that hangs down over the next.
		const int32 Tiers = bClose ? 10 : 6, Points1 = bClose ? 16 : 10;
		for (int32 Tier = 0; Tier < Tiers; ++Tier)
		{
			const double Up = static_cast<double>(Tier) / Tiers, Deep = (Tall - Foot) / Tiers, Low = Foot + (Tall - Foot) * Up, Wide = Crown * (1.08 - Up) * Dice.FRandRange(0.88f, 1.12f);
			const double Turn = Spin + Tier * 2.4;
			const int32 Tip = Set(FVector(At, FMath::Min(Low + 1.9 * Deep, Tall)), FVector::UpVector, 0.62);
			const int32 First = Points.Num();
			for (int32 k = 0; k < Points1; ++k)
			{
				const double Angle = Turn + (k + Dice.FRandRange(-0.25f, 0.25f)) * UE_TWO_PI / Points1, R = Wide * (k % 2 ? 0.66 : 1.0) * Dice.FRandRange(0.88f, 1.12f);
				const FVector2D Out(FMath::Cos(Angle), FMath::Sin(Angle));
				Set(FVector(At + Out * R, Low - (k % 2 ? -0.25 : 0.12) * Deep), FVector(Out, 0.45).GetSafeNormal(), k % 2 ? 0.8 : 1.08);
			}
			for (int32 k = 0; k < Points1; ++k)
				Triangles.Append({Tip, First + k, First + (k + 1) % Points1});
		}
		return;
	}
	if (bFine)
	{
		// The crown is made of clumps, each at the end of a bough, and one in the middle. What lies inside another clump is left out.
		static const FBall Coarse(false), Smooth(true);
		const FBall& Ball = bClose ? Smooth : Coarse;
		const int32 Many = bClose ? 15 : 8;
		struct FClump
		{
			FVector Middle, Size;
		};
		TArray<FClump, TInlineAllocator<16>> Clumps;
		Clumps.Add({Heart, Half * 0.62});
		for (int32 i = 1; i < Many; ++i)
		{
			const double Z = FMath::Lerp(-0.62, 0.95, (i - 0.5) / (Many - 1)), Angle = Spin + i * 2.39996, R = FMath::Sqrt(1 - Z * Z);
			const double Size = Crown * (bClose ? Dice.FRandRange(0.36f, 0.54f) : Dice.FRandRange(0.5f, 0.64f));
			Clumps.Add({Heart + FVector(FMath::Cos(Angle) * R, FMath::Sin(Angle) * R, Z) * Half * (bClose ? Dice.FRandRange(0.52f, 0.74f) : Dice.FRandRange(0.42f, 0.6f)), FVector(Size, Size, 0.82 * Size)});
			if (bClose && i % 3 == 1)
				Stem(FVector(At, FMath::Lerp(Foot, Heart.Z, Dice.FRandRange(0.f, 0.8f))), Clumps.Last().Middle, 0.45 * Thick, 0.15 * Thick, 3);
		}
		TArray<TPair<int32, FVector>> Skin; // the points of it, and which way is out
		for (int32 i = 0; i < Clumps.Num(); ++i)
		{
			TArray<FVector, TInlineAllocator<42>> Here;
			TArray<int32, TInlineAllocator<42>> Index; // -1 until a triangle uses it
			TArray<bool, TInlineAllocator<42>> Hidden; // inside another clump
			for (const FVector& Way : Ball.Ways)
			{
				const FVector P = Clumps[i].Middle + Way * Clumps[i].Size * Dice.FRandRange(0.84f, 1.14f);
				bool bHidden = false;
				for (int32 j = 0; j < Clumps.Num() && !bHidden; ++j)
					bHidden = j != i && ((P - Clumps[j].Middle) / Clumps[j].Size).SizeSquared() < 0.72;
				Here.Add(P), Index.Add(-1), Hidden.Add(bHidden);
			}
			for (int32 k = 0; k < Ball.Faces.Num(); k += 3)
			{
				const int32* Face = &Ball.Faces[k];
				if (Hidden[Face[0]] && Hidden[Face[1]] && Hidden[Face[2]])
					continue;
				for (int32 c = 0; c < 3; ++c)
				{
					int32& Which = Index[Face[c]];
					const FVector& P = Here[Face[c]];
					if (Which < 0)
					{
						const FVector Whole = ((P - Heart) / Half), Out = (0.55 * Ball.Ways[Face[c]] + 0.45 * Whole.GetSafeNormal()).GetSafeNormal();
						// Less light gets inside the crown and under the clumps.
						Which = Set(P, Out, (0.66 + 0.40 * FMath::SmoothStep(0.45, 1.0, Whole.Size())) * (0.88 + 0.12 * Ball.Ways[Face[c]].Z));
						if (!Hidden[Face[c]])
							Skin.Add({Which, Out});
					}
					Triangles.Add(Which);
				}
			}
		}
		// Close by, twigs that stand out from it.
		for (int32 i = 0, Twigs = bClose && Skin.Num() ? 130 : 0; i < Twigs; ++i)
		{
			const TPair<int32, FVector>& Spot = Skin[Dice.RandHelper(Skin.Num())];
			const FVector Out = Spot.Value, P = Points[Spot.Key] / 100 + FVector(Dice.GetUnitVector()) * 0.10 * Crown;
			const FVector Aside = FVector::CrossProduct(Out, FVector(Dice.GetUnitVector())).GetSafeNormal(), Way = (Out + 0.8 * FVector(Dice.GetUnitVector())).GetSafeNormal();
			const double Size = Dice.FRandRange(0.025f, 0.06f) * Tall, Light = Dice.FRandRange(0.8f, 1.15f);
			const int32 First = Points.Num();
			for (int32 c = 0; c < 3; ++c)
				Set(P + (c == 2 ? Way * Size : Aside * (c ? 0.5 : -0.5) * Size - Out * 0.3 * Size), Out, Light);
			Triangles.Append({First, First + 1, First + 2});
		}
		return;
	}
	// Far away it is two rings and a point above and below, each a little out of true.
	const auto Add = [&](double Angle, double R, double Z) {
		const FVector2D Out(FMath::Cos(Angle), FMath::Sin(Angle));
		return Set(FVector(At + Out * R, Z), FVector(Out * FMath::Max(R, 0.01), bNeedles ? 0.35 * Crown : (Z - Heart.Z) * 2 * Crown / (Tall - Foot)).GetSafeNormal(), 0.94);
	};
	int32 Ring[2][6];
	const int32 Under = Add(0, 0, Foot), Over = Add(0, 0, Tall);
	for (int32 k = 0; k < 6; ++k)
	{
		const double Angle = Spin + k * UE_TWO_PI / 6;
		Ring[0][k] = Add(Angle, Crown * Dice.FRandRange(0.75f, 1.25f) * (bNeedles ? 1 : 0.82), Foot + (Tall - Foot) * (bNeedles ? 0.1 : 0.26));
		Ring[1][k] = Add(Angle + UE_TWO_PI / 12, Crown * Dice.FRandRange(0.75f, 1.25f) * (bNeedles ? 0.55 : 0.88), Foot + (Tall - Foot) * (bNeedles ? 0.52 : 0.68));
	}
	for (int32 k = 0; k < 6; ++k)
	{
		const int32 Next = (k + 1) % 6;
		Triangles.Append({Under, Ring[0][Next], Ring[0][k], Ring[0][k], Ring[0][Next], Ring[1][k], Ring[0][Next], Ring[1][Next], Ring[1][k], Ring[1][k], Ring[1][Next], Over});
	}
}

void FImpactTown::Park(const FVector2D& At, const FVector2D& Along, FRandomStream& Dice)
{
	static const FColor Paints[] = {{190, 192, 194}, {40, 42, 46}, {96, 100, 106}, {222, 222, 220}, {132, 30, 28}, {34, 56, 96}, {70, 78, 72}};
	FThing Of;
	Of.Middle = At, Of.Dice = FVector2D(Dice.FRand(), Dice.FRand()), Of.Tall = 1.45;
	const FVector2D Across(-Along.Y, Along.X);
	const FColor Paint = Any(Paints, Dice);
	const auto Box = [&](double Front, double Rear, double Wide, double Taper, double Low, double Up, const FColor& Colour) {
		int32 V[8];
		for (int32 i = 0; i < 8; ++i)
		{
			const double In = i < 4 ? 0 : Taper, X = i % 4 == 0 || i % 4 == 3 ? Rear + In : Front - In, Y = (i % 4 < 2 ? -1 : 1) * (Wide - In * 0.35);
			V[i] = Put(Of, At + Along * X + Across * Y, i < 4 ? Low : Up, Car, 0, FVector::UpVector, Colour);
		}
		for (int32 i = 0; i < 4; ++i)
			Quad(V[i], V[(i + 1) % 4], V[4 + (i + 1) % 4], V[4 + i]);
		Quad(V[4], V[5], V[6], V[7]);
	};
	Box(2.15, -2.15, 0.88, 0.12, 0.25, 0.85, Paint);
	Box(1.0, -1.75, 0.8, 0.45, 0.85, 1.42, FColor(30, 34, 40));
}

// A strip along a line. `Off` holds how far across and along it a point is, for the markings.
void FImpactTown::Pave(const TArray<FVector2D>& Line, double Wide, int32 Type, double Z)
{
	double Along = 0;
	int32 Before[2] = {-1, -1};
	for (int32 i = 0; i < Line.Num(); ++i)
	{
		if (i && (Line[i] - Line[i - 1]).IsNearlyZero(0.01))
			continue;
		Along += i ? (Line[i] - Line[i - 1]).Size() : 0;
		const FVector2D In = (Line[i] - Line[FMath::Max(i - 1, 0)]).GetSafeNormal(), Out = (Line[FMath::Min(i + 1, Line.Num() - 1)] - Line[i]).GetSafeNormal();
		const FVector2D Way = (In + Out).IsNearlyZero(1e-4) ? In : (In + Out).GetSafeNormal(), Across(-Way.Y, Way.X);
		const double Corner = 1 / FMath::Max(0.6, FMath::Abs(FVector2D::DotProduct(Way, In.IsZero() ? Out : In)));
		int32 Now[2];
		for (int32 k = 0; k < 2; ++k)
		{
			FThing Of;
			Of.Middle = Line[i] + Across * ((k ? 0.5 : -0.5) * Wide * Corner);
			Of.Dice = FVector2D(k ? 1 : -1, Along);
			Of.Tall = Wide;
			Now[k] = Put(Of, Of.Middle, Z, Street, Type, FVector::UpVector, FColor::White);
		}
		if (Before[0] >= 0)
			Quad(Before[0], Now[0], Now[1], Before[1]);
		Before[0] = Now[0], Before[1] = Now[1];
	}
}

void FImpactTown::Spread(const std::vector<MapRing>& Rings, EKind Kind, double Z, const FColor& Colour)
{
	const int32 First = Points.Num();
	for (const MapRing& Ring : Rings)
		for (const MapPoint& P : Ring)
		{
			FThing Of;
			Of.Middle = Flat(P);
			Put(Of, Of.Middle, Z, Kind, 0, FVector::UpVector, Colour);
		}
	for (const int i : impact::triangles(Rings))
		Triangles.Add(First + i);
}

// How far the houses hide the sky to both sides of the way there, as an angle, against how far one would have to go for a better view
// and how high up. What weighs how much is our own.
FVector FImpactTown::Lookout(const TArray<FBlock>& Blocks, const FVector2D& Toward)
{
	constexpr double StandM = 30, FarthestM = 260, OutlookM = 1000;
	constexpr int32 Most = 80, Rays = 17;
	const FVector2D Ahead = Toward.IsNearlyZero() ? FVector2D(1, 0) : Toward.GetSafeNormal();
	TArray<FVector2D, TInlineAllocator<Rays>> Ways;
	for (int32 i = 0; i < Rays; ++i)
		Ways.Add(Ahead.GetRotated(5.0 * (i - Rays / 2)));
	const auto Cost = [&](const FVector& From) {
		const FVector2D At(From);
		double Highest[Rays];
		for (double& Up : Highest)
			Up = -0.03;
		for (const FBlock& Block : Blocks)
		{
			const FVector2D Off = Block.Middle - At;
			const double Top = Block.Foot + Block.Top;
			if (Top < From.Z - 0.03 * Off.Size() || Off.SizeSquared() > OutlookM * OutlookM)
				continue;
			const int32 Count = Block.Corners.Num();
			for (int32 i = 0; i < Count; ++i)
			{
				const FVector2D A = Block.Corners[i] - At, Edge = Block.Corners[(i + 1) % Count] - Block.Corners[i];
				for (int32 k = 0; k < Rays; ++k)
				{
					const double Across = FVector2D::CrossProduct(Ways[k], Edge);
					if (FMath::Abs(Across) < 1e-9)
						continue;
					const double Metres = FVector2D::CrossProduct(A, Edge) / Across, Along = FVector2D::CrossProduct(A, Ways[k]) / Across;
					if (Metres > 0 && Along >= 0 && Along <= 1)
						Highest[k] = FMath::Max(Highest[k], FMath::Atan2(Top - From.Z, FMath::Max(Metres, 1.0)));
				}
			}
		}
		double Sum = 0, Whole = 0;
		for (int32 k = 0; k < Rays; ++k)
		{
			const double Counts = 1 - 0.08 * FMath::Abs(k - Rays / 2);
			Sum += Counts * FMath::Min(FMath::RadiansToDegrees(Highest[k] + 0.03), 40.0), Whole += Counts;
		}
		return Sum / Whole + 0.008 * At.Size() + 0.015 * FMath::Max(0.0, From.Z - StandM);
	};
	FVector Best(0, 0, StandM);
	double Least = Cost(Best);
	TArray<const FBlock*> Near;
	for (const FBlock& Block : Blocks)
		if (Block.Middle.Size() < FarthestM)
			Near.Add(&Block);
	Near.Sort([](const FBlock& A, const FBlock& B) { return A.Middle.SizeSquared() < B.Middle.SizeSquared(); });
	for (int32 i = 0; i < FMath::Min(Near.Num(), Most) && Least > 2; ++i)
	{
		// At the edge of the roof, so that one looks past it.
		FVector2D Edge = Near[i]->Middle;
		for (const FVector2D& Corner : Near[i]->Corners)
			if (FVector2D::DotProduct(Corner - Edge, Ahead) > 0)
				Edge = Corner;
		const FVector At(Edge + Ahead, FMath::Max(StandM, Near[i]->Foot + Near[i]->Top + 3));
		if (const double Now = Cost(At); Now < Least)
			Least = Now, Best = At;
	}
	return Best;
}

void FImpactTown::Settle(const impact::Terrain& Land)
{
	const auto IsFlat = [this](int32 i) { const EKind Kind = static_cast<EKind>(FMath::RoundToInt32(What[i].X)); return Kind == Street || Kind == Field || Kind == Water; };
	// Pieces of streets and fields no longer than this, or hills would come through them. An edge is cut at its middle in both of the
	// triangles that share it, so there are no gaps.
	constexpr double LongestCm = 2400;
	TMap<uint64, int32> Middles;
	const auto Between = [&](int32 A, int32 B) {
		int32& Point = Middles.FindOrAdd(static_cast<uint64>(FMath::Min(A, B)) << 32 | static_cast<uint32>(FMath::Max(A, B)), INDEX_NONE);
		if (Point == INDEX_NONE)
		{
			const auto Half = [A, B](auto& Of) { const auto Sum = (Of[A] + Of[B]) * 0.5; Of.Add(Sum); };
			Half(Points), Half(Normals), Half(Off), Half(High), Half(Luck), Half(What);
			const FColor Colour = Colours[A];
			Colours.Add(Colour);
			Point = Points.Num() - 1;
		}
		return Point;
	};
	const double Here = Land.heightM(0, 0);
	const auto Height = [&](const FVector2D& Place) { return Land.heightM(Place.Y, Place.X) - Here; };
	// Nobody builds on a cliff, so an invented town leaves it out.
	const auto IsCliff = [&](const FVector2D& Place) {
		constexpr double Step = 15, Steepest = 0.45;
		return FVector2D(Height(Place + FVector2D(Step, 0)) - Height(Place - FVector2D(Step, 0)), Height(Place + FVector2D(0, Step)) - Height(Place - FVector2D(0, Step))).Size() > 2 * Step * Steepest;
	};
	const auto IsPlant = [this](int32 i) { const EKind Kind = static_cast<EKind>(FMath::RoundToInt32(What[i].X)); return Kind == Leaves || Kind == Trunk; };
	TArray<int32> Out, Left;
	Out.Reserve(Triangles.Num());
	for (int32 t = 0; t < Triangles.Num(); t += 3)
	{
		if (!IsFlat(Triangles[t]))
		{
			if (bReal || IsPlant(Triangles[t]) || !IsCliff(FVector2D(Points[Triangles[t]]) / 100 - Off[Triangles[t]]))
				Out.Append(&Triangles[t], 3);
			continue;
		}
		Left.Append(&Triangles[t], 3);
		while (!Left.IsEmpty())
		{
			const int32 C = Left.Pop(EAllowShrinking::No), B = Left.Pop(EAllowShrinking::No), A = Left.Pop(EAllowShrinking::No);
			const double AB = FVector::DistSquared(Points[A], Points[B]), BC = FVector::DistSquared(Points[B], Points[C]), CA = FVector::DistSquared(Points[C], Points[A]);
			if (const double Longest = FMath::Max3(AB, BC, CA); Longest <= LongestCm * LongestCm)
			{
				if (bReal || !IsCliff(FVector2D(Points[A] + Points[B] + Points[C]) / 300))
					Out.Append({A, B, C});
			}
			else if (Longest == AB)
			{
				const int32 M = Between(A, B);
				Left.Append({A, M, C, M, B, C});
			}
			else if (Longest == BC)
			{
				const int32 M = Between(B, C);
				Left.Append({A, B, M, A, M, C});
			}
			else
			{
				const int32 M = Between(C, A);
				Left.Append({A, B, M, M, B, C});
			}
		}
	}
	Triangles = MoveTemp(Out);
	for (int32 i = 0; i < Points.Num(); ++i)
	{
		FVector2D Place = FVector2D(Points[i]) / 100;
		double Up;
		if (IsFlat(i))
		{
			// The ground between is drawn in pieces that are level across a hollow, so there they lie as high as those.
			constexpr double Around = 8;
			Up = FMath::Max(Height(Place), (Height(Place + FVector2D(Around, 0)) + Height(Place - FVector2D(Around, 0)) + Height(Place + FVector2D(0, Around)) + Height(Place - FVector2D(0, Around))) / 4);
			Up += 0.15;
			// Lit as the slope they lie on. By its triangles a big lawn on a hill would look folded out of paper.
			constexpr double Reaching = 10;
			const double East = Height(Place + FVector2D(Reaching, 0)) - Height(Place - FVector2D(Reaching, 0)), South = Height(Place + FVector2D(0, Reaching)) - Height(Place - FVector2D(0, Reaching));
			if (static_cast<EKind>(FMath::RoundToInt32(What[i].X)) != Water)
				Normals[i] = decltype(Normals)::ElementType(FVector(-East, -South, 2 * Reaching).GetSafeNormal());
		}
		else
		{
			Up = Height(Place - Off[i]);
			if (What[i].X < 0.5 && High[i].X < 0.05) // the foot of a wall goes down to the ground on the side where that is lower
				Up = FMath::Min(Up, Height(Place) - 0.3);
		}
		Points[i].Z += Up * 100;
	}
	for (FBlock& Block : Blocks)
		Block.Foot = Height(Block.Middle);
}

bool FImpactTown::Fits(const impact::StreetMap& Map, double PeopleKm2)
{
	double Floors = 0, Seen = 0;
	for (const impact::MapBuilding& B : Map.buildings)
		if (Flat(B.middle).Size() < ReachM)
			Floors += B.areaM2 * FMath::Max(1.0, (B.heightM - B.fromM) / 3.5);
	Seen = UE_DOUBLE_PI * ReachM * ReachM / 1e6 * PeopleKm2;
	return Floors >= 6 * Seen; // square metres for each of them: our own, few homes in the world are smaller
}

FImpactTown FImpactTown::Of(const impact::StreetMap& Map, double Wooded, double LatitudeDeg, uint32 Seed)
{
	// As much as the graphics card can take: triangle corners in all, and how far trees, cars and the like go.
	static constexpr int32 Corners[] = {260000, 400000, 520000, 1300000};
	static constexpr int32 Forests[] = {2500, 4000, 6000, 12000};
	const int32 MostPoints = Corners[FImpactPace::Size()], MostTrees = Forests[FImpactPace::Size()];
	const double FineM = Reaches[FImpactPace::Size()];
	constexpr double Clear = 14; // nothing stands closer to the observer
	FImpactTown Out;
	Out.bReal = true;
	FRandomStream Dice(static_cast<int32>(Seed));
	FTaken Taken;
	const auto Near = [](const std::vector<MapRing>& Rings) {
		FBox2D Box(ForceInit);
		for (const MapPoint& P : Rings[0])
			Box += Flat(P);
		return Box.ComputeSquaredDistanceToPoint(FVector2D::ZeroVector) < ReachM * ReachM;
	};
	// Woods and lawns first, then water, paths and streets on top of each other.
	struct FWood
	{
		FVector2D A, B, C;
		double Until;
	};
	TArray<FWood> Woods;
	double WoodM2 = 0;
	for (const impact::MapArea& Area : Map.areas)
	{
		if (!Near(Area.rings))
			continue;
		const bool bWood = Area.kind == AreaKind::Wood, bSea = Area.kind == AreaKind::Sea, bWater = bSea || Area.kind == AreaKind::Water;
		const int32 First = Out.Triangles.Num();
		if (bWater)
			Out.Spread(Area.rings, Water, 0.10, FColor(22, 40, 50));
		else if (bWood || Area.kind == AreaKind::Grass)
			Out.Spread(Area.rings, Field, bWood ? 0.05 : 0.07, Shaded(bWood ? FColor(56, 62, 36) : FColor(84, 104, 50), Dice.FRandRange(0.88f, 1.1f)));
		else if (Area.kind == AreaKind::Sand)
			Out.Spread(Area.rings, Field, 0.06, FColor(202, 184, 144));
		for (int32 i = First; i < Out.Triangles.Num(); i += 3)
		{
			const auto At = [&](int32 k) { return FVector2D(Out.Points[Out.Triangles[i + k]]) / 100; };
			if (bWater)
				Taken.MarkTriangle(At(0), At(1), At(2));
			else if (bWood)
				WoodM2 += FMath::Abs(FVector2D::CrossProduct(At(1) - At(0), At(2) - At(0))) / 2, Woods.Add({At(0), At(1), At(2), WoodM2});
		}
		// It comes as squares as large as the pieces of the map, and the ground already has it, with its waves and shallows.
		if (bSea)
			Out.Triangles.SetNum(First);
	}
	TArray<TPair<FVector2D, FVector2D>> Kerbs; // where cars may stand, and which way
	TArray<FVector2D> Avenues;				   // where trees may stand along the streets. The map does not have them, so which streets have some is made up
	for (const impact::MapRoad& Road : Map.roads)
	{
		TArray<FVector2D> Line;
		double Nearest = UE_DOUBLE_BIG_NUMBER;
		for (const MapPoint& P : Road.line)
		{
			if (Line.Num())
				Nearest = FMath::Min(Nearest, FMath::PointDistToSegment(FVector::ZeroVector, FVector(Line.Last(), 0), FVector(Flat(P), 0)));
			Line.Add(Flat(P));
		}
		if (Nearest > ReachM)
			continue;
		const double Wide = Road.widthM();
		const bool bLined = (Road.kind == RoadKind::Street || Road.kind == RoadKind::Main) && Nearest < 1200 && Dice.FRand() < 0.15 + 0.35 * Wooded;
		Out.Pave(Line, Wide, static_cast<int32>(Road.kind), 0.14 + 0.02 * (static_cast<int32>(RoadKind::Rail) - static_cast<int32>(Road.kind)));
		for (int32 i = 1; i < Line.Num(); ++i)
		{
			const FVector2D Way = (Line[i] - Line[i - 1]).GetSafeNormal(), Across(-Way.Y, Way.X);
			const double Length = (Line[i] - Line[i - 1]).Size();
			for (double D = 0; D < Length; D += 2.5)
				for (double W = -0.5 * Wide - 1; W <= 0.5 * Wide + 1; W += 2.5)
					Taken.Mark(Line[i - 1] + Way * D + Across * W);
			if (Road.kind == RoadKind::Street && Nearest < 900)
				for (double D = Dice.FRandRange(6.f, 12.f); D < Length - 6; D += Dice.FRandRange(6.f, 26.f))
					Kerbs.Add({Line[i - 1] + Way * D + Across * (Dice.FRand() < 0.5 ? -1 : 1) * (0.5 * Wide - 2.1), Way});
			if (bLined)
				for (double D = Dice.FRandRange(3.f, 11.f); D < Length - 3; D += Dice.FRandRange(8.f, 13.f))
					for (const double Edge : {-1.0, 1.0})
						if (Dice.FRand() < 0.85)
							Avenues.Add(Line[i - 1] + Way * D + Across * Edge * (0.5 * Wide - 0.4));
		}
	}

	// The nearest buildings first, until there are as many as can be drawn.
	TArray<const impact::MapBuilding*> Standing;
	for (const impact::MapBuilding& B : Map.buildings)
		if (Flat(B.middle).Size() < ReachM)
			Standing.Add(&B);
	Standing.Sort([](const impact::MapBuilding& A, const impact::MapBuilding& B) { return Flat(A.middle).SizeSquared() < Flat(B.middle).SizeSquared(); });
	double Built = 0;
	FTaken Roofed;
	for (const impact::MapBuilding* B : Standing)
	{
		double Closest = UE_DOUBLE_BIG_NUMBER;
		bool bAround = false; // the observer would stand inside it
		for (std::size_t i = 0, j = B->rings[0].size() - 1; i < B->rings[0].size(); j = i++)
		{
			const FVector2D P = Flat(B->rings[0][i]), Q = Flat(B->rings[0][j]);
			Closest = FMath::Min(Closest, FMath::PointDistToSegment(FVector::ZeroVector, FVector(P, 0), FVector(Q, 0)));
			if ((P.Y > 0) != (Q.Y > 0) && P.X + (Q.X - P.X) * P.Y / (P.Y - Q.Y) > 0)
				bAround = !bAround;
		}
		const int32 First = Out.Triangles.Num();
		if (bAround || (Closest < Clear && B->areaM2 < 5000))
			continue;
		if (Out.Points.Num() > MostPoints)
			break;
		// Towards the edge only the larger ones, which are the ones that can be seen from here.
		if (Closest > 0.6 * ReachM && B->heightM * FMath::Sqrt(B->areaM2) < 220 * (Closest / ReachM - 0.6) / 0.4 * Dice.FRandRange(0.5f, 1.5f))
			continue;
		Out.Build(B->rings, B->fromM, B->heightM, Closest < FineM, Dice);
		Built += B->areaM2;
		for (int32 i = First; i < Out.Triangles.Num(); i += 3)
			if (Out.What[Out.Triangles[i]].X == Roof)
				for (FTaken* Which : {&Taken, &Roofed})
					Which->MarkTriangle(FVector2D(Out.Points[Out.Triangles[i]]) / 100, FVector2D(Out.Points[Out.Triangles[i + 1]]) / 100, FVector2D(Out.Points[Out.Triangles[i + 2]]) / 100);
	}
	for (const TPair<FVector2D, FVector2D>& Kerb : Kerbs)
		if (Dice.FRand() < 0.55 && Kerb.Key.Size() < 900 && Kerb.Key.Size() > Clear)
			Out.Park(Kerb.Key, Kerb.Value, Dice);

	// Trees: in the woods of the map, and between the houses as many as the land has. Fewer far away, where they are hard to see.
	const double Needles = NeedlesAt(LatitudeDeg);
	const auto Grow = [&](const FVector2D& At) {
		if (At.Size() < 20 || At.Size() > ReachM || Taken.At(At))
			return;
		const bool bNeedles = Dice.FRand() < Needles;
		Out.Plant(At, bNeedles, TreeHeight(bNeedles, Dice), At.Size() < FineM, Dice);
		Taken.Mark(At);
	};
	for (const FVector2D& At : Avenues)
		if (At.Size() > 20 && !Roofed.At(At) && Out.Trees < MostTrees / 2)
			Out.Plant(At, false, Dice.FRandRange(6.f, 10.f), At.Size() < FineM, Dice);
	for (int32 i = 0, Tries = Woods.IsEmpty() ? 0 : FMath::Min(26000, FMath::RoundToInt32(WoodM2 / 45)); i < Tries && Out.Trees < 0.8 * MostTrees; ++i)
	{
		const double Pick = Dice.FRand() * WoodM2;
		const FWood& W = Woods[FMath::Min(Algo::LowerBoundBy(Woods, Pick, &FWood::Until), Woods.Num() - 1)];
		const double U = FMath::Sqrt(Dice.FRand()), V = Dice.FRand();
		const FVector2D At = W.A * (1 - U) + W.B * (U * (1 - V)) + W.C * (U * V);
		if (Dice.FRand() < 1.15 - At.Size() / ReachM)
			Grow(At);
	}
	const double Open = FMath::Clamp(1 - 2.5 * Built / (UE_DOUBLE_PI * ReachM * ReachM), 0.2, 1.0);
	for (int32 i = 0, Tries = FMath::RoundToInt32((0.12 * FMath::Clamp(Wooded / 0.03, 0.05, 1.0) + 0.6 * Wooded) * Open * MostTrees); i < Tries && LatitudeDeg < 72 && LatitudeDeg > -60; ++i)
	{
		const double Way = Dice.FRandRange(0.f, UE_TWO_PI);
		Grow(FVector2D(FMath::Cos(Way), FMath::Sin(Way)) * (20 + (ReachM - 20) * FMath::Pow(Dice.FRand(), 1.35)));
	}
	return Out;
}

// Two rows of houses back to back between streets, as in most towns. Where few people live, most of the plots are empty.
FImpactTown FImpactTown::Invent(double PeopleKm2, double Wooded, double LatitudeDeg, uint32 Seed)
{
	constexpr double PerHouse = 2.5, Rows = 31, Closest = 15;
	static constexpr int32 Built[] = {3500, 5000, 7000, 14000}; // for a phone, a tablet, a laptop and a large graphics card
	const int32 Most = Built[FImpactPace::Size()];
	const double FineM = Reaches[FImpactPace::Size()];
	FImpactTown Out;
	FRandomStream Dice(static_cast<int32>(Seed));
	const double Turned = Dice.FRandRange(0.f, UE_HALF_PI);
	const FVector2D Along(FMath::Cos(Turned), FMath::Sin(Turned)), Across(-Along.Y, Along.X);
	// In dense towns people live above each other.
	const double Floors = FMath::Clamp(PeopleKm2 / (PerHouse * 1e6 / (Rows * Closest)), 1.4, 9.0), Homes = PeopleKm2 / PerHouse / FMath::Max(1.0, Floors / 1.4);
	const double Kept = FMath::Clamp(Homes * Rows * Closest / 1e6, 0.0, 0.9);
	// As far as there are houses for. Nine plots of ten can have one, and where they thin out they fill six tenths of the circle.
	const double Reach = FMath::Min(ReachM, FMath::Sqrt(Most * Rows * Closest / (0.9 * 0.6 * FMath::Max(Kept, 0.01) * UE_DOUBLE_PI)));
	FTaken Taken;
	const int32 Plots = FMath::CeilToInt32(Reach / Closest), Lines = FMath::CeilToInt32(Reach / Rows);
	const auto Lane = [&](const FVector2D& From, const FVector2D& To, double Z) {
		if (Kept * Thins(From.Size(), Reach) < 0.12 || Kept * Thins(To.Size(), Reach) < 0.12)
			return;
		Out.Pave({From, To}, 9, static_cast<int32>(RoadKind::Street), Z);
		const FVector2D Way = (To - From).GetSafeNormal(), Aside(-Way.Y, Way.X);
		for (double D = 0; D < (To - From).Size(); D += 2.5)
			for (double W = -5; W <= 5; W += 2.5)
				Taken.Mark(From + Way * D + Aside * W);
		if (Dice.FRand() < 0.5 && From.Size() < 900 && From.Size() > 16)
			Out.Park(From + Way * 6 + Aside * (Dice.FRand() < 0.5 ? -2.6 : 2.6), Way, Dice);
	};
	for (int32 Row = -Lines; Row <= Lines; ++Row)
		for (int32 Plot = -Plots; Plot <= Plots && Out.Houses < Most; ++Plot)
		{
			const bool bAside = (Plot % 10 + 10) % 10 == 0; // a street across, every tenth plot
			const FVector2D Middle = Along * (Plot * Closest) + Across * (Row * Rows);
			if (bAside)
				Lane(Middle - Across * (Rows / 2), Middle + Across * (Rows / 2), 0.2);
			if (Row % 2)
				Lane(Middle + Across * (Rows / 2) - Along * (Closest / 2), Middle + Across * (Rows / 2) + Along * (Closest / 2), 0.24);
			const double Shift = Row % 2 ? 5.5 : -5.5;
			const FVector2D At = Middle + Along * Dice.FRandRange(-1.2f, 1.2f) + Across * (Shift + Dice.FRandRange(-1.5f, 1.5f));
			if (bAside || Dice.FRand() > Kept * Thins(At.Size(), Reach) || At.Size() < 30)
				continue;
			const double Skew = (Kept < 0.3 ? Dice.FRandRange(-1.f, 1.f) : Dice.FRandRange(-0.05f, 0.05f)) * 57;
			const FVector2D Front = Along.GetRotated(Skew), Side = Across.GetRotated(Skew);
			const int32 Storeys = FMath::Max(1, FMath::RoundToInt32(Floors * Dice.FRandRange(0.7f, 1.35f)));
			const double Wide = Storeys > 3 ? Dice.FRandRange(6.f, 7.2f) : Dice.FRandRange(4.f, 5.6f), Deep = Storeys > 3 ? Dice.FRandRange(5.5f, 7.f) : Dice.FRandRange(3.6f, 4.8f);
			MapRing Outline;
			for (const FVector2D& Sign : {FVector2D(-1, -1), FVector2D(1, -1), FVector2D(1, 1), FVector2D(-1, 1)})
				Outline.push_back(Mapped(At + Front * (Sign.X * Wide) + Side * (Sign.Y * Deep)));
			if (impact::ringAreaM2(Outline) < 0)
				std::reverse(Outline.begin(), Outline.end());
			// Behind it a garden, which is only green where the land is.
			if (Kept > 0.12)
			{
				const double Back = Row % 2 ? -1 : 1;
				MapRing Garden;
				for (const FVector2D& P : {FVector2D(-0.48, 4), FVector2D(0.48, 4), FVector2D(0.48, 20.5), FVector2D(-0.48, 20.5)})
					Garden.push_back(Mapped(Middle + Along * (P.X * Closest) + Across * (Shift + Back * P.Y)));
				const FLinearColor Green = FMath::Lerp(FLinearColor(150, 128, 92), FLinearColor(80, 98, 48), static_cast<float>(FMath::Clamp(0.25 + 1.6 * Wooded, 0.0, 1.0))) * Dice.FRandRange(0.82f, 1.12f);
				Out.Spread({Garden}, Field, 0.08, FColor(static_cast<uint8>(Green.R), static_cast<uint8>(Green.G), static_cast<uint8>(Green.B)));
			}
			const int32 First = Out.Triangles.Num();
			Out.Build({Outline}, 0, 2.9 * Storeys + (Storeys > 3 ? 0.4 : 2.4), At.Size() < FineM, Dice);
			for (int32 i = First; i < Out.Triangles.Num(); i += 3)
				Taken.MarkTriangle(FVector2D(Out.Points[Out.Triangles[i]]) / 100, FVector2D(Out.Points[Out.Triangles[i + 1]]) / 100, FVector2D(Out.Points[Out.Triangles[i + 2]]) / 100);
		}
	const double Needles = NeedlesAt(LatitudeDeg);
	for (int32 i = 0, Tries = FMath::RoundToInt32(5200 * Wooded * (Kept > 0.5 ? 0.45 : 1)); i < Tries; ++i)
	{
		const double Far = 28 + (ReachM - 28) * FMath::Pow(Dice.FRand(), 1.35), Way = Dice.FRandRange(0.f, UE_TWO_PI);
		const FVector2D At = FVector2D(FMath::Cos(Way), FMath::Sin(Way)) * Far;
		if (Dice.FRand() > Thins(Far, ReachM) || Taken.At(At))
			continue;
		const bool bNeedles = Dice.FRand() < Needles;
		Out.Plant(At, bNeedles, TreeHeight(bNeedles, Dice), Far < FineM, Dice);
	}
	return Out;
}
