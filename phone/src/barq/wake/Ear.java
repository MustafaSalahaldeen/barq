package barq.wake;

import android.app.Notification;
import android.content.ComponentName;
import android.content.Context;
import android.os.Bundle;
import android.provider.Settings;
import android.service.notification.NotificationListenerService;
import android.service.notification.StatusBarNotification;
import java.util.Locale;

/** Google Home can not open a program, but it can send a notice. Of all notices only those of Google Home and of Google are looked at. */
public class Ear extends NotificationListenerService {
    private static final String HOME = "com.google.android.apps.chromecast.app", GOOGLE = "com.google.android.googlequicksearchbox"; // the voice itself may send it as well
    private static long last = 0;

    static boolean allowed(Context c) {
        String s = Settings.Secure.getString(c.getContentResolver(), "enabled_notification_listeners");
        if (s != null) for (String x : s.split(":")) if (new ComponentName(c, Ear.class).equals(ComponentName.unflattenFromString(x))) return true;
        return false;
    }

    /** The words of the notice, wherever they stand in it. */
    static boolean meant(String notice) {
        String n = " " + notice.toLowerCase(Locale.ROOT).replaceAll("[^\\p{L}\\p{N}]+", " ") + " ";
        for (String w : new String[] {" turn on pc ", " turn on the pc ", " turn on my pc ", " turn on computer ", " turn on the computer ", " turn on my computer ", " شغل الكمبيوتر ", " شغل البي سي "})
            if (n.contains(w)) return true;
        return false;
    }

    @Override public void onNotificationPosted(StatusBarNotification s) {
        if (!HOME.equals(s.getPackageName()) && !GOOGLE.equals(s.getPackageName())) return;
        long now = System.currentTimeMillis();
        if (now - s.getPostTime() > 120000 || now - last < 5000) return; // an old one is no order, and one order is enough
        Bundle e = s.getNotification().extras;
        StringBuilder t = new StringBuilder();
        for (String k : new String[] {Notification.EXTRA_TITLE, Notification.EXTRA_TEXT, Notification.EXTRA_BIG_TEXT}) t.append(e.getCharSequence(k, "")).append(" . ");
        if (!meant(t.toString().replace("\u0651", ""))) return;
        last = now;
        String key = s.getKey();
        new Thread(() -> {
            for (int i = 0; i < 6; i++) { // a phone that sleeps may need a moment until it has its Wi-Fi again
                if (Wake.send(this) == Wake.SENT) { try { cancelNotification(key); } catch (Exception x) { /* it stays */ } return; }
                try { Thread.sleep(4000); } catch (InterruptedException x) { return; }
            }
        }).start();
    }
}
