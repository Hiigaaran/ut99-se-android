package org.ut99se.android;

import android.content.Context;
import android.content.SharedPreferences;

/** Launcher settings, stored in SharedPreferences and handed to GameActivity through the intent. */
final class Settings {

    static final String[] UI_SCALE_VALUES = { "auto", "1", "2", "3", "4" };
    static final String[] UI_SCALE_LABELS = { "Auto", "1x", "2x", "3x", "4x" };

    static final int[] OVERLAY_OPACITY_VALUES = { 100, 75, 50, 30 };
    static final String[] OVERLAY_OPACITY_LABELS = { "100%", "75%", "50%", "30%" };

    private static final String PREFS = "settings";
    private static final String KEY_UI_SCALE = "uiScale";
    private static final String KEY_OVERLAY_OPACITY = "overlayOpacity";
    private static final String KEY_SERVER = "server";
    private static final String KEY_PLAYER_NAME = "playerName";

    private final SharedPreferences prefs;

    Settings(Context context) {
        prefs = context.getSharedPreferences(PREFS, Context.MODE_PRIVATE);
    }

    String uiScale() {
        String value = prefs.getString(KEY_UI_SCALE, "auto");
        for (String v : UI_SCALE_VALUES) if (v.equals(value)) return value;
        return "auto"; // e.g. "1.5" saved by 0.3.0: fractional scales were dropped
    }

    void setUiScale(String value) {
        prefs.edit().putString(KEY_UI_SCALE, value).apply();
    }

    String uiScaleLabel() {
        return label(UI_SCALE_VALUES, UI_SCALE_LABELS, uiScale());
    }

    int overlayOpacity() {
        return prefs.getInt(KEY_OVERLAY_OPACITY, 100);
    }

    void setOverlayOpacity(int value) {
        prefs.edit().putInt(KEY_OVERLAY_OPACITY, value).apply();
    }

    /** Gamepad right stick look speed, in tenths (10 = the engine's default). */
    int gamepadLookSpeed() {
        return prefs.getInt("gamepadLook", 10);
    }

    void setGamepadLookSpeed(int tenths) {
        prefs.edit().putInt("gamepadLook", tenths).apply();
    }

    /** Gamepad stick deadzone in percent of full deflection. */
    int gamepadDeadzone() {
        return prefs.getInt("gamepadDeadzone", 20);
    }

    void setGamepadDeadzone(int percent) {
        prefs.edit().putInt("gamepadDeadzone", percent).apply();
    }

    String gamepadLabel() {
        return "Gamepad: vista " + String.format(java.util.Locale.ROOT, "%.1f", gamepadLookSpeed() / 10f) + "x, zona " + gamepadDeadzone() + "%";
    }

    /** True once the gamepad bindings went into this game's User.ini (GamepadProfile). */
    boolean gamepadProfileApplied(String gameRoot) {
        return prefs.getBoolean("gamepadProfile2:" + gameRoot, false);
    }

    void setGamepadProfileApplied(String gameRoot) {
        prefs.edit().putBoolean("gamepadProfile2:" + gameRoot, true).apply();
    }

    /** Last server address typed in the connect dialog ("host:port"). */
    String server() {
        return prefs.getString(KEY_SERVER, "");
    }

    void setServer(String value) {
        prefs.edit().putString(KEY_SERVER, value).apply();
    }

    /** Player name for servers; empty uses the one in the game's User.ini. */
    String playerName() {
        return prefs.getString(KEY_PLAYER_NAME, "");
    }

    void setPlayerName(String value) {
        prefs.edit().putString(KEY_PLAYER_NAME, value).apply();
    }

    /** Last password used for a server ("host:port"), like the game's SavedPasswords. */
    String password(String server) {
        return prefs.getString("password:" + server, "");
    }

    void setPassword(String server, String value) {
        prefs.edit().putString("password:" + server, value).apply();
    }

    private static String label(String[] values, String[] labels, String value) {
        for (int i = 0; i < values.length; i++) if (values[i].equals(value)) return labels[i];
        return labels[0];
    }
}
