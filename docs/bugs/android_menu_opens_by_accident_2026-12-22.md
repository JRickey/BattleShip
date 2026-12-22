# Android: the port menu opens by accident during a match

**Date:** 2026-12-22
**Status:** FIXED (port + Android Java; the Escape part is in libultraship). Needs on-device verify.

## Root cause

Three separate paths open the menu:

1. **Back gesture.** `BattleShipActivity.dispatchKeyEvent` toggled the menu on every `KEYCODE_BACK`. The touch controls sit at the screen edges and did not reserve them, so a swipe near the stick or the right-side buttons became a system Back.
2. **Menu button release.** The on-screen menu button toggled on `ACTION_UP` wherever the finger was, so touching it and sliding onto the stick opened the menu.
3. **Gamepad B as Escape.** `port.cpp` initialized the game controller subsystem before `osContInit` turned HIDAPI off. When HIDAPI claims a pad, SDL's Android joystick driver ignores it and `Android_OnPadDown` falls back to the keyboard, where B is `SDL_SCANCODE_ESCAPE`, a menu key in `Gui::DrawMenu`.

## Fix

- `MenuInputPolicy` decides when a key toggles the menu. While the touch controls are active, Back only closes an open menu. With a gamepad it still toggles, and Select always does. Back events with `FLAG_FALLBACK` are ignored.
- The menu button toggles only when the finger lifts inside it.
- The gameplay layer reserves the left and right edges with `setSystemGestureExclusionRects` (API 29+, up to 200dp per edge).
- `SDL_HINT_JOYSTICK_HIDAPI` is set to 0 before the early `SDL_INIT_GAMECONTROLLER`.
- libultraship ignores Escape as a menu key on Android, for pads SDL does not own yet (reconnects, unknown models).
