package com.duojin.l1wremote;

import android.Manifest;
import android.app.AlertDialog;
import android.content.Context;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.location.LocationManager;
import android.net.ConnectivityManager;
import android.net.MacAddress;
import android.net.Network;
import android.net.NetworkCapabilities;
import android.net.NetworkRequest;
import android.net.wifi.ScanResult;
import android.net.wifi.WifiInfo;
import android.net.wifi.WifiManager;
import android.net.wifi.WifiNetworkSpecifier;
import android.os.Build;
import android.os.Handler;
import android.os.SystemClock;
import android.text.InputType;
import android.view.View;
import android.view.inputmethod.EditorInfo;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ScrollView;

import java.nio.charset.StandardCharsets;

// The activity, its foreground Wi-Fi poll and these network callbacks all use the main looper.
final class DogHotspot {
    private final GameActivity activity;
    private final Handler handler;
    private final SharedPreferences settings;
    private final ConnectivityManager connectivity;
    private final WifiManager wifi;
    private ConnectivityManager.NetworkCallback request;
    private Network bound;
    private boolean foreground;
    private boolean waitForUser;
    private long retryAfter;
    private long nextScan;
    private String status = "";

    DogHotspot(GameActivity activity, Handler handler) {
        this.activity = activity;
        this.handler = handler;
        settings = activity.getSharedPreferences("dog_hotspot", Context.MODE_PRIVATE);
        connectivity = activity.getSystemService(ConnectivityManager.class);
        wifi = activity.getApplicationContext().getSystemService(WifiManager.class);
    }

    boolean enabled() { return settings.getBoolean("enabled", false); }
    String ssid() { return settings.getString("ssid", "XG03-64T041"); }
    String status() { return status; }

    WifiStatus signal() {
        return WifiStatus.read(connectivity, wifi, bound, ssid());
    }

    void resume() {
        foreground = true;
    }

    void stop() {
        foreground = false;
        waitForUser = false;
        retryAfter = 0;
        release();
    }

    private void release() {
        if (bound != null) {
            if (bound.equals(connectivity.getBoundNetworkForProcess()))
                connectivity.bindProcessToNetwork(null);
            bound = null;
        }
        ConnectivityManager.NetworkCallback previous = request;
        request = null;
        if (previous != null)
            connectivity.unregisterNetworkCallback(previous);
    }

    private WifiNetworkSpecifier specifier(String name, String password, String bssid) {
        WifiNetworkSpecifier.Builder builder = new WifiNetworkSpecifier.Builder().setSsid(name);
        if (!password.isEmpty())
            builder.setWpa2Passphrase(password);
        if (!bssid.isEmpty())
            builder.setBssid(MacAddress.fromString(bssid));
        return builder.build();
    }

