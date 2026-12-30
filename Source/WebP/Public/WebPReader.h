#pragma once

#include "CoreMinimal.h"

namespace WebPReader
{
// A picture in Google's WebP format, row by row from the top with blue, green, red and alpha for each point. False if it is none, or not of that size.
WEBP_API bool Read(TArray64<uint8>& Pixels, const FIntPoint& Size, const TArray<uint8>& File);
} // namespace WebPReader
