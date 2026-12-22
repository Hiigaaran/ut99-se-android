package org.ut99se.android;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.hardware.input.InputManager;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.util.SparseArray;
import android.view.DisplayCutout;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowInsets;

import org.libsdl.app.SDLActivity;

/**
 * On-screen controls drawn over SDLSurface.
 *
 * In game (the engine has the cursor locked):
 *   left half   = floating analog stick -> the joystick's JoyX/JoyY axes (nativeMoveStick)
 *   right half  = drag -> relative mouse look
 *   buttons     = Fire (left mouse, hold), AltFire (right mouse), Jump (Space),
 *                 Duck (C), Next weapon (mouse wheel down), Chat (T), Console (`)
 * Always: Menu button (Escape) in the top-left corner.
 *
 * In menus (cursor unlocked) every touch outside the Menu button is passed through to
 * SDLSurface, so SDL's touch -> mouse emulation keeps working for UWindow menus.
 * The overlay hides itself while an external gamepad or mouse is connected.
 */
public class TouchOverlay extends View implements InputManager.InputDeviceListener {

    private static final String TAG = "UT99SE";

    // Implemented in engine/SurrealEngine/Android/AndroidMain.cpp (libmain.so)
    private static native boolean nativeIsCursorLocked();
    private static native void nativeLook(int dx, int dy);
    private static native void nativeMouseButton(int button, boolean down);
    private static native void nativeMouseWheel(int direction);
    private static native void nativeMoveStick(float x, float y);

    private static final int SDL_BUTTON_LEFT = 1;
    private static final int SDL_BUTTON_RIGHT = 3;

    /** Mouse counts per screen pixel dragged in the look zone. */
    private static final float LOOK_SENSITIVITY = 1.0f;
    /** Stick deadzone as a fraction of the stick radius. */
    private static final float STICK_DEADZONE = 0.25f;

    private enum Action { MENU, FIRE, ALTFIRE, JUMP, DUCK, NEXT_WEAPON, CHAT, CONSOLE }

    private static final class Button {
        final Action action;
        final String label;
        float cx, cy, radius;
        int pointerId = -1;

        Button(Action action, String label) {
            this.action = action;
            this.label = label;
        }

        boolean contains(float x, float y) {
            float dx = x - cx, dy = y - cy;
            return dx * dx + dy * dy <= radius * radius * 1.2f;
        }
    }

    private final Button[] buttons;
    private final Button menuButton;
    private final Paint circlePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint ringPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint textPaint = new Paint(Paint.ANTI_ALIAS_FLAG);

    // Virtual stick
    private int stickPointer = -1;
    private float stickCenterX, stickCenterY, stickX, stickY, stickRadius;
    private int safeLeft, safeRight;
    private float sentStickX, sentStickY;

    // Look zone: pointer id -> last position
    private final SparseArray<float[]> lookPointers = new SparseArray<>();
    private float lookRemainderX, lookRemainderY;

    private boolean gameMode = false;      // engine has the cursor locked
    private boolean externalInput = false; // physical gamepad or mouse connected
    private boolean nativeReady = true;

    private final Handler handler = new Handler(Looper.getMainLooper());
    private final Runnable pollMode = new Runnable() {
        @Override
        public void run() {
            boolean locked = false;
            if (nativeReady) {
                try {
                    locked = nativeIsCursorLocked();
                } catch (UnsatisfiedLinkError e) {
                    // libmain.so not loaded yet; try again next tick
                }
            }
            if (locked != gameMode) {
                gameMode = locked;
                if (!gameMode)
                    releaseGameplayInput();
                placeMenuButton();
                invalidate();
            }
            handler.postDelayed(this, 150);
        }
    };

    public TouchOverlay(Context context) {
        super(context);
        menuButton = new Button(Action.MENU, "MENU");
        buttons = new Button[] {
                new Button(Action.FIRE, "FIRE"),
                new Button(Action.ALTFIRE, "ALT"),
                new Button(Action.JUMP, "JUMP"),
                new Button(Action.DUCK, "DUCK"),
                new Button(Action.NEXT_WEAPON, "NEXT"),
                new Button(Action.CHAT, "CHAT"),
                new Button(Action.CONSOLE, "CON"),
                menuButton,
        };
        circlePaint.setColor(0x40000000);
        ringPaint.setColor(0x80FFFFFF);
        ringPaint.setStyle(Paint.Style.STROKE);
        ringPaint.setStrokeWidth(4f);
        textPaint.setColor(0xB0FFFFFF);
        textPaint.setTextAlign(Paint.Align.CENTER);
        textPaint.setFakeBoldText(true);

        InputManager im = (InputManager) context.getSystemService(Context.INPUT_SERVICE);
        if (im != null)
            im.registerInputDeviceListener(this, handler);
        updateExternalInput();
    }

