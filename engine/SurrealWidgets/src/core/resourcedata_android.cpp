// Android resource loader: no fontconfig/GTK, use the fonts shipped with the OS.
#include "surrealwidgets/core/resourcedata.h"
#include <fstream>
#include <stdexcept>
#include <vector>
#include <string>

static std::vector<uint8_t> ReadAllBytes(const std::string& filename)
{
	std::ifstream file(filename, std::ios::binary | std::ios::ate);
	if (!file)
		throw std::runtime_error("Could not open: " + filename);

	std::streamsize size = file.tellg();
	file.seekg(0, std::ios::beg);

	std::vector<uint8_t> buffer(size);
	if (!file.read(reinterpret_cast<char*>(buffer.data()), size))
		throw std::runtime_error("Could not read: " + filename);

	return buffer;
}

static std::vector<SingleFontData> LoadFirstFont(std::initializer_list<const char*> candidates)
{
	for (const char* candidate : candidates)
	{
		std::ifstream test(candidate, std::ios::binary);
		if (test)
		{
			SingleFontData fontdata;
			fontdata.fontdata = ReadAllBytes(candidate);
			return { std::move(fontdata) };
		}
	}
	throw std::runtime_error("Could not find a system font");
}

std::vector<SingleFontData> ResourceData::LoadSystemFont()
{
	return LoadFirstFont({ "/system/fonts/Roboto-Regular.ttf", "/system/fonts/NotoSans-Regular.ttf", "/system/fonts/DroidSans.ttf" });
}

std::vector<SingleFontData> ResourceData::LoadMonospaceSystemFont()
{
	return LoadFirstFont({ "/system/fonts/DroidSansMono.ttf", "/system/fonts/CutiveMono.ttf", "/system/fonts/Roboto-Regular.ttf" });
}

double ResourceData::GetSystemFontSize()
{
	return 11.0;
}

class ResourceLoaderAndroid : public ResourceLoader
{
public:
	std::vector<SingleFontData> LoadFont(const std::string& name) override
	{
		if (name == "system")
			return ResourceData::LoadSystemFont();
		else if (name == "monospace")
			return ResourceData::LoadMonospaceSystemFont();
		else
			return { SingleFontData{::ReadAllBytes(name + ".ttf"), ""} };
	}

	std::vector<uint8_t> ReadAllBytes(const std::string& filename) override
	{
		return ::ReadAllBytes(filename);
	}
};

struct ResourceDefaultLoader
{
	ResourceDefaultLoader() { loader = std::make_unique<ResourceLoaderAndroid>(); }
	std::unique_ptr<ResourceLoader> loader;
};

static std::unique_ptr<ResourceLoader>& GetLoader()
{
	static ResourceDefaultLoader loader;
	return loader.loader;
}

ResourceLoader* ResourceLoader::Get()
{
	return GetLoader().get();
}

void ResourceLoader::Set(std::unique_ptr<ResourceLoader> instance)
{
	GetLoader() = std::move(instance);
}
