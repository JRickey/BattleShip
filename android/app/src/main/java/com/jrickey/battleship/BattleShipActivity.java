package com.jrickey.battleship;

import android.content.pm.ActivityInfo;
import android.os.Bundle;
import android.util.Log;
import android.view.InputDevice;
import android.view.KeyEvent;

import org.libsdl.app.SDLActivity;

/**
 * BattleShipActivity — entry point for the SSB64 PC port on Android.
 *
 * Subclasses SDLActivity (vendored at android/app/src/main/java/org/libsdl/app/
 * from SDL release-2.32.10). SDLActivity:
 *   1. Calls getLibraries() to know which .so files to System.loadLibrary
 *      (in order). The last one is treated as "the main library" and SDL
 *      dlopens it + dlsym's the entry function.
 *   2. Looks up getMainSharedObject() — defaults to libmain.so in our
 *      nativeLibraryDir, which is exactly what we ship.
 *   3. Looks up getMainFunction() — defaults to "SDL_main", which our
 *      port.cpp now exports thanks to SDL_main.h's `#define main SDL_main`
 *      on Android.
 *   4. Invokes nativeRunMain(library, function, argv) on a dedicated thread.
 *
 * That's it. All the GLES surface, audio, controller, IME, and lifecycle
 * plumbing is handled by SDLActivity itself.
 */
public class BattleShipActivity extends SDLActivity {

    @Override
    protected String[] getLibraries() {
        // Order matters: SDL2 first (so its symbols are visible when libmain
        // resolves DT_NEEDED), then libmain (the one with SDL_main).
        return new String[] {
            "SDL2",
            "main",
        };
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        // Orientation is forced landscape via setRequestedOrientation() below,
        // which intercepts SDLActivity's own request — no explicit call here.
        super.onCreate(savedInstanceState);
        // Lay the touch overlay on top of SDL's GLES surface. Has to come
        // after super.onCreate so SDLActivity has already installed its
        // surface as the root content view.
        TouchOverlay.install(this);
    }

    /**
     * Lock the game to landscape.
     *
     * The manifest pins this activity to {@code landscape}, but SDLActivity
     * re-asserts orientation at runtime from {@code setOrientationBis()}. Our
     * SDL window is resizable (for wide-aspect presentation), and SSB64 sets no
     * {@code SDL_HINT_ORIENTATIONS}, so SDL hits the "resizable + no hint" branch
     * and requests {@link ActivityInfo#SCREEN_ORIENTATION_FULL_USER} — which lets
     * the device's physical rotation win and overrides the manifest. On a
     * portrait-held device the game then renders portrait with the landscape
     * touch overlay squished.
     *
     * SSB64 is landscape-only, so coerce every orientation request (SDL's and
     * any system call) to sensor-landscape. SENSOR_LANDSCAPE keeps the window
     * wide (preserving the wide-aspect/letterbox behavior) while allowing either
     * landscape facing.
     */
    @Override
    public void setRequestedOrientation(int requestedOrientation) {
        super.setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE);
    }

    /**
     * Route hardware menu keys to {@link TouchOverlay#toggleMenu()}.
     *
     * Gamepad Select (KEYCODE_BUTTON_SELECT) always toggles the menu.
     * Android Back (KEYCODE_BACK) toggles when physical gamepads are in
     * control (virtual overlay hidden), or closes an already-open menu; while
     * virtual touch controls are active and the menu is closed, Back is
     * consumed silently so edge-swipe gestures cannot pop up the menu (the
     * on-screen hamburger opens it instead). Fallback Back events synthesized
     * from unhandled gamepad buttons are ignored.
     */
    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        final int keyCode = event.getKeyCode();
        final MenuInputPolicy.MenuKey menuKey;
        if (keyCode == KeyEvent.KEYCODE_BACK) {
            menuKey = MenuInputPolicy.MenuKey.BACK;
        } else if (keyCode == KeyEvent.KEYCODE_BUTTON_SELECT) {
            menuKey = MenuInputPolicy.MenuKey.SELECT;
        } else {
            menuKey = MenuInputPolicy.MenuKey.NONE;
        }
        final boolean isMenuKey = menuKey != MenuInputPolicy.MenuKey.NONE;
        final boolean isInitialDown =
            event.getAction() == KeyEvent.ACTION_DOWN && event.getRepeatCount() == 0;
        final boolean isFallback = (event.getFlags() & KeyEvent.FLAG_FALLBACK) != 0;

        // Diagnostic: log gamepad button-downs so an unexpected Select
        // mapping (pads vary) can be identified from `adb logcat -s ssb64.keys`.
        if (isInitialDown
            && (isMenuKey
                || (event.getSource() & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD)) {
            Log.i("ssb64.keys", "keyDown code=" + keyCode
                + " (" + KeyEvent.keyCodeToString(keyCode) + ") menuKey=" + isMenuKey
                + " fallback=" + isFallback);
        }

        if (isMenuKey) {
            if (isInitialDown) {
                boolean virtualControlsActive = TouchOverlay.areVirtualControlsActive();
                boolean menuVisible = TouchOverlay.isMenuVisibleSafe();
                if (MenuInputPolicy.shouldToggleMenuForKey(
                        menuKey, true, isFallback, virtualControlsActive, menuVisible)) {
                    try {
                        TouchOverlay.toggleMenu();
                    } catch (UnsatisfiedLinkError e) {
                        // Native side not up yet (pre-SDL_main) — ignore this press.
                    }
                }
            }
            return true; // consume DOWN and UP
        }
        return super.dispatchKeyEvent(event);
    }

    @Override
    protected void onDestroy() {
        // Unregister the InputManager listener and stop the menu poller —
        // both hold strong references into this Activity's view hierarchy
        // and would leak it (and keep ticking) across recreations.
        TouchOverlay.uninstall();
        super.onDestroy();
    }
}
