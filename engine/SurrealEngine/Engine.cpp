
#include "Precomp.h"

extern "C" void SurrealWidgets_GetMoveStick(float* x, float* y);
#ifdef __ANDROID__
void AndroidDamageTestTick(float elapsed);
#endif // SurrealWidgets SDL3 backend
#include "Engine.h"
#include "Utils/File.h"
#include "Utils/StrTools.h"
#include "Utils/SHA1Sum.h"
#include "Render/RenderSubsystem.h"
#include "Package/PackageManager.h"
#include "Package/ObjectStream.h"
#include "Packages/Core/UClass.h"
#include "Packages/Core/UFunction.h"
#include "Packages/Core/USubsystem.h"
#include "Packages/Core/Properties/UObjectProperty.h"
#include "Packages/Core/Properties/UStructProperty.h"
#include "Packages/Engine/Actors/UDecal.h"
#include "GC/GC.h"
#include <unordered_set>
#include <unordered_map>
#include <functional>
#include "Packages/Core/Properties/UStringProperty.h"
#include "Packages/Core/Properties/UFloatProperty.h"
#include "Packages/Core/Properties/UIntProperty.h"
#include "Packages/Engine/UClient.h"
#include "Packages/Engine/UConsole.h"
#include "Packages/Engine/UViewport.h"
#include "Packages/Engine/UCanvas.h"
#include "Packages/Engine/Actors/UActor.h"
#include "Packages/Engine/Actors/Pawn/UPlayerPawn.h"
#include "Packages/Engine/Actors/Info/ULevelInfo.h"
#include "Packages/Engine/Actors/Info/UGameInfo.h"
#include "Packages/Engine/Actors/Info/UZoneInfo.h"
#include "Packages/Engine/Actors/Info/UPlayerReplicationInfo.h"
#include "Packages/Engine/Resources/Level/ULevel.h"
#include "Packages/Engine/Resources/Level/UModel.h"
#include "Packages/Engine/Resources/UFont.h"
#include "Packages/Engine/Resources/Mesh/USkeletalMesh.h"
#include "Packages/Engine/Resources/Textures/UTexture.h"
#include "Packages/Engine/Resources/UMusic.h"
#include "Packages/Engine/Resources/USound.h"
#include "Packages/Engine/USurrealClient.h"
#include "Net/Replication.h"
#include "Net/NetConnection.h"
#include "Net/NetClientWorld.h"
#include <chrono>
#include <thread>
#include <atomic>
#include "Net/HttpGet.h"
#include "Net/UzFile.h"
#include "Packages/Engine/Subsystems/UGameEngine.h"
#include "Packages/Engine/Subsystems/USurrealRenderDevice.h"
#include "Packages/Engine/Subsystems/USurrealAudioDevice.h"
#include "Packages/Engine/Subsystems/USurrealNetworkDevice.h"
#include "Packages/Extension/UPlayerPawnExt.h"
#include "Packages/Extension/Flags/UFlag.h"
#include "Packages/Extension/Flags/UFlagBase.h"
#include "Packages/Extension/Windows/UGC.h"
#include "Packages/Extension/Windows/TabGroup/URootWindow.h"
#include "Packages/ConSys/UConItem.h"
#include "Packages/ConSys/UConversation.h"
#include "Packages/ConSys/UConversationList.h"
#include "Packages/ConSys/UConversationMissionList.h"
#include "Packages/ConSys/Events/UConEvent.h"
#include "Packages/ConSys/Events/UConEventTransferObject.h"
#include "Packages/ConSys/Events/UConEventCheckObject.h"
#include "Packages/DeusEx/UDeusExLevelInfo.h"
#include "Packages/DeusEx/UDeusExSaveInfo.h"
#include "ObjectTravelInfo.h"
#include "Math/quaternion.h"
#include "Math/FrustumPlanes.h"
#include "GameWindow.h"
#include "RenderDevice/RenderDevice.h"
#include "VM/Frame.h"
#include "Packages/Engine/Actors/Inventory/UWeapon.h"
#include "VM/ScriptCall.h"
#include "Video/VideoPlayer.h"
#include "Utils/Convert.h"
#include "Utils/UTF8Reader.h"
#include <chrono>
#include <set>

Engine* engine = nullptr;

Engine::Engine(GameLaunchInfo launchinfo) : LaunchInfo(launchinfo)
{
	engine = this;

	packages = std::make_unique<PackageManager>(LaunchInfo);

	std::srand((unsigned int)std::time(nullptr));

	auto transientpkg = packages->GetTransientPackage();
	auto enginepkg = packages->GetPackage("Engine");
	gameengine = UObject::Cast<UGameEngine>(transientpkg->NewObject("gameengine", enginepkg->GetClass("GameEngine"), ObjectFlags::Transient));
	audiodev = UObject::Cast<USurrealAudioDevice>(transientpkg->NewObject("audiodev", enginepkg->GetClass("SurrealAudioDevice"), ObjectFlags::Transient));
	renderdev = UObject::Cast<USurrealRenderDevice>(transientpkg->NewObject("renderdev", enginepkg->GetClass("SurrealRenderDevice"), ObjectFlags::Transient));
	netdev = UObject::Cast<USurrealNetworkDevice>(transientpkg->NewObject("netdev", enginepkg->GetClass("SurrealNetworkDevice"), ObjectFlags::Transient));
	client = UObject::Cast<USurrealClient>(transientpkg->NewObject("client", enginepkg->GetClass("SurrealClient"), ObjectFlags::Transient));
	viewport = UObject::Cast<UViewport>(transientpkg->NewObject("viewport", enginepkg->GetClass("Viewport"), ObjectFlags::Transient));
	canvas = UObject::Cast<UCanvas>(transientpkg->NewObject("canvas", enginepkg->GetClass("Canvas"), ObjectFlags::Transient));
	DefaultTexture = UObject::Cast<UTexture>(packages->GetPackage("Engine")->GetUObject("Texture", "DefaultTexture"));

	floatprop = GC::Alloc<UFloatProperty>(NameString(), nullptr, ObjectFlags::NoFlags);

	if (LaunchInfo.IsDeusEx())
	{
		auto extpkg = packages->GetPackage("Extension");
		deusExPackage = packages->GetPackage("DeusEx");
		dxgc = UObject::Cast<UGC>(transientpkg->NewObject("gc", extpkg->GetClass("GC"), ObjectFlags::Transient));
		dxgc->Canvas() = canvas;
		dxSaveInfo = UObject::Cast<UDXSaveInfo>(transientpkg->NewObject("DeusExSaveInfo", deusExPackage->GetClass("DeusExSaveInfo"), ObjectFlags::Transient));
		dxConMissionList = UObject::Cast<UConversationMissionList>(packages->GetPackage("DeusExConText")->GetUObject("ConversationMissionList", "ConMissionList"));

		// Console is blocked unless cheats are enabled! (well, sort of. They implemented it so badly you can still get there via Say and TeamSay...)
		deusExPackage->GetClass("JCDentonMale")->GetDefaultObject<UPlayerPawnExt>()->bCheatsEnabled() = true;
	}

	std::string consolestr = packages->GetIniValue("system", "Engine.Engine", "Console");
	std::string consolepkg = consolestr.substr(0, consolestr.find('.'));
	std::string consolecls = consolestr.substr(consolestr.find('.') + 1);
	console = UObject::Cast<UConsole>(transientpkg->NewObject("console", packages->GetPackage(consolepkg)->GetClass(consolecls), ObjectFlags::Transient));

	console->TopLine() = 64;
	console->Viewport() = viewport;
	canvas->Viewport() = viewport;
	viewport->Console() = console;
}

Engine::~Engine()
{
	if (audiodev)
		audiodev->ShutdownDevice();

	Logger::Get()->SaveLogAsPlaintext((Directory::localAppData() / "SurrealEngine/SE-Log-LastRun.txt").string());

	engine = nullptr;
}

void Engine::Run()
{
	LogMessage("Game: " + LaunchInfo.gameName + " (Version: " + LaunchInfo.gameVersionString + ")");
	LoadEngineSettings();
	LogMessage("Loaded Engine settings");
	LoadKeybindings();
	LogMessage("Loaded key bindings");
	LogGamePackageSHA1Sums();

	OpenWindow();

	audiodev->InitDevice();
	render = std::make_unique<RenderSubsystem>(window->GetRenderDevice());

#ifdef __ANDROID__
	// Touch input needs absolute mouse positions in UWindow menus (this also unlocks the
	// cursor while a menu is open, which the touch overlay uses to tell menus from gameplay).
	if (engine->LaunchInfo.ue1Version > 219)
		viewport->bWindowsMouseAvailable() = true;
#else
	if (engine->LaunchInfo.ue1Version > 219 && !client->StartupFullscreen)
		viewport->bWindowsMouseAvailable() = true;
#endif

	window->LockCursor();

	if (packages->IsKlingonHonorGuard())
	{
		PlayAVI({ "playavi", "INTRO.AVI", "N" });
	}

	if (!LaunchInfo.noEntryMap)
		LoadEntryMap();

	UnrealURL startURL = LaunchInfo.url.empty() ?
		GetDefaultURL(packages->GetIniValue("system", "URL", "LocalMap")) :
		UnrealURL(GetDefaultURL(packages->GetIniValue("system", "URL", "LocalMap")), LaunchInfo.url);

	// A server address instead of a map name joins a network game (see docs/multiplayer.md).
	if (IsServerAddress(startURL.Map))
	{
		JoinServer(startURL);
	}
	else
	{
		LoadMap(startURL);
		LoginPlayer();
	}

	auto objprop = GC::Alloc<UObjectProperty>(NameString(), nullptr, ObjectFlags::NoFlags);
	auto vecprop = GC::Alloc<UStructProperty>(NameString(), nullptr, ObjectFlags::NoFlags);
	auto rotprop = GC::Alloc<UStructProperty>(NameString(), nullptr, ObjectFlags::NoFlags);

	bool firstCall = true;

	float currentZoneTimeDilation = 1.0f; // Unreal 227 allows zones to specify their own time dilations

	while (!quit)
	{
		// Main game loop should consist of these 4 steps:
		// Tick everything
		// Render the scene
		// Check if there is a request to save the game: save the game if that's the case
		// Check if there is a new map to load (next level, saved game etc.): load it if that's the case

		// Tick everything
		if (LaunchInfo.IsUnreal1_227() && viewport->Actor())
			currentZoneTimeDilation = viewport->Actor()->PlayerReplicationInfo()->PlayerZone()->ZoneTimeDilation();

		float realTimeElapsed = CalcTimeElapsed();
		float entryLevelElapsed = EntryLevel ? realTimeElapsed * clamp(EntryLevelInfo->TimeDilation() * currentZoneTimeDilation, 0.0025f, 25.0f) : 0.0f;
		float levelElapsed = realTimeElapsed * clamp(LevelInfo->TimeDilation() * currentZoneTimeDilation, 0.0025f, 25.0f);

		TotalTime += realTimeElapsed;

		if (netConnection)
		{
			netConnection->Tick();
			if (netConnection->GetState() == NetClientConnection::State::Failed)
			{
				LogMessage("Net: disconnected: " + netConnection->GetError());
				netDropped = netConnection->GetError();
				netConnection.reset();
			}
			else
			{
				UpdateNetClientView();
				if (netWorld)
					netWorld->PredictSimulatedPawns(levelElapsed);
			}
		}

		CollectDestroyedActors(false);

		if (ConfigDirty)
		{
			ConfigDirty = false;
			try
			{
				packages->SaveAllIniFiles();
			}
			catch (const std::exception& e)
			{
				LogMessage(std::string("Could not save the ini files: ") + e.what());
			}
		}

		if (EntryLevel && EntryLevel != Level)
			EntryLevelInfo->TimeSeconds() += entryLevelElapsed;
		if (Level)
			LevelInfo->TimeSeconds() += levelElapsed;

		Logger::Get()->SetTimeSeconds(LevelInfo->TimeSeconds());

		// Update the time fields
		std::time_t now = std::time(nullptr);
		std::tm* timedesc = std::localtime(&now);

		LevelInfo->Year() = timedesc->tm_year;
		LevelInfo->Month() = timedesc->tm_mon;
		LevelInfo->Day() = timedesc->tm_mday;
		LevelInfo->DayOfWeek() = timedesc->tm_wday;
		LevelInfo->Hour() = timedesc->tm_hour;
		LevelInfo->Minute() = timedesc->tm_min;
		LevelInfo->Second() = timedesc->tm_sec;
		LevelInfo->Millisecond() = 0; // No timedesc equivalent for LevelInfo->Millisecond()

		// To do: set these to true if the frame rate is too low
		if (LaunchInfo.ue1Version >= 436)
		{
			LevelInfo->bDropDetail() = false;
			LevelInfo->bAggressiveLOD() = false;
		}

		UpdateInput(realTimeElapsed);

		SetPause(!LevelInfo->Pauser().empty());

		// Do NOT pause this Tick event otherwise some messages will stay on screen forever.
		CallEvent(console, EventName::Tick, { ExpressionValue::FloatValue(levelElapsed) });

		if (EntryLevel && EntryLevel != Level)
			EntryLevel->Tick(entryLevelElapsed, m_GamePaused);
		Level->Tick(levelElapsed, m_GamePaused);
#ifdef __ANDROID__
		if (!netConnection && !m_GamePaused)
			AndroidDamageTestTick(levelElapsed); // Android/DamageTest.cpp: only with System/SE-DamageTest.txt
#endif

		if (dxRootWindow)
			dxRootWindow->Tick(levelElapsed); // Should this maybe be realTimeElapsed?

		// To do: improve CallEvent so parameter passing isn't this painful
		UFunction* funcPlayerCalcView = viewport->Actor() ? FindEventFunction(viewport->Actor(), "PlayerCalcView") : nullptr;
		if (funcPlayerCalcView)
		{
			vecprop->Struct = UObject::Cast<UStructProperty>(funcPlayerCalcView->Properties[1])->Struct;
			rotprop->Struct = UObject::Cast<UStructProperty>(funcPlayerCalcView->Properties[2])->Struct;
			CameraActor = viewport->Actor();
			CameraLocation = viewport->Actor()->Location();
			CameraRotation = viewport->Actor()->Rotation();
			CameraFovAngle = viewport->Actor()->FovAngle();
			CallEvent(viewport->Actor(), EventName::PlayerCalcView, {
				ExpressionValue::Variable(&CameraActor, objprop),
				ExpressionValue::Variable(&CameraLocation, vecprop),
				ExpressionValue::Variable(&CameraRotation, rotprop)
				});
		}

		UpdateAudio();

		viewport->SetViewportRect(0, 0, engine->window->GetPixelWidth(), engine->window->GetPixelHeight());
		render->DrawGame(levelElapsed);

		// Save the game if there is a request for it
		if (SaveGameInfo.SaveGameSlot != DONT_SAVE_GAME)
		{
			SaveGameToSlot(SaveGameInfo.SaveGameSlot, SaveGameInfo.SaveGameDescription);

			SaveGameInfo.SaveGameSlot = DONT_SAVE_GAME;
			SaveGameInfo.SaveGameDescription.clear();
		}

		// Check if there is a new map to load
		if (!LevelInfo->NextURL().empty())
		{
			LevelInfo->NextSwitchCountdown() -= levelElapsed;
			if (LevelInfo->NextSwitchCountdown() <= 0.0f)
			{
				// LoginPlayer only transfers travel actors when ClientTravelInfo.TravelType is
				// TRAVEL_Relative, and TravelType is otherwise assigned only in ClientTravel. These
				// NextURL routes never go through ClientTravel, so without setting it here they
				// inherit whatever the last ClientTravel left behind (or TRAVEL_Absolute, the
				// default) - which silently discarded the inventory the bNextItems branch exists
				// specifically to carry. State the intent explicitly on each branch instead of
				// depending on leftover state.
				if (UnrealURL(LevelInfo->NextURL()).HasOption("restart"))
				{
					// Passes the level's own TravelInfo back in, so it means to preserve it.
					ClientTravelInfo.TravelType = ETravelType::TRAVEL_Relative;
					LoadMap(LevelInfo->URL, Level->TravelInfo);
					LoginPlayer();
				}
				else if (LevelInfo->bNextItems())
				{
					ClientTravelInfo.TravelType = ETravelType::TRAVEL_Relative;
					LoadMap(UnrealURL(LevelInfo->URL, LevelInfo->NextURL()), CreateTravelInfo(true));
					LoginPlayer();
				}
				else
				{
					// Deliberately carries nothing - it passes no travel info at all.
					ClientTravelInfo.TravelType = ETravelType::TRAVEL_Absolute;
					LoadMap(UnrealURL(LevelInfo->URL, LevelInfo->NextURL()), {});
					LoginPlayer();
				}
			}
		}

		// Network games: a relative travel keeps the server (the server changes map and sends
		// ClientTravel), a server address joins that server, anything else leaves the game.
		if (!ClientTravelInfo.URL.Map.empty() && (IsServerAddress(ClientTravelInfo.URL.Map) || (NetClientMode && ClientTravelInfo.TravelType == ETravelType::TRAVEL_Relative)))
		{
			bool serverTravel = !IsServerAddress(ClientTravelInfo.URL.Map);
			UnrealURL url = serverTravel ? netJoinURL : ClientTravelInfo.URL;
			ClientTravelInfo.URL.Clear();
			LogMessage("Net: travel to " + url.Map);
			JoinServer(url, serverTravel);
		}
		else if (!netDropped.empty())
		{
			std::string reason = netDropped;
			LeaveNetGame();
			LoadMap(GetDefaultURL(packages->GetIniValue("system", "URL", "LocalMap")));
			LoginPlayer();
			ShowProgressMessage("Disconnected", reason);
		}
		else if (NetClientMode && (!ClientTravelInfo.URL.Map.empty() || ClientTravelInfo.TravelToEntryLevel))
		{
			std::string notice = AntiCheatNotice();
			LeaveNetGame();
			if (!notice.empty())
				ShowProgressMessage("Disconnected", notice);
		}

		if (ClientTravelInfo.URL.HasOption("restart"))
		{
			LoadMap(LevelInfo->URL, Level->TravelInfo);
			LoginPlayer();
		}

		if (ClientTravelInfo.URL.HasOption("load"))
		{
			UnrealURL url(ClientTravelInfo.URL);
			LoadFromSaveFile(url);
			PossessSavedPlayer();
		}

		if (!ClientTravelInfo.URL.Map.empty())
		{
			// To do: need to do something about that travel type and transfering of items

			UnrealURL url(ClientTravelInfo.URL);
			LogMessage("Client travel to " + url.ToString());
			LoadMap(url, CreateTravelInfo(ClientTravelInfo.TransferItems));
			LoginPlayer();
		}

		if (ClientTravelInfo.TravelToEntryLevel)
		{
			ClientTravelInfo.TravelToEntryLevel = false;
			if (EntryLevel && Level != EntryLevel)
			{
				LogMessage("Client travel to entry");
				audiodev->StopSounds();
				UnloadMap();
				LevelPackage = EntryLevelPackage;
				Level = EntryLevel;
				LevelInfo = EntryLevelInfo;
				GameInfo = EntryGameInfo;
				LoginPlayer();
			}
		}
	}

	LogMessage("Shutting down...");
	window->UnlockCursor();

	LogMessage("Saving configurations...");
	if (packages->MissingSESystemIni())
	{
		// Add the missing Subsystem entries
		client->SaveConfig();
		audiodev->SaveConfig();
		renderdev->SaveConfig();
	}
	packages->SetIniValue("System", "Engine.SurrealWindowSystem", "WindowSystem", windowingSystemName);
	packages->SaveAllIniFiles();

	LogMessage("Closing window...");
	CloseWindow();
}

