package barq.wake;

import android.app.Activity;
import android.content.ComponentName;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.RippleDrawable;
import android.content.res.ColorStateList;
import android.os.Bundle;
import android.text.InputType;
import android.view.Gravity;
import android.view.View;
import android.widget.EditText;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import java.io.BufferedReader;
import java.io.InputStreamReader;

/** Opening it is the order: the computer is switched on at once. */
public class Main extends Activity {
    private static final int BACK = 0xFF15151C, CARD = 0xFF22222C, TEXT = 0xFFF4F2FA, DIM = 0xFFA8A4B8, ACCENT = 0xFFB98CFF, GOOD = 0xFF5EDC9A, BAD = 0xFFFF8A80;
    private static final String[] NAMES = {"AsPc", "AsComputer", "AsDevice", "AsBarq"};
    private static final int[] LABELS = {R.string.n_pc, R.string.n_computer, R.string.n_device, R.string.n_barq};
    private TextView title, sub;
    private ImageView sign;
    private int turn = 0; // an older question that is still running has nothing to say any more
    private boolean settings = false;

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        setShown();
        first();
        if (b != null && b.getBoolean("settings") || !ready()) edit(); else go();
    }
    @Override protected void onNewIntent(Intent i) { super.onNewIntent(i); if (ready()) go(); }
    @Override protected void onSaveInstanceState(Bundle b) { super.onSaveInstanceState(b); b.putBoolean("settings", settings); }
    @Override protected void onRestart() { super.onRestart(); if (settings && Ear.allowed(this)) edit(); } // back from the permission
    @Override protected void onDestroy() { turn++; super.onDestroy(); }
    @Override public void onBackPressed() { if (settings && ready()) wait_(); else super.onBackPressed(); }
    private void setShown() { if (android.os.Build.VERSION.SDK_INT >= 27) { setShowWhenLocked(true); } }
    private SharedPreferences prefs() { return Wake.prefs(this); }
    private boolean ready() { return Wake.mac(prefs().getString("mac", "")) != null; }

    private void first() { // a copy built for one computer brings its address along
        if (prefs().contains("mac")) return;
        try (BufferedReader r = new BufferedReader(new InputStreamReader(getAssets().open("pc.txt")))) {
            String mac = r.readLine(), ip = r.readLine();
            if (Wake.mac(mac) != null) prefs().edit().putString("mac", mac.trim()).putString("ip", ip == null ? "" : ip.trim()).apply();
        } catch (Exception e) { /* the ordinary copy */ }
    }

    // ------------------------------------------------------------ switching on
    private void go() {
        wait_();
        int me = ++turn;
        say(R.string.sent, R.string.sent_sub, ACCENT);
        new Thread(() -> {
            int r = Wake.send(this); // the order comes first, then the question: no computer starts within two seconds
            if (Wake.answers(this)) { tell(me, R.string.was_on, 0, GOOD); return; }
            if (r != Wake.SENT) { tell(me, r == Wake.NO_WIFI ? R.string.nowifi : R.string.failed, r == Wake.NO_WIFI ? R.string.nowifi_sub : 0, BAD); return; }
            if (!prefs().getString("ip", "").trim().isEmpty())
                for (long end = System.currentTimeMillis() + 75000; me == turn && System.currentTimeMillis() < end; ) {
                    if (Wake.answers(this)) { tell(me, R.string.on, 0, GOOD); return; }
                    try { Thread.sleep(1500); } catch (InterruptedException e) { return; }
                }
            tell(me, R.string.quiet, R.string.quiet_sub, ACCENT);
        }).start();
    }
    private void tell(int me, int t, int s, int c) { runOnUiThread(() -> { if (me == turn && !settings) say(t, s, c); }); }
    private void say(int t, int s, int c) {
        title.setText(t);
        sub.setText(s == 0 ? "" : getString(s));
        sign.setBackground(round(c & 0x30FFFFFF, 90));
        sign.setColorFilter(c);
    }
    private void wait_() {
        settings = false;
        LinearLayout v = column();
        v.setGravity(Gravity.CENTER);
        sign = new ImageView(this);
        sign.setImageResource(R.drawable.power);
        sign.setPadding(dp(44), dp(44), dp(44), dp(44));
        v.addView(sign, new LinearLayout.LayoutParams(dp(172), dp(172)));
        title = text("", 25, TEXT, true);
        title.setGravity(Gravity.CENTER);
        v.addView(title, full(28));
        sub = text("", 15, DIM, false);
        sub.setGravity(Gravity.CENTER);
        v.addView(sub, full(8));
        v.addView(button(R.string.again, true, x -> go()), full(40));
        v.addView(button(R.string.settings, false, x -> edit()), full(12));
        show(v);
        say(R.string.n_pc, 0, ACCENT);
    }

    // ------------------------------------------------------------ settings
    private void edit() {
        turn++;
        settings = true;
        LinearLayout v = column();
        v.addView(text(getString(R.string.settings), 27, TEXT, true), full(8));
        EditText mac = field(v, R.string.mac, 0, "mac", InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_CAP_CHARACTERS | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        TextView bad = text(getString(R.string.mac_bad), 13, DIM, false);
        v.addView(bad, full(6));
        EditText ip = field(v, R.string.ip, R.string.ip_sub, "ip", InputType.TYPE_CLASS_PHONE);
        EditText far = field(v, R.string.far, R.string.far_sub, "far", InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_URI);
        v.addView(text(getString(R.string.name), 14, ACCENT, true), full(22));
        int now = prefs().getInt("name", 0);
        LinearLayout row = null;
        for (int i = 0; i < 4; i++) {
            if (i % 2 == 0) { row = new LinearLayout(this); v.addView(row, full(8)); }
            int n = i;
            TextView t = button(LABELS[i], i == now, x -> { keep(mac, ip, far); name(n); edit(); });
            LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(0, dp(50), 1);
            if (i % 2 == 1) p.setMarginStart(dp(8));
            row.addView(t, p);
        }
        v.addView(text(getString(R.string.voice), 14, ACCENT, true), full(22));
        v.addView(text(getString(R.string.voice_sub), 14, DIM, false), full(6));
        boolean ear = Ear.allowed(this);
        v.addView(button(ear ? R.string.ear_on : R.string.ear, false, x -> { keep(mac, ip, far); startActivity(new Intent("android.settings.ACTION_NOTIFICATION_LISTENER_SETTINGS")); }), full(12));
        if (!ear) v.addView(text(getString(R.string.ear_no), 13, DIM, false), full(6));
        v.addView(button(R.string.save, true, x -> {
            if (Wake.mac(mac.getText().toString()) == null) { bad.setTextColor(BAD); mac.requestFocus(); return; }
            keep(mac, ip, far);
            go();
        }), full(28));
        show(v);
    }
    private void keep(EditText mac, EditText ip, EditText far) {
        prefs().edit().putString("mac", mac.getText().toString().trim()).putString("ip", ip.getText().toString().trim()).putString("far", far.getText().toString().trim()).apply();
    }
    private void name(int n) { // the new name first, so that there is never none
        prefs().edit().putInt("name", n).apply();
        for (int pass = 0; pass < 2; pass++) for (int i = 0; i < 4; i++) if ((i == n) == (pass == 0))
            getPackageManager().setComponentEnabledSetting(new ComponentName(this, "barq.wake." + NAMES[i]), i == n ? PackageManager.COMPONENT_ENABLED_STATE_ENABLED : PackageManager.COMPONENT_ENABLED_STATE_DISABLED, PackageManager.DONT_KILL_APP);
    }

    // ------------------------------------------------------------ pieces
    private int dp(float x) { return Math.round(x * getResources().getDisplayMetrics().density); }
    private LinearLayout.LayoutParams full(int top) { LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(-1, -2); p.topMargin = dp(top); return p; }
    private GradientDrawable round(int c, float r) { GradientDrawable d = new GradientDrawable(); d.setColor(c); d.setCornerRadius(dp(r)); return d; }
    private LinearLayout column() { LinearLayout v = new LinearLayout(this); v.setOrientation(LinearLayout.VERTICAL); v.setPadding(dp(24), dp(24), dp(24), dp(24)); return v; }
    private void show(View v) {
        ScrollView s = new ScrollView(this);
        s.setFillViewport(true);
        s.setBackgroundColor(BACK);
        s.setOnApplyWindowInsetsListener((w, i) -> { w.setPadding(i.getSystemWindowInsetLeft(), i.getSystemWindowInsetTop(), i.getSystemWindowInsetRight(), i.getSystemWindowInsetBottom()); return i; });
        s.addView(v);
        setContentView(s);
    }
    private TextView text(String t, float size, int c, boolean bold) {
        TextView v = new TextView(this);
        v.setText(t); v.setTextSize(size); v.setTextColor(c); v.setLineSpacing(dp(3), 1);
        if (bold) v.setTypeface(Typeface.create("sans-serif-medium", Typeface.BOLD));
        return v;
    }
    private TextView button(int t, boolean main, View.OnClickListener f) {
        TextView v = text(getString(t), 16, main ? 0xFF1B1030 : TEXT, true);
        v.setGravity(Gravity.CENTER);
        v.setPadding(dp(12), dp(14), dp(12), dp(14));
        v.setBackground(new RippleDrawable(ColorStateList.valueOf(0x40FFFFFF), round(main ? ACCENT : CARD, 16), null));
        v.setOnClickListener(f);
        return v;
    }
    private EditText field(LinearLayout v, int name, int hint, String key, int type) {
        v.addView(text(getString(name), 14, ACCENT, true), full(20));
        EditText e = new EditText(this);
        e.setText(prefs().getString(key, ""));
        e.setInputType(type); e.setTextColor(TEXT); e.setTextSize(17); e.setSingleLine(true);
        e.setTextDirection(View.TEXT_DIRECTION_LTR);
        e.setBackground(round(CARD, 14));
        e.setPadding(dp(16), dp(14), dp(16), dp(14));
        v.addView(e, full(8));
        if (hint != 0) v.addView(text(getString(hint), 13, DIM, false), full(6));
        return e;
    }
}
