#include "ImpactPicture.h"

#include "Engine/Texture2D.h"

UTexture2D* ImpactPicture::Make(int32 Columns, int32 Rows, EPixelFormat Format, bool bAround)
{
	UTexture2D* Out = UTexture2D::CreateTransient(Columns, Rows, Format);
	Out->SRGB = false;
	Out->CompressionSettings = TC_HDR;
	Out->Filter = TF_Bilinear;
	Out->AddressX = bAround ? TA_Wrap : TA_Clamp;
	Out->AddressY = TA_Clamp;
	Out->NeverStream = true;
	Out->UpdateResource();
	return Out;
}

void ImpactPicture::Send(UTexture2D* To, TConstArrayView<FFloat16> Values)
{
	const int32 Columns = To->GetSizeX(), Rows = To->GetSizeY(), Total = Values.Num() * sizeof(FFloat16), Bytes = Total / (Columns * Rows);
	uint8* Copy = static_cast<uint8*>(FMemory::Malloc(Total));
	FMemory::Memcpy(Copy, Values.GetData(), Total);
	FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, Columns, Rows);
	To->UpdateTextureRegions(0, 1, Region, Columns * Bytes, Bytes, Copy, [](uint8* Data, const FUpdateTextureRegion2D* Regions) {
		FMemory::Free(Data);
		delete Regions;
	});
}