    @Override
    protected void onAttachedToWindow() {
        super.onAttachedToWindow();
        handler.post(pollMode);
    }

    @Override
    protected void onDetachedFromWindow() {
        handler.removeCallbacks(pollMode);
        releaseGameplayInput();
        InputManager im = (InputManager) getContext().getSystemService(Context.INPUT_SERVICE);
        if (im != null)
            im.unregisterInputDeviceListener(this);
        super.onDetachedFromWindow();
    }

    @Override
    protected void onSizeChanged(int w, int h, int oldw, int oldh) {
        super.onSizeChanged(w, h, oldw, oldh);
        layoutControls();
    }

    @Override
    public WindowInsets onApplyWindowInsets(WindowInsets insets) {
        WindowInsets result = super.onApplyWindowInsets(insets);
        layoutControls();
        return result;
    }

    /**
     * Places the buttons clear of the UT and Unreal HUDs (in units of u = the short screen side):
     *   bottom band, ~0.11u: UT weapon bar, frags and ammo; Unreal health and ammo
     *   top right, to ~0.33u down the right edge: UT armor/health, doll, team scores
     *   top left, ~0.12u: chat messages with the speaker's face
     * and inside the display cutout's safe insets.
     */
    private void layoutControls() {
        int w = getWidth(), h = getHeight();
        if (w == 0 || h == 0)
            return;
        float u = layoutUnit(w, h);
        updateSafeInsets();
        float left = safeLeft, right = w - safeRight;
        place(Action.FIRE, right - 0.20f * u, h - 0.27f * u, 0.10f * u);
        place(Action.ALTFIRE, right - 0.42f * u, h - 0.20f * u, 0.075f * u);
        place(Action.DUCK, right - 0.40f * u, h - 0.42f * u, 0.065f * u);
        place(Action.JUMP, right - 0.62f * u, h - 0.24f * u, 0.075f * u);
        place(Action.NEXT_WEAPON, right - 0.58f * u, 0.10f * u, 0.06f * u);
        // Left column, below the chat messages that UT and Unreal draw along the top
        place(Action.CHAT, left + 0.09f * u, 0.38f * u, 0.055f * u);
        place(Action.CONSOLE, left + 0.09f * u, 0.51f * u, 0.055f * u);
        placeMenuButton();
        stickRadius = 0.15f * u;
        textPaint.setTextSize(0.035f * u);
        invalidate();
    }

