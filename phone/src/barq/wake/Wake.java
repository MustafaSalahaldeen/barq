package barq.wake;

import android.content.Context;
import android.content.SharedPreferences;
import android.net.ConnectivityManager;
import android.net.LinkAddress;
import android.net.LinkProperties;
import android.net.Network;
import android.net.NetworkCapabilities;
import java.net.ConnectException;
import java.net.DatagramPacket;
import java.net.DatagramSocket;
import java.net.Inet4Address;
import java.net.InetAddress;
import java.net.InetSocketAddress;
import java.net.Socket;
import java.util.LinkedHashSet;
import java.util.Set;

/** The signal itself: six times FF, then sixteen times the address of the network card. */
final class Wake {
    static final int SENT = 0, NO_WIFI = 1, FAILED = 2;

    static SharedPreferences prefs(Context c) { return c.getSharedPreferences("pc", 0); }

    static byte[] mac(String s) {
        String h = s == null ? "" : s.replaceAll("[\\s:.\\-]", "");
        if (!h.matches("[0-9A-Fa-f]{12}")) return null;
        byte[] m = new byte[6];
        for (int i = 0; i < 6; i++) m[i] = (byte) Integer.parseInt(h.substring(i * 2, i * 2 + 2), 16);
        return m;
    }

    static byte[] signal(byte[] mac) {
        byte[] p = new byte[102];
        for (int i = 0; i < 6; i++) p[i] = (byte) 0xff;
        for (int i = 6; i < 102; i++) p[i] = mac[i % 6];
        return p;
    }

    /** The address that everybody in this network hears. */
    static InetAddress everybody(InetAddress a, int bits) throws Exception {
        byte[] b = a.getAddress();
        for (int i = 0; i < 32; i++) if (i >= bits) b[i / 8] |= (byte) (0x80 >> (i % 8));
        return InetAddress.getByAddress(b);
    }

    /** Mobile data may be in front while the phone is on the Wi-Fi as well: the signal has to take the Wi-Fi. */
    static Network wifi(Context c) {
        ConnectivityManager m = c.getSystemService(ConnectivityManager.class);
        for (Network n : m.getAllNetworks()) {
            NetworkCapabilities k = m.getNetworkCapabilities(n);
            if (k != null && !k.hasTransport(NetworkCapabilities.TRANSPORT_VPN) && (k.hasTransport(NetworkCapabilities.TRANSPORT_WIFI) || k.hasTransport(NetworkCapabilities.TRANSPORT_ETHERNET))) return n;
        }
        return null;
    }

    static int send(Context c) {
        SharedPreferences p = prefs(c);
        byte[] mac = mac(p.getString("mac", ""));
        if (mac == null) return FAILED;
        byte[] data = signal(mac);
        Network home = wifi(c);
        boolean near = home != null && toHome(c, home, data), far = toFar(p.getString("far", ""), data);
        return near || far ? SENT : home == null ? NO_WIFI : FAILED;
    }

    private static boolean toHome(Context c, Network home, byte[] data) {
        try (DatagramSocket s = new DatagramSocket()) {
            home.bindSocket(s);
            s.setBroadcast(true);
            Set<InetAddress> to = new LinkedHashSet<>();
            to.add(InetAddress.getByName("255.255.255.255"));
            LinkProperties l = c.getSystemService(ConnectivityManager.class).getLinkProperties(home);
            if (l != null) for (LinkAddress a : l.getLinkAddresses()) if (a.getAddress() instanceof Inet4Address) to.add(everybody(a.getAddress(), a.getPrefixLength()));
            boolean ok = false;
            for (int n = 0; n < 3; n++) { // Wi-Fi may lose one
                for (InetAddress a : to) for (int port : new int[] {9, 7}) try { s.send(new DatagramPacket(data, data.length, a, port)); ok = true; } catch (Exception e) { /* the next one */ }
                Thread.sleep(120);
            }
            return ok;
        } catch (Exception e) { return false; }
    }

    private static boolean toFar(String far, byte[] data) {
        if (far.trim().isEmpty()) return false;
        try (DatagramSocket s = new DatagramSocket()) {
            String f = far.trim();
            int i = f.lastIndexOf(':'), port = i > 0 ? Integer.parseInt(f.substring(i + 1)) : 9;
            InetAddress a = InetAddress.getByName(i > 0 ? f.substring(0, i) : f);
            for (int n = 0; n < 3; n++) s.send(new DatagramPacket(data, data.length, a, port));
            return true;
        } catch (Exception e) { return false; }
    }

    /** Whether the computer answers. A door that is closed is an answer, too. */
    static boolean answers(Context c) {
        String ip = prefs(c).getString("ip", "").trim();
        if (!ip.matches("\\d{1,3}(\\.\\d{1,3}){3}")) return false; // numbers only: nothing is looked up
        try { if (InetAddress.getByName(ip).isReachable(700)) return true; } catch (Exception e) { /* another way */ }
        Network home = wifi(c);
        for (int port : new int[] {445, 3389}) {
            try (Socket s = home != null ? home.getSocketFactory().createSocket() : new Socket()) {
                s.connect(new InetSocketAddress(ip, port), 500);
                return true;
            } catch (ConnectException e) { if (String.valueOf(e.getMessage()).contains("ECONNREFUSED")) return true; } catch (Exception e) { /* no answer */ }
        }
        return false;
    }
}
