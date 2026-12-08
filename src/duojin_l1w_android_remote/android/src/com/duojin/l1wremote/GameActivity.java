package com.duojin.l1wremote;

import android.Manifest;
import android.content.Context;
import android.content.pm.ActivityInfo;
import android.content.pm.PackageManager;
import android.hardware.input.InputManager;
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
import java.lang.ref.WeakReference;
import java.util.ArrayList;

public class GameActivity extends QtActivity implements InputManager.InputDeviceListener {
    private static WeakReference<GameActivity> current = new WeakReference<>(null);
    static GameActivity currentActivity() { return current.get(); }
    private static final int LOCATION_PERMISSION_REQUEST = 41;
    private static final long GAMEPAD_POLL_MS = 100;
    private final Handler signalHandler = new Handler(Looper.getMainLooper());
    private DogHotspot hotspot;
    private InputManager inputManager;
    private int activeControllerId = -1;
    private boolean inputActive = false;
    private boolean gamepadConnected = false;
    private final ControllerKeys controllerKeys = new ControllerKeys();
    private float leftX = 0.0f;
    private float leftY = 0.0f;
    private float rightX = 0.0f;
    private float rightY = 0.0f;
    private int navigationHatAction = 0;
    private long previousRxBytes = -1L;
    private long previousRxTimestamp = -1L;

    private static native void nativeWifiSignal(
        String ssid, int rssi, int percent, boolean connected, double downloadKbps,
        String hotspotStatus, String targetSsid);
    private static native void nativeGamepadState(
        float leftX, float leftY, float rightX, float rightY, boolean connected,
        boolean realSample);
    private static native void nativeNavigationStep(int direction);
    private static native void nativeNavigationDrawerStep(int direction);
    private static native void nativeShoulderA(long generation);

    private final ArmChords armChords = new ArmChords(GameActivity::nativeArmChord);
    private static native void nativeArmChord(boolean stop, long generation);
    public static void setArmChords(int binding, long generation) {
        GameActivity a = currentActivity();
        if (a != null) a.armChords.configure(binding, generation);
    }

    private static native void nativeJogShoulder(boolean down, long generation);
    private int jogKey = KeyEvent.KEYCODE_UNKNOWN;
    private long jogGeneration;

    public static void setJogShoulder(boolean enabled, boolean left, long generation) {
        GameActivity a = currentActivity();
        if (a != null) synchronized (a) {
            a.jogKey = enabled ? (left ? KeyEvent.KEYCODE_BUTTON_L1 : KeyEvent.KEYCODE_BUTTON_R1)
                               : KeyEvent.KEYCODE_UNKNOWN;
            a.jogGeneration = generation;
        }
    }

    private synchronized boolean handleJogKey(KeyEvent event) {
        if (jogKey == KeyEvent.KEYCODE_UNKNOWN || event.getKeyCode() != jogKey
                || event.getDeviceId() != activeControllerId || !inputActive || controllerKeys.isLocked())
            return false;
        if (event.getAction() == KeyEvent.ACTION_UP || (event.getAction() == KeyEvent.ACTION_DOWN
                && event.getRepeatCount() == 0))
            nativeJogShoulder(event.getAction() == KeyEvent.ACTION_DOWN, jogGeneration);
        return true;
    }

    public static void setShoulderAShortcut(String binding, long generation) {
        GameActivity activity = currentActivity();
        if (activity != null)
            activity.controllerKeys.setShortcut(binding, generation);
    }

    public static void setControllerInputLocked(boolean locked) {
        GameActivity activity = currentActivity();
        if (activity != null)
            activity.controllerKeys.setLocked(locked);
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        if (event != null && inputActive && event.getDeviceId() == activeControllerId
                && isControllerKey(event) && armChords.key(event.getKeyCode(), event.getAction(), event.getRepeatCount()))
            return true;
        if (event != null && isControllerKey(event) && handleJogKey(event)) return true;
        if (event != null && isControllerKey(event)
                && controllerKeys.handle(event.getDeviceId(), event.getKeyCode(), event.getAction(),
                        event.getRepeatCount(), inputActive, generation -> { if (!armChords.stopHeld()) nativeShoulderA(generation); }))
            return true;
        return super.dispatchKeyEvent(event);
    }

    private static boolean isControllerKey(KeyEvent event) {
        int sources = event.getSource();
        InputDevice device = event.getDevice();
        if (device != null)
            sources |= device.getSources();
        return (sources & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD
            || (sources & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK
            || (sources & InputDevice.SOURCE_DPAD) == InputDevice.SOURCE_DPAD;
    }

    private final Runnable signalPoll = new Runnable() {
        @Override
        public void run() {
            hotspot.tick();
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
            // Presence changes invalidate input. Polling attachment must not
            // fabricate axis samples; unchanged Android axes need no heartbeat.
            if (previousControllerId != activeControllerId
                    || wasConnected != gamepadConnected) {
                publishGamepadState(false);
            }
            signalHandler.postDelayed(this, GAMEPAD_POLL_MS);
        }
    };

    @Override
    public void onCreate(Bundle savedInstanceState) {
        setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_LANDSCAPE);
        super.onCreate(savedInstanceState);
        current = new WeakReference<>(this);
        inputManager = (InputManager)getSystemService(Context.INPUT_SERVICE);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        enterImmersiveMode();
        hotspot = new DogHotspot(this, signalHandler);
        requestWifiPermissions();
    }

    void requestWifiPermissions() {
        ArrayList<String> missing = new ArrayList<>();
        if (checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION) != PackageManager.PERMISSION_GRANTED) {
            missing.add(Manifest.permission.ACCESS_COARSE_LOCATION);
            missing.add(Manifest.permission.ACCESS_FINE_LOCATION);
        }
        if (android.os.Build.VERSION.SDK_INT >= 33 && hotspot.enabled()
                && checkSelfPermission(Manifest.permission.NEARBY_WIFI_DEVICES) != PackageManager.PERMISSION_GRANTED)
            missing.add(Manifest.permission.NEARBY_WIFI_DEVICES);
        if (!missing.isEmpty())
            requestPermissions(missing.toArray(new String[0]), LOCATION_PERMISSION_REQUEST);
    }

