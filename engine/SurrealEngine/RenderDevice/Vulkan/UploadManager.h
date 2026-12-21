#pragma once

#include "TextureUploader.h"
#include <unordered_map>

class VulkanRenderDevice;
class CachedTexture;
struct TextureInfo;

class UploadManager
{
public:
	UploadManager(VulkanRenderDevice* renderer);
	~UploadManager();

	bool SupportsTextureFormat(TextureFormat Format) const;

	void UploadTexture(CachedTexture* tex, const TextureInfo& Info, bool masked);
	void UploadTextureRect(CachedTexture* tex, const TextureInfo& Info, int x, int y, int w, int h);

	void SubmitUploads();

	void ClearCache();

private:
	// The uploader for a format, or a CPU converter when the GPU can't sample the native format
	TextureUploader* GetUploader(TextureFormat format) const;
	bool IsFormatSupported(VkFormat format) const;

	void UploadData(CachedTexture* tex, const TextureInfo& Info, bool masked, TextureUploader* uploader);
	void UploadWhite(CachedTexture* tex);
	void WaitIfUploadBufferIsFull(int bytes);
	void AddPendingUpload(CachedTexture* tex, const VkBufferImageCopy& region, bool isPartial);

	VulkanRenderDevice* renderer = nullptr;

	int UploadBufferPos = 0;
	std::vector<CachedTexture*> PendingUploads;
	mutable std::unordered_map<int, bool> FormatSupport;
	bool ForceDecompress = false;
};
