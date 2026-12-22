// Android entry point for SurrealEngine.
// SDLActivity (Java) loads libSDL3.so + libmain.so and calls SDL_main with the
// arguments returned by GameActivity.getArguments(): the game folder plus
// optional --url / --engineversion switches.

#include "Precomp.h"
#include "GameApp.h"
#include <android/log.h>
#include <pthread.h>
#include <unistd.h>
#include <cstdio>
#include <string>

static int logPipe[2] = { -1, -1 };

// Forward everything the engine prints on stdout/stderr to logcat (tag SurrealEngine).
static void* LogcatPump(void*)
{
	char buffer[1024];
	std::string line;
	ssize_t count;
	while ((count = read(logPipe[0], buffer, sizeof(buffer))) > 0)
	{
		for (ssize_t i = 0; i < count; i++)
		{
			if (buffer[i] == '\n')
			{
				__android_log_write(ANDROID_LOG_INFO, "SurrealEngine", line.c_str());
				line.clear();
			}
			else
			{
				line.push_back(buffer[i]);
			}
		}
	}
	return nullptr;
}

static void RedirectStdioToLogcat()
{
	if (logPipe[0] != -1)
		return;
	setvbuf(stdout, nullptr, _IOLBF, 0);
	setvbuf(stderr, nullptr, _IONBF, 0);
	if (pipe(logPipe) != 0)
		return;
	dup2(logPipe[1], STDOUT_FILENO);
	dup2(logPipe[1], STDERR_FILENO);
	pthread_t thread;
	if (pthread_create(&thread, nullptr, LogcatPump, nullptr) == 0)
		pthread_detach(thread);
}

// GameApp has a member called main(), so run it before SDL_main.h renames main to SDL_main.
static int RunGameApp(Array<std::string> args)
{
	GameApp app;
	return app.main(std::move(args));
}

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <jni.h>

// Defined in the SDL3 SurrealWidgets backend: true while gameplay has the cursor locked.
extern "C" bool SurrealWidgets_IsCursorLocked();

// Polled by org.ut99se.android.TouchOverlay to show the gameplay controls only in game;
// in menus touches go straight to SDL (touch -> mouse clicks).
extern "C" JNIEXPORT jboolean JNICALL Java_org_ut99se_android_TouchOverlay_nativeIsCursorLocked(JNIEnv*, jclass)
{
	return SurrealWidgets_IsCursorLocked() ? JNI_TRUE : JNI_FALSE;
}

extern "C" Uint32 SurrealWidgets_GetInputWindowID();

// The touch overlay injects mouse input as SDL events (SDL_PushEvent is thread safe).
// Relative motion is pushed directly instead of going through SDL's Android mouse path,
// because SDL clamps relative motion to the window when relative mouse mode is off,
// which would stop mouse look at the screen edge.
static SDL_WindowID OverlayTargetWindow()
{
	SDL_WindowID id = SurrealWidgets_GetInputWindowID();
	if (id == 0)
	{
		SDL_Window* focus = SDL_GetKeyboardFocus();
		id = focus ? SDL_GetWindowID(focus) : 0;
	}
	return id;
}

extern "C" JNIEXPORT void JNICALL Java_org_ut99se_android_TouchOverlay_nativeLook(JNIEnv*, jclass, jint dx, jint dy)
{
	SDL_WindowID id = OverlayTargetWindow();
	if (id == 0 || (dx == 0 && dy == 0))
		return;
	SDL_Event e = {};
	e.type = SDL_EVENT_MOUSE_MOTION;
	e.motion.timestamp = SDL_GetTicksNS();
	e.motion.windowID = id;
	SDL_GetMouseState(&e.motion.x, &e.motion.y);
	e.motion.xrel = (float)dx;
	e.motion.yrel = (float)dy;
	SDL_PushEvent(&e);
}

extern "C" JNIEXPORT void JNICALL Java_org_ut99se_android_TouchOverlay_nativeMouseButton(JNIEnv*, jclass, jint button, jboolean down)
{
	SDL_WindowID id = OverlayTargetWindow();
	if (id == 0)
		return;
	SDL_Event e = {};
	e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
	e.button.timestamp = SDL_GetTicksNS();
	e.button.windowID = id;
	e.button.button = (Uint8)button; // SDL_BUTTON_LEFT = 1, SDL_BUTTON_RIGHT = 3
	e.button.down = down;
	e.button.clicks = 1;
	SDL_GetMouseState(&e.button.x, &e.button.y);
	SDL_PushEvent(&e);
}

extern "C" JNIEXPORT void JNICALL Java_org_ut99se_android_TouchOverlay_nativeMouseWheel(JNIEnv*, jclass, jint direction)
{
	SDL_WindowID id = OverlayTargetWindow();
	if (id == 0 || direction == 0)
		return;
	SDL_Event e = {};
	e.type = SDL_EVENT_MOUSE_WHEEL;
	e.wheel.timestamp = SDL_GetTicksNS();
	e.wheel.windowID = id;
	e.wheel.y = (float)direction; // > 0 = wheel up, < 0 = wheel down
	e.wheel.integer_y = direction;
	e.wheel.direction = SDL_MOUSEWHEEL_NORMAL;
	SDL_GetMouseState(&e.wheel.mouse_x, &e.wheel.mouse_y);
	SDL_PushEvent(&e);
}

int main(int argc, char** argv)
{
	RedirectStdioToLogcat();

	Array<std::string> args;
	for (int i = 1; i < argc; i++)
	{
		args.push_back(argv[i]);
		__android_log_print(ANDROID_LOG_INFO, "SurrealEngine", "arg[%d] = %s", i, argv[i]);
	}

	SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");

	int result = RunGameApp(std::move(args));
	__android_log_print(ANDROID_LOG_INFO, "SurrealEngine", "GameApp::main returned %d", result);
	return result;
}

// The touch overlay's movement stick, -1..1 (x right, y down). The game reads it every frame
// with the gamepad's left stick as the joystick's JoyX/JoyY axes, so it moves the player whatever
// keys User.ini binds (UT 436's stock User.ini leaves W, A and D unbound).
extern "C" void SurrealWidgets_SetTouchMoveStick(float x, float y);

extern "C" JNIEXPORT void JNICALL Java_org_ut99se_android_TouchOverlay_nativeMoveStick(JNIEnv*, jclass, jfloat x, jfloat y)
{
	SurrealWidgets_SetTouchMoveStick(x, y);
}