    public static void configureDogHotspot() {
        GameActivity activity = currentActivity();
        if (activity != null)
            activity.runOnUiThread(() -> activity.hotspot.showSettings());
    }

    @Override
    protected void onStop() {
        hotspot.stop();
        super.onStop();
    }

    @Override
    protected void onResume() {
        super.onResume();
        hotspot.resume();
        inputActive = true;
        clearAxes();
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
        armChords.reset();
        controllerKeys.focusLost();
        clearAxes();
        navigationHatAction = 0;
        publishGamepadState(false);
        super.onPause();
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        inputActive = hasFocus;
        if (!hasFocus) armChords.reset();
        if (!hasFocus)
            controllerKeys.focusLost();
        clearAxes();
        navigationHatAction = 0;
        publishGamepadState(false);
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
                if (activeControllerId != device.getId()) {
                    clearAxes();
                    armChords.reset();
                    activeControllerId = device.getId();
                    gamepadConnected = true;
                    publishGamepadState(false);
                }
                activeControllerId = device.getId();
                gamepadConnected = true;
                if (inputActive) {
                    armChords.triggers(Math.max(event.getAxisValue(MotionEvent.AXIS_LTRIGGER),
                                                event.getAxisValue(MotionEvent.AXIS_BRAKE)),
                                       Math.max(event.getAxisValue(MotionEvent.AXIS_RTRIGGER),
                                                event.getAxisValue(MotionEvent.AXIS_GAS)));
                }
                handleNavigationHat(event, device);
                if (!isCenteredAxis(device, MotionEvent.AXIS_X, event.getSource())
                        || !isCenteredAxis(device, MotionEvent.AXIS_Y, event.getSource())) {
                    return true;
                }
                leftX = centeredAxis(event, device, MotionEvent.AXIS_X);
                leftY = centeredAxis(event, device, MotionEvent.AXIS_Y);

                int horizontalAxis = MotionEvent.AXIS_Z;
                int verticalAxis = MotionEvent.AXIS_RZ;
                if (!isCenteredAxis(device, horizontalAxis, event.getSource())
                        || !isCenteredAxis(device, verticalAxis, event.getSource())) {
                    horizontalAxis = MotionEvent.AXIS_RX;
                    verticalAxis = MotionEvent.AXIS_RY;
                }
                if (!isCenteredAxis(device, horizontalAxis, event.getSource())
                        || !isCenteredAxis(device, verticalAxis, event.getSource())) {
                    return true;
                }
                rightX = centeredAxis(event, device, horizontalAxis);
                rightY = centeredAxis(event, device, verticalAxis);
                publishGamepadState(true);
                return true;
            }
        }
        return super.dispatchGenericMotionEvent(event);
    }

    @Override
    public void onInputDeviceAdded(int deviceId) {
        refreshControllerPresence();
        publishGamepadState(false);
    }

    @Override
    public void onInputDeviceRemoved(int deviceId) {
        controllerKeys.deviceRemoved(deviceId);
        if (deviceId == activeControllerId) {
            armChords.reset();
            activeControllerId = -1;
        }
        refreshControllerPresence();
        publishGamepadState(false);
    }

    @Override
    public void onInputDeviceChanged(int deviceId) {
        controllerKeys.deviceChanged(deviceId);
        if (deviceId == activeControllerId) armChords.reset();
        if (deviceId == activeControllerId)
            clearAxes();
        refreshControllerPresence();
        publishGamepadState(false);
    }

    private void updateWifiSignal() {
        WifiStatus signal = hotspot.signal();
        if (!signal.connected) {
            resetWifiTrafficSample();
            nativeWifiSignal("", WifiStatus.UNKNOWN_RSSI, 0, false, 0.0, hotspot.status(), hotspot.ssid());
            return;
        }
        int percent = WifiManager.calculateSignalLevel(signal.rssi, 101);
        long now = android.os.SystemClock.elapsedRealtime();
        long rxBytes = TrafficStats.getTotalRxBytes();
        double downloadKbps = 0.0;
        if (rxBytes >= 0 && previousRxBytes >= 0 && now > previousRxTimestamp) {
            downloadKbps = Math.max(0.0,
                (rxBytes - previousRxBytes) * 8.0 / (now - previousRxTimestamp));
        }
        previousRxBytes = rxBytes;
        previousRxTimestamp = now;
        nativeWifiSignal(signal.ssid, signal.rssi, percent, true, downloadKbps, hotspot.status(), hotspot.ssid());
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
            armChords.reset();
            clearAxes();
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

        if (action != 0 && action != navigationHatAction && !controllerKeys.isLocked()) {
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

    private void publishGamepadState(boolean realSample) {
        boolean enabled = inputActive && gamepadConnected;
        nativeGamepadState(
            enabled ? leftX : 0.0f,
            enabled ? leftY : 0.0f,
            enabled ? rightX : 0.0f,
            enabled ? rightY : 0.0f,
            enabled, enabled && realSample);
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
