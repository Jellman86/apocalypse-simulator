#include "WebPReader.h"

#include "Modules/ModuleManager.h"

THIRD_PARTY_INCLUDES_START
#include "src/webp/decode.h"
THIRD_PARTY_INCLUDES_END

IMPLEMENT_MODULE(FDefaultModuleImpl, WebP)

bool WebPReader::Read(TArray64<uint8>& Pixels, FIntPoint& Size, const TArray<uint8>& File)
{
	constexpr int32 Most = 4096;
	int Wide = 0, High = 0;
	if (!WebPGetInfo(File.GetData(), File.Num(), &Wide, &High) || Wide > Most || High > Most)
		return false;
	Size = FIntPoint(Wide, High);
	Pixels.SetNumUninitialized(4ll * Wide * High);
	return WebPDecodeBGRAInto(File.GetData(), File.Num(), Pixels.GetData(), Pixels.Num(), 4 * Wide) != nullptr;
}
