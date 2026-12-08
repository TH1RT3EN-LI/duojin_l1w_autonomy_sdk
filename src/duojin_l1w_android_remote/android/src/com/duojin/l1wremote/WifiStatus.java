package com.duojin.l1wremote;

import android.net.ConnectivityManager;
import android.net.Network;
import android.net.NetworkCapabilities;
import android.net.wifi.SupplicantState;
import android.net.wifi.WifiInfo;
import android.net.wifi.WifiManager;

// Foreground status sample. The robot's local-only Wi-Fi need not be the
// default internet route, and Android may redact the SSID and network ID.
final class WifiStatus {
    static final int UNKNOWN_RSSI = -127;
    static final WifiStatus OFF = new WifiStatus(false, "", UNKNOWN_RSSI);
    final boolean connected;
    final String ssid;
    final int rssi;

    private WifiStatus(boolean connected, String ssid, int rssi) {
        this.connected = connected;
        this.ssid = ssid;
        this.rssi = rssi;
    }

    private static boolean isWifi(NetworkCapabilities caps) {
        return caps != null && caps.hasTransport(NetworkCapabilities.TRANSPORT_WIFI)
                && !caps.hasTransport(NetworkCapabilities.TRANSPORT_VPN);
    }

    private static boolean validRssi(int rssi) {
        return rssi > UNKNOWN_RSSI && rssi < 0;
    }

    private static String name(WifiInfo info) {
        String ssid = info == null ? null : info.getSSID();
        if (ssid == null || WifiManager.UNKNOWN_SSID.equals(ssid)) return "";
        if (ssid.length() >= 2 && ssid.startsWith("\"") && ssid.endsWith("\""))
            return ssid.substring(1, ssid.length() - 1);
        return ssid;
    }

    static WifiStatus read(ConnectivityManager connectivity, WifiManager wifi, Network bound, String target) {
        if (wifi == null || !wifi.isWifiEnabled()) return OFF;
        NetworkCapabilities caps = null;
        boolean boundWifi = false;
        if (connectivity != null) {
            caps = bound == null ? null : connectivity.getNetworkCapabilities(bound);
            boundWifi = isWifi(caps);
            if (!boundWifi) caps = connectivity.getNetworkCapabilities(connectivity.getActiveNetwork());
            if (!isWifi(caps)) {
                for (Network network : connectivity.getAllNetworks()) {
                    caps = connectivity.getNetworkCapabilities(network);
                    if (isWifi(caps)) break;
                }
            }
        }
        WifiInfo radio = wifi.getConnectionInfo();
        boolean associated = radio != null && radio.getSupplicantState() == SupplicantState.COMPLETED;
        if (!isWifi(caps) && !associated) return OFF;

        WifiInfo link = isWifi(caps) && caps.getTransportInfo() instanceof WifiInfo
                ? (WifiInfo)caps.getTransportInfo() : null;
        String ssid = boundWifi ? target : name(link);
        String radioName = name(radio);
        boolean sameRadio = associated && (ssid.isEmpty() || ssid.equals(radioName)
                || (link != null && link.getNetworkId() >= 0 && link.getNetworkId() == radio.getNetworkId()));
        if (ssid.isEmpty() && sameRadio) ssid = radioName;

        int rssi = sameRadio ? radio.getRssi() : UNKNOWN_RSSI;
        if (!validRssi(rssi) && link != null) rssi = link.getRssi();
        if (!validRssi(rssi) && isWifi(caps)) rssi = caps.getSignalStrength();
        return new WifiStatus(true, ssid, validRssi(rssi) ? rssi : UNKNOWN_RSSI);
    }
}