void Engine::PlayAVI(const Array<std::string>& args)
{
	if (args.size() < 3)
		return;

	// What did KHG request?
	std::string buildup, breakdown, video;
	if (args.size() > 4 && args[2] == "C")
	{
		buildup = args[1];
		video = args[3];
		breakdown = "breakdn.avi";
	}
	else if (args.size() > 3 && args[2] == "Y")
	{
		buildup = "buildup.avi";
		video = args[1];
		breakdown = "breakdn.avi";
	}
	else
	{
		video = args[1];
	}

	playingAvi = true;
	skipAvi = false;

	ReleaseAllInput();

	try
	{
		// Load the videos

		std::unique_ptr<VideoPlayer> buildupPlayer, videoPlayer, breakdownPlayer;
		if (!buildup.empty())
			buildupPlayer = VideoPlayer::Create(packages->GetVideoFilename(buildup));
		if (!video.empty())
			videoPlayer = VideoPlayer::Create(packages->GetVideoFilename(video));
		if (!breakdown.empty())
			breakdownPlayer = VideoPlayer::Create(packages->GetVideoFilename(breakdown));

		CalcTimeElapsed(); // Reset so load time doesn't affect playback

		UnrealMipmap* background = nullptr;
		if (buildupPlayer)
		{
			background = PlayVideo(buildupPlayer.get(), nullptr);
			if (!background)
			{
				CalcTimeElapsed();
				return;
			}

			// Cut a hole in the background image
			uint32_t* pixels = (uint32_t*)background->Data.data();
			int w = background->Width;
			int h = background->Height;

			ivec2 v0 = { 232, 125 };
			ivec2 v1 = { 161, 246 };
			ivec2 v2 = { 406, 125 };
			ivec2 v3 = { 475, 246 };
			ivec2 v4 = { 258, 125 };
			ivec2 v5 = { 270, 144 };
			ivec2 v6 = { 380, 125 };
			ivec2 v7 = { 368, 144 };
			ivec2 v8 = { 210, 327 };
			ivec2 v9 = { 427, 327 };

			for (int y = 126; y < 144; y++)
			{
				int x0 = (int)(v0.x + 0.5f + (y - v0.y + 0.5f) * (v1.x - v0.x) / (v1.y - v0.y));
				int x1 = (int)(v4.x + 0.5f + (y - v4.y + 0.5f) * (v5.x - v4.x) / (v5.y - v4.y));
				int x2 = (int)(v6.x + 0.5f + (y - v6.y + 0.5f) * (v7.x - v6.x) / (v7.y - v6.y));
				int x3 = (int)(v2.x + 0.5f + (y - v2.y + 0.5f) * (v3.x - v2.x) / (v3.y - v2.y));

				pixels[x0 + y * w] = 0x80000000;
				pixels[x1 - 1 + y * w] = 0x80000000;
				for (int x = x0 + 1; x < x1 - 1; x++)
					pixels[x + y * w] = 0;

				pixels[x2 + y * w] = 0x80000000;
				pixels[x3 - 1 + y * w] = 0x80000000;
				for (int x = x2 + 1; x < x3 - 1; x++)
					pixels[x + y * w] = 0;
			}

			for (int y = 144; y < 246; y++)
			{
				int x0 = (int)(v0.x + 0.5f + (y - v0.y + 0.5f) * (v1.x - v0.x) / (v1.y - v0.y));
				int x1 = (int)(v2.x + 0.5f + (y - v2.y + 0.5f) * (v3.x - v2.x) / (v3.y - v2.y));
				pixels[x0 + y * w] = 0x80000000;
				pixels[x1 - 1 + y * w] = 0x80000000;
				for (int x = x0 + 1; x < x1 - 1; x++)
					pixels[x + y * w] = 0;
			}

			for (int y = 246; y < 325; y++)
			{
				int x0 = (int)(v1.x + 0.5f + (y - v1.y + 0.5f) * (v8.x - v1.x) / (v8.y - v1.y));
				int x1 = (int)(v3.x + 0.5f + (y - v3.y + 0.5f) * (v9.x - v3.x) / (v9.y - v3.y));
				pixels[x0 + y * w] = 0x80000000;
				pixels[x1 - 1 + y * w] = 0x80000000;
				for (int x = x0 + 1; x < x1 - 1; x++)
					pixels[x + y * w] = 0;
			}
		}

		if (videoPlayer)
		{
			if (!PlayVideo(videoPlayer.get(), background))
			{
				playingAvi = false;
				CalcTimeElapsed();
				return;
			}
		}

		if (breakdownPlayer)
		{
			PlayVideo(breakdownPlayer.get(), nullptr);
		}
	}
	catch (const std::exception& e)
	{
		LogMessage("Error playing " + video + ": " + e.what());
	}

	playingAvi = false;
	CalcTimeElapsed(); // Reset so game isn't affected
}

UnrealMipmap* Engine::PlayVideo(VideoPlayer* video, UnrealMipmap* background)
{
	UnrealMipmap* frame = nullptr;

	TextureInfo texinfo[2];
	texinfo[0].CacheID = 0xffffffff'ffffffffULL;
	texinfo[0].Format = TextureFormat::BGRA8;
	texinfo[0].NumMips = 1;

	if (background)
	{
		texinfo[1].CacheID = 0xffffffff'fffffffeULL;
		texinfo[1].Format = TextureFormat::BGRA8;
		texinfo[1].NumMips = 1;
		texinfo[1].Mips = background;
		texinfo[1].USize = background->Width;
		texinfo[1].VSize = background->Height;
		texinfo[1].bRealtimeChanged = true;
	}

	audiodev->SetViewport(nullptr);
	audiodev->PlayMusic(video->GetAudio());

	float timestamp = 0.0f;
	int curframe = -1;
	while (!quit && !skipAvi)
	{
		timestamp += CalcTimeElapsed();

		bool done = false;
		while (curframe < video->GetFrameIndexForTime(timestamp))
		{
			while (true)
			{
				UnrealMipmap* nextframe = video->NextVideoFrame();
				if (nextframe)
				{
					frame = nextframe;
					curframe++;
					texinfo[0].bRealtimeChanged = true;
					break;
				}
				if (!video->Decode())
				{
					done = true;
					break;
				}
			}
			if (done)
				break;
		}
		if (done)
			break;

		audiodev->Update();
		GameWindow::ProcessEvents();

		if (frame)
		{
			texinfo[0].Mips = frame;
			texinfo[0].USize = frame->Width;
			texinfo[0].VSize = frame->Height;

			viewport->SetViewportRect(0, 0, engine->window->GetPixelWidth(), engine->window->GetPixelHeight());
			render->DrawVideoFrame(&texinfo[0], background ? &texinfo[1] : nullptr);
		}
	}

	audiodev->StopMusic();

	if (quit || skipAvi)
		return nullptr;

	return frame;
}

UConversationList* Engine::GetDeusExMission()
{
	if (!dxConMissionList || !DeusExLevelInfo)
		return nullptr;

	int missionNumber = DeusExLevelInfo->MissionNumber();
	for (UConItem* item = dxConMissionList->missions(); item; item = item->Next())
	{
		auto mission = UObject::Cast<UConversationList>(item->ConObject());
		if (mission->missionNumber() == missionNumber)
		{
			return mission;
		}
	}
	return nullptr;
}

void Engine::UpdateAudio()
{
	audiodev->SetViewport(viewport);
	audiodev->Update();
}

void Engine::ClientTravel(const std::string& newURL, ETravelType travelType, bool transferItems)
{
	UnrealURL url(newURL);

	if (url.HasOption("entry"))
	{
		// Intro map travels to ?entry when escape is pressed.
		// It wants EntryLevel to be active.
		ClientTravelInfo.TravelToEntryLevel = true;
		return;
	}

	// If the URL doesn't contain the player info, add them here.
	// As they have to persist somehow
	for (std::string optionKey : { "Name", "Class", "team", "skin", "Face", "Voice", "OverrideClass" })
	{
		if (engine->LaunchInfo.ue1Version > 219)
		{
			if (url.HasOption(optionKey))
				engine->packages->SetIniValue("User", "DefaultPlayer", optionKey, url.GetOption(optionKey));
			else
				url.AddOrReplaceOption(optionKey + "=" + packages->GetIniValue("user", "DefaultPlayer", optionKey));
		}
		else
		{
			if (url.HasOption(optionKey))
				engine->packages->SetIniValue("System", "URL", optionKey, url.GetOption(optionKey));
			else
				url.AddOrReplaceOption(optionKey + "=" + packages->GetIniValue("System", "URL", optionKey));
		}
	}

	if (travelType == ETravelType::TRAVEL_Absolute)
		ClientTravelInfo.URL = url;
	else if (travelType == ETravelType::TRAVEL_Partial)
	{
		auto name = ClientTravelInfo.URL.GetOption("name");
		ClientTravelInfo.URL = url;
		ClientTravelInfo.URL.AddOrReplaceOption("name=" + name);
	}
	else if (travelType == ETravelType::TRAVEL_Relative)
	{
		ClientTravelInfo.URL = UnrealURL(ClientTravelInfo.URL, url);
		// Add difficulty if it isn't there (a network client has no GameInfo)
		if (GameInfo && ClientTravelInfo.URL.GetOption("Difficulty").empty())
		{
			ClientTravelInfo.URL.AddOrReplaceOption("Difficulty=" + std::to_string(GameInfo->Difficulty()));
		}
	}

	ClientTravelInfo.TravelType = travelType;
	ClientTravelInfo.TransferItems = transferItems;
}

UnrealURL Engine::GetDefaultURL(const std::string& map)
{
	UnrealURL url;
	std::string teleporterTag = "";
	std::string finalMapName = map;

	size_t tagPos = map.find('#');

	if (tagPos != std::string::npos)
	{
		teleporterTag = map.substr(tagPos + 1);
		finalMapName = map.substr(0, tagPos);
	}
	if (map.find("." + packages->GetMapExtension()) == std::string::npos)
		url.Map = finalMapName + "." + packages->GetMapExtension();
	else
		url.Map = finalMapName;

	if (!teleporterTag.empty())
		url.Portal = teleporterTag;
	for (std::string optionKey : { "Name", "Class", "team", "skin", "Face", "Voice", "OverrideClass" })
	{
		url.Options.push_back(optionKey + "=" + packages->GetIniValue("user", "DefaultPlayer", optionKey));
	}
	return url;
}

void Engine::LoadEntryMap()
{
	// The entry map is the map you see in the game when no other map is playing. For example when disconnected from a server. It is always loaded and running.
	const auto entryMapName = packages->GetIniValue("System", "URL", "EntryMap", "Entry");
	LoadMap(GetDefaultURL(entryMapName));
	EntryLevelPackage = LevelPackage;
	EntryLevel = Level;
	EntryLevelInfo = LevelInfo;
	EntryGameInfo = GameInfo;
	LevelPackage = nullptr;
	Level = nullptr;
	LevelInfo = nullptr;
	GameInfo = nullptr;
	viewport->Actor() = nullptr;
}

void Engine::UnloadMap()
{
	if (LevelPackage && LevelPackage != EntryLevelPackage)
		packages->UnloadPackage(LevelPackage);

	LevelPackage = nullptr;
	Level = nullptr;
	LevelInfo = nullptr;
	GameInfo = nullptr;
	DeusExLevelInfo = nullptr;
	dxRootWindow = nullptr;
	viewport->Actor() = nullptr;

	// The old level's destroyed actors are left alone, like the rest of the unloaded level
	DestroyedActors.clear();

	// GC::Collect();
}

// Whether the level start-up loops must send BeginPlay and the other start-up events to
// this actor. One spawned after bBegunPlay was set already got them from Spawn.
static bool NeedsBeginPlay(UActor* actor)
{
	return !actor->BegunPlayAtSpawn || engine->LaunchInfo.IsDeusEx();
}

