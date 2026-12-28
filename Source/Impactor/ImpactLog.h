#pragma once

#include "CoreMinimal.h"

class AImpactMode;
class AImpactScene;

// A plain text file about how the app has been running: what was worked out and how long it took, how smooth the picture was, and
// whether the app ended as it should. Unreal's own log is not written by the finished app. Never says where the user is, nor
// where anything was dropped, because that is often near them.
class FImpactLog
{
public:
	static void Open(); // and keeps the one from last time
	static void Follow(const AImpactMode& Mode, float DeltaSeconds); // every frame
	static void Write(const FString& Line); // from any thread
	static void Close();
	static FString Folder();
};
