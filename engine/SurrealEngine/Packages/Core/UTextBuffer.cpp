
#include "Precomp.h"
#include "UTextBuffer.h"
#include "Utils/Logger.h"

void UTextBuffer::Load(ObjectStream* stream)
{
	try
	{
		UObject::Load(stream);

		Pos = stream->ReadUInt32();
		Top = stream->ReadUInt32();

		int size = stream->ReadIndex();
		if (size > 0)
		{
			Text.resize(size);
			stream->ReadBytes(&Text[0], size);
			if (!Text.empty() && Text.back() == 0) Text.pop_back();
		}
	}
	catch (const std::exception& e)
	{
		// Some obfuscated mod packages (NPLoader) put a bogus property in their ScriptText objects.
		// The text is only the class source, which nothing needs to run it, so it stays empty.
		LogMessage("Ignoring unreadable text " + Name.ToString() + ": " + e.what());
		Pos = 0;
		Top = 0;
		Text.clear();
	}
}

void UTextBuffer::Save(PackageStreamWriter* stream)
{
	UObject::Save(stream);
	stream->WriteUInt32(Pos);
	stream->WriteUInt32(Top);
	stream->WriteIndex((int)Text.size() + 1);
	stream->WriteBytes(Text.c_str(), (uint32_t)Text.size() + 1);
}