void Engine::LoadMap(const UnrealURL& url, const std::map<std::string, std::string>& travelInfo)
{
	ClientTravelInfo.URL.Clear();

	if (Level)
		CallEvent(console, EventName::NotifyLevelChange);

	audiodev->StopSounds();
	UnloadMap();

	// Load map objects

	LevelPackage = packages->LoadMap(url.Map);

	GetLevelInfoObject();

	LevelInfo->ComputerName() = "MyComputer";
	LevelInfo->HubStackLevel() = 0; // To do: handle level hubs
	LevelInfo->EngineVersion() = LaunchInfo.gameVersionString + " SE";
	if (LaunchInfo.ue1Version > 219)
		LevelInfo->MinNetVersion() = LaunchInfo.gameVersionString + " SE";
	LevelInfo->bHighDetailMode() = true;
	LevelInfo->NetMode() = 0; // NM_StandAlone
	LevelInfo->DefaultTexture() = engine->DefaultTexture;

	LevelInfo->URL = url;

	GetLevelObject();

	Level->TravelInfo = travelInfo; // Initially used travel info for level restart

	// Remove the actors meant for the editor (to do: should we do this at the package manager level?)
	for (UActor*& actor : Level->Actors)
	{
		if (actor && AllFlags(actor->Flags, ObjectFlags::NotForServer))
		{
			actor->bDeleteMe() = true;
			actor = nullptr;
		}
	}

	if (NetClientMode)
	{
		// As a client the server owns the game: keep only the actors that can't be destroyed and
		// let the server replicate the rest. The roles swap, the server has the authority.
		LevelInfo->NetMode() = NM_Client;
		for (UActor*& actor : Level->Actors)
		{
			if (actor && actor != LevelInfo && !actor->bStatic() && !actor->bNoDelete())
			{
				actor->bDeleteMe() = true;
				actor = nullptr;
			}
		}
		for (UActor* actor : Level->Actors)
		{
			if (actor)
				std::swap(actor->Role(), actor->RemoteRole());
		}
	}

	LinkActorsToLevel();

	if (NetClientMode)
	{
		GameInfo = nullptr;
		LevelInfo->Game() = nullptr;
		if (!LevelInfo->bBegunPlay())
		{
			LevelInfo->TimeSeconds() = 0.0f;
			LevelInfo->bBegunPlay() = true;
			LevelInfo->bStartup() = true;
			for (size_t i = 0; i < Level->Actors.size(); i++) { if (Level->Actors[i] && NeedsBeginPlay(Level->Actors[i])) CallEvent(Level->Actors[i], EventName::PreBeginPlay); }
			for (size_t i = 0; i < Level->Actors.size(); i++) { if (Level->Actors[i] && NeedsBeginPlay(Level->Actors[i])) CallEvent(Level->Actors[i], EventName::BeginPlay); }
			for (size_t i = 0; i < Level->Actors.size(); i++) { if (Level->Actors[i] && NeedsBeginPlay(Level->Actors[i])) CallEvent(Level->Actors[i], EventName::PostBeginPlay); }
			for (size_t i = 0; i < Level->Actors.size(); i++) { if (Level->Actors[i] && NeedsBeginPlay(Level->Actors[i])) CallEvent(Level->Actors[i], EventName::SetInitialState); }
			for (size_t i = 0; i < Level->Actors.size(); i++) { if (Level->Actors[i]) Level->Actors[i]->InitBase(); }
			LevelInfo->bStartup() = false;
		}
		return;
	}

	// Find the game info class
	UClass* gameInfoClass = packages->FindClass(LevelInfo->URL.GetOption("game"));
	if (!gameInfoClass)
		gameInfoClass = LevelInfo->DefaultGameType();
	if (!gameInfoClass)
		gameInfoClass = packages->FindClass(packages->GetIniValue("system", "Engine.Engine", "DefaultGame"));
	if (!gameInfoClass)
		gameInfoClass = packages->FindClass("Botpack.DeathMatchPlus");
	if (!gameInfoClass)
		Exception::Throw("Could not find any gameinfo class!");

	// Spawn GameInfo actor
	GameInfo = UObject::Cast<UGameInfo>(LevelPackage->NewObject("gameinfo", gameInfoClass, ObjectFlags::NoFlags));
	GameInfo->XLevel() = Level;
	GameInfo->Level() = LevelInfo;
	Level->Collision.AddToCollision(GameInfo);
	GameInfo->Tag() = gameInfoClass->Name;
	GameInfo->bTicked() = false;
	GameInfo->InitActorZone();
	GameInfo->Index = (int)Level->Actors.size();
	Level->Actors.push_back(GameInfo);

	LevelInfo->Game() = GameInfo;

	if (!LevelInfo->bBegunPlay())
	{
		LevelInfo->TimeSeconds() = 0.0f;
		LevelInfo->bBegunPlay() = true;

		std::string options = url.GetOptions();

		auto stringProp = GC::Alloc<UStringProperty>("", nullptr, ObjectFlags::NoFlags);
		std::string error;

		LevelInfo->bStartup() = true;
		CallEvent(GameInfo, EventName::InitGame, { ExpressionValue::StringValue(options), ExpressionValue::Variable(&error, stringProp) });
		if (!error.empty())
			Exception::Throw("InitGame failed: " + error);

		// Note: the events may spawn actors. We can't use iterators here.
		// An actor spawned meanwhile (InitGame spawns the mutators, PostBeginPlay may spawn more)
		// already got these events from Spawn, and UT sends them only once: a mutator that
		// registers itself in PostBeginPlay would otherwise be in its list twice.
		// Deus Ex still gets them twice:
		// DX breaks if SetInitialState isn't called a second time on the spawned inventory after DeusExCarcass.PostBeginPlay finishes.
		for (size_t i = 0; i < Level->Actors.size(); i++) { if (Level->Actors[i] && NeedsBeginPlay(Level->Actors[i])) CallEvent(Level->Actors[i], EventName::PreBeginPlay); }
		for (size_t i = 0; i < Level->Actors.size(); i++) { if (Level->Actors[i] && NeedsBeginPlay(Level->Actors[i])) CallEvent(Level->Actors[i], EventName::BeginPlay); }
		for (size_t i = 0; i < Level->Actors.size(); i++) { if (Level->Actors[i] && NeedsBeginPlay(Level->Actors[i])) CallEvent(Level->Actors[i], EventName::PostBeginPlay); }
		for (size_t i = 0; i < Level->Actors.size(); i++) { if (Level->Actors[i] && NeedsBeginPlay(Level->Actors[i])) CallEvent(Level->Actors[i], EventName::SetInitialState); }

		if (engine->LaunchInfo.IsDeusEx())
		{
			for (size_t i = 0; i < Level->Actors.size(); i++) { if (Level->Actors[i]) CallEvent(Level->Actors[i], "PostPostBeginPlay"); }
		}

		for (size_t i = 0; i < Level->Actors.size(); i++) { if (Level->Actors[i]) Level->Actors[i]->InitBase(); }
		LevelInfo->bStartup() = false;
	}

	if (LevelInfo->Game())
		CallEvent(LevelInfo->Game(), "DetailChange", {});
}

void Engine::LoadFromSaveFile(const UnrealURL& url)
{
	ClientTravelInfo.URL.Clear();

	if (Level)
		CallEvent(console, EventName::NotifyLevelChange);

	Package* savefilePackage = nullptr;
	uint32_t slotNum = 0;

	if (url.HasOption("load"))
	{
		slotNum = Convert::to_uint32(url.GetOption("load"));
		savefilePackage = packages->LoadSaveSlot(slotNum);
	}

	if (!savefilePackage)
		return;

	audiodev->StopSounds();
	UnloadMap();

	LevelPackage = savefilePackage;

	GetLevelInfoObject();

	// Same as LoadMap: these are session/engine identity, not save data, and must be
	// re-established on every load regardless of what the package/save file contains.
	LevelInfo->ComputerName() = "MyComputer";
	LevelInfo->HubStackLevel() = 0; // To do: handle level hubs
	LevelInfo->EngineVersion() = LaunchInfo.gameVersionString + " SE";
	if (LaunchInfo.ue1Version > 219)
		LevelInfo->MinNetVersion() = LaunchInfo.gameVersionString + " SE";
	LevelInfo->bHighDetailMode() = true;
	LevelInfo->NetMode() = 0; // NM_StandAlone
	LevelInfo->DefaultTexture() = engine->DefaultTexture;

	// LevelInfo->URL is not serialized, so it is
	// never restored by loading the save package and must be rebuilt
	std::string realMapName = packages->GetIniValue("user", "SaveGame", "MapName" + std::to_string(slotNum));
	if (realMapName.empty())
		realMapName = LevelPackage->GetPackageName().ToString();
	LevelInfo->URL = UnrealURL(realMapName);

	GetLevelObject();

	LinkActorsToLevel();

	// engine->GameInfo is otherwise only assigned in LoadMap, so without this it keeps
	// pointing at the previous, now-unloaded level's GameInfo. LevelInfo->Game() is a normal
	// script property, so it round-trips through the save correctly; just re-point at it.
	GameInfo = UObject::Cast<UGameInfo>(LevelInfo->Game());
	if (!GameInfo)
		Exception::Throw("Save file has no GameInfo actor for " + LevelPackage->GetPackageName().ToString() + "!");
}

void Engine::PossessSavedPlayer()
{
	// Loading a save must not reuse LoginPlayer, because that always calls GameInfo.Login,
	// which always spawns a brand new pawn. The save package already contains the actual saved
	// pawn - deserialized with its real position, health and inventory - sitting in
	// Level->Actors. Find and possess that one directly instead.
	UPlayerPawn* pawn = nullptr;
	for (UActor* actor : Level->Actors)
	{
		UPlayerPawn* p = UObject::TryCast<UPlayerPawn>(actor);
		if (p && p->bIsPlayer())
		{
			pawn = p;
			break;
		}
	}

	if (!pawn)
		Exception::Throw("Save file has no player pawn for " + LevelPackage->GetPackageName().ToString() + "!");

	if (auto pawnExt = UObject::TryCast<UPlayerPawnExt>(pawn))
	{
		// FlagBase is Transient (not saved), so it needs the same reconstruction LoginPlayer
		// does for a fresh spawn.
		if (!pawnExt->FlagBase())
		{
			auto flagBaseCls = packages->FindClass("Extension.FlagBase");
			pawnExt->FlagBase() = UObject::Cast<UFlagBase>(packages->GetTransientPackage()->NewObject("FlagBase", flagBaseCls, ObjectFlags::Transient));
		}
	}

	viewport->Actor() = pawn;
	viewport->Actor()->Player() = viewport;
	CallEvent(viewport->Actor(), EventName::Possess);

	render->OnMapLoaded();
}

void Engine::SaveGameToSlot(int32_t slotNum, const std::string& saveDescription) const
{
	if (slotNum < -1 || (!packages->IsDeusEx() && slotNum < 0))
		Exception::Throw("Invalid save slot: " + std::to_string(slotNum));

	// First and foremost ensure the Save folder exists
	const auto saveFolderPath = packages->GetSaveFolderPath();
	if (!fs::exists(saveFolderPath))
		fs::create_directory(saveFolderPath);

	if (packages->IsDeusEx())
	{
		// Saving a game on Deus Ex does the following:
		// - Create a folder using the slotNum (e.g. 1 -> "Save0001")
		// - Save the level package using the name [MapName].dxs
		// - Save the associated DeusExSaveInfo class as SaveInfo.dxs within that same folder,
		// in which saveDescription parameter will be used in DeusExSaveInfo.Description
		auto slotNumStr = std::to_string(slotNum);
		slotNumStr.insert(0, 4 - slotNumStr.length(), '0'); // Pad it with 0s
		auto saveFolder = "Save" + slotNumStr;

		auto saveSlotFolder = saveFolderPath / saveFolder;
		if (!fs::exists(saveSlotFolder) || !fs::is_directory(saveSlotFolder))
			fs::create_directory(saveSlotFolder);

		auto levelName = Level->package->GetPackageName().ToString() + "." + packages->GetSaveExtension();
		auto saveInfoName = "SaveInfo." + packages->GetSaveExtension();
		auto saveFileFullPath = (saveSlotFolder / levelName).string();
		auto saveInfoFullPath = (saveSlotFolder / saveInfoName).string();
		LevelPackage->Save(Level, saveFileFullPath);

		dxSaveInfo->DirectoryIndex() = slotNum;
		dxSaveInfo->Description() = saveDescription;
		dxSaveInfo->MissionLocation() = DeusExLevelInfo ? DeusExLevelInfo->MissionLocation() : "";
		dxSaveInfo->MapName() = Level->package->GetPackageName().ToString();
		dxSaveInfo->UpdateTimeStamp();
		deusExPackage->Save(dxSaveInfo, saveInfoFullPath);
	}
	else
	{
		const std::string saveFileName = "Save" + std::to_string(slotNum) + "." + packages->GetSaveExtension();
		const std::string saveFileFullPath = (saveFolderPath / saveFileName).string();
		LevelPackage->Save(Level, saveFileFullPath);

		// The save package is later reloaded by its slot filename ("SaveN"), not by the original
		// map name, so record the real map name here for LoadFromSaveFile() to recover.
		packages->SetIniValue("user", "SaveGame", "MapName" + std::to_string(slotNum), Level->package->GetPackageName().ToString());
	}
}

std::map<std::string, std::string> Engine::CreateTravelInfo(bool transferItems)
{
	auto travelInfo = Level->TravelInfo;
	for (UActor* actor : Level->Actors)
	{
		UPlayerPawn* pawn = UObject::TryCast<UPlayerPawn>(actor);
		if (pawn && pawn->Player())
		{
			std::string playerName = engine->LaunchInfo.ue1Version > 219 ? pawn->PlayerReplicationInfo()->PlayerName() : std::string("Player"); // To do: how to get the travel player name?
			travelInfo[playerName] = ActorTravelInfo::Create(pawn, transferItems);
		}
	}
	return travelInfo;
}

// Logs the replicated fields of an actor's class and how their conditions evaluate on this
// side. Development aid for the network code (SURREAL_NETDEBUG=1).
void Engine::NetDebugDumpReplication(UClass* cls)
{
	NetClassInfo* info = NetClassInfo::Get(cls);
	for (size_t i = 0; i < info->Records().size(); i++)
	{
		const NetRepRecord& rec = info->Records()[i];
		auto typeName = [](UProperty* p) {
			std::string t = p->Class ? p->Class->Name.ToString() : std::string("?");
			if (auto sp = UObject::TryCast<UStructProperty>(p)) t += ":" + sp->Struct->Name.ToString();
			if (AnyFlags(p->PropFlags, PropertyFlags::OptionalParm)) t += "?";
			if (AnyFlags(p->PropFlags, PropertyFlags::CoerceParm)) t += "!";
			return t;
		};
		std::string type;
		if (auto prop = UObject::TryCast<UProperty>(rec.Field))
			type = typeName(prop);
		else if (auto func = UObject::TryCast<UFunction>(rec.Field))
		{
			type = std::string(AnyFlags(func->FuncFlags, FunctionFlags::NetReliable) ? "reliable" : "unreliable") + "(";
			for (UField* f = func->Children; f; f = f->Next)
				if (auto parm = UObject::TryCast<UProperty>(f))
					if (AnyFlags(parm->PropFlags, PropertyFlags::Parm) && !AnyFlags(parm->PropFlags, PropertyFlags::ReturnParm))
						type += parm->Name.ToString() + "=" + typeName(parm) + ",";
			type += ")";
		}
		LogMessage("NetRepC " + cls->Name.ToString() + " " + std::to_string(i) + " " + rec.DeclaringClass->Name.ToString() + "." + rec.Field->Name.ToString() + (rec.ArrayIndex ? "[" + std::to_string(rec.ArrayIndex) + "]" : std::string()) + (rec.IsFunction ? " (function)" : "") + " @" + std::to_string(rec.ConditionOffset) + " " + type);
	}
}

void Engine::NetDebugDumpReplication(UActor* actor)
{
	NetClassInfo* info = NetClassInfo::Get(actor->Class);
	int properties = 0, functions = 0, active = 0;
	for (size_t i = 0; i < info->Records().size(); i++)
	{
		const NetRepRecord& rec = info->Records()[i];
		bool value = NetClassInfo::EvalCondition(rec, actor);
		if (rec.IsFunction) functions++; else properties++;
		if (value) active++;
		LogMessage("NetRep " + std::to_string(i) + " " + rec.DeclaringClass->Name.ToString() + "." + rec.Field->Name.ToString() +
			(rec.ArrayIndex ? "[" + std::to_string(rec.ArrayIndex) + "]" : std::string()) + (rec.IsFunction ? " (function)" : "") + " = " + (value ? "true" : "false") + " @" + std::to_string(rec.ConditionOffset));
	}
	LogMessage("NetRep " + actor->Class->Name.ToString() + ": " + std::to_string(properties) + " properties, " + std::to_string(functions) +
		" functions, " + std::to_string(active) + " conditions true (Role=" + std::to_string(actor->Role()) + " RemoteRole=" + std::to_string(actor->RemoteRole()) + ")");
}

bool Engine::IsServerAddress(const std::string& map)
{
	// "1.2.3.4", "1.2.3.4:7777", "host.name:7777" or "unreal://..."
	if (map.rfind("unreal://", 0) == 0)
		return true;
	size_t colon = map.find(':');
	if (colon != std::string::npos)
		return colon != 1; // not a Windows drive letter
	bool digitsAndDots = !map.empty();
	int dots = 0;
	for (char c : map)
	{
		if (c == '.') dots++;
		else if (c < '0' || c > '9') digitsAndDots = false;
	}
	return digitsAndDots && dots == 3;
}

