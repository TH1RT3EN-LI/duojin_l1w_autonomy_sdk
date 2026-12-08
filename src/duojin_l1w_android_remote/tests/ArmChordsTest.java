package com.duojin.l1wremote;

import static android.view.KeyEvent.*;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

public final class ArmChordsTest {
    public static void main(String[] args) {
        if (!ArmChordsTest.class.desiredAssertionStatus()) throw new IllegalStateException("Use -ea");
        List<String> calls = new ArrayList<>();
        ArmChords pad = new ArmChords((stop, epoch) -> calls.add((stop ? "stop" : "zero") + epoch));
        pad.configure(5, 1);
        pad.key(KEYCODE_BUTTON_L1, ACTION_DOWN, 0);
        assert pad.key(KEYCODE_BUTTON_B, ACTION_DOWN, 0);
        assert pad.key(KEYCODE_BUTTON_B, ACTION_DOWN, 1);
        assert pad.key(KEYCODE_BUTTON_B, ACTION_UP, 0);
        pad.key(KEYCODE_BUTTON_R1, ACTION_DOWN, 0);
        pad.key(KEYCODE_BUTTON_L2, ACTION_DOWN, 0);
        assert calls.equals(Arrays.asList("zero1"));
        pad.triggers(1, 1);
        pad.key(KEYCODE_BUTTON_R2, ACTION_DOWN, 0);
        pad.triggers(0, 0);
        pad.key(KEYCODE_BUTTON_R2, ACTION_UP, 0);
        pad.key(KEYCODE_BUTTON_R2, ACTION_DOWN, 0);
        assert pad.stopHeld();
        assert pad.key(KEYCODE_BUTTON_B, ACTION_DOWN, 0);
        assert calls.equals(Arrays.asList("zero1", "stop1"));
        for (int key : new int[]{KEYCODE_BUTTON_L1, KEYCODE_BUTTON_R1, KEYCODE_BUTTON_L2, KEYCODE_BUTTON_R2})
            pad.key(key, ACTION_UP, 0);
        assert !pad.stopHeld();
        pad.key(KEYCODE_BUTTON_B, ACTION_UP, 0);
        pad.key(KEYCODE_BUTTON_R1, ACTION_DOWN, 0);
        pad.configure(6, 2);
        assert !pad.key(KEYCODE_BUTTON_B, ACTION_DOWN, 0);
        pad.reset();
        pad.key(KEYCODE_BUTTON_R1, ACTION_DOWN, 0);
        assert pad.key(KEYCODE_BUTTON_B, ACTION_DOWN, 0);
        assert calls.equals(Arrays.asList("zero1", "stop1", "zero2"));
    }
}
