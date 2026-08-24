package com.duojin.l1wremote;

import android.Manifest;
import android.content.Context;
import android.content.pm.ActivityInfo;
import android.content.pm.PackageManager;
import android.hardware.input.InputManager;
import android.net.wifi.WifiInfo;
import android.net.wifi.WifiManager;
import android.net.TrafficStats;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowManager;

import org.qtproject.qt.android.bindings.QtActivity;

public class GameActivity extends QtActivity implements InputManager.InputDeviceListener {
    private static final int LOCATION_PERMISSION_REQUEST = 41;
    private static final long GAMEPAD_POLL_MS = 100;
    private final Handler signalHandler = new Handler(Looper.getMainLooper());
    private InputManager inputManager;
    private int activeControllerId = -1;
    private boolean inputActive = false;
    private boolean gamepadConnected = false;
    private float leftX = 0.0f;
    private float leftY = 0.0f;
    private float rightX = 0.0f;
    private float rightY = 0.0f;
    private boolean leftShoulderPressed = false;
    private boolean rightShoulderPressed = false;
    private boolean leftTriggerKeyPressed = false;
    private boolean rightTriggerKeyPressed = false;
    private boolean leftTriggerAxisPressed = false;
    private boolean rightTriggerAxisPressed = false;
    private boolean valveCombinationLatched = false;
    private int navigationHatAction = 0;
    private long previousRxBytes = -1L;
    private long previousRxTimestamp = -1L;

    private static native void nativeWifiSignal(
        String ssid, int rssi, int percent, boolean connected, double downloadKbps);
    private static native void nativeGamepadState(
        float leftX, float leftY, float rightX, float rightY, boolean connected);
    private static native void nativeNavigationStep(int direction);
    private static native void nativeNavigationDrawerStep(int direction);
    private static native void nativeValveToggleRequested();

    private final Runnable signalPoll = new Runnable() {
        @Override
        public void run() {
            updateWifiSignal();
            signalHandler.postDelayed(this, 1000);
        }
    };

    private final Runnable gamepadPoll = new Runnable() {
        @Override
        public void run() {
            final int previousControllerId = activeControllerId;
            final boolean wasConnected = gamepadConnected;
            refreshControllerPresence();
            // Presence polling must never make an old non-zero axis sample look
            // fresh. Only real MotionEvents are allowed to refresh motion.
            if (previousControllerId != activeControllerId
                    || wasConnected != gamepadConnected) {
                publishGamepadState();
            }
            signalHandler.postDelayed(this, GAMEPAD_POLL_MS);
        }
    };