// Two lines in the middle of the screen for a few seconds, like the original engine does for
// connection failures (PlayerPawn.ProgressMessage, drawn by the HUD).
void Engine::ShowProgressMessage(const std::string& title, const std::string& text)
{
	UPlayerPawn* player = viewport ? viewport->Actor() : nullptr;
	if (!player)
		return;
	try
	{
		CallEvent(player, NameString("ClearProgressMessages"));
		CallEvent(player, NameString("SetProgressTime"), { ExpressionValue::FloatValue(8.0f) });
		CallEvent(player, NameString("SetProgressMessage"), { ExpressionValue::StringValue(title), ExpressionValue::IntValue(0) });
		CallEvent(player, NameString("SetProgressMessage"), { ExpressionValue::StringValue(text), ExpressionValue::IntValue(1) });
	}
	catch (const std::exception& e)
	{
		LogMessage(std::string("Could not show a progress message: ") + e.what());
	}
}

// Joins the server url.Map names and loads its map. If that fails, loads the default map and
// shows why.
void Engine::JoinServer(UnrealURL url, bool serverTravel)
{
	LeaveNetGame();
	bool joined = ConnectToServer(url);
	// After a map change the server is still loading the next map for a few seconds, and an
	// answer from the old level can make the login fail (469 says FAILURE CHALLENGE): try again.
	for (int attempt = 1; !joined && serverTravel && netFailCode.empty() && attempt <= 5; attempt++)
	{
		LogMessage("Net: the server is changing maps, trying again");
		auto until = std::chrono::steady_clock::now() + std::chrono::seconds(2);
		while (std::chrono::steady_clock::now() < until)
		{
			ShowNetScreen({ "The server is changing maps", "Connecting to " + url.Map });
			std::this_thread::sleep_for(std::chrono::milliseconds(50));
		}
		joined = ConnectToServer(url);
	}
	std::string serverAddress = url.Map;
	if (!joined)
		url = GetDefaultURL(packages->GetIniValue("system", "URL", "LocalMap"));
	NetClientMode = joined;
	LoadMap(url);
	if (joined)
	{
		StartNetClient();
	}
	else
	{
		LoginPlayer();
		ShowProgressMessage("Connection failed", netFailure);

		// The server wants a password: on Android the launcher asks for it and starts the game again.
		const char* passwordFile = std::getenv("SURREAL_PASSWORD_FILE");
		if (passwordFile && (netFailCode == "NEEDPW" || netFailCode == "WRONGPW"))
		{
			File::write_all_text(passwordFile, netFailCode + "\n" + serverAddress + "\n");
			LogMessage("Net: the server wants a password, asking for it");
			quit = true;
		}
	}
}

// The server runs an anti-cheat mod that needs native modules (Windows or Linux x86 libraries),
// which no Android client can load: such servers disconnect it.
std::string Engine::AntiCheatNotice() const
{
	for (const auto& entry : netPackageMap)
	{
		std::string name = entry.Name;
		for (char& c : name) c = (char)std::tolower((unsigned char)c);
		if (name.rfind("nploader", 0) == 0 || name.rfind("acev", 0) == 0 || name.rfind("iace", 0) == 0)
			return "This server uses the ACE anti-cheat (" + entry.Name + "), which needs native Windows or Linux modules. It can't be played from Android.";
	}
	return {};
}

void Engine::LeaveNetGame()
{
	if (netConnection)
		netConnection->Disconnect();
	netConnection.reset();
	netWorld.reset();
	netPackageMap.clear();
	netDropped.clear();
	NetClientMode = false;
}

bool Engine::ConnectToServer(UnrealURL& url)
{
	netFailure.clear();
	netFailCode.clear();
	netJoinURL = url;
	std::string address = url.Map;
	if (address.rfind("unreal://", 0) == 0)
		address = address.substr(9);
	while (!address.empty() && address.back() == '/')
		address.pop_back();

	std::string name = url.GetOption("Name");
	if (name.empty())
		name = packages->GetIniValue("user", "DefaultPlayer", "Name");
	if (name.empty())
		name = "Player";
	std::string playerClass = url.GetOption("Class");
	if (playerClass.empty())
		playerClass = packages->GetIniValue("user", "DefaultPlayer", "Class");
	std::string loginURL = "Index.unr?Name=" + name;
	if (!playerClass.empty())
		loginURL += "?Class=" + playerClass;
	for (const char* option : { "Team", "Skin", "Face", "Voice" })
	{
		std::string value = url.GetOption(option);
		if (value.empty())
			value = packages->GetIniValue("user", "DefaultPlayer", option);
		if (!value.empty())
			loginURL += std::string("?") + option + "=" + value;
	}
	// The game password, and OverrideClass=Botpack.CHSpectator to join as a spectator.
	for (const char* option : { "Password", "OverrideClass" })
	{
		std::string value = url.GetOption(option);
		if (!value.empty())
			loginURL += std::string("?") + option + "=" + value;
	}

	LogMessage("Net: connecting to " + address);
	netConnection = std::make_unique<NetClientConnection>();
	// The speed we ask for is also the one the player's script paces its moves by (Player.CurrentNetSpeed).
	int netSpeed = viewport->ConfiguredInternetSpeed() > 0 ? viewport->ConfiguredInternetSpeed() : 10000;
	viewport->CurrentNetSpeed() = netSpeed;
	if (!netConnection->Connect(address, loginURL, netSpeed))
	{
		LogMessage("Net: " + netConnection->GetError());
		netFailure = netConnection->GetError();
		netConnection.reset();
		return false;
	}

	// The map name comes with WELCOME; wait for it here (up to 15 seconds).
	auto start = std::chrono::steady_clock::now();
	while (true)
	{
		double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
		netConnection->Tick();
		ShowNetScreen({ "Connecting to " + address });
		auto state = netConnection->GetState();
		if (state == NetClientConnection::State::Welcomed)
			break;
		if (state == NetClientConnection::State::Failed || elapsed > 15.0)
		{
			netFailure = address + ": " + (state == NetClientConnection::State::Failed ? netConnection->GetError() : std::string("no answer"));
			netFailCode = netConnection->GetFailCode();
			LogMessage("Net: could not join " + netFailure + (netFailCode.empty() ? "" : " (" + netFailCode + ")"));
			netConnection.reset();
			return false;
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(5));
	}

	std::string packageError;
	if (!GetNetPackages(packageError))
	{
		netFailure = address + ": " + packageError;
		LogMessage("Net: could not join " + netFailure);
		netConnection.reset();
		return false;
	}

	// Package map: every package the server uses contributes its exports and names, in USES order.
	netPackageMap.clear();
	std::vector<std::string> haveMessages;
	uint32_t objectBase = 0, nameBase = 0;
	for (const auto& use : netConnection->GetPackageUses())
	{
		Package* package = nullptr;
		try
		{
			package = packages->GetPackage(NameString(use.Package));
		}
		catch (const std::exception&)
		{
		}
		NetPackageMapEntry entry;
		entry.Pkg = package;
		entry.Name = use.Package;
		entry.ObjectBase = objectBase;
		entry.NameBase = nameBase;
		if (package)
		{
			// A newer server (469) can have more generations of a stock package than our copy.
			// Then the map only has what our copy has, and the server learns it from HAVE
			// before JOIN (observed with the 436 client against a 469 server).
			int localGenerations = NetPackageCounts(package, use.Generation, entry.ObjectCount, entry.NameCount);
			if (localGenerations > 0 && localGenerations < use.Generation)
				haveMessages.push_back("HAVE GUID=" + use.Guid + " GEN=" + std::to_string(localGenerations));
		}
		else
			LogMessage("Net: missing package " + use.Package + " (" + use.FileName + ")");
		objectBase += entry.ObjectCount;
		nameBase += entry.NameCount;
		netPackageMap.push_back(entry);
	}
	netConnection->PackageMapSize = objectBase;
	netConnection->SetHaveMessages(haveMessages);
	LogMessage("Net: welcome to " + netConnection->GetLevel() + ", " + std::to_string(netConnection->GetPackageUses().size()) +
		" packages, " + std::to_string(objectBase) + " objects and " + std::to_string(nameBase) + " names in the package map");

	url.Map = netConnection->GetLevel();
	return true;
}

// GUID of a package as the server writes it in USES (four 32 bit values in hex), or empty.
// From version 68 it is in the header; before, it is the last entry of the heritage table.
// read(offset, size, dest) reads bytes of the package.
static std::string PackageGuidOf(const std::function<bool(size_t, size_t, uint8_t*)>& read)
{
	uint8_t header[52];
	if (!read(0, sizeof(header), header) || header[0] != 0xc1 || header[1] != 0x83 || header[2] != 0x2a || header[3] != 0x9e)
		return {};
	auto u32 = [](const uint8_t* p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); };
	int version = header[4] | (header[5] << 8);
	uint8_t guid[16];
	if (version >= 68)
	{
		memcpy(guid, header + 36, 16);
	}
	else
	{
		uint32_t heritageCount = u32(header + 36);
		uint32_t heritageOffset = u32(header + 40);
		if (heritageCount == 0 || !read((size_t)heritageOffset + (size_t)(heritageCount - 1) * 16, 16, guid))
			return {};
	}
	char text[33];
	for (int i = 0; i < 4; i++)
		snprintf(text + i * 8, 9, "%08X", u32(guid + i * 4));
	return std::string(text, 32);
}

static std::string PackageGuidOf(const std::vector<uint8_t>& data)
{
	return PackageGuidOf([&](size_t offset, size_t size, uint8_t* dest) {
		if (offset + size > data.size())
			return false;
		memcpy(dest, data.data() + offset, size);
		return true;
	});
}

static std::string PackageGuidOfFile(const std::string& path)
{
	FILE* file = fopen(path.c_str(), "rb");
	if (!file)
		return {};
	std::string guid = PackageGuidOf([&](size_t offset, size_t size, uint8_t* dest) {
		return fseek(file, (long)offset, SEEK_SET) == 0 && fread(dest, 1, size, file) == size;
	});
	fclose(file);
	return guid;
}

static std::string UpperCase(std::string text)
{
	for (char& c : text)
		c = (char)toupper((unsigned char)c);
	return text;
}

// Finds every package the server uses with the GUID it announced: the local file, a copy in the
// download cache, or a download from the server on a file channel. Downloads go to the cache as
// <GUID>.uxx with an entry in Cache/cache.ini, like the original client.
// Gets the file of a package from the server: from its HTTP redirect when it offers one
// (uncompressed only), else over a file channel. Keeps the connection ticking meanwhile.
void Engine::ShowNetScreen(const std::vector<std::string>& lines)
{
	auto now = std::chrono::steady_clock::now();
	if (now - netScreenTime < std::chrono::milliseconds(100))
		return;
	netScreenTime = now;
	try
	{
		viewport->SetViewportRect(0, 0, window->GetPixelWidth(), window->GetPixelHeight());
		render->DrawMessageScreen(lines);
	}
	catch (const std::exception& e)
	{
		LogMessage(std::string("Net: could not draw the status screen: ") + e.what());
	}
}

void Engine::ShowDownloadProgress(const std::string& fileName, uint64_t received, uint64_t size)
{
	std::string progress = std::to_string(received / 1024) + " KB";
	if (size > 0)
		progress = std::to_string(std::min<uint64_t>(100, received * 100 / size)) + "%  (" + progress + " of " + std::to_string(size / 1024) + " KB)";
	ShowNetScreen({ "Connecting to " + netJoinURL.Map, "Downloading " + fileName, progress });
}

bool Engine::DownloadNetPackage(const std::string& fileName, const std::string& guid, int size, std::vector<uint8_t>& data, std::string& error)
{
	auto tick = [&]() {
		netConnection->Tick();
		return netConnection->GetState() != NetClientConnection::State::Failed;
	};

	const auto& managers = netConnection->GetDownloadManagers();
	bool channelAllowed = managers.empty();
	for (const auto& manager : managers)
	{
		if (manager.Class == "Engine.ChannelDownload")
		{
			channelAllowed = true;
			continue;
		}
		if (manager.Class != "IpDrv.HTTPDownload" || manager.Params.empty())
			continue;

		// With compression the redirect holds <file>.uz (see Net/UzFile.h).
		std::string url = manager.Params;
		if (url.back() != '/')
			url += "/";
		url += fileName;
		if (manager.Compression)
			url += ".uz";
		LogMessage("Net: downloading " + url);
		std::string httpError;
		std::atomic<bool> finished = false;
		std::atomic<uint64_t> received = 0;
		bool ok = false;
		std::vector<uint8_t> body;
		std::thread worker([&]() { ok = HttpGet(url, body, httpError, 30, &received); finished = true; });
		while (!finished)
		{
			ShowDownloadProgress(fileName, received, manager.Compression ? 0 : size);
			if (!tick())
				break;
			std::this_thread::sleep_for(std::chrono::milliseconds(10));
		}
		worker.join();
		if (netConnection->GetState() == NetClientConnection::State::Failed)
		{
			error = "lost the connection while downloading " + fileName;
			return false;
		}
		if (ok && manager.Compression)
		{
			std::string storedName;
			ok = DecompressUz(body, data, storedName, httpError);
		}
		else if (ok)
		{
			data = std::move(body);
		}
		if (ok)
			return true;
		LogMessage("Net: " + httpError);
	}

	if (!channelAllowed)
	{
		error = "the server offers no way to download " + fileName;
		return false;
	}

	LogMessage("Net: downloading " + fileName + " from the server (" + std::to_string(size) + " bytes)");
	netConnection->RequestFile(guid);
	auto start = std::chrono::steady_clock::now();
	double limit = 30.0 + size / 1000.0; // generous for slow links
	while (netConnection->GetDownloadState() == NetClientConnection::DownloadState::Running)
	{
		double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
		ShowDownloadProgress(fileName, netConnection->GetDownloadedBytes(), size);
		if (!tick() || elapsed > limit)
		{
			error = "download of " + fileName + " failed";
			return false;
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(5));
	}
	if (netConnection->GetDownloadState() != NetClientConnection::DownloadState::Done)
	{
		error = "the server did not send " + fileName;
		return false;
	}
	data = netConnection->GetDownload();
	return true;
}

bool Engine::GetNetPackages(std::string& error)
{
	fs::path cacheFolder = packages->GetCacheFolderPath();
	for (const auto& use : netConnection->GetPackageUses())
	{
		std::string guid = UpperCase(use.Guid);
		NameString name(use.Package);

		std::string localFile = packages->FindPackageFile(name);
		if (!localFile.empty() && PackageGuidOfFile(localFile) == guid)
			continue;

		std::string cacheFile = (cacheFolder / (guid + ".uxx")).string();
		if (PackageGuidOfFile(cacheFile) != guid)
		{
			if ((use.Flags & 1) == 0)
			{
				error = localFile.empty() ? "missing package " + use.Package : "package " + use.Package + " is a different version than the server's";
				return false;
			}

			std::vector<uint8_t> data;
			if (!DownloadNetPackage(use.FileName, guid, use.Size, data, error))
				return false;
			if (PackageGuidOf(data) != guid)
			{
				error = "the server sent " + use.FileName + " with a different GUID";
				return false;
			}

			std::error_code ec;
			fs::create_directories(cacheFolder, ec);
			FILE* file = fopen(cacheFile.c_str(), "wb");
			bool written = file && fwrite(data.data(), 1, data.size(), file) == data.size();
			if (file)
				fclose(file);
			if (!written)
			{
				error = "could not write " + cacheFile;
				return false;
			}
			FILE* index = fopen((cacheFolder / "cache.ini").string().c_str(), "ab");
			if (index)
			{
				fseek(index, 0, SEEK_END);
				if (ftell(index) == 0)
					fputs("[Cache]\r\n", index);
				fputs((guid + "=" + use.FileName + "\r\n").c_str(), index);
				fclose(index);
			}
			LogMessage("Net: downloaded " + use.FileName + " to the cache");
		}

		if (!packages->SetPackageFile(name, cacheFile))
		{
			error = "package " + use.Package + " is already loaded in another version";
			return false;
		}
	}
	return true;
}

// Number of objects and names a package had at a generation (the server announces it in USES).
// Later generations only append exports and names, so the map stays compatible with older clients.
// Returns how many generations the local file has (0 before package version 68).
int Engine::NetPackageCounts(Package* package, int generation, uint32_t& objects, uint32_t& names)
{
	objects = (uint32_t)package->GetExportCount();
	names = (uint32_t)package->GetNameCount();
	int localGenerations = 0;
	FILE* file = fopen(package->GetPackageFilePath().c_str(), "rb");
	if (!file)
		return 0;
	uint8_t header[60];
	if (fread(header, 1, sizeof(header), file) == sizeof(header))
	{
		auto u16 = [&](int pos) { return (int)(header[pos] | (header[pos + 1] << 8)); };
		auto i32 = [&](const uint8_t* p) { return (uint32_t)(p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24)); };
		int version = u16(4);
		int generationCount = (int)i32(header + 52);
		if (version >= 68)
			localGenerations = generationCount;
		// A server with more generations than our copy gets HAVE: then our last generation counts.
		if (version >= 68 && generation > generationCount)
			generation = generationCount;
		if (version >= 68 && generation > 0 && generation <= generationCount && fseek(file, 56 + (generation - 1) * 8, SEEK_SET) == 0)
		{
			uint8_t entry[8];
			if (fread(entry, 1, 8, file) == 8)
			{
				objects = i32(entry);
				names = i32(entry + 4);
			}
		}
	}
	fclose(file);
	return localGenerations;
}

