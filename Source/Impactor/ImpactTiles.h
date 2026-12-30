#pragma once

#include "CoreMinimal.h"

class IHttpRequest;

// Pieces of maps from servers that are free for everyone. So it asks for a few at a time, and keeps what comes on the disk.
class FImpactTiles
{
public:
	using FDone = TFunction<void(TArray<uint8>&& File, bool bKnown)>; // on a thread of its own. It can be known that there is nothing

	static bool Read(TArray<uint8>& File, const FString& Path); // if it has been fetched before
	// On the game thread. Done is never called for what is no longer wanted when its turn comes.
	static void Fetch(const FString& Address, const FString& Path, TFunction<bool()> Wanted, FDone Done, bool bGaps = false); // whether it says 404 where it has nothing
	static TSharedRef<IHttpRequest> Ask(const FString& Address);
	static FString Folder();

	// The tiles that a square map around a place needs, on the usual map of the whole world (Web Mercator).
	struct FSquare
	{
		static constexpr int32 TileSize = 512;
		int32 Zoom = 0, Left = 0, Top = 0, Wide = 0, High = 0; // in tiles
		FVector Middle, East, North;
		double HalfM = 0;

		FSquare() = default;
		FSquare(const FVector& Place, double HalfWidthM, double PixelM, int32 Finest, int32 Most); // at most so many tiles
		FVector2D OnMap(const FVector& Direction) const; // position on the map of the whole world, in tiles
		// The direction from Earth's centre seen at a point of the square, from -1 to 1 eastwards and northwards.
		FVector Out(double X, double Y) const;
		int32 Num() const { return Wide * High; }
		int32 Column(int32 Tile) const { return (Left + Tile % Wide + (2 << Zoom)) % (1 << Zoom); }
		int32 Row(int32 Tile) const { return Top + Tile / Wide; }
		// The four pixels around a place, as numbers of tiles and pixels in them, and their shares.
		struct FFour
		{
			int32 Tile[4], Pixel[4];
			float Share[4];
		};
		FFour Around(const FVector& Direction) const;
	};
	// A tile of the world as BGRA, from the disk or from Mapterhorn, which has the heights of the land and pictures of it from space. Where it is
	// less sharp than that, the part of a wider tile. Empty without a connection. `Done` runs on a thread of its own, unless nobody wants it.
	enum class ELayer : uint8 { Heights, Pictures };
	static void Get(ELayer Layer, int32 Zoom, int32 Column, int32 Row, TFunction<bool()> Wanted, TFunction<void(TArray64<uint8>&& Pixels)> Done);
	static constexpr const TCHAR* Credit = TEXT("© Mapterhorn https://mapterhorn.com/attribution. Contains modified Copernicus Sentinel data");
	static void Trim(); // what has not been looked at for the longest goes when it gets too much
};
