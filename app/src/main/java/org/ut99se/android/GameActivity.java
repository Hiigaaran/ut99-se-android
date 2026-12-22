package org.ut99se.android;

import android.content.Intent;
import android.os.Build;
import android.os.Bundle;
import android.os.SystemClock;
import android.system.ErrnoException;
import android.system.Os;
import android.util.Log;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.ViewGroup;

import org.libsdl.app.SDLActivity;

import java.util.ArrayList;
import java.util.List;

/**
 * Runs SurrealEngine. SDLActivity loads libSDL3.so and libmain.so, then calls
 * SDL_main (AndroidMain.cpp) with the arguments from getArguments().
 * Runs in the ":game" process (see AndroidManifest.xml).
 */
public class GameActivity extends SDLActivity {

    static final String EXTRA_GAME_DIR = "gameDir";
    static final String EXTRA_URL = "url";
    static final String EXTRA_ENGINE_VERSION = "engineVersion";
    static final String EXTRA_UI_SCALE = "uiScale";
    static final String EXTRA_OVERLAY_OPACITY = "overlayOpacity";
    static final String EXTRA_NET_DEBUG = "netDebug";
    static final String EXTRA_GAMEPAD_LOOK = "gamepadLook";
    static final String EXTRA_GAMEPAD_DEADZONE = "gamepadDeadzone";

    private static final String TAG = "UT99SE";

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        // The native side reads these during startup, so set them before SDL loads libmain.so.
        try {
            EnginePaths paths = new EnginePaths(this);
            paths.prepare(this);
            Os.setenv("HOME", paths.home.getAbsolutePath(), true);
            Os.setenv("SURREAL_ERROR_FILE", paths.errorFile.getAbsolutePath(), true);
            Os.setenv("SURREAL_PASSWORD_FILE", paths.passwordFile.getAbsolutePath(), true);
            // UI scale for the 2D canvas: "auto" lets the engine pick from the screen height.
            String uiScale = getIntent().getStringExtra(EXTRA_UI_SCALE);
            if (uiScale != null && !uiScale.equals("auto")) Os.setenv("SURREAL_UI_SCALE", uiScale, true);
            else Os.unsetenv("SURREAL_UI_SCALE");
            // Gamepad right stick speed and stick deadzone (sdl3_display_window.cpp)
            Os.setenv("SURREAL_GAMEPAD_LOOK_SENSITIVITY", String.valueOf(getIntent().getIntExtra(EXTRA_GAMEPAD_LOOK, 10) / 10f), true);
            Os.setenv("SURREAL_GAMEPAD_DEADZONE", String.valueOf(getIntent().getIntExtra(EXTRA_GAMEPAD_DEADZONE, 20) / 100f), true);
            // Development aid: logs replication data of the player's class (adb only, see docs/multiplayer.md).
            String netDebug = getIntent().getStringExtra(EXTRA_NET_DEBUG);
            if (netDebug != null) Os.setenv("SURREAL_NETDEBUG", netDebug, true);
            else Os.unsetenv("SURREAL_NETDEBUG");
        } catch (ErrnoException | java.io.IOException e) {
            Log.e(TAG, "Could not prepare engine environment", e);
        }
        super.onCreate(savedInstanceState);

        // On-screen controls above SDLSurface (SDLActivity may bail out early and leave no layout).
        if (mLayout != null) {
            TouchOverlay overlay = new TouchOverlay(this);
            overlay.setFocusable(false);
            overlay.setAlpha(getIntent().getIntExtra(EXTRA_OVERLAY_OPACITY, 100) / 100f);
            mLayout.addView(overlay, new ViewGroup.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        }

        // targetSdk 36 uses predictive back: Back arrives as a callback, not as a key event.
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            getOnBackInvokedDispatcher().registerOnBackInvokedCallback(
                    android.window.OnBackInvokedDispatcher.PRIORITY_DEFAULT, this::sendEscape);
        }
    }

    private long lastBackEscape;

    /**
     * One Escape press, unless a Back key event was just handled: some builds deliver both the
     * key events and this callback (between key down and key up) for one press.
     */
    private void sendEscape() {
        if (SystemClock.uptimeMillis() - lastBackEscape < 300) return;
        try {
            onNativeKeyDown(KeyEvent.KEYCODE_ESCAPE);
            onNativeKeyUp(KeyEvent.KEYCODE_ESCAPE);
        } catch (UnsatisfiedLinkError e) {
            // engine not loaded yet
        }
    }

    /**
     * Back acts as Escape (opens/closes the game menu) instead of closing the activity.
     * The IME consumes Back itself while the keyboard is visible, so it still hides the keyboard.
     * Quit the game from its own menu.
     */
    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        // Not for a gamepad's B button, which some controllers also send as Back: SDL reads the
        // pad itself (B = Duck in game, Escape in menus).
        int source = event.getSource();
        boolean fromPad = (source & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD
                || (source & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK;
        if (event.getKeyCode() == KeyEvent.KEYCODE_BACK && !fromPad
                && (source & InputDevice.SOURCE_MOUSE) != InputDevice.SOURCE_MOUSE) {
            try {
                lastBackEscape = SystemClock.uptimeMillis();
                if (event.getAction() == KeyEvent.ACTION_DOWN && event.getRepeatCount() == 0)
                    onNativeKeyDown(KeyEvent.KEYCODE_ESCAPE);
                else if (event.getAction() == KeyEvent.ACTION_UP)
                    onNativeKeyUp(KeyEvent.KEYCODE_ESCAPE);
            } catch (UnsatisfiedLinkError e) {
                return super.dispatchKeyEvent(event); // engine not loaded: normal Back
            }
            return true;
        }
        return super.dispatchKeyEvent(event);
    }

    @Override
    protected String[] getLibraries() {
        return new String[] { "SDL3", "main" };
    }

    @Override
    protected String[] getArguments() {
        Intent intent = getIntent();
        List<String> args = new ArrayList<>();
        String url = intent.getStringExtra(EXTRA_URL);
        if (url != null && !url.isEmpty()) args.add("--url=" + url);
        int engineVersion = intent.getIntExtra(EXTRA_ENGINE_VERSION, 0);
        if (engineVersion > 0) args.add("--engineversion=" + engineVersion);
        String gameDir = intent.getStringExtra(EXTRA_GAME_DIR);
        if (gameDir != null) args.add(gameDir);
        Log.i(TAG, "Engine arguments: " + args);
        return args.toArray(new String[0]);
    }
}