// The map is loaded: replicate the server's actors into it and send JOIN.
void Engine::StartNetClient()
{
	netWorld = std::make_unique<NetClientWorld>(netPackageMap);
	netConnection->OnActorChannelOpened = [this](uint32_t channel, uint32_t objectIndex) {
		if (getenv("SURREAL_NETDEBUG"))
			LogMessage("Net: channel " + std::to_string(channel) + " opened for " + netWorld->ObjectName(objectIndex));
		netWorld->ChannelOpened(channel, objectIndex);
	};
	netConnection->OnActorChannelClosed = [this](uint32_t channel) {
		netWorld->ChannelClosed(channel);
	};
	netConnection->OnActorBunch = [this](uint32_t channel, BitReader& data) {
		netWorld->ReceiveBunch(channel, data);
	};
	netWorld->SendBunch = [this](uint32_t channel, const BitWriter& data, bool reliable) {
		if (netConnection)
			netConnection->SendActorBunch(channel, data, reliable);
	};
	Frame::RemoteCall = [](UFunction* func, UObject* instance, const ArrayView<ExpressionValue>& args) {
		if (!engine->netWorld)
			return false;
		if (engine->netWorld->TrySendFunction(func, instance, args))
			return true;
		// An actor that only simulates here runs simulated script functions only; natives always run.
		if (AnyFlags(func->FuncFlags, FunctionFlags::Simulated) || AnyFlags(func->FuncFlags, FunctionFlags::Native))
			return false;
		UActor* actor = UObject::TryCast<UActor>(instance);
		return actor && actor->Role() < ROLE_AutonomousProxy;
	};

	// Until the server sends our pawn, look at the map from a spectator at a player start.
	UClass* viewClass = packages->FindClass("Engine.Spectator");
	if (!viewClass)
		viewClass = packages->FindClass(packages->GetIniValue("system", "URL", "Class"));
	vec3 location = LevelInfo->Location();
	Rotator rotation(0, 0, 0);
	for (UActor* actor : Level->Actors)
	{
		if (actor && actor->IsA("PlayerStart"))
		{
			location = actor->Location();
			rotation = actor->Rotation();
			break;
		}
	}
	UPlayerPawn* pawn = UObject::Cast<UPlayerPawn>(LevelInfo->Spawn(viewClass, nullptr, NameString(), location, rotation));
	if (!pawn)
		Exception::Throw("Could not create the view for the network game");
	pawn->ViewRotation() = rotation;
	viewport->Actor() = pawn;
	viewport->Actor()->Player() = viewport;
	CallEvent(viewport->Actor(), EventName::Possess);

	netConnection->Join();
}

// Moves the view to our pawn once the server has sent it.
void Engine::UpdateNetClientView()
{
	if (!netWorld)
		return;
	UPlayerPawn* pawn = UObject::TryCast<UPlayerPawn>(netWorld->GetLocalPawn());

	// The server starts our player in PlayerRestartState (GameInfo.StartPlayer) and from then on
	// tells us the state in ClientAdjustPosition, the answer to our moves. Our moves only go out
	// from a state, so begin in the one it replicated.
	static UPlayerPawn* startedPawn = nullptr;
	if (pawn && pawn != startedPawn && !pawn->bDeleteMe() && !pawn->PlayerReStartState().IsNone())
	{
		startedPawn = pawn;
		pawn->GotoState(pawn->PlayerReStartState(), {});
		LogMessage("Net: our player starts in " + pawn->PlayerReStartState().ToString());
	}

	const char* netDebugValue = getenv("SURREAL_NETDEBUG");
	if (pawn && netDebugValue && strstr(netDebugValue, "face"))
	{
		// Debugging aid: keep the view on the nearest other pawn.
		UPawn* nearest = nullptr;
		float best = 1e9f;
		for (UActor* a : Level->Actors)
		{
			UPawn* other = UObject::TryCast<UPawn>(a);
			if (!other || other == pawn || other->bDeleteMe() || other->bHidden())
				continue;
			float d = length(other->Location() - pawn->Location());
			if (d < best) { best = d; nearest = other; }
		}
		if (nearest && strstr(netDebugValue, "track"))
		{
			const vec3& l = nearest->Location();
			const vec3& v = nearest->Velocity();
			LogMessage("Net: track " + nearest->Name.ToString() + " t " + std::to_string(TotalTime) + " at " + std::to_string((int)l.x) + "," + std::to_string((int)l.y) + "," + std::to_string((int)l.z) +
				" vel " + std::to_string((int)v.x) + "," + std::to_string((int)v.y) + "," + std::to_string((int)v.z) + " phys " + std::to_string((int)nearest->Physics()));
		}
		if (nearest)
		{
			vec3 dir = nearest->Location() - pawn->Location();
			pawn->ViewRotation().Yaw = (int)(std::atan2(dir.y, dir.x) * 32768.0f / 3.14159265f) & 0xffff;
			pawn->ViewRotation().Pitch = 0;
		}
	}

	if (pawn && netDebugValue && strstr(netDebugValue, "anim"))
	{
		static std::string lastAnim;
		for (UActor* a : Level->Actors)
		{
			UWeapon* w = UObject::TryCast<UWeapon>(a);
			if (!w || w->Owner() != pawn)
				continue;
			std::string text = w->Name.ToString() + " " + w->GetStateName().ToString() + " " + w->AnimSequence().ToString() + " rate " + std::to_string(w->AnimRate()) + (pawn->Weapon() == w ? " (current)" : "");
			if (pawn->Weapon() == w && text != lastAnim)
			{
				lastAnim = text;
				LogMessage("Net: anim " + text + " frame " + std::to_string(w->AnimFrame()) + " at " + std::to_string(TotalTime));
			}
		}
	}

	if (netDebugValue)
	{
		static float nextReport = 0.0f;
		if (pawn && TotalTime > nextReport)
		{
			nextReport = (float)TotalTime + 2.0f;
			const vec3& l = pawn->Location();
			LogMessage("Net: pawn state " + pawn->GetStateName().ToString() + " at " + std::to_string((int)l.x) + "," + std::to_string((int)l.y) + "," + std::to_string((int)l.z) +
				" yaw " + std::to_string(pawn->Rotation().Yaw) + " physics " + std::to_string((int)pawn->Physics()) + ", sent " + netWorld->SentSummary());
			UWeapon* w = pawn->Weapon();
			LogMessage("Net:   weapon " + (w ? w->Name.ToString() + " state " + w->GetStateName().ToString() + " owner " + (w->Owner() ? w->Owner()->Name.ToString() : std::string("None")) +
				" deleted " + std::to_string((int)w->bDeleteMe()) + " mesh " + (w->Mesh() ? w->Mesh()->Name.ToString() : std::string("None")) + " hidden " + std::to_string((int)w->bHidden()) + " anim " + w->AnimSequence().ToString() + " rate " + std::to_string(w->AnimRate()) + " frame " + std::to_string(w->AnimFrame()) + " last " + std::to_string(w->AnimLast()) : std::string("None")) +
				", inventory " + (pawn->Inventory() ? pawn->Inventory()->Name.ToString() : std::string("None")));
			for (UActor* a : Level->Actors)
			{
				UPawn* other = UObject::TryCast<UPawn>(a);
				if (!other || other == pawn || other->bDeleteMe())
					continue;
				const vec3& o = other->Location();
				LogMessage("Net:   " + other->Name.ToString() + " at " + std::to_string((int)o.x) + "," + std::to_string((int)o.y) + "," + std::to_string((int)o.z) +
					" state " + other->GetStateName().ToString() + " mesh " + (other->Mesh() ? other->Mesh()->Name.ToString() : std::string("None")) +
					" draw " + std::to_string((int)other->DrawType()) + " hidden " + std::to_string((int)other->bHidden()) + " role " + std::to_string((int)other->Role()) +
					" anim " + other->AnimSequence().ToString() + " frame " + std::to_string(other->AnimFrame()));
			}
		}
	}
	if (!pawn || pawn->bDeleteMe() || viewport->Actor() == pawn)
		return;

	UPlayerPawn* old = viewport->Actor();
	viewport->Actor() = pawn;
	pawn->Player() = viewport;
	if (old)
	{
		old->Player() = nullptr;
		old->Destroy();
	}
	LogMessage("Net: viewing through " + pawn->Name.ToString());
}

void Engine::LoginPlayer()
{
	UnrealURL url = LevelInfo->URL;
	std::map<std::string, std::string> travelInfo = Level->TravelInfo;

	auto stringProp = GC::Alloc<UStringProperty>("", nullptr, ObjectFlags::NoFlags);
	std::string error, failcode;

	std::string portal = url.GetPortal();
	std::string options = url.GetOptions();

	std::string playerPawnClass = url.GetOption("Class");
	if (playerPawnClass.empty())
		playerPawnClass = packages->GetIniValue("system", "URL", "Class");
	UClass* pawnClass = packages->FindClass(playerPawnClass);

	// Perform PreLogin check (used for early rejection in network games)
	CallEvent(LevelInfo->Game(), EventName::PreLogin, {
		ExpressionValue::StringValue(options),
		ExpressionValue::Variable(&error, stringProp),
		ExpressionValue::Variable(&failcode, stringProp),
		});
	if (!error.empty() || !failcode.empty())
		Exception::Throw("GameInfo prelogin failed: " + error + " (" + failcode + ")");

	// Create viewport pawn
	size_t numActors = Level->Actors.size();
	UPlayerPawn* pawn = UObject::Cast<UPlayerPawn>(CallEvent(LevelInfo->Game(), EventName::Login, {
		ExpressionValue::StringValue(portal),
		ExpressionValue::StringValue(options),
		ExpressionValue::Variable(&error, stringProp),
		ExpressionValue::ObjectValue(pawnClass)
		}).ToObject());
	if (!pawn || !error.empty())
		Exception::Throw("GameInfo login failed: " + error);
	bool actorActuallySpawned = Level->Actors.size() != numActors;

	pawn->LoadProperties();

	if (auto pawnExt = UObject::TryCast<UPlayerPawnExt>(pawn))
	{
		// Unclear if this is how DeusEx spawned this object
		if (!pawnExt->FlagBase())
		{
			auto flagBaseCls = packages->FindClass("Extension.FlagBase");
			pawnExt->FlagBase() = UObject::Cast<UFlagBase>(packages->GetTransientPackage()->NewObject("FlagBase", flagBaseCls, ObjectFlags::Transient));
		}
	}

	// Assign the pawn to the viewport
	viewport->Actor() = pawn;
	viewport->Actor()->Player() = viewport;
	CallEvent(viewport->Actor(), EventName::Possess);

	if (const char* netDebug = getenv("SURREAL_NETDEBUG"))
	{
		NetDebugDumpReplication(pawn);
		// SURREAL_NETDEBUG can also name more classes: "1,Botpack.ShockCore,Engine.Mover"
		std::string list = netDebug;
		size_t start = list.find(',');
		while (start != std::string::npos)
		{
			size_t end = list.find(',', start + 1);
			std::string name = list.substr(start + 1, end == std::string::npos ? std::string::npos : end - start - 1);
			if (UClass* cls = packages->FindClass(name))
				NetDebugDumpReplication(cls);
			start = end;
		}
	}

	// Transfer travel actors to the new map

	CallEvent(pawn, EventName::TravelPreAccept);

	Array<UObject*> acceptedObjects;
	if (actorActuallySpawned && ClientTravelInfo.TravelType == ETravelType::TRAVEL_Relative)
	{
		std::string playerName = url.GetOption("Name");
		if (playerName.empty())
			playerName = packages->GetIniValue("system", "URL", "Name");

		auto it = travelInfo.find(playerName);
		if (!playerName.empty() && it != travelInfo.end())
		{
			acceptedObjects = ActorTravelInfo::Accept(pawn, it->second);
		}
		else
		{
			if (travelInfo.empty())
				LogMessage("Skipping travel transfer. No travel data");
			else if (playerName.empty())
				LogMessage("Skipping travel transfer. Player name is empty");
			else
				LogMessage("Skipping travel transfer. Player '" + playerName + "' not found in travel info");
		}
	}

	for (UObject* object : acceptedObjects)
		CallEvent(object, EventName::TravelPreAccept);

	CallEvent(LevelInfo->Game(), EventName::AcceptInventory, { ExpressionValue::ObjectValue(pawn) });

	for (UObject* object : acceptedObjects)
		CallEvent(object, EventName::TravelPostAccept);

	CallEvent(pawn, EventName::TravelPostAccept);
	CallEvent(LevelInfo->Game(), EventName::PostLogin, { ExpressionValue::ObjectValue(pawn) });

	render->OnMapLoaded();
}

UZoneInfo* Engine::GetZoneActor(int zoneIndex)
{
	if (auto zone = UObject::TryCast<UZoneInfo>(Level->Model->Zones[zoneIndex].ZoneActor))
		return zone;
	else
		return LevelInfo;
}

UObject* Engine::FindObject(NameString name, NameString className)
{
	for (auto actor : Level->Actors)
	{
		if (actor && actor->Name == name && UObject::GetUClassFullName(actor) == className)
			return actor;
	}

	return nullptr;
}

float Engine::CalcTimeElapsed()
{
	using namespace std::chrono;

	uint64_t currentTime = duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
	if (lastTime == 0)
		lastTime = currentTime;

	uint64_t deltaTime = currentTime - lastTime;
	lastTime = currentTime;
	return clamp(deltaTime / 1'000'000.0f, 0.0f, 1.0f);
}

std::string Engine::ParseClassName(std::string className)
{
	// Workaround for broken unrealscript code referencing windrv.windowsclient directly
	if (StrTools::equals_ignore_case(className, "windrv.windowsclient"))
	{
		className = "ini:Engine.Engine.ViewportManager";
	}

	if (className.size() < 4 || className.substr(0, 4) != "ini:")
		return className;

	size_t pos = className.find_last_of('.');
	if (pos == std::string::npos)
		Exception::Throw("Parse error");

	NameString sectionName = className.substr(4, pos - 4);
	NameString keyName = className.substr(pos + 1);

	// Override the ini file for things that are internal in Surreal Engine
	if (sectionName == "Engine.Engine")
	{
		if (keyName == "GameRenderDevice" || keyName == "WindowedRenderDevice")
		{
			return renderdev->Class;
		}
		else if (keyName == "AudioDevice")
		{
			return audiodev->Class;
		}
		else if (keyName == "NetworkDevice")
		{
			return netdev->Class;
		}
		else if (keyName == "ViewportManager")
		{
			return client->Class;
		}
	}

	return packages->GetIniValue("system", sectionName, keyName);
}