    @Override
    public void onCreate(Bundle savedInstanceState) {
        setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_LANDSCAPE);
        super.onCreate(savedInstanceState);
        inputManager = (InputManager)getSystemService(Context.INPUT_SERVICE);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        enterImmersiveMode();
        if (android.os.Build.VERSION.SDK_INT >= 23
                && checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION)
                   != PackageManager.PERMISSION_GRANTED) {
            requestPermissions(
                new String[] {Manifest.permission.ACCESS_FINE_LOCATION},
                LOCATION_PERMISSION_REQUEST);
        }
    }

    @Override
    protected void onResume() {
        super.onResume();
        inputActive = true;
        clearAxes();
        clearButtons();
        navigationHatAction = 0;
        if (inputManager != null)
            inputManager.registerInputDeviceListener(this, signalHandler);
        refreshControllerPresence();
        signalHandler.removeCallbacks(signalPoll);
        signalHandler.removeCallbacks(gamepadPoll);
        signalHandler.post(signalPoll);
        signalHandler.post(gamepadPoll);
        enterImmersiveMode();
    }

    @Override
    protected void onPause() {
        signalHandler.removeCallbacks(signalPoll);
        signalHandler.removeCallbacks(gamepadPoll);
        if (inputManager != null)
            inputManager.unregisterInputDeviceListener(this);
        inputActive = false;
        clearAxes();
        clearButtons();
        navigationHatAction = 0;
        publishGamepadState();
        super.onPause();
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        inputActive = hasFocus;
        clearAxes();
        clearButtons();
        navigationHatAction = 0;
        publishGamepadState();
        if (hasFocus)
            enterImmersiveMode();
    }

    @Override
    public boolean dispatchGenericMotionEvent(MotionEvent event) {
        if (event != null
                && event.getAction() == MotionEvent.ACTION_MOVE
                && isControllerMotionSource(event.getSource())) {
            InputDevice device = event.getDevice();
            if (device != null) {
                activeControllerId = device.getId();
                gamepadConnected = true;
                handleNavigationHat(event, device);
                leftX = centeredAxis(event, device, MotionEvent.AXIS_X);
                leftY = centeredAxis(event, device, MotionEvent.AXIS_Y);

                int horizontalAxis = MotionEvent.AXIS_Z;
                int verticalAxis = MotionEvent.AXIS_RZ;
                if (!isCenteredAxis(device, horizontalAxis, event.getSource())
                        || !isCenteredAxis(device, verticalAxis, event.getSource())) {
                    horizontalAxis = MotionEvent.AXIS_RX;
                    verticalAxis = MotionEvent.AXIS_RY;
                }
                rightX = centeredAxis(event, device, horizontalAxis);
                rightY = centeredAxis(event, device, verticalAxis);
                updateTriggerAxes(event, device);
                maybeRequestValveToggle();
                publishGamepadState();
                return true;
            }
        }
        return super.dispatchGenericMotionEvent(event);
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        if (event != null) {
            boolean pressed = event.getAction() == KeyEvent.ACTION_DOWN;
            boolean handled = true;
            switch (event.getKeyCode()) {
            case KeyEvent.KEYCODE_BUTTON_L1:
                leftShoulderPressed = pressed;
                break;
            case KeyEvent.KEYCODE_BUTTON_R1:
                rightShoulderPressed = pressed;
                break;
            case KeyEvent.KEYCODE_BUTTON_L2:
                leftTriggerKeyPressed = pressed;
                break;
            case KeyEvent.KEYCODE_BUTTON_R2:
                rightTriggerKeyPressed = pressed;
                break;
            default:
                handled = false;
                break;
            }
            if (handled) {
                maybeRequestValveToggle();
                return true;
            }
        }
        return super.dispatchKeyEvent(event);
    }

    @Override
    public void onInputDeviceAdded(int deviceId) {
        refreshControllerPresence();
        publishGamepadState();
    }

    @Override
    public void onInputDeviceRemoved(int deviceId) {
        if (deviceId == activeControllerId) {
            activeControllerId = -1;
            clearButtons();
        }
        refreshControllerPresence();
        publishGamepadState();
    }

    @Override
    public void onInputDeviceChanged(int deviceId) {
        if (deviceId == activeControllerId)
            clearAxes();
        refreshControllerPresence();
        publishGamepadState();
    }

    private void updateWifiSignal() {
        WifiManager manager = (WifiManager)getApplicationContext()
            .getSystemService(Context.WIFI_SERVICE);
        if (manager == null || !manager.isWifiEnabled()) {
            resetWifiTrafficSample();
            nativeWifiSignal("", -127, 0, false, 0.0);
            return;
        }
        WifiInfo info = manager.getConnectionInfo();
        if (info == null || info.getNetworkId() < 0) {
            resetWifiTrafficSample();
            nativeWifiSignal("", -127, 0, false, 0.0);
            return;
        }
        String ssid = info.getSSID();
        if (ssid == null || WifiManager.UNKNOWN_SSID.equals(ssid))
            ssid = "";
        else if (ssid.length() >= 2 && ssid.startsWith("\"") && ssid.endsWith("\""))
            ssid = ssid.substring(1, ssid.length() - 1);
        int rssi = info.getRssi();
        int percent = WifiManager.calculateSignalLevel(rssi, 101);
        long now = android.os.SystemClock.elapsedRealtime();
        long rxBytes = TrafficStats.getTotalRxBytes();
        double downloadKbps = 0.0;
        if (rxBytes >= 0 && previousRxBytes >= 0 && now > previousRxTimestamp) {
            downloadKbps = Math.max(0.0,
                (rxBytes - previousRxBytes) * 8.0 / (now - previousRxTimestamp));
        }
        previousRxBytes = rxBytes;
        previousRxTimestamp = now;
        nativeWifiSignal(ssid, rssi, percent, true, downloadKbps);
    }

    private void resetWifiTrafficSample() {
        previousRxBytes = -1L;
        previousRxTimestamp = -1L;
    }

    private void refreshControllerPresence() {
        int selectedId = -1;
        for (int deviceId : InputDevice.getDeviceIds()) {
            InputDevice device = InputDevice.getDevice(deviceId);
            if (device == null || !isJoystick(device))
                continue;
            if (deviceId == activeControllerId) {
                selectedId = deviceId;
                break;
            }
            if (selectedId < 0)
                selectedId = deviceId;
        }

        boolean connected = selectedId >= 0;
        if (!connected || selectedId != activeControllerId) {
            clearAxes();
            clearButtons();
        }
        activeControllerId = selectedId;
        gamepadConnected = connected;
    }

    private static boolean isJoystick(InputDevice device) {
        return (device.getSources() & InputDevice.SOURCE_JOYSTICK)
               == InputDevice.SOURCE_JOYSTICK;
    }

    private void handleNavigationHat(MotionEvent event, InputDevice device) {
        if (!hasAxis(device, MotionEvent.AXIS_HAT_X)
                && !hasAxis(device, MotionEvent.AXIS_HAT_Y)) {
            return;
        }

        float hatX = event.getAxisValue(MotionEvent.AXIS_HAT_X);
        float hatY = event.getAxisValue(MotionEvent.AXIS_HAT_Y);
        int action = 0;
        if (hatX < -0.5f)
            action = -2;
        else if (hatX > 0.5f)
            action = 2;
        else if (hatY < -0.5f)
            action = -1;
        else if (hatY > 0.5f)
            action = 1;

        if (action != 0 && action != navigationHatAction) {
            if (Math.abs(action) == 2)
                nativeNavigationDrawerStep(action < 0 ? -1 : 1);
            else
                nativeNavigationStep(action);
        }
        navigationHatAction = action;
    }

    private static boolean hasAxis(InputDevice device, int axis) {
        return device.getMotionRange(axis) != null;
    }

    private static boolean isControllerMotionSource(int source) {
        return (source & InputDevice.SOURCE_DPAD) == InputDevice.SOURCE_DPAD
            || (source & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD
            || (source & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK;
    }

    private void updateTriggerAxes(MotionEvent event, InputDevice device) {
        if (hasAxis(device, MotionEvent.AXIS_LTRIGGER))
            leftTriggerAxisPressed = event.getAxisValue(MotionEvent.AXIS_LTRIGGER) > 0.5f;
        else if (hasAxis(device, MotionEvent.AXIS_BRAKE))
            leftTriggerAxisPressed = event.getAxisValue(MotionEvent.AXIS_BRAKE) > 0.5f;
        if (hasAxis(device, MotionEvent.AXIS_RTRIGGER))
            rightTriggerAxisPressed = event.getAxisValue(MotionEvent.AXIS_RTRIGGER) > 0.5f;
        else if (hasAxis(device, MotionEvent.AXIS_GAS))
            rightTriggerAxisPressed = event.getAxisValue(MotionEvent.AXIS_GAS) > 0.5f;
    }

    private void maybeRequestValveToggle() {
        boolean combinationPressed = inputActive
            && leftShoulderPressed && rightShoulderPressed
            && (leftTriggerKeyPressed || leftTriggerAxisPressed)
            && (rightTriggerKeyPressed || rightTriggerAxisPressed);
        if (combinationPressed && !valveCombinationLatched) {
            valveCombinationLatched = true;
            nativeValveToggleRequested();
        } else if (!combinationPressed) {
            valveCombinationLatched = false;
        }
    }

    private static boolean isCenteredAxis(InputDevice device, int axis, int source) {
        InputDevice.MotionRange range = device.getMotionRange(axis, source);
        return range != null && range.getMin() < -0.25f && range.getMax() > 0.25f;
    }

    private static float centeredAxis(MotionEvent event, InputDevice device, int axis) {
        InputDevice.MotionRange range = device.getMotionRange(axis, event.getSource());
        if (range == null)
            return 0.0f;

        float center = (range.getMin() + range.getMax()) * 0.5f;
        float raw = event.getAxisValue(axis) - center;
        float span = raw >= 0.0f ? range.getMax() - center : center - range.getMin();
        if (span <= 0.0001f)
            return 0.0f;

        float value = Math.max(-1.0f, Math.min(1.0f, raw / span));
        // The Retroid left stick can settle a few percent away from its reported
        // center after a lateral release. Keep the center decisively neutral so
        // a tiny residual cannot continuously renew a sideways motion lease.
        float deadZone = Math.min(0.95f, Math.max(0.12f, range.getFlat() / span));
        if (Math.abs(value) <= deadZone)
            return 0.0f;
        float magnitude = (Math.abs(value) - deadZone) / (1.0f - deadZone);
        return Math.copySign(Math.min(1.0f, magnitude), value);
    }

    private void clearAxes() {
        leftX = 0.0f;
        leftY = 0.0f;
        rightX = 0.0f;
        rightY = 0.0f;
    }

    private void clearButtons() {
        leftShoulderPressed = false;
        rightShoulderPressed = false;
        leftTriggerKeyPressed = false;
        rightTriggerKeyPressed = false;
        leftTriggerAxisPressed = false;
        rightTriggerAxisPressed = false;
        valveCombinationLatched = false;
    }

    private void publishGamepadState() {
        boolean enabled = inputActive && gamepadConnected;
        nativeGamepadState(
            enabled ? leftX : 0.0f,
            enabled ? leftY : 0.0f,
            enabled ? rightX : 0.0f,
            enabled ? rightY : 0.0f,
            enabled);
    }

    private void enterImmersiveMode() {
        getWindow().getDecorView().setSystemUiVisibility(
            View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                | View.SYSTEM_UI_FLAG_FULLSCREEN
                | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
    }
}
