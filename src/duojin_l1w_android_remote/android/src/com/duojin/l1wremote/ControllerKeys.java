package com.duojin.l1wremote;

import android.view.KeyEvent;
import java.util.HashSet;
import java.util.Set;
import java.util.function.LongConsumer;

final class ControllerKeys {
    private final Set<Long> down = new HashSet<>();
    private final Set<Long> suppressed = new HashSet<>();
    private final Set<Integer> modifierDevices = new HashSet<>();
    private int shoulder = KeyEvent.KEYCODE_UNKNOWN;
    private long shortcutGeneration;
    private boolean locked;

    synchronized void setShortcut(String binding, long generation) {
        shoulder = "L1".equals(binding) ? KeyEvent.KEYCODE_BUTTON_L1
                 : "R1".equals(binding) ? KeyEvent.KEYCODE_BUTTON_R1 : KeyEvent.KEYCODE_UNKNOWN;
        shortcutGeneration = generation;
        modifierDevices.clear();
    }

    synchronized void setLocked(boolean value) {
        locked = value;
        if (locked) {
            suppressed.addAll(down);
            modifierDevices.clear();
        }
    }

    synchronized boolean isLocked() { return locked; }

    synchronized void focusLost() {
        modifierDevices.clear();
        suppressed.addAll(down);
        down.clear();
    }

    synchronized void deviceChanged(int device) { modifierDevices.remove(device); }

    synchronized void deviceRemoved(int device) {
        modifierDevices.remove(device);
        down.removeIf(key -> (int)(key >> 32) == device);
        suppressed.removeIf(key -> (int)(key >> 32) == device);
    }

    synchronized boolean handle(int device, int code, int action, int repeats, boolean active,
                                LongConsumer toggle) {
        long key = ((long)device << 32) | (code & 0xffffffffL);
        if (action == KeyEvent.ACTION_DOWN) {
            boolean first = down.add(key) && repeats == 0;
            if (locked) {
                suppressed.add(key);
            } else if (first) {
                suppressed.remove(key);  // A fresh press after a focus change.
                if (active && device >= 0 && shoulder != KeyEvent.KEYCODE_UNKNOWN) {
                    if (code == shoulder) {
                        modifierDevices.add(device);
                        suppressed.add(key);
                    } else if (code == KeyEvent.KEYCODE_BUTTON_A && modifierDevices.contains(device)) {
                        suppressed.add(key);
                        toggle.accept(shortcutGeneration);
                    }
                }
            }
        }
        boolean consume = locked || suppressed.contains(key);
        if (action == KeyEvent.ACTION_UP) {
            down.remove(key);
            suppressed.remove(key);
            if (code == shoulder)
                modifierDevices.remove(device);
        }
        return consume;
    }
}
