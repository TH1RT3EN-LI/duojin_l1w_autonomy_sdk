package com.duojin.l1wremote;

import static android.view.KeyEvent.*;

// One instance follows the active pad. Analog and digital trigger reports can overlap.
final class ArmChords {
    interface Listener { void request(boolean stop, long generation); }
    private final Listener listener;
    private int digital, analog, blocked, binding;
    private boolean stopLatched, bDown, consumeB;
    private long generation;

    ArmChords(Listener listener) { this.listener = listener; }

    synchronized void configure(int value, long epoch) {
        binding = value;
        generation = epoch;
        blocked = digital | analog;
    }

    synchronized void reset() {
        digital = analog = blocked = 0;
        stopLatched = bDown = consumeB = false;
    }

    synchronized boolean stopHeld() { return stopLatched; }

    private void updated() {
        int held = digital | analog;
        blocked &= held;
        if (held == 0) stopLatched = false;
        if (held == 15 && blocked == 0 && !stopLatched && (binding & 4) != 0) {
            stopLatched = true;
            listener.request(true, generation);
        }
    }

    synchronized void triggers(float left, float right) {
        analog = trigger(left, 4) | trigger(right, 8);
        updated();
    }

    private int trigger(float pressure, int bit) {
        return pressure >= 0.75f || ((analog & bit) != 0 && pressure > 0.35f) ? bit : 0;
    }

    synchronized boolean key(int code, int action, int repeat) {
        boolean press = action == ACTION_DOWN;
        if (!press && action != ACTION_UP) return false;
        int bit;
        switch (code) {
        case KEYCODE_BUTTON_L1: bit = 1; break;
        case KEYCODE_BUTTON_R1: bit = 2; break;
        case KEYCODE_BUTTON_L2: bit = 4; break;
        case KEYCODE_BUTTON_R2: bit = 8; break;
        case KEYCODE_BUTTON_B:
            if (press && !bDown && repeat == 0) {
                int modifier = binding & 3;
                boolean zero = modifier != 0 && (digital | analog) == modifier && blocked == 0;
                consumeB = stopLatched || zero;
                if (zero && !stopLatched) listener.request(false, generation);
            }
            bDown = press;
            boolean consumed = consumeB;
            if (!press) consumeB = false;
            return consumed;
        default: return false;
        }
        if (repeat == 0) {
            digital = press ? digital | bit : digital & ~bit;
            updated();
        }
        return false; // Jog and gripper still observe the shoulder's press and release.
    }
}