std::string Engine::ConsoleCommand(UObject* context, const std::string& commandline, BitfieldBool& found)
{
	found = false;

	Array<std::string> args = GetArgs(commandline);
	if (args.empty())
	{
		return {};
	}

	std::string command = args[0];
	for (char& c : command) c = std::tolower(c);

	found = true;
	if (command == "exit" || command == "quit")
	{
		quit = true;
#ifdef __ANDROID__
		// An anti-cheat mod (ACE through NPLoader) closes the game when its native modules are
		// missing, which they always are on Android: tell the launcher why.
		std::string notice = AntiCheatNotice();
		const char* errorFile = std::getenv("SURREAL_ERROR_FILE");
		if (!notice.empty() && errorFile)
			File::write_all_text(errorFile, "SERVER:" + notice);
#endif
	}
	else if (command == "timedemo" && args.size() == 2)
	{
		render->ShowTimedemoStats = args[1] == "1";
	}
	else if (command == "stat" && args.size() == 2)
	{
		render->ShowRenderStats = false;
		render->ShowAudioStats = false;

		if (args[1] == "render")
			render->ShowRenderStats = true;
		else if (args[1] == "audio")
			render->ShowAudioStats = true;
	}
	else if (command == "collisiondebug" && args.size() == 2)
	{
		render->ShowCollisionDebug = args[1] == "1";
	}
	else if (command == "dxwindowdebug" && LaunchInfo.IsDeusEx())
	{
		m_DrawDebugDXWindowHierarchy = !m_DrawDebugDXWindowHierarchy;
	}
	else if (command == "showlog")
	{
		//Frame::ShowDebuggerWindow();
	}
	/*else if (command == "playsong")
	{
		auto music = LevelInfo->Song();
		if (music)
			audio->PlayMusic(AudioSource::CreateMod(music->Data, true, 0, LevelInfo->SongSection()));
	}
	else if (command == "stopsong")
	{
		audio->PlayMusic(nullptr);
	}*/
	else if (command == "getres")
	{
		if (LaunchInfo.IsHarryPotter1()) // FEOptionsPage.IsSupportedResolution is so sad :)
			return "1024x768";
		return window->GetAvailableResolutions();
	}
	else if (command == "getcolordepths")
	{
		return "32 16";
	}
	else if (command == "getcurrentres")
	{
		int width = window->GetPixelWidth();
		int height = window->GetPixelHeight();

		return std::to_string(width) + "x" + std::to_string(height);
	}
	else if (command == "getcurrentcolordepth")
	{
		return "32";
	}
	else if (command == "getping")
	{
		return "0";
	}
	else if (command == "getloss")
	{
		return "0";
	}
	else if (command == "keyname" && args.size() == 2)
	{
		uint8_t index = Convert::to_uint8(args[1]);
		return keynames[index];
	}
	else if (command == "keybinding" && args.size() == 2)
	{
		const std::string& name = args[1];
		return keybindings[name];
	}
	else if ((command == "open" || command == "start") && args.size() == 2)
	{
		const std::string& maparg = args[1];

		UnrealURL url(maparg);

		for (auto& map : packages->GetMaps())
		{
			std::string mapname = fs::path(map).stem().string();

			if (StrTools::equals_ignore_case(mapname, url.Map))
			{
				ClientTravel(url.ToString(), ETravelType::TRAVEL_Absolute, false);
				return {};
			}	
		}

		LogMessage("Couldn't find map " + maparg);
	}
	else if (command == "switchlevel" && args.size() == 2)
	{
		// This works like open/start, but keeps the difficulty level
		// As well as the game type
		const std::string& maparg = args[1];

		UnrealURL url(maparg);

		// First check if the provided URL has a difficulty option
		std::string difficulty = url.GetOption("difficulty");

		// If there isn't, try to get it from the current level's options
		if (difficulty.empty())
			difficulty = LevelInfo->URL.GetOption("difficulty");

		// If there still isn't, refer to GameInfo for difficulty
		if (difficulty.empty())
			difficulty = std::to_string(GameInfo->Difficulty());

		if (!difficulty.empty())
			url.AddOrReplaceOption("difficulty=" + difficulty);

		for (auto& map : packages->GetMaps())
		{
			std::string mapname = fs::path(map).stem().string();

			if (StrTools::equals_ignore_case(mapname, url.Map))
			{
				LevelInfo->NextURL() = url.ToString();
				return {};
			}
		}

		LogMessage("Couldn't find map " + maparg);
	}
	else if (command == "savegame" && (args.size() == 2 || args.size() == 3))
	{

		int32_t slotNum;
		// slotNum not being parsable shouldn't cause a crash
		try
		{
			slotNum = Convert::to_int32(args[1]);
		}
		catch (...)
		{
			return {};
		}

		SaveGameInfo.SaveGameSlot = slotNum;

		if (args.size() == 3)
			SaveGameInfo.SaveGameDescription = args[2];

		// SaveGameToSlot(slotNum, "");

		//LogMessage("SaveGame command not fully implemented yet!");
		return {};
	}
	else if (command == "get" && args.size() == 3)
	{
		NameString className = ParseClassName(args[1]);
		NameString propertyName = args[2];

		UClass* cls = packages->FindClass(className);
		if (!cls)
		{
			LogMessage("Could not find class '" + className.ToString() + "': " + commandline);
			return {};
		}

		if (className == renderdev->Class)
		{
			return renderdev->GetPropertyAsString(propertyName);
		}
		else if (className == audiodev->Class)
		{
			return audiodev->GetPropertyAsString(propertyName);
		}
		else if (className == netdev->Class)
		{
			return netdev->GetPropertyAsString(propertyName);
		}
		else if (className == client->Class)
		{
			return client->GetPropertyAsString(propertyName);
		}
		else
		{
			try
			{
				return cls->GetPropertyAsString(propertyName);
			}
			catch (const std::exception&)
			{
				LogMessage("Could not get property '" + propertyName.ToString() + "': " + commandline);
				return {};
			}
		}
	}
	else if (command == "set" && args.size() == 4)
	{
		NameString className = ParseClassName(args[1]);
		NameString propertyName = args[2];
		std::string value = args[3];

		// Special input setting handling
		if (className == "input")
		{
			keybindings[propertyName.ToString()] = value;
			packages->SetIniValue("user", "Engine.Input", propertyName, value);
			return {};
		}

		if (LaunchInfo.IsDeusEx() && className == "inputext")
		{
			// DeusEx version of input handling. How does this differ from the other one?
			keybindings[propertyName.ToString()] = value;
			packages->SetIniValue("user", "Engine.Input", propertyName, value);
			return {};
		}

		UClass* cls = packages->FindClass(className);
		if (!cls)
		{
			LogMessage("Could not find class '" + className.ToString() + "': " + commandline);
			return {};
		}

		if (className == renderdev->Class)
		{
			renderdev->SetPropertyFromString(propertyName, value);
		}
		else if (className == audiodev->Class)
		{
			audiodev->SetPropertyFromString(propertyName, value);
		}
		else if (className == netdev->Class)
		{
			netdev->SetPropertyFromString(propertyName, value);
		}
		else if (className == client->Class)
		{
			client->SetPropertyFromString(propertyName, value);
		}
		else
		{
			try
			{
				cls->SetPropertyFromString(propertyName, value);
			}
			catch (const std::exception&)
			{
				LogMessage("Could not set property '" + propertyName.ToString() + "': " + commandline);
			}
			return {};
		}
	}
	else if (command == "setres" && args.size() == 2)
	{
		window->SetResolution(args[1]);
	}
	else if (command == "togglefullscreen")
	{
		bool isFullscreen = window->IsFullscreen();

		// Get the resolution to SWITCH TO
		int width = isFullscreen ? client->WindowedViewportX : client->FullscreenViewportX;
		int height = isFullscreen ? client->WindowedViewportY : client->FullscreenViewportY;

		Size resolution;
		resolution.width = width;
		resolution.height = height;

		window->ToggleWindowFullscreen(resolution);
		viewport->SetViewportRect(0, 0, width, height);

		return {};
	}
	else if (command == "prsq")
	{
		// Klingon Honor Guard: CD check
		// "mpgameplay"
		// "mpinstall"
		return "mpgameplay";
	}
	else if (command == "os")
	{
		// 227 Seems to have this command
#ifdef WIN32
		return "Windows";
#elif __APPLE__
		return "macOS";
#else
		return "Linux"; // With apologies to BSD, Haiku and others...
#endif
	}
	else if (command == "getsplash")
	{
		return khgSplashScreen ? "true" : "false";
	}
	else if (command == "setsplash")
	{
		khgSplashScreen = true;
		return {};
	}
	else if (command == "playavi")
	{
		PlayAVI(args);
		return {};
	}
	else if (command == "flush")
	{
		engine->render->Device->Flush(1);
		return {};
	}
	else
	{
		if (!ExecCommand(args))
		{
			LogMessage("Unknown command: " + commandline);
			found = false;
		}
	}
	return {};
}

Array<std::string> Engine::GetArgs(const std::string& commandline)
{
	Array<std::string> args;
	size_t i = 0;
	while (i < commandline.size())
	{
		size_t j = commandline.find_first_not_of(" \t", i);
		if (j == std::string::npos)
			break;
		i = j;
		j = commandline.find_first_of(" \t", i);
		if (j == std::string::npos)
			j = commandline.size();
		if (j > i)
			args.push_back(commandline.substr(i, j - i));
		i = j;
	}
	return args;
}

Array<std::string> Engine::GetSubcommands(const std::string& command)
{
	Array<std::string> subcommands;
	size_t pos = 0;
	while (pos < command.size())
	{
		size_t endpos = command.find('|', pos);
		if (endpos == std::string::npos)
			endpos = command.size();

		std::string subcommand = command.substr(pos, endpos - pos);
		if (!subcommand.empty())
			subcommands.push_back(subcommand);
		pos = endpos + 1;
	}
	return subcommands;
}

void Engine::LoadEngineSettings()
{
	if (packages->MissingSESystemIni())
	{
		client->LoadProperties("WinDrv.WindowsClient");
		audiodev->LoadProperties("Galaxy.GalaxyAudioSubsystem");
		renderdev->LoadProperties("D3DDrv.Direct3DRenderDevice");
	}
	else
	{
		client->LoadProperties();
		audiodev->LoadProperties();
		renderdev->LoadProperties();
	}

#ifdef WIN32
	windowingSystemName = packages->GetIniValue("System", "Engine.SurrealWindowSystem", "WindowSystem", "Win32");
#else
	windowingSystemName = packages->GetIniValue("System", "Engine.SurrealWindowSystem", "WindowSystem", "SDL2");
#endif
}

void Engine::LoadKeybindings()
{
	for (int i = 0; i < 256; i++)
	{
		std::string keyname = keynames[i];
		keybindings[keyname] = packages->GetIniValue("user", "Engine.Input", keyname);
	}

	for (int i = 0; i < 40; i++)
	{
		std::string alias = packages->GetIniValue("user", "Engine.Input", "Aliases[" + std::to_string(i) + "]");

		// Total trash parsing, but it will do for the aliases I have! Feel free to improve it!
		std::string commandStart = "(Command=\"";
		std::string commandSplit = "\",Alias=";
		std::string commandEnd = ")";
		if (alias.size() > commandStart.size() + commandSplit.size() + commandEnd.size())
		{
			size_t pos = alias.find(commandSplit, commandStart.size());
			if (pos != std::string::npos)
			{
				size_t pos2 = alias.find(commandEnd, pos);
				if (pos2 != std::string::npos)
				{
					std::string aliasCommand = alias.substr(commandStart.size(), pos - commandStart.size());
					std::string aliasName = alias.substr(pos + commandSplit.size(), pos2 - pos - commandSplit.size());
					if (!aliasName.empty() && aliasName != "None")
						inputAliases[aliasName] = aliasCommand;
				}
			}
		}
	}

	if (LaunchInfo.IsDeusEx())
	{
		// Bind the tilde key to the console if it isn't bound to anything else
		auto& binding = keybindings[keynames[IK_Tilde]];
		if (binding.empty())
			binding = "Type";
	}
}

void Engine::UpdateInput(float timeElapsed)
{
	if (timeElapsed <= 0.0f)
		return;

	// Buttons let go in the same frame they were pressed were held through one tick: release them now.
	for (const std::string& name : deferredButtonReleases)
	{
		if (viewport->Actor())
			viewport->Actor()->SetBool(name, false);
		activeInputButtons.erase(name);
	}
	deferredButtonReleases.clear();
	buttonsPressedThisFrame.clear();

	TickWindow();
	if (tickDebugger)
		tickDebugger();

	if (!viewport->Actor())
		return;

	for (auto& it : activeInputButtons)
		viewport->Actor()->SetBool(it.first, true);
	for (auto& it : activeInputAxes)
	{
		if (it.first == "aMouseX" || it.first == "aMouseY")
		{
			viewport->Actor()->SetFloat(it.first, it.second.Value / (timeElapsed * 150.0f));
		}
		else
		{
			viewport->Actor()->SetFloat(it.first, it.second.Value);
		}
	}
}

void Engine::OpenWindow()
{
	if (!window)
		window = GameWindow::Create(this);

	int width = client->StartupFullscreen ? client->FullscreenViewportX : client->WindowedViewportX;
	int height = client->StartupFullscreen ? client->FullscreenViewportY : client->WindowedViewportY;
	bool fullscreen = client->StartupFullscreen;

	std::string versionString = !LaunchInfo.gameVersionString.empty() ? " (v" + LaunchInfo.gameVersionString + ")" : "";

	window->SetWindowTitle(LaunchInfo.gameName + versionString + " - Surreal Engine");
	window->SetFrameGeometry(Rect::xywh(0.0, 0.0, width, height));
	viewport->SetViewportRect(0, 0, width, height);

	if (fullscreen)
		window->ShowFullscreen();
	else
		window->ShowNormal();
}

void Engine::CloseWindow()
{
	window.reset();
}

#ifdef __ANDROID__
// UWindow (UT/Unreal script GUI) has no native class in SurrealEngine, so read its script
// properties by name. Missing properties (other games/mods) simply read as null/false.
static UObject* GetScriptObjectProperty(UObject* obj, const char* name)
{
	if (!obj)
		return nullptr;
	PropertyDataOffset offset = obj->GetPropertyDataOffset(name);
	if (offset.DataOffset == ~(size_t)0)
		return nullptr;
	return obj->Value<UObject*>(offset);
}

static bool GetScriptBoolProperty(UObject* obj, const char* name)
{
	if (!obj)
		return false;
	PropertyDataOffset offset = obj->GetPropertyDataOffset(name);
	if (offset.DataOffset == ~(size_t)0)
		return false;
	return obj->BoolValue(offset);
}

static void SetScriptBoolProperty(UObject* obj, const char* name, bool value)
{
	if (!obj)
		return;
	PropertyDataOffset offset = obj->GetPropertyDataOffset(name);
	if (offset.DataOffset != ~(size_t)0)
		obj->BoolValue(offset).Set(value);
}

// The UWindow edit box that currently takes typed text, if any
// UWindow is open: the menu (bUWindowActive), or the console key's "quick" mode (bQuickKeyEnable),
// where the game keeps running and bUWindowActive stays false but the console is in state UWindow.
static bool IsUWindowOpen(UObject* console)
{
	return console && (GetScriptBoolProperty(console, "bUWindowActive") || console->GetStateName() == NameString("UWindow"));
}

static UObject* GetUWindowFocusedEditBox(UObject* console)
{
	if (!IsUWindowOpen(console))
		return nullptr;
	UObject* focus = GetScriptObjectProperty(GetScriptObjectProperty(console, "Root"), "KeyFocusWindow");
	if (focus && focus->IsA("UWindowEditBox") &&
		GetScriptBoolProperty(focus, "bCanEdit") &&
		GetScriptBoolProperty(focus, "bHasKeyboardFocus") &&
		GetScriptBoolProperty(focus, "bWindowVisible"))
		return focus;
	return nullptr;
}

static float GetScriptFloatProperty(UObject* obj, const char* name, float defaultValue)
{
	if (!obj)
		return defaultValue;
	PropertyDataOffset offset = obj->GetPropertyDataOffset(name);
	if (offset.DataOffset == ~(size_t)0)
		return defaultValue;
	return obj->Value<float>(offset);
}

// Canvas-space rectangle of a UWindow window (WinLeft/WinTop are relative to the parent)
static bool GetUWindowCanvasRect(UObject* console, UObject* win, float& x, float& y, float& w, float& h)
{
	if (!win)
		return false;
	w = GetScriptFloatProperty(win, "WinWidth", 0.0f);
	h = GetScriptFloatProperty(win, "WinHeight", 0.0f);
	x = 0.0f;
	y = 0.0f;
	for (UObject* cur = win; cur; cur = GetScriptObjectProperty(cur, "ParentWindow"))
	{
		x += GetScriptFloatProperty(cur, "WinLeft", 0.0f);
		y += GetScriptFloatProperty(cur, "WinTop", 0.0f);
	}
	float guiScale = GetScriptFloatProperty(GetScriptObjectProperty(console, "Root"), "GUIScale", 1.0f);
	if (guiScale > 0.0f)
	{
		x *= guiScale;
		y *= guiScale;
		w *= guiScale;
		h *= guiScale;
	}
	return w > 0.0f && h > 0.0f;
}

static bool IsUWindowTextInputActive(UObject* console)
{
	if (!IsUWindowOpen(console))
		return false;

	// The UWindow system console window (` key) has an edit line that always takes keys
	if (GetScriptBoolProperty(console, "bShowConsole"))
		return true;

	return GetUWindowFocusedEditBox(console) != nullptr;
}
#endif

