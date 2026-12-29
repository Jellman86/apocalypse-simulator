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
	static void Fetch(const FString& Address, const FString& Path, TFunction<bool()> Wanted, FDone Done);
	static TSharedRef<IHttpRequest> Ask(const FString& Address);
	static FString Folder();
	static void Trim(); // what has not been looked at for the longest goes when it gets too much
};
