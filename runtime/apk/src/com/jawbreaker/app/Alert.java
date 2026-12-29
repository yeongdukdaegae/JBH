package com.jawbreaker.app;

import android.app.Activity;
import android.app.AlarmManager;
import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.webkit.JavascriptInterface;
import java.util.ArrayList;
import java.util.Map;

/* 운영체제 알림 (jaw.setAlert · jaw.clearAlert) — window.JBAlert.show(글자, ms) · clear()
 *   예약 = SharedPreferences "jbalert" 에 번호 → "때|글자" 로 적고 AlarmManager 에 맡김 (앱을 꺼도 이 클래스가 받아서 울림)
 *   앱이 켜져 있는 동안은 Handler 가 제때 울림 (AlarmManager 는 절전 때문에 몇 분 늦을 수 있음) — 적힌 것을 지운 쪽이 울리므로 한 번만
 *   휴대폰을 다시 켜면 (BOOT_COMPLETED) 남은 예약을 다시 맡김 · Android 13 부터는 알림 권한을 처음 한 번 물음 */
public class Alert extends BroadcastReceiver {
    static final int REQ = 7103;
    private static final String PREF = "jbalert", CH = "jb";
    private Activity act;
    private final ArrayList<String> wait = new ArrayList<String>();
    private boolean asked, asking;   /* asking = 허락 창이 떠 있음 */

    public Alert() { }                      /* 시스템이 알람 · 부팅 때 만듦 */
    Alert(Activity a) { act = a; }

    private static SharedPreferences pref(Context c) { return c.getSharedPreferences(PREF, Context.MODE_PRIVATE); }

    private static PendingIntent intent(Context c, int id) {
        Intent i = new Intent(c, Alert.class); i.putExtra("id", id);
        return PendingIntent.getBroadcast(c, id, i, PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE);
    }

    private static void arm(Context c, int id, long at) {
        AlarmManager m = (AlarmManager) c.getSystemService(Context.ALARM_SERVICE);
        if (m != null) m.setAndAllowWhileIdle(AlarmManager.RTC_WAKEUP, at, intent(c, id));
    }

    private static synchronized void fire(Context c, int id) {   /* 아직 적혀 있으면 지우고 띄움 */
        String v = pref(c).getString("a" + id, null); if (v == null) return;
        pref(c).edit().remove("a" + id).commit();
        AlarmManager m = (AlarmManager) c.getSystemService(Context.ALARM_SERVICE); if (m != null) m.cancel(intent(c, id));
        post(c, id, v.substring(v.indexOf('|') + 1));
    }

    private static void post(Context c, int id, String text) {
        try {
            NotificationManager m = (NotificationManager) c.getSystemService(Context.NOTIFICATION_SERVICE);
            CharSequence app = c.getApplicationInfo().loadLabel(c.getPackageManager());
            Notification.Builder b;
            if (Build.VERSION.SDK_INT >= 26) {
                m.createNotificationChannel(new NotificationChannel(CH, app, NotificationManager.IMPORTANCE_HIGH));
                b = new Notification.Builder(c, CH);
            } else b = new Notification.Builder(c).setPriority(Notification.PRIORITY_HIGH).setDefaults(Notification.DEFAULT_ALL);
            Intent open = new Intent(c, MainActivity.class); open.setFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            b.setSmallIcon(android.R.drawable.ic_popup_reminder).setContentTitle(app).setContentText(text).setStyle(new Notification.BigTextStyle().bigText(text)).setAutoCancel(true)
                .setContentIntent(PendingIntent.getActivity(c, 0, open, PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE));
            m.notify(id, b.build());
        } catch (Exception e) { }
    }

    @Override
    public void onReceive(Context c, Intent i) {
        if (!Intent.ACTION_BOOT_COMPLETED.equals(i.getAction())) { fire(c, i.getIntExtra("id", 0)); return; }
        for (Map.Entry<String, ?> e : pref(c).getAll().entrySet()) {
            if (!e.getKey().startsWith("a")) continue;
            try { String v = String.valueOf(e.getValue()); arm(c, Integer.parseInt(e.getKey().substring(1)), Long.parseLong(v.substring(0, v.indexOf('|')))); } catch (Exception x) { }
        }
    }

    private boolean denied() { return Build.VERSION.SDK_INT >= 33 && act.checkSelfPermission("android.permission.POST_NOTIFICATIONS") != PackageManager.PERMISSION_GRANTED; }

    private static synchronized int nextId(Context c) { int id = pref(c).getInt("next", 1); pref(c).edit().putInt("next", id >= 1000000 ? 1 : id + 1).commit(); return id; }

    @JavascriptInterface
    public void show(final String text, final double ms) {
        final int id = nextId(act);
        if (ms > 0) {
            long at = System.currentTimeMillis() + (long) ms;
            pref(act).edit().putString("a" + id, at + "|" + text).commit(); arm(act, id, at);
            final Context app = act.getApplicationContext();
            new Handler(Looper.getMainLooper()).postDelayed(new Runnable() { @Override public void run() { fire(app, id); } }, (long) ms);
        }
        act.runOnUiThread(new Runnable() {
            @Override
            public void run() {
                boolean no = denied();
                if (ms <= 0) { if (no) { if (!asked || asking) wait.add(text); } else post(act, id, text); }
                if (no && !asked) { asked = asking = true; act.requestPermissions(new String[] { "android.permission.POST_NOTIFICATIONS" }, REQ); }
            }
        });
    }

    void permitted(int req) {   /* 허락 창이 닫힘 — 기다리던 알림을 띄움 (거절이면 버림) */
        if (req != REQ) return;
        asking = false;
        if (!denied()) for (String t : wait) post(act, nextId(act), t);
        wait.clear();
    }

    @JavascriptInterface
    public void clear() {
        SharedPreferences p = pref(act); SharedPreferences.Editor ed = p.edit();
        AlarmManager m = (AlarmManager) act.getSystemService(Context.ALARM_SERVICE);
        for (String k : p.getAll().keySet()) {
            if (!k.startsWith("a")) continue;
            try { if (m != null) m.cancel(intent(act, Integer.parseInt(k.substring(1)))); } catch (Exception e) { }
            ed.remove(k);
        }
        ed.commit();
    }
}