void Engine::TickWindow()
{
	if (window && engine->LaunchInfo.ue1Version > 219)
	{
		if (viewport->bShowWindowsMouse() && viewport->bWindowsMouseAvailable())
			window->UnlockCursor();
		else
			window->LockCursor();
	}

#ifdef __ANDROID__
	// Only show the on-screen keyboard while text is being typed: the console/chat line,
	// the UWindow system console or a focused UWindow edit box.
	if (window)
	{
		static bool textInputActive = false;
		static int areaX = -1, areaY = -1, areaW = -1, areaH = -1;
		bool typing = console && (console->bTyping() || IsUWindowTextInputActive(console));
		if (typing)
		{
			// Where the text is, so Android can keep it above the keyboard: the focused
			// UWindow edit box, or else the console/chat line. UT's HUD draws that line in the
			// message area at the top; Unreal's console draws it at the bottom.
			int width = viewport->ViewportWidth();
			int height = viewport->ViewportHeight();
			float uiscale = render ? render->GetUIScale() : 1.0f;
			int x = 0, w = width, h = (int)(24 * uiscale);
			int y = LaunchInfo.ue1Version >= 400 ? 0 : height - h;
			float ex, ey, ew, eh;
			if (GetUWindowCanvasRect(console, GetUWindowFocusedEditBox(console), ex, ey, ew, eh))
			{
				x = (int)(ex * uiscale);
				y = (int)(ey * uiscale);
				w = (int)(ew * uiscale);
				h = (int)(eh * uiscale);
			}
			if (x != areaX || y != areaY || w != areaW || h != areaH)
			{
				areaX = x;
				areaY = y;
				areaW = w;
				areaH = h;
				window->SetTextInputArea(x, y, w, h);
			}
		}
		if (typing != textInputActive)
		{
			// Talk/Say set bNoStuff to swallow the character of the key that opened the line.
			// That key arrived while text input was off, so no character will come; don't let
			// the first character typed on the soft keyboard be swallowed instead.
			if (typing && console->bTyping())
				SetScriptBoolProperty(console, "bNoStuff", false);
			textInputActive = typing;
			window->SetTextInputActive(typing);
			if (!typing)
				areaX = areaY = areaW = areaH = -1;
		}
	}
#endif

	InputEvent(IK_MouseX, IST_Axis, 0);
	InputEvent(IK_MouseY, IST_Axis, 0);

	GameWindow::ProcessEvents();

	// Analog movement stick (gamepad left stick, Android touch stick) as the joystick's JoyX/JoyY
	// axes, sent every frame like UE1 reads a joystick. 188 at full deflection matches the
	// keyboard with the stock bindings (JoyX=Axis aStrafe Speed=2 vs Left=StrafeLeft, Speed=300).
	{
		float stickX = 0.0f, stickY = 0.0f;
		SurrealWidgets_GetMoveStick(&stickX, &stickY);
		int joyX = (int)std::lround(stickX * 188.0f);
		int joyY = (int)std::lround(-stickY * 188.0f);
		if (joyX != 0 || lastJoyX != 0)
			InputEvent(IK_JoyX, IST_Axis, joyX);
		if (joyY != 0 || lastJoyY != 0)
			InputEvent(IK_JoyY, IST_Axis, joyY);
		lastJoyX = joyX;
		lastJoyY = joyY;
	}

	if (MouseMoveX != 0 || MouseMoveY != 0)
	{
		int dx = MouseMoveX;
		int dy = MouseMoveY;
		MouseMoveX = 0;
		MouseMoveY = 0;

		// Send to input subsystem.
		if (dx)
			InputEvent(IK_MouseX, IST_Axis, dx);
		if (dy)
			InputEvent(IK_MouseY, IST_Axis, -dy);
	}
}

void Engine::OnWindowPaint()
{
}

void Engine::OnWindowMouseMove(const Point& pos)
{
	if (playingAvi)
		return;

	if (engine->dxRootWindow && engine->dxRootWindow->OnWindowMouseMove(pos))
		return;

	if (engine->LaunchInfo.ue1Version > 219)
	{
		// UWindow works in canvas coordinates, which are scaled down by the UI scale
		float uiscale = render ? render->GetUIScale() : 1.0f;
		viewport->WindowsMouseX() = (float)(pos.x * window->GetDpiScale() / uiscale);
		viewport->WindowsMouseY() = (float)(pos.y * window->GetDpiScale() / uiscale);
	}
}

void Engine::OnWindowMouseDown(const Point& pos, EInputKey key)
{
	if (playingAvi)
		return;

	if (engine->dxRootWindow && engine->dxRootWindow->OnWindowMouseDown(pos, key))
	{
		ReleaseAllInput();
		return;
	}

	InputEvent(key, IST_Press);
}

void Engine::OnWindowMouseDoubleclick(const Point& pos, EInputKey key)
{
	if (engine->dxRootWindow && engine->dxRootWindow->OnWindowMouseDoubleclick(pos, key))
	{
		ReleaseAllInput();
		return;
	}

	// Double click event sequence is: mouse down, up, doubleclick, up
	// Since we don't have double click events in the UE1 event system, the second click
	// should be treated as a normal mouse down event.
	InputEvent(key, IST_Press);
}

void Engine::OnWindowMouseUp(const Point& pos, EInputKey key)
{
	if (playingAvi)
		return;

	if (engine->dxRootWindow && engine->dxRootWindow->OnWindowMouseUp(pos, key))
	{
		ReleaseAllInput();
		return;
	}

	InputEvent(key, IST_Release);
}

void Engine::OnWindowMouseWheel(const Point& pos, EInputKey key)
{
	if (playingAvi)
		return;

	if (engine->dxRootWindow && engine->dxRootWindow->OnWindowMouseWheel(pos, key))
	{
		ReleaseAllInput();
		return;
	}

	InputEvent(key, IST_Press);
	InputEvent(key, IST_Release);
}

void Engine::OnWindowRawMouseMove(int dx, int dy)
{
	if (playingAvi)
		return;

	if (engine->dxRootWindow && engine->dxRootWindow->OnWindowRawMouseMove(dx, dy))
		return;

	MouseMoveX += dx;
	MouseMoveY += dy;
}

void Engine::OnWindowKeyChar(std::string utf8chars)
{
	if (playingAvi)
		return;

	std::string chars;
	chars.reserve(utf8chars.size());
	UTF8Reader reader(utf8chars.data(), utf8chars.size());
	while (!reader.is_end())
	{
		// UE1 expects ISO-8859-1 or something along those lines.
		unsigned int codepoint = reader.character();

		if (LaunchInfo.IsDeusEx())
		{
			if (codepoint == 0xa7) // Map danish key below escape to shift+tilde on a US keyboard layout
				codepoint = 0x7e;
		}

		if (codepoint < 256)
			chars.push_back(codepoint);

		reader.next();
	}

	if (engine->dxRootWindow && engine->dxRootWindow->OnWindowKeyChar(chars))
	{
		ReleaseAllInput();
		return;
	}

	Key(chars);
}

void Engine::OnWindowKeyDown(EInputKey key)
{
	if (playingAvi)
	{
		if (key == EInputKey::IK_Escape)
			skipAvi = true;
		return;
	}

	if (engine->dxRootWindow && engine->dxRootWindow->OnWindowKeyDown(key))
	{
		ReleaseAllInput();
		return;
	}

	InputEvent(key, IST_Press);
}

void Engine::OnWindowKeyUp(EInputKey key)
{
	if (playingAvi)
		return;

	if (engine->dxRootWindow && engine->dxRootWindow->OnWindowKeyUp(key))
	{
		ReleaseAllInput();
		return;
	}

	InputEvent(key, IST_Release);
}

void Engine::OnWindowGeometryChanged()
{
}

void Engine::OnWindowClose()
{
	quit = true;
}

void Engine::OnWindowActivated()
{
	//SetPause(false);
}

void Engine::OnWindowDeactivated()
{
	ReleaseAllInput();
	//SetPause(true);
}

void Engine::OnWindowDpiScaleChanged()
{
}

void Engine::LockCursor()
{
	if (window)
		window->LockCursor();
}

void Engine::UnlockCursor()
{
	if (window)
		window->UnlockCursor();
}

void Engine::Key(std::string key)
{
	if (Frame::RunState != FrameRunState::Running || playingAvi)
		return;

#ifdef __ANDROID__
	// UWindowEditBox.KeyType only accepts a character while bKeyDown is set by a preceding
	// KeyDown. Soft keyboards commit text without key events, so mark the key as down here.
	UObject* editBox = GetUWindowFocusedEditBox(console);
#endif

	for (char c : key)
	{
#ifdef __ANDROID__
		SetScriptBoolProperty(editBox, "bKeyDown", true);
#endif
		CallEvent(console, EventName::KeyType, { ExpressionValue::ByteValue(c) });
	}
}

void Engine::ReleaseAllInput()
{
	buttonsPressedThisFrame.clear();
	deferredButtonReleases.clear();
	for (auto it = activeInputButtons.begin(); it != activeInputButtons.end();)
	{
		if (viewport->Actor())
			viewport->Actor()->SetBool(it->first, false);
		it = activeInputButtons.erase(it);
	}

	for (auto it = activeInputAxes.begin(); it != activeInputAxes.end();)
	{
		if (viewport->Actor())
			viewport->Actor()->SetFloat(it->first, 0.0f);
		it = activeInputAxes.erase(it);
	}
}

void Engine::InputEvent(EInputKey key, EInputType type, int delta)
{
	if (Frame::RunState != FrameRunState::Running || playingAvi)
		return;

	bool handled = CallEvent(console, EventName::KeyEvent, { ExpressionValue::ByteValue(key), ExpressionValue::ByteValue(type), ExpressionValue::FloatValue((float)delta) }).ToBool();
	
	if (!handled)
	{
		if ((type == EInputType::IST_Press || type == EInputType::IST_Axis) && key >= 0 && key < 256)
		{
			if (type == EInputType::IST_Press)
				delta = 20;
			else
				delta *= 16;

			for (const std::string& command : GetSubcommands(keybindings[keynames[key]]))
			{
				auto it = inputAliases.find(command);
				if (it != inputAliases.end())
				{
					InputCommand(it->second, key, delta);
				}
				else
				{
					InputCommand(command, key, delta);
				}
			}
		}
		else if (type == EInputType::IST_Release)
		{
			for (auto it = activeInputButtons.begin(); it != activeInputButtons.end();)
			{
				if (it->second == key && buttonsPressedThisFrame.count(it->first))
				{
					// A quick tap: the game hasn't seen the button yet (a spectator's Fire, for example)
					deferredButtonReleases.insert(it->first);
					++it;
				}
				else if (it->second == key)
				{
					if (viewport->Actor())
						viewport->Actor()->SetBool(it->first, false);
					it = activeInputButtons.erase(it);
				}
				else
				{
					++it;
				}
			}

			for (auto it = activeInputAxes.begin(); it != activeInputAxes.end();)
			{
				if (it->second.Key == key)
				{
					if (viewport->Actor())
						viewport->Actor()->SetFloat(it->first, 0.0f);
					it = activeInputAxes.erase(it);
				}
				else
				{
					++it;
				}
			}
		}
	}
}

bool Engine::ExecCommand(const Array<std::string>& args)
{
	for (UObject* target : { static_cast<UObject*>(viewport->Actor()), static_cast<UObject*>(console) })
	{
		if (!target)
			continue;

		UFunction* func = FindEventFunction(target, args[0]);
		if (func && AllFlags(func->FuncFlags, FunctionFlags::Exec))
		{
			// Like UE1, a string as the last parameter takes the rest of the line ("say hello there")
			int paramCount = 0;
			for (UField* field = func->Children; field != nullptr; field = field->Next)
			{
				UProperty* prop = UObject::TryCast<UProperty>(field);
				if (prop && AllFlags(prop->PropFlags, PropertyFlags::Parm) && !AllFlags(prop->PropFlags, PropertyFlags::ReturnParm))
					paramCount++;
			}

			Array<ExpressionValue> vmArgs;
			int argindex = 0;
			for (UField* field = func->Children; field != nullptr; field = field->Next)
			{
				UProperty* prop = UObject::TryCast<UProperty>(field);
				if (!prop)
					continue;

				if (AllFlags(prop->PropFlags, PropertyFlags::ReturnParm))
					continue;

				if (!AllFlags(prop->PropFlags, PropertyFlags::Parm))
					continue;

				if (argindex + 1 < args.size())
				{
					const std::string& arg = args[1 + argindex];
					switch (prop->ValueType)
					{
					case ExpressionValueType::Nothing: vmArgs.push_back(ExpressionValue::NothingValue()); break;
					case ExpressionValueType::ValueByte: vmArgs.push_back(ExpressionValue::ByteValue(std::atoi(arg.c_str()))); break;
					case ExpressionValueType::ValueInt: vmArgs.push_back(ExpressionValue::IntValue(std::atoi(arg.c_str()))); break;
					case ExpressionValueType::ValueBool: vmArgs.push_back(ExpressionValue::BoolValue(arg == "1" || arg == "true")); break;
					case ExpressionValueType::ValueFloat: vmArgs.push_back(ExpressionValue::FloatValue((float)std::atof(arg.c_str()))); break;
					case ExpressionValueType::ValueString:
						if (argindex + 1 == paramCount)
						{
							std::string rest = arg;
							for (size_t i = 2 + argindex; i < args.size(); i++)
								rest += " " + args[i];
							vmArgs.push_back(ExpressionValue::StringValue(rest));
						}
						else
						{
							vmArgs.push_back(ExpressionValue::StringValue(arg));
						}
						break;
					case ExpressionValueType::ValueName: vmArgs.push_back(ExpressionValue::NameValue(arg)); break;
					default: LogMessage("Unsupported value type found in Engine.ExecCommand"); return false;
					}
				}
				else if (AllFlags(prop->PropFlags, PropertyFlags::OptionalParm))
				{
					vmArgs.push_back(ExpressionValue::NothingValue());
				}
				else
				{
					switch (prop->ValueType)
					{
					case ExpressionValueType::Nothing: vmArgs.push_back(ExpressionValue::NothingValue()); break;
					case ExpressionValueType::ValueByte: vmArgs.push_back(ExpressionValue::ByteValue(0)); break;
					case ExpressionValueType::ValueInt: vmArgs.push_back(ExpressionValue::IntValue(0)); break;
					case ExpressionValueType::ValueBool: vmArgs.push_back(ExpressionValue::BoolValue(false)); break;
					case ExpressionValueType::ValueFloat: vmArgs.push_back(ExpressionValue::FloatValue(0.0f)); break;
					case ExpressionValueType::ValueString: vmArgs.push_back(ExpressionValue::StringValue({})); break;
					case ExpressionValueType::ValueName: vmArgs.push_back(ExpressionValue::NameValue({})); break;
					default: LogMessage("Unsupported value type found in Engine.ExecCommand"); return false;
					}
				}
				argindex++;
			}

			CallEvent(target, func->Name, vmArgs);
			return true;
		}
	}

	return false;
}

void Engine::InputCommand(const std::string& commands, EInputKey key, int delta)
{
	for (const std::string& commandline : GetSubcommands(commands))
	{
		Array<std::string> args = GetArgs(commandline);
		if (!args.empty())
		{
			std::string command = args[0];
			for (char& c : command) c = std::tolower(c);

			if (command == "button" && args.size() == 2)
			{
				activeInputButtons[args[1]] = key;
				buttonsPressedThisFrame.insert(args[1]);
				deferredButtonReleases.erase(args[1]);
			}
			else if (command == "axis" && args.size() == 3)
			{
				float speed = 1.0f;
				if (args[2].size() > 6 && args[2].substr(0, 6) == "Speed=")
					speed = (float)std::atof(args[2].substr(6).c_str());
				activeInputAxes[args[1]] = { speed * delta, key };
			}
			else
			{
				ExecCommand(args);
			}
		}
	}
}

void Engine::SetPause(bool value)
{
	m_GamePaused = value;
}

void Engine::LogGamePackageSHA1Sums() const
{
	auto systemPath = packages->GetSystemFolderPath();

	LogMessage("SHA1Sums of some system files:");
	LogMessage("Core.u: " + SHA1Sum::of_file(systemPath / "Core.u"));
	LogMessage("Engine.u: " + SHA1Sum::of_file(systemPath / "Engine.u"));

	if (packages->IsUnrealTournament())
	{
		LogMessage("Botpack.u: " + SHA1Sum::of_file(systemPath / "Botpack.u"));
		LogMessage("UnrealI.u: " + SHA1Sum::of_file(systemPath / "UnrealI.u"));
		LogMessage("UnrealShare.u: " + SHA1Sum::of_file(systemPath / "UnrealShare.u"));
	}
	else if (packages->IsUnreal1())
	{
		LogMessage("UnrealI.u: " + SHA1Sum::of_file(systemPath / "UnrealI.u"));
		LogMessage("UnrealShare.u: " + SHA1Sum::of_file(systemPath / "UnrealShare.u"));
	}
	else if (packages->IsKlingonHonorGuard())
	{
		LogMessage("Klingons.u: " + SHA1Sum::of_file(systemPath / "Klingons.u"));
	}
}