    private boolean waitingForAccessPoint(String name, String bssid) {
        if (bssid.isEmpty() || activity.checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION)
                != PackageManager.PERMISSION_GRANTED || !activity.getSystemService(LocationManager.class).isLocationEnabled())
            return false;
        long now = SystemClock.elapsedRealtime();
        WifiInfo current = wifi.getConnectionInfo();
        if (current != null && bssid.equalsIgnoreCase(current.getBSSID()))
            return false;
        for (ScanResult ap : wifi.getScanResults()) {
            long age = now - ap.timestamp / 1000;
            if (age >= 0 && age < 30000 && bssid.equalsIgnoreCase(ap.BSSID) && name.equals(ap.SSID))
                return false;
        }
        if (now >= nextScan) {
            wifi.startScan();
            nextScan = now + 35000;
        }
        // Wait for a later scan if the dog is still starting. A manual setup can
        // always issue a fresh SSID-only request, including for replacement hardware.
        status = "正在等待热点 " + name;
        retryAfter = now + 3000;
        return true;
    }

    // onUnavailable covers refusal as well as failure. Allow an explicit retry or a new
    // foreground session without reopening the system picker after a user dismissed it.
    void tick() {
        if (!foreground || request != null || waitForUser || SystemClock.elapsedRealtime() < retryAfter)
            return;
        if (!enabled()) {
            status = "自动连接已关闭";
            return;
        }
        if (!wifi.isWifiEnabled()) {
            status = "请先打开掌机 Wi-Fi";
            return;
        }
        boolean nearbyPermission = Build.VERSION.SDK_INT >= 33;
        String permission = nearbyPermission ? Manifest.permission.NEARBY_WIFI_DEVICES
                                             : Manifest.permission.ACCESS_FINE_LOCATION;
        if (activity.checkSelfPermission(permission) != PackageManager.PERMISSION_GRANTED) {
            status = nearbyPermission ? "请允许访问附近设备" : "请允许 DPilot 使用精确位置";
            return;
        }
        if (!nearbyPermission && !activity.getSystemService(LocationManager.class).isLocationEnabled()) {
            status = "请打开掌机系统定位以连接热点";
            return;
        }

        final String name = ssid();
        try {
            String bssid = settings.getString("bssid", "");
            if (waitingForAccessPoint(name, bssid))
                return;
            NetworkRequest networkRequest = new NetworkRequest.Builder()
                .addTransportType(NetworkCapabilities.TRANSPORT_WIFI)
                .removeCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET)
                .setNetworkSpecifier(specifier(name, settings.getString("password", ""), bssid))
                .build();
            ConnectivityManager.NetworkCallback callback = new ConnectivityManager.NetworkCallback() {
                @Override public void onAvailable(Network network) {
                    if (request != this) return;
                    if (!connectivity.bindProcessToNetwork(network)) {
                        release();
                        status = "热点路由失败，正在重试";
                        retryAfter = SystemClock.elapsedRealtime() + 3000;
                        return;
                    }
                    bound = network;
                    status = "已连接热点 " + name;
                    rememberAccessPoint(name, wifi.getConnectionInfo());
                }

                @Override public void onCapabilitiesChanged(Network network, NetworkCapabilities caps) {
                    if (request == this && network.equals(bound) && caps.getTransportInfo() instanceof WifiInfo) {
                        rememberAccessPoint(name, (WifiInfo)caps.getTransportInfo());
                    }
                }

                @Override public void onLost(Network network) {
                    if (request != this || !network.equals(bound)) return;
                    release();
                    status = "热点已断开，正在重连";
                    retryAfter = SystemClock.elapsedRealtime() + 2000;
                }

                @Override public void onUnavailable() {
                    if (request != this) return;
                    request = null; // Android has already released the timed-out or rejected request.
                    waitForUser = true;
                    status = "热点未连上，可在热点设置中重试";
                }
            };
            connectivity.requestNetwork(networkRequest, callback, handler, 60000);
            request = callback;
            status = "正在连接 " + name;
        } catch (IllegalArgumentException | SecurityException | IllegalStateException error) {
            waitForUser = true;
            status = "无法请求热点，请检查系统权限和热点设置";
        }
    }

    private void rememberAccessPoint(String name, WifiInfo info) {
        // Android 11 can reuse approval for a specific AP. Only remember an actual
        // BSSID reported for the requested SSID, never Android's redacted identifier.
        if (info == null || !("\"" + name + "\"").equals(info.getSSID())) return;
        String bssid = info.getBSSID();
        if (bssid != null && !bssid.equals("02:00:00:00:00:00")
                && !bssid.equals(settings.getString("bssid", "")))
            settings.edit().putString("bssid", bssid).apply();
    }

    void showSettings() {
        LinearLayout form = new LinearLayout(activity);
        form.setOrientation(LinearLayout.VERTICAL);
        int pad = Math.round(16 * activity.getResources().getDisplayMetrics().density);
        form.setPadding(pad, 0, pad, 0);
        EditText name = field(form, "热点名称（SSID）", ssid(), InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        EditText password = field(form, "WPA2 密码（开放热点留空）", settings.getString("password", ""),
                                  InputType.TYPE_TEXT_VARIATION_PASSWORD);
        ScrollView scroll = new ScrollView(activity);
        scroll.addView(form);
        AlertDialog.Builder builder = new AlertDialog.Builder(activity)
            .setTitle("自动连接狗的热点")
            .setView(scroll)
            .setNegativeButton("取消", null)
            .setPositiveButton("保存并连接", null);
        if (enabled())
            builder.setNeutralButton("关闭自动连接", (dialog, which) -> {
                settings.edit().putBoolean("enabled", false).apply();
                release();
                waitForUser = false;
                status = "自动连接已关闭";
            });
        AlertDialog dialog = builder.show();
        dialog.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener(view -> {
            String target = name.getText().toString();
            String key = password.getText().toString();
            if (target.isEmpty() || target.getBytes(StandardCharsets.UTF_8).length > 32) {
                name.setError("请输入 1–32 字节的热点名称");
                return;
            }
            if (!key.isEmpty() && (key.length() < 8 || key.length() > 63 || !key.matches("[ -~]+"))) {
                password.setError("WPA2 密码需要 8–63 个可打印 ASCII 字符");
                return;
            }
            // Explicit setup also allows replacement hardware with the same SSID to pair.
            settings.edit().putBoolean("enabled", true).putString("ssid", target)
                    .putString("password", key).remove("bssid").apply();
            release();
            waitForUser = false;
            retryAfter = 0;
            dialog.dismiss();
            activity.requestWifiPermissions();
            tick();
        });
    }

    private EditText field(LinearLayout form, String hint, String value, int variation) {
        EditText input = new EditText(activity);
        input.setSingleLine(true);
        input.setInputType(InputType.TYPE_CLASS_TEXT | variation);
        input.setImeOptions(EditorInfo.IME_FLAG_NO_EXTRACT_UI | EditorInfo.IME_ACTION_DONE);
        input.setImportantForAutofill(View.IMPORTANT_FOR_AUTOFILL_NO);
        input.setSaveEnabled(false);
        input.setHint(hint);
        input.setContentDescription(hint);
        input.setText(value);
        form.addView(input);
        return input;
    }
}
