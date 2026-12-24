# Upstream: SurrealEngine

This folder is a **modified copy** of [SurrealEngine](https://github.com/dpjudas/SurrealEngine)
by Magnus Norddahl, Lupert Everett and contributors. Its license is in [LICENSE.md](LICENSE.md).
As that license asks, the changed source is marked as altered here: it is not the original
SurrealEngine.

- Upstream repository: https://github.com/dpjudas/SurrealEngine
- Base commit: [`cbf151f720dd50a63fd7bb02ff6c2eb3af569802`](https://github.com/dpjudas/SurrealEngine/commit/cbf151f720dd50a63fd7bb02ff6c2eb3af569802)
  ("Add the 227 exclusive UDynamicCorona class", 18 Dec 2026)

## Changes for Android

The changes were made with the help of an AI coding assistant. Upstream's
[No AI Code Rule](NO-AI%20Code%20Rule.md) asks that such changes are kept in a fork and not
sent as pull requests. They live in this repository only and are **not** offered upstream.

The same changes are in [`../patches/engine`](../patches/engine) as `git format-patch` files.
They apply on top of the base commit with `git am`.

| Patch | Change |
|---|---|
| 0001 | Android port: SDL3 widgets backend, OpenAL-soft, libmain entry, skip desktop launcher |
| 0002 | SurrealGPU: accept Vulkan 1.2 core descriptorIndexing/samplerMirrorClampToEdge without the extensions |
| 0003 | Android: only show the on-screen keyboard while the console is typing |
| 0004 | SurrealGPU: use identity preTransform so the compositor handles display rotation |
| 0005 | SDL3 backend: gamepad support (open pads, sticks, triggers, in-game button map) |
| 0006 | Android: JNI query for the cursor lock state (touch overlay game/menu mode) |
| 0007 | Android: JNI entry points for the touch overlay to inject look, mouse buttons and wheel |
| 0008 | Android: always use the absolute (windows) mouse in UWindow menus |
| 0009 | SDL3 backend: dispatch touch-synthesized mouse buttons one frame after the motion |
| 0010 | Android: UI scale and on-screen keyboard for UWindow |
| 0011 | Android: chat/console text fixes |
| 0012 | Android: survive pause/resume by recreating the Vulkan surface |
| 0013 | Android: CPU texture decode fallback (BC1/2/3, RGB8) and whole UI scale factors |
| 0014 | Engine: free destroyed actors, skip Deus Ex blend frames for other games, save ini files while playing, ini array fixes |
| 0015 | Network stage 1: UDP socket, UE1 packet framing and replication tables (new `Net/` folder, debug log behind `SURREAL_NETDEBUG`) |
| 0016 | Network stage 2: client connection to UT 436 servers up to the map load; fix `Package::GetExportName` overwriting the export table |
| 0017 | Network stage 2b: replicated actors, `ServerMove` and the VM hook for calls sent to the server; simulated-only events and state code on a client |
| 0018 | Network stage 3a: channel sequences kept across reopen, references to channels not open yet, non-simulated calls skipped on simulated proxies, movement prediction for other pawns |
| 0019 | Network stage 3b: package GUID check and downloads (HTTP redirect or file channel) into `Cache/`, `Net/HttpGet`, connection failure messages |
| 0020 | Network stage 3c: `HAVE` for packages with fewer local generations than the server's, to join UT 469 servers |
| 0021 | Network stage 4a: reconnect on server map changes, `.uz` downloads from the HTTP redirect (`Net/UzFile`), connect and download status screen (`RenderSubsystem::DrawMessageScreen`), own clock for the connection |
| 0022 | Network stage 4b: challenge response for negative challenges (469 servers), join retries while the server changes maps |
| 0023 | Network stage 5: keep the server's FAILCODE (password requests), pass `Password` and `OverrideClass` to the server, ask the Android launcher for a password; `UnrealURL` keeps the last option of a URL |
| 0024 | UT 400: recognize an unknown UT executable with version 68 packages as `UT99_400`, call natives by name when a package numbers them differently, `HELLO VER=400` with 400 data |
| 0025 | Controls: the gamepad's left stick and the touch stick drive the `JoyX`/`JoyY` axes (analog) instead of W/A/S/D; gamepad buttons arrive as `Joy1`..`Joy16`, triggers as keys in game and a click in menus; configurable deadzone; JNI entry for the touch stick |
| 0026 | Weapons: a line trace that starts inside an actor hits it at the start; a new actor touches the non-blocking actors it overlaps (point-blank projectiles); splash damage: the sphere/capsule overlap keeps the capsule upright and `VisibleCollidingActors` checks visibility; Android damage test harness (`Android/DamageTest.cpp`, only with `System/SE-DamageTest.txt`) |
| 0027 | Bots: `MoveTimer` counts down (latent moves time out); route finding is Dijkstra from the nearest reachable nav points with nav point costs and reach spec flags, and `FindBestInventoryPath` skips items with no route; walking fires `HitWall` on any surface too steep to walk on |
| 0028 | `Sleep()` keeps `LatentFloat` (the time left that scripts read), so UT's bots only wait by an item that respawns within 5 seconds |
| 0029 | Start-up events sent once to actors spawned during start-up; moves aim their acceleration as they start; falling slides along creases and air control does not push up; `SetLocation` updates the zone; swimming bots stay at the surface and leave the water at walls; walking looks for the floor again from a step higher |
| 0030 | `Falling` event when a walking pawn steps off a ledge; `EAdjustJump` aims at `Destination` with the current vertical speed; `PickWallAdjust` jump destination; walking reach fails through pain zones; `SetCollision(false)` ends touches; reverts the ramp floor re-check of 0029 |
| 0031 | Pawn pitch: `UPawn::TickRotating` holds the desired pitch within `RotationRate.Pitch` upward too (it used `max`, so bots looked 17 degrees up) |
| 0032 | Walking: when the script changes the physics during the move (HitWall → `PickWallAdjust` jump), the walking tick stops and keeps that velocity; `PickWallAdjust` no longer moves `Destination` when it jumps |
| 0033 | Android: the console key's UWindow system console (quick mode, `bUWindowActive` false, state `UWindow`) opens the phone keyboard and takes its text |
| 0034 | Servers with mods: `.uz` with signature 5678, `LoadMap` uses a downloaded map, a missing `.ini` reads as empty, an unreadable `TextBuffer` stays empty, and one object that fails in `DelayLoadNow` no longer makes the rest of the queue fail |
| 0035 | Input: `SetBool` writes a `byte` input button (UT's `bFire`, `bAltFire`…) as 0 or 1, and a button pressed and released in the same frame stays pressed for one tick (a spectator's Fire now reaches the server) |
| 0036 | When the server's package map lists NPLoader or ACE, a disconnect explains that the ACE anti-cheat can't run here; on Android the reason goes to the launcher through the error file |
| 0037 | Bots: a walking `MoveTo`/`MoveToward` ends within 8 units of the target (a blocking pawn target: when they touch) and clears the acceleration, instead of ending 0.2 s early and walking on |

Most changes are under `#ifdef __ANDROID__` or in Android-only files, so desktop builds behave
as upstream.
Patches 0014 to 0037 are the exception (0033 is Android-only). 0026 to 0032 are game logic fixes for every platform (collision, splash damage, bot movement and routes, pawn pitch); only `DamageTest.cpp` is Android-only. 0034 also applies to every platform: package loading for servers with mods. 0035 applies to every platform: input buttons. 0037 is a bot movement fix for every platform. 0036 changes the disconnect message on every platform; writing the error file is Android-only. 0015 to 0023 add the `Net/` code and the status screen, which only run when the start URL is a server address (or for a debug log); 0021 also makes `Engine::ClientTravel` skip the difficulty option when there is no `GameInfo` (a network client); 0019 adds `PackageManager::FindPackageFile` and `SetPackageFile`, used only when joining. 0016 also fixes `Package::GetExportName` for every platform. 0023 fixes `UnrealURL` for every platform: a URL with several options (`map?a=1?b=2`) lost the last one. 0024 applies to every platform: the UT 400 detection only runs when an executable's SHA1 is unknown, and the native index check only acts when a package's native index names another function (it never did with 436, 469 or Unreal Gold). 0025 changes the SDL3 gamepad input on every platform: on desktop too the left stick moves through `JoyX`/`JoyY` and the buttons are `Joy1`..`Joy16` (the Steam Deck workaround that drops a Joy press stays, off Android only). In 0014, the actor cleanup, the mesh change and the ini fixes apply to every
platform.
