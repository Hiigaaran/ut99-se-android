#pragma once

#include "Utils/Logger.h"
#include <set>
#include "Net/NetClientWorld.h"
#include "Math/vec.h"
#include "Math/mat.h"
#include "Math/floating.h"
#include "RenderDevice/RenderDevice.h"
#include "GameWindow.h"
#include "Packages/Engine/Actors/UActor.h"
#include "UnrealURL.h"
#include "GameFolder.h"
#include <set>
#include <chrono>
#include <list>

class RenderSubsystem;
class PackageManager;
class UObject;
class ULevel;
class UModel;
class GameWindow;
class UTexture;
class UActor;
class UFont;
class UMesh;
class ULodMesh;
class USkeletalMesh;
class ULevelSummary;
class ULevelInfo;
class UZoneInfo;
class UClient;
class UViewport;
class UCanvas;
class UConsole;
class UPlayerPawn;
class UGameInfo;
class UGameReplicationInfo;
class UPlayerReplicationInfo;
class UGameEngine;
class USurrealRenderDevice;
class USurrealAudioDevice;
class USurrealNetworkDevice;
class USurrealClient;
class BspSurface;
class BspNode;
class LightMapIndex;
class FrustumPlanes;
class AudioSubsystem;
class Rotator;
class ExpressionValue;
class UnrealURL;
class VideoPlayer;
class UnrealMipmap;
class UFloatProperty;
class UConversationMissionList;
class UConversationList;
class UDXSaveInfo;
class UDeusExLevelInfo;
class URootWindow;
class UGC;
struct TextureInfo;
struct SceneNode;
struct SurfaceFacet;
struct MeshFace;

static constexpr int32_t DONT_SAVE_GAME = -2; // Since -1 might be used as the autosave slot in some UE1 games...

class NetClientConnection;
class NetClientWorld;
class Package;

class Engine : public GameWindowHost
{
public:
	Engine(GameLaunchInfo launchinfo);
	~Engine();

	void Run();
	void ClientTravel(const std::string& URL, ETravelType travelType, bool transferItems);
	UnrealURL GetDefaultURL(const std::string& map);
	void LoadEntryMap();
	void LoadMap(const UnrealURL& url, const std::map<std::string, std::string>& travelInfo = {});
	void LoadFromSaveFile(const UnrealURL& url);
	void SaveGameToSlot(int32_t slotNum, const std::string& saveDescription) const;
	void UnloadMap();

	// Destroyed actors are kept until nothing refers to them, then freed (see CollectDestroyedActors)
	void ActorDestroyed(UActor* actor);
	void CollectDestroyedActors(bool force);

	// Set by SaveConfig. On Android the process is usually killed rather than shut down,
	// so ini files are written while the game runs instead of only on exit.
	bool ConfigDirty = false;
	void LoginPlayer();
	void NetDebugDumpReplication(UActor* actor);
	void NetDebugDumpReplication(UClass* cls);
	static bool IsServerAddress(const std::string& map);
	bool ConnectToServer(UnrealURL& url);
	bool GetNetPackages(std::string& error);
	void ShowProgressMessage(const std::string& title, const std::string& text);
	std::string netFailure;
	std::string netFailCode;
	int lastJoyX = 0, lastJoyY = 0; // movement stick sent last frame (UpdateInput) // NEEDPW or WRONGPW when the server wants a password
	std::string netDropped; // the connection broke during the game: go back to the menu
	UnrealURL netJoinURL;   // the server address and options of the current network game
	void JoinServer(UnrealURL url, bool serverTravel = false);
	void LeaveNetGame();
	std::string AntiCheatNotice() const;
	void ShowNetScreen(const std::vector<std::string>& lines);
	void ShowDownloadProgress(const std::string& fileName, uint64_t received, uint64_t size);
	std::chrono::steady_clock::time_point netScreenTime;
	bool DownloadNetPackage(const std::string& fileName, const std::string& guid, int size, std::vector<uint8_t>& data, std::string& error);
	int NetPackageCounts(Package* package, int generation, uint32_t& objects, uint32_t& names);
	void StartNetClient();
	void UpdateNetClientView();

	std::unique_ptr<NetClientConnection> netConnection;
	std::unique_ptr<NetClientWorld> netWorld;
	std::vector<NetPackageMapEntry> netPackageMap;
	bool NetClientMode = false; // the map is loaded as a client of a server: no GameInfo, the server's actors are replicated
	void PossessSavedPlayer();

	UObject* FindObject(NameString name, NameString className);

	std::string ConsoleCommand(UObject* context, const std::string& command, BitfieldBool& found);

	void UpdateInput(float timeElapsed);
	void InputCommand(const std::string& command, EInputKey key, int delta);

	void LockCursor();
	void UnlockCursor();

	bool ExecCommand(const Array<std::string>& args);
	Array<std::string> GetArgs(const std::string& commandline);
	Array<std::string> GetSubcommands(const std::string& commandline);

	void PlayAVI(const Array<std::string>& args);
	UnrealMipmap* PlayVideo(VideoPlayer* video, UnrealMipmap* background);

	UConversationList* GetDeusExMission();

	void UpdateAudio();

	void OpenWindow();
	void CloseWindow();
	void TickWindow();

