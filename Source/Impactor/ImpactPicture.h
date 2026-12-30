#pragma once

#include "CoreMinimal.h"
#include "Engine/TextureDefines.h"

class UTexture2D;
class UVolumeTexture;

// Tables of numbers as pictures, for the materials to look things up in.
namespace ImpactPicture
{
UTexture2D* Make(int32 Columns, int32 Rows, EPixelFormat Format, bool bAround); // whether the last column meets the first again
void Send(UTexture2D* To, TConstArrayView<FFloat16> Values);					// row by row, as many for each place as its format has
void Send(UTexture2D* To, TConstArrayView<float> Values);
void Send(UTexture2D* To, TConstArrayView<uint8> Values);
UVolumeTexture* MakeVolume(const FIntVector& Size, EPixelFormat Format, const void* Data, int64 Bytes, TextureAddress Address);
} // namespace ImpactPicture
