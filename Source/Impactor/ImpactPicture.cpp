#include "ImpactPicture.h"

#include "Engine/Texture2D.h"
#include "Engine/VolumeTexture.h"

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

template <typename Number> static void SendAll(UTexture2D* To, TConstArrayView<Number> Values)
{
	const int32 Columns = To->GetSizeX(), Rows = To->GetSizeY(), Total = Values.Num() * sizeof(Number), Bytes = Total / (Columns * Rows);
	uint8* Copy = static_cast<uint8*>(FMemory::Malloc(Total));
	FMemory::Memcpy(Copy, Values.GetData(), Total);
	FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, Columns, Rows);
	To->UpdateTextureRegions(0, 1, Region, Columns * Bytes, Bytes, Copy, [](uint8* Data, const FUpdateTextureRegion2D* Regions) {
		FMemory::Free(Data);
		delete Regions;
	});
}

void ImpactPicture::Send(UTexture2D* To, TConstArrayView<FFloat16> Values) { SendAll(To, Values); }
void ImpactPicture::Send(UTexture2D* To, TConstArrayView<float> Values) { SendAll(To, Values); }
void ImpactPicture::Send(UTexture2D* To, TConstArrayView<uint8> Values) { SendAll(To, Values); }

UVolumeTexture* ImpactPicture::MakeVolume(const FIntVector& Size, EPixelFormat Format, const void* Data, int64 Bytes, TextureAddress Address)
{
	UVolumeTexture* Texture = UVolumeTexture::CreateTransient(Size.X, Size.Y, Size.Z, Format);
	Texture->SRGB = false;
	Texture->CompressionSettings = Format == PF_FloatRGBA ? TC_HDR : TC_VectorDisplacementmap;
	Texture->Filter = TF_Bilinear;
	Texture->AddressMode = Address;
	Texture->NeverStream = true;
	FTexture2DMipMap& Mip = Texture->GetPlatformData()->Mips[0];
	void* To = Mip.BulkData.Lock(LOCK_READ_WRITE);
	check(Mip.BulkData.GetBulkDataSize() == Bytes);
	FMemory::Memcpy(To, Data, Bytes);
	Mip.BulkData.Unlock();
	Texture->UpdateResource();
	return Texture;
}