void Engine::GetLevelInfoObject()
{
	LevelInfo = UObject::Cast<ULevelInfo>(LevelPackage->GetUObject("LevelInfo", "LevelInfo0"));
	if (LaunchInfo.ue1Version < 300) // Unknown when this changed
	{
		for (int grr = 1; !LevelInfo && grr < 20; grr++)
			LevelInfo = UObject::Cast<ULevelInfo>(LevelPackage->GetUObject("LevelInfo", "LevelInfo" + std::to_string(grr)));
	}
	if (!LevelInfo)
		Exception::Throw("Could not find the LevelInfo object for " + LevelPackage->GetPackageName().ToString() + "!");
}

void Engine::GetLevelObject()
{
	Level = UObject::Cast<ULevel>(LevelPackage->GetUObject("Level", "MyLevel"));
	if (!Level)
		Exception::Throw("Could not find the Level object for" + LevelPackage->GetPackageName().ToString() + "!");

	Level->SetOwner(LevelInfo);

	if (LaunchInfo.IsDeusEx())
	{
		// Also try to find DeusExLevelInfo
		DeusExLevelInfo = UObject::Cast<UDeusExLevelInfo>(LevelPackage->GetUObject("DeusExLevelInfo", "DeusExLevelInfo0"));

		// Didn't find it. Keep searching.
		for (int grr = 1; !DeusExLevelInfo && grr < 20; grr++)
			DeusExLevelInfo = UObject::Cast<UDeusExLevelInfo>(LevelPackage->GetUObject("DeusExLevelInfo", "DeusExLevelInfo" + std::to_string(grr)));

		// Entry.dx does not have a DeusExLevelInfo
		/*
		if (!DeusExLevelInfo)
			Exception::Throw("Could not find the DeusExLevelInfo object for " + url.Map + "!");
		*/

		// Link giveObject for all events in the mission
		if (UConversationList* conList = GetDeusExMission())
		{
			for (UConItem* item = conList->conversations(); item; item = item->Next())
			{
				auto conversation = UObject::Cast<UConversation>(item->ConObject());
				for (UConEvent* e = conversation->eventList(); e; e = e->nextEvent())
				{
					EEventType eventType = (EEventType)e->eventType();
					if (eventType == EEventType::TransferObject)
					{
						if (auto transfer = UObject::Cast<UConEventTransferObject>(e))
						{
							UClass* cls = engine->packages->FindClass("DeusEx." + transfer->ObjectName());
							if (!cls)
								LogMessage("Could not find class for TransferObject: " + transfer->ObjectName());
							transfer->giveObject() = cls;
						}
					}
					else if (eventType == EEventType::CheckObject)
					{
						if (auto eventCheckObject = UObject::Cast<UConEventCheckObject>(e))
						{
							if (eventCheckObject->ObjectName().starts_with("NK_"))
							{
								eventCheckObject->checkObject() = nullptr;
							}
							else
							{
								UClass* cls = engine->packages->FindClass("DeusEx." + eventCheckObject->ObjectName());
								if (!cls)
									LogMessage("Could not find class for CheckObject: " + eventCheckObject->ObjectName());
								eventCheckObject->checkObject() = cls;
							}
						}
					}
				}

				// Remove comments from event lists:
				while (conversation->eventList() && (EEventType)conversation->eventList()->eventType() == EEventType::Comment)
					conversation->eventList() = conversation->eventList()->nextEvent();
				UConEvent* cur = conversation->eventList();
				while (cur != nullptr)
				{
					auto next = cur->nextEvent();
					if (next && (EEventType)next->eventType() == EEventType::Comment)
					{
						cur->nextEvent() = next->nextEvent();
					}
					else
					{
						cur = next;
					}
				}
			}
		}
	}
}

void Engine::LinkActorsToLevel()
{
	// Link actors to the level
	for (UActor* actor : Level->Actors)
	{
		if (actor)
		{
			actor->XLevel() = Level;
			Level->Collision.AddToCollision(actor);
		}
	}

	// BasedActors (who is standing on me, so I carry them when I move) is native, runtime-only
	// state - never serialized - while ActorBase() (what am I standing on) is a normal property
	// that does round-trip through a package/save. Without this, an actor that starts a level (or
	// a load) already resting on a mover has its own ActorBase() pointer intact, but the mover's
	// own BasedActors list is empty, so the mover has no way to carry it along once it moves.
	for (UActor* actor : Level->Actors)
	{
		if (actor)
			actor->RelinkBasedActor();
	}
}

const char* Engine::keynames[256] =
{
	/*00*/ "None", "LeftMouse", "RightMouse", "Cancel",
	/*04*/ "MiddleMouse", "Unknown05", "Unknown06", "Unknown07",
	/*08*/ "Backspace", "Tab", "Unknown0A", "Unknown0B",
	/*0C*/ "Unknown0C", "Enter", "Unknown0E", "Unknown0F",
	/*10*/ "Shift", "Ctrl", "Alt", "Pause",
	/*14*/ "CapsLock", "Unknown15", "Unknown16", "Unknown17",
	/*18*/ "Unknown18", "Unknown19", "Unknown1A", "Escape",
	/*1C*/ "Unknown1C", "Unknown1D", "Unknown1E", "Unknown1F",
	/*20*/ "Space", "PageUp", "PageDown", "End",
	/*24*/ "Home", "Left", "Up", "Right",
	/*28*/ "Down", "Select", "Print", "Execute",
	/*2C*/ "PrintScrn", "Insert", "Delete", "Help",
	/*30*/ "0", "1", "2", "3",
	/*34*/ "4", "5", "6", "7",
	/*38*/ "8", "9", "Unknown3A", "Unknown3B",
	/*3C*/ "Unknown3C", "Unknown3D", "Unknown3E", "Unknown3F",
	/*40*/ "Unknown40", "A", "B", "C",
	/*44*/ "D", "E", "F", "G",
	/*48*/ "H", "I", "J", "K",
	/*4C*/ "L", "M", "N", "O",
	/*50*/ "P", "Q", "R", "S",
	/*54*/ "T", "U", "V", "W",
	/*58*/ "X", "Y", "Z", "Unknown5B",
	/*5C*/ "Unknown5C", "Unknown5D", "Unknown5E", "Unknown5F",
	/*60*/ "NumPad0", "NumPad1", "NumPad2", "NumPad3",
	/*64*/ "NumPad4", "NumPad5", "NumPad6", "NumPad7",
	/*68*/ "NumPad8", "NumPad9", "GreyStar", "GreyPlus",
	/*6C*/ "Separator", "GreyMinus", "NumPadPeriod", "GreySlash",
	/*70*/ "F1", "F2", "F3", "F4",
	/*74*/ "F5", "F6", "F7", "F8",
	/*78*/ "F9", "F10", "F11", "F12",
	/*7C*/ "F13", "F14", "F15", "F16",
	/*80*/ "F17", "F18", "F19", "F20",
	/*84*/ "F21", "F22", "F23", "F24",
	/*88*/ "Unknown88", "Unknown89", "Unknown8A", "Unknown8B",
	/*8C*/ "Unknown8C", "Unknown8D", "Unknown8E", "Unknown8F",
	/*90*/ "NumLock", "ScrollLock", "Unknown92", "Unknown93",
	/*94*/ "Unknown94", "Unknown95", "Unknown96", "Unknown97",
	/*98*/ "Unknown98", "Unknown99", "Unknown9A", "Unknown9B",
	/*9C*/ "Unknown9C", "Unknown9D", "Unknown9E", "Unknown9F",
	/*A0*/ "LShift", "RShift", "LControl", "RControl",
	/*A4*/ "UnknownA4", "UnknownA5", "UnknownA6", "UnknownA7",
	/*A8*/ "UnknownA8", "UnknownA9", "UnknownAA", "UnknownAB",
	/*AC*/ "UnknownAC", "UnknownAD", "UnknownAE", "UnknownAF",
	/*B0*/ "UnknownB0", "UnknownB1", "UnknownB2", "UnknownB3",
	/*B4*/ "UnknownB4", "UnknownB5", "UnknownB6", "UnknownB7",
	/*B8*/ "UnknownB8", "UnknownB9", "Semicolon", "Equals",
	/*BC*/ "Comma", "Minus", "Period", "Slash",
	/*C0*/ "Tilde", "UnknownC1", "UnknownC2", "UnknownC3",
	/*C4*/ "UnknownC4", "UnknownC5", "UnknownC6", "UnknownC7",
	/*C8*/ "Joy1", "Joy2", "Joy3", "Joy4",
	/*CC*/ "Joy5", "Joy6", "Joy7", "Joy8",
	/*D0*/ "Joy9", "Joy10", "Joy11", "Joy12",
	/*D4*/ "Joy13", "Joy14", "Joy15", "Joy16",
	/*D8*/ "UnknownD8", "UnknownD9", "UnknownDA", "LeftBracket",
	/*DC*/ "Backslash", "RightBracket", "SingleQuote", "UnknownDF",
	/*E0*/ "JoyX", "JoyY", "JoyZ", "JoyR",
	/*E4*/ "MouseX", "MouseY", "MouseZ", "MouseW",
	/*E8*/ "JoyU", "JoyV", "UnknownEA", "UnknownEB",
	/*EC*/ "MouseWheelUp", "MouseWheelDown", "Unknown10E", "Unknown10F",
	/*F0*/ "JoyPovUp", "JoyPovDown", "JoyPovLeft", "JoyPovRight",
	/*F4*/ "UnknownF4", "UnknownF5", "Attn", "CrSel",
	/*F8*/ "ExSel", "ErEof", "Play", "Zoom",
	/*FC*/ "NoName", "PA1", "OEMClear", ""
};

/////////////////////////////////////////////////////////////////////////////

void Engine::ActorDestroyed(UActor* actor)
{
	DestroyedActors.push_back({ actor, TotalTime });
}

// SurrealEngine does not run its garbage collector during play, so every actor the game spawns
// (projectiles, effects, decals...) used to stay in memory after it was destroyed: ~3 MB/min in a
// UT botmatch. This frees destroyed actors the way UE1 cleans them up: references to them from
// live actors are set to None, and an actor is freed once no other object refers to it.
//
// Only enabled for games without dynamic arrays (the scan below does not look inside them).
void Engine::CollectDestroyedActors(bool force)
{
	if (DestroyedActors.empty())
		return;
	if (!force && TotalTime < NextDestroyedActorsCollect)
		return;
	NextDestroyedActorsCollect = TotalTime + 5.0f;

	bool supported = (LaunchInfo.IsUnrealTournament() && !LaunchInfo.IsUnrealTournament_469()) || (LaunchInfo.IsUnreal1() && !LaunchInfo.IsUnreal1_227());
	if (!supported)
	{
		DestroyedActors.clear();
		return;
	}

	// Give scripts and native code that still look at a just destroyed actor a few seconds
	const double minAge = 3.0;
	std::unordered_set<UObject*> candidates;
	for (const DestroyedActor& d : DestroyedActors)
	{
		if (TotalTime - d.Time >= minAge)
			candidates.insert(d.Actor);
	}
	if (candidates.empty())
		return;

	// Object and struct properties of each class, flattened to offsets
	struct RefSlot
	{
		size_t Offset;
		int Count;
		size_t Pitch;
		UStruct* Struct; // nullptr: object reference, else struct to look inside
	};
	static std::unordered_map<UStruct*, std::vector<RefSlot>> slotCache;
	std::function<const std::vector<RefSlot>&(UStruct*)> getSlots = [&](UStruct* type) -> const std::vector<RefSlot>& {
		auto it = slotCache.find(type);
		if (it != slotCache.end())
			return it->second;
		std::vector<RefSlot> slots;
		for (UProperty* prop : type->Properties)
		{
			if (dynamic_cast<UObjectProperty*>(prop))
				slots.push_back({ prop->DataOffset.DataOffset, prop->ArrayDimension, prop->ElementPitch(), nullptr });
			else if (auto sp = dynamic_cast<UStructProperty*>(prop); sp && sp->Struct)
				slots.push_back({ prop->DataOffset.DataOffset, prop->ArrayDimension, prop->ElementPitch(), sp->Struct });
		}
		return slotCache[type] = std::move(slots);
	};

	std::unordered_set<UObject*> referenced;
	std::function<void(UStruct*, uint8_t*, bool)> scan = [&](UStruct* type, uint8_t* data, bool clearRefs) {
		for (const RefSlot& slot : getSlots(type))
		{
			for (int i = 0; i < slot.Count; i++)
			{
				uint8_t* element = data + slot.Offset + i * slot.Pitch;
				if (!slot.Struct)
				{
					UObject*& ref = *reinterpret_cast<UObject**>(element);
					if (ref && candidates.count(ref))
					{
						if (clearRefs)
							ref = nullptr;
						else
							referenced.insert(ref);
					}
				}
				else
				{
					scan(slot.Struct, element, clearRefs);
				}
			}
		}
	};

	for (GCObject* gcobj : GC::GetObjects())
	{
		UObject* obj = dynamic_cast<UObject*>(gcobj);
		if (!obj || candidates.count(obj) || !obj->PropertyData.Data || !obj->PropertyData.Class)
			continue;

		// Like UE1: live actors forget destroyed actors. Anything else keeps them alive.
		UActor* actor = dynamic_cast<UActor*>(obj);
		bool clearRefs = actor && actor->Index != -1 && !actor->bDeleteMe();
		scan(obj->PropertyData.Class, static_cast<uint8_t*>(obj->PropertyData.Data), clearRefs);
	}

	// Native references
	for (UActor* a : std::initializer_list<UActor*>{ CameraActor, viewport ? static_cast<UActor*>(viewport->Actor()) : nullptr })
	{
		if (a && candidates.count(a))
			referenced.insert(a);
	}

	std::vector<GCObject*> freeList;
	for (UObject* obj : candidates)
	{
		if (!referenced.count(obj))
			freeList.push_back(obj);
	}
	if (freeList.empty())
		return;

	std::unordered_set<UObject*> freeSet;
	for (GCObject* gcobj : freeList)
		freeSet.insert(static_cast<UObject*>(gcobj));
	for (ULevel* level : std::initializer_list<ULevel*>{ Level, EntryLevel })
	{
		if (!level)
			continue;
		for (UActor* a : level->Actors)
		{
			if (!a)
				continue;
			a->ChildActors.erase(std::remove_if(a->ChildActors.begin(), a->ChildActors.end(), [&](UActor* c) { return freeSet.count(c) != 0; }), a->ChildActors.end());
			a->BasedActors.erase(std::remove_if(a->BasedActors.begin(), a->BasedActors.end(), [&](UActor* c) { return freeSet.count(c) != 0; }), a->BasedActors.end());
			auto& lights = a->TouchingLights.List;
			size_t before = lights.size();
			lights.erase(std::remove_if(lights.begin(), lights.end(), [&](UActor* l) { return freeSet.count(l) != 0; }), lights.end());
			if (lights.size() != before)
				a->TouchingLights.NeedsUpdate = true;
		}
	}

	for (GCObject* gcobj : freeList)
	{
		UObject* obj = static_cast<UObject*>(gcobj);
		if (auto decal = dynamic_cast<UDecal*>(obj))
			decal->DetachDecal();
		// Scripts can still move or play sounds on an actor after Destroy() (Razor2 calls SetRoll),
		// which puts it back in native lists. Take it out of them again.
		if (auto actor = dynamic_cast<UActor*>(obj))
		{
			if (Level)
				Level->Collision.RemoveFromCollision(actor);
			actor->RemoveFromBspNode();
			if (audiodev)
				audiodev->ActorDestroyed(actor);
		}
		// Release strings and other property values before the memory goes
		if (UClass* cls = obj->PropertyData.Class)
		{
			for (UProperty* prop : cls->Properties)
				prop->DestructArray(obj->PropertyData.Ptr(prop));
		}
	}

	DestroyedActors.erase(std::remove_if(DestroyedActors.begin(), DestroyedActors.end(), [&](const DestroyedActor& d) { return freeSet.count(d.Actor) != 0; }), DestroyedActors.end());
	GC::Free(freeList);
}