	void Key(std::string key);
	void InputEvent(EInputKey key, EInputType type, int delta = 0);
	void ReleaseAllInput();

	void OnWindowPaint() override;
	void OnWindowMouseMove(const Point& pos) override;
	void OnWindowMouseDown(const Point& pos, EInputKey key) override;
	void OnWindowMouseDoubleclick(const Point& pos, EInputKey key) override;
	void OnWindowMouseUp(const Point& pos, EInputKey key) override;
	void OnWindowMouseWheel(const Point& pos, EInputKey key) override;
	void OnWindowRawMouseMove(int dx, int dy) override;
	void OnWindowKeyChar(std::string chars) override;
	void OnWindowKeyDown(EInputKey key) override;
	void OnWindowKeyUp(EInputKey key) override;
	void OnWindowGeometryChanged() override;
	void OnWindowClose() override;
	void OnWindowActivated() override;
	void OnWindowDeactivated() override;
	void OnWindowDpiScaleChanged() override;

	void SetPause(bool value);

	UZoneInfo* GetZoneActor(int zoneIndex);

	std::string ParseClassName(std::string className);

	UGameEngine* gameengine = nullptr;
	USurrealRenderDevice* renderdev = nullptr;
	USurrealAudioDevice* audiodev = nullptr;
	USurrealNetworkDevice* netdev = nullptr;
	USurrealClient* client = nullptr;
	UViewport* viewport = nullptr;
	UCanvas* canvas = nullptr;
	UGC* dxgc = nullptr;
	UDXSaveInfo* dxSaveInfo = nullptr;
	UConversationMissionList* dxConMissionList = nullptr;
	UConsole* console = nullptr;
	URootWindow* dxRootWindow = nullptr;

	UFloatProperty* floatprop = nullptr;

	double TotalTime = 0.0;

	Package* EntryLevelPackage = nullptr;
	ULevel* EntryLevel = nullptr;
	ULevelInfo* EntryLevelInfo = nullptr;
	UGameInfo* EntryGameInfo = nullptr;

	Package* LevelPackage = nullptr;
	ULevel* Level = nullptr;
	ULevelInfo* LevelInfo = nullptr;
	UGameInfo* GameInfo = nullptr;
	UDeusExLevelInfo* DeusExLevelInfo = nullptr;

	UTexture* DefaultTexture = nullptr;

	Package* deusExPackage = nullptr;
	struct
	{
		UnrealURL URL;
		ETravelType TravelType = ETravelType::TRAVEL_Absolute;
		bool TransferItems = false;
		bool TravelToEntryLevel = false;
	} ClientTravelInfo;

	struct
	{
		int32_t SaveGameSlot = DONT_SAVE_GAME;
		std::string SaveGameDescription;
	} SaveGameInfo;

	GameLaunchInfo LaunchInfo;
	std::unique_ptr<PackageManager> packages;
	std::unique_ptr<GameWindow> window;
	std::unique_ptr<RenderSubsystem> render;

	int MouseMoveX = 0;
	int MouseMoveY = 0;

	float CalcTimeElapsed();

	UActor* CameraActor = nullptr;

	struct DestroyedActor
	{
		UActor* Actor = nullptr;
		double Time = 0.0;
	};
	Array<DestroyedActor> DestroyedActors;
	double NextDestroyedActorsCollect = 0.0;
	vec3 CameraLocation = vec3(0.0f);
	Rotator CameraRotation = Rotator(0,0,0);
	float CameraFovAngle = 95.0f;

	std::string windowingSystemName;

	// Collision debug
	BspNode* PlayerBspNode = nullptr;
	vec3 PlayerHitNormal = vec3(0.0f);
	vec3 PlayerHitLocation = vec3(0.0f);

	bool quit = false;

	uint64_t lastTime = 0;

	void LoadEngineSettings();

	void LoadKeybindings();
	std::map<std::string, std::string> keybindings;
	std::map<std::string, std::string> inputAliases;
	static const char* keynames[256];

	struct ActiveInputAxis
	{
		float Value;
		EInputKey Key;
	};

	std::map<std::string, EInputKey> activeInputButtons;
	std::set<std::string> buttonsPressedThisFrame; // a tap shorter than a frame still counts for one tick
	std::set<std::string> deferredButtonReleases;
	std::map<std::string, ActiveInputAxis> activeInputAxes;

	std::function<void()> tickDebugger;

	bool getEditorMode() const { return m_EditorMode; }
	void setEditorMode(const bool value) { m_EditorMode = value; }

	bool getDXWindowDebugMode() const { return m_DrawDebugDXWindowHierarchy; }

private:
	std::map<std::string, std::string> CreateTravelInfo(bool transferItems);

	void LogGamePackageSHA1Sums() const;
	void GetLevelInfoObject();
	void GetLevelObject();
	void LinkActorsToLevel();

	bool m_EditorMode = false; // Set this to true to allow rendering of invisible polys.
	bool m_GamePaused = false;

	bool m_DrawDebugDXWindowHierarchy = false; // If set to true, engine will show the Deus Ex window hierarchy

	bool khgSplashScreen = false;
	bool playingAvi = false;
	bool skipAvi = false;
};

extern Engine* engine;