    private void updateSafeInsets() {
        safeLeft = 0;
        safeRight = 0;
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            WindowInsets insets = getRootWindowInsets();
            DisplayCutout cutout = insets != null ? insets.getDisplayCutout() : null;
            if (cutout != null) {
                safeLeft = cutout.getSafeInsetLeft();
                safeRight = cutout.getSafeInsetRight();
            }
        }
    }

    /**
     * Layout unit: the short side of the screen, capped at 420dp so the controls keep a
     * thumb-friendly physical size on tablets and large screens.
     */
    private float layoutUnit(int w, int h) {
        float maxUnit = 420f * getResources().getDisplayMetrics().density;
        return Math.min(Math.min(w, h), maxUnit);
    }

    /** Top-left in game; left edge, middle in menus (keeps the UWindow menu bar free). */
    private void placeMenuButton() {
        float u = layoutUnit(getWidth(), getHeight());
        float cy = gameMode ? 0.24f * u : getHeight() * 0.5f;
        place(Action.MENU, safeLeft + 0.09f * u, cy, 0.06f * u);
    }

    private void place(Action action, float cx, float cy, float r) {
        for (Button b : buttons) {
            if (b.action == action) {
                b.cx = cx;
                b.cy = cy;
                b.radius = r;
            }
        }
    }

    @Override
    protected void onDraw(Canvas canvas) {
        if (externalInput)
            return;
        drawButton(canvas, menuButton);
        if (!gameMode)
            return;
        for (Button b : buttons) {
            if (b != menuButton)
                drawButton(canvas, b);
        }
        if (stickPointer != -1) {
            canvas.drawCircle(stickCenterX, stickCenterY, stickRadius, circlePaint);
            canvas.drawCircle(stickCenterX, stickCenterY, stickRadius, ringPaint);
            float knob = stickRadius * 0.45f;
            circlePaint.setColor(0x50FFFFFF);
            canvas.drawCircle(stickX, stickY, knob, circlePaint);
            circlePaint.setColor(0x40000000);
            canvas.drawCircle(stickX, stickY, knob, ringPaint);
        } else {
            // Hint where the floating stick lives
            float u = layoutUnit(getWidth(), getHeight());
            canvas.drawCircle(safeLeft + 0.25f * u, getHeight() - 0.27f * u, stickRadius, ringPaint);
        }
    }

    private void drawButton(Canvas canvas, Button b) {
        boolean pressed = b.pointerId != -1;
        circlePaint.setColor(pressed ? 0x70FFFFFF : 0x40000000);
        canvas.drawCircle(b.cx, b.cy, b.radius, circlePaint);
        canvas.drawCircle(b.cx, b.cy, b.radius, ringPaint);
        circlePaint.setColor(0x40000000);
        if (b.action == Action.FIRE) {
            // Crosshair ticks around the label
            float r1 = b.radius * 0.78f, r2 = b.radius * 0.95f;
            canvas.drawLine(b.cx - r2, b.cy, b.cx - r1, b.cy, ringPaint);
            canvas.drawLine(b.cx + r1, b.cy, b.cx + r2, b.cy, ringPaint);
            canvas.drawLine(b.cx, b.cy - r2, b.cx, b.cy - r1, ringPaint);
            canvas.drawLine(b.cx, b.cy + r1, b.cx, b.cy + r2, ringPaint);
        }
        // Label sized to the circle, shrunk if it is too wide
        float size = textPaint.getTextSize();
        textPaint.setTextSize(b.radius * 0.5f);
        float width = textPaint.measureText(b.label);
        float scale = Math.min(1f, b.radius * 1.4f / Math.max(width, 1f));
        textPaint.setTextSize(b.radius * 0.5f * scale);
        canvas.drawText(b.label, b.cx, b.cy + textPaint.getTextSize() / 3, textPaint);
        textPaint.setTextSize(size);
    }

    @Override
    public boolean onTouchEvent(MotionEvent event) {
        if (externalInput)
            return false;

        int action = event.getActionMasked();
        int index = event.getActionIndex();
        int id = event.getPointerId(index);
        float x = event.getX(index), y = event.getY(index);

        switch (action) {
            case MotionEvent.ACTION_DOWN:
            case MotionEvent.ACTION_POINTER_DOWN: {
                if (menuButton.contains(x, y)) {
                    menuButton.pointerId = id;
                    invalidate();
                    return true;
                }
                if (!gameMode) {
                    // Menus: let SDLSurface see the gesture (touch -> mouse click)
                    return action == MotionEvent.ACTION_POINTER_DOWN;
                }
                for (Button b : buttons) {
                    if (b != menuButton && b.pointerId == -1 && b.contains(x, y)) {
                        b.pointerId = id;
                        press(b.action, true);
                        invalidate();
                        return true;
                    }
                }
                if (x < getWidth() / 2f) {
                    if (stickPointer == -1) {
                        stickPointer = id;
                        stickCenterX = stickX = x;
                        stickCenterY = stickY = y;
                        invalidate();
                    }
                } else {
                    lookPointers.put(id, new float[] { x, y });
                }
                return true;
            }

            case MotionEvent.ACTION_MOVE: {
                for (int i = 0; i < event.getPointerCount(); i++) {
                    int pid = event.getPointerId(i);
                    float px = event.getX(i), py = event.getY(i);
                    if (pid == stickPointer) {
                        updateStick(px, py);
                    } else {
                        float[] last = lookPointers.get(pid);
                        if (last != null) {
                            look(px - last[0], py - last[1]);
                            last[0] = px;
                            last[1] = py;
                        }
                    }
                }
                return true;
            }

            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_POINTER_UP:
            case MotionEvent.ACTION_CANCEL: {
                if (action == MotionEvent.ACTION_CANCEL) {
                    releaseGameplayInput();
                    menuButton.pointerId = -1;
                    invalidate();
                    return true;
                }
                releasePointer(id);
                return true;
            }
        }
        return true;
    }

    private void releasePointer(int id) {
        if (menuButton.pointerId == id) {
            menuButton.pointerId = -1;
            sendKey(KeyEvent.KEYCODE_ESCAPE, true);
            sendKey(KeyEvent.KEYCODE_ESCAPE, false);
            invalidate();
        }
        for (Button b : buttons) {
            if (b != menuButton && b.pointerId == id) {
                b.pointerId = -1;
                press(b.action, false);
                invalidate();
            }
        }
        if (id == stickPointer) {
            stickPointer = -1;
            setMoveStick(0f, 0f);
            invalidate();
        }
        lookPointers.remove(id);
    }

    private void updateStick(float x, float y) {
        float dx = x - stickCenterX, dy = y - stickCenterY;
        float len = (float) Math.sqrt(dx * dx + dy * dy);
        if (len > stickRadius) {
            dx = dx / len * stickRadius;
            dy = dy / len * stickRadius;
        }
        stickX = stickCenterX + dx;
        stickY = stickCenterY + dy;
        // Analog, with a deadzone; full speed from 80% of the radius out
        float len2 = (float) Math.sqrt(dx * dx + dy * dy) / stickRadius;
        float mag = len2 < STICK_DEADZONE ? 0f : Math.min((len2 - STICK_DEADZONE) / (0.8f - STICK_DEADZONE), 1f);
        float nx = len2 > 0f ? dx / stickRadius / len2 * mag : 0f;
        float ny = len2 > 0f ? dy / stickRadius / len2 * mag : 0f;
        setMoveStick(nx, ny);
        invalidate();
    }

    private void setMoveStick(float x, float y) {
        if (x == sentStickX && y == sentStickY)
            return;
        sentStickX = x;
        sentStickY = y;
        callNative(() -> nativeMoveStick(x, y));
    }

    private void look(float dx, float dy) {
        lookRemainderX += dx * LOOK_SENSITIVITY;
        lookRemainderY += dy * LOOK_SENSITIVITY;
        int ix = (int) lookRemainderX, iy = (int) lookRemainderY;
        lookRemainderX -= ix;
        lookRemainderY -= iy;
        if (ix != 0 || iy != 0)
            callNative(() -> nativeLook(ix, iy));
    }

    private void press(Action action, boolean down) {
        switch (action) {
            case FIRE:
                callNative(() -> nativeMouseButton(SDL_BUTTON_LEFT, down));
                break;
            case ALTFIRE:
                callNative(() -> nativeMouseButton(SDL_BUTTON_RIGHT, down));
                break;
            case JUMP:
                sendKey(KeyEvent.KEYCODE_SPACE, down);
                break;
            case DUCK:
                sendKey(KeyEvent.KEYCODE_C, down);
                break;
            case NEXT_WEAPON:
                if (down)
                    callNative(() -> nativeMouseWheel(-1)); // wheel down = NextWeapon in UT
                break;
            case CHAT:
                sendKey(KeyEvent.KEYCODE_T, down); // Talk
                break;
            case CONSOLE:
                sendKey(KeyEvent.KEYCODE_GRAVE, down); // ` = UWindow/system console
                break;
            default:
                break;
        }
    }

    private void releaseGameplayInput() {
        for (Button b : buttons) {
            if (b != menuButton && b.pointerId != -1) {
                b.pointerId = -1;
                press(b.action, false);
            }
        }
        stickPointer = -1;
        setMoveStick(0f, 0f);
        lookPointers.clear();
    }

    private static void sendKey(int keycode, boolean down) {
        try {
            if (down)
                SDLActivity.onNativeKeyDown(keycode);
            else
                SDLActivity.onNativeKeyUp(keycode);
        } catch (UnsatisfiedLinkError e) {
            // SDL not loaded yet
        }
    }

    private void callNative(Runnable call) {
        if (!nativeReady)
            return;
        try {
            call.run();
        } catch (UnsatisfiedLinkError e) {
            Log.w(TAG, "Touch overlay native call failed", e);
        }
    }

    // ---- Physical gamepad / mouse detection ----

    private void updateExternalInput() {
        boolean found = false;
        String foundName = null;
        for (int deviceId : InputDevice.getDeviceIds()) {
            InputDevice dev = InputDevice.getDevice(deviceId);
            // Only devices plugged in or paired: phones list built-in ones too (Samsung's
            // "sec_touchpad" reports itself as a mouse and kept the controls hidden).
            if (dev == null || dev.isVirtual() || !dev.isExternal())
                continue;
            int sources = dev.getSources();
            boolean gamepad = (sources & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD
                    || (sources & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK;
            boolean mouse = (sources & InputDevice.SOURCE_MOUSE) == InputDevice.SOURCE_MOUSE
                    && (sources & InputDevice.SOURCE_TOUCHSCREEN) != InputDevice.SOURCE_TOUCHSCREEN;
            if (gamepad || mouse) {
                found = true;
                foundName = dev.getName();
                break;
            }
        }
        if (found != externalInput) {
            externalInput = found;
            if (found)
                releaseGameplayInput();
            Log.i(TAG, "Touch overlay " + (found ? "hidden (gamepad/mouse connected: " + foundName + ")" : "shown"));
            invalidate();
        }
    }

    @Override
    public void onInputDeviceAdded(int deviceId) {
        updateExternalInput();
    }

    @Override
    public void onInputDeviceRemoved(int deviceId) {
        updateExternalInput();
    }

    @Override
    public void onInputDeviceChanged(int deviceId) {
        updateExternalInput();
    }
}
