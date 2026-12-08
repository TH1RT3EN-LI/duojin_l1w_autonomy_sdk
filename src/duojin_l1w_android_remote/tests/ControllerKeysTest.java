package com.duojin.l1wremote;

import static android.view.KeyEvent.*;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

// Run on a host JVM with -ea. Only Android's compile-time key constants are used.
public final class ControllerKeysTest {
    private final ControllerKeys keys = new ControllerKeys();
    private final List<Long> toggles = new ArrayList<>();

    private boolean press(int key) {
        return keys.handle(1, key, ACTION_DOWN, 0, true, toggles::add);
    }

    private boolean release(int key) {
        return keys.handle(1, key, ACTION_UP, 0, true, toggles::add);
    }

    private void exercise() {
        keys.setShortcut("L1", 1);
        assert !press(KEYCODE_BUTTON_A);
        assert press(KEYCODE_BUTTON_L1);
        assert !release(KEYCODE_BUTTON_A);  // A before the shoulder.
        assert !keys.handle(2, KEYCODE_BUTTON_A, ACTION_DOWN, 0, true, toggles::add);
        assert press(KEYCODE_BUTTON_A);
        assert keys.handle(1, KEYCODE_BUTTON_A, ACTION_DOWN, 1, true, toggles::add);
        assert release(KEYCODE_BUTTON_A);
        assert press(KEYCODE_BUTTON_A);
        assert release(KEYCODE_BUTTON_L1);
        assert release(KEYCODE_BUTTON_A);
        assert toggles.equals(Arrays.asList(1L, 1L));

        assert press(KEYCODE_BUTTON_L1);
        keys.setLocked(true);
        keys.setLocked(false);
        assert !press(KEYCODE_BUTTON_A);
        assert !release(KEYCODE_BUTTON_A);
        assert release(KEYCODE_BUTTON_L1);
        assert press(KEYCODE_BUTTON_L1);
        keys.focusLost();
        assert !press(KEYCODE_BUTTON_A);
        assert !release(KEYCODE_BUTTON_A);
        assert release(KEYCODE_BUTTON_L1);

        keys.setShortcut("R1", 2);
        assert !press(KEYCODE_BUTTON_L1);
        assert !press(KEYCODE_BUTTON_A);
        assert !release(KEYCODE_BUTTON_A);
        assert press(KEYCODE_BUTTON_R1);
        assert press(KEYCODE_BUTTON_A);
        keys.setShortcut("", 3);
        assert release(KEYCODE_BUTTON_A);
        assert !press(KEYCODE_BUTTON_A);
        assert !release(KEYCODE_BUTTON_A);
        assert release(KEYCODE_BUTTON_R1);

        keys.setShortcut("R1", 4);
        assert press(KEYCODE_BUTTON_R1);
        keys.deviceRemoved(1);
        assert !press(KEYCODE_BUTTON_A);
        assert toggles.equals(Arrays.asList(1L, 1L, 2L));
    }

    public static void main(String[] args) {
        if (!ControllerKeysTest.class.desiredAssertionStatus())
            throw new IllegalStateException("Run with -ea");
        new ControllerKeysTest().exercise();
    }
}
