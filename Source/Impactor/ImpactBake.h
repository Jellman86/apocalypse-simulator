// Connects the app to ImpactCore's pre-baked and cached simulation store.
#pragma once

#include "CoreMinimal.h"
#include "Templates/Function.h"

#include <cstddef>
#include <string>

namespace ImpactBake
{
void Init();
void Override(const FString& ReadOnlyDir, const FString& CacheRoot, const FString& Stamp, std::size_t CapBytes);
void Restore();
bool CanCache();
void SaveAsync(TFunction<void()> Job);
std::string CurrentStamp();
} // namespace ImpactBake
