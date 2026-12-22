package com.jrickey.battleship;

/**
 * Pure decision logic for Android menu-button keys and touch release bounds.
 */
final class MenuInputPolicy {
    enum MenuKey {
        NONE,
        BACK,
        SELECT
    }

    private MenuInputPolicy() {
    }

    static boolean shouldToggleMenuForKey(
            MenuKey key,
            boolean isInitialDown,
            boolean isFallback,
            boolean virtualControlsActive,
            boolean menuVisible) {
        if (key == MenuKey.NONE || !isInitialDown) {
            return false;
        }
        if (key == MenuKey.SELECT) {
            return true;
        }
        if (isFallback) {
            return false;
        }
        return !virtualControlsActive || menuVisible;
    }

    static boolean isPointInside(float x, float y, int width, int height) {
        return width > 0 && height > 0 && x >= 0f && x < width && y >= 0f && y < height;
    }
}
