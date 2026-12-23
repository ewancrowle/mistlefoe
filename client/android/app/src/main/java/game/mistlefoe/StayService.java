package game.mistlefoe;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.content.pm.ServiceInfo;
import android.os.Build;
import android.os.Handler;
import android.os.IBinder;
import android.os.Looper;

/**
 * Android cuts a hidden app off the network within seconds. While this runs it does not,
 * so there is time to send someone an invite without losing the room.
 */
public final class StayService extends Service {
    private static final long STAY = 60_000;  // kLinger in platform_android.cpp
    private static final String CHANNEL = "stay";
    private static boolean wanted;  // main thread only
    private static StayService running;
    private final Handler ui = new Handler(Looper.getMainLooper());

    /** Call while the app is still allowed to: just as it goes out of sight. */
    static void start(Context c) {
        wanted = true;
        try {
            c.startForegroundService(new Intent(c, StayService.class));
        } catch (IllegalStateException e) {
            // Too late for Android. The room is lost if this takes long.
        }
    }

    /** One that has yet to start stops itself: Android crashes apps that call it off before that. */
    static void stop() {
        wanted = false;
        if (running != null) running.stopSelf();
    }

    @Override
    public int onStartCommand(Intent intent, int flags, int id) {
        getSystemService(NotificationManager.class).createNotificationChannel(
                new NotificationChannel(CHANNEL, getString(R.string.stay_channel), NotificationManager.IMPORTANCE_LOW));
        Intent open = new Intent(this, MainActivity.class).setAction(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_LAUNCHER);
        Notification n = new Notification.Builder(this, CHANNEL)
                .setSmallIcon(R.drawable.ic_stay)
                .setContentTitle(getString(R.string.stay_title))
                .setContentText(getString(R.string.stay_text))
                .setContentIntent(PendingIntent.getActivity(this, 0, open, PendingIntent.FLAG_IMMUTABLE))
                .build();
        if (Build.VERSION.SDK_INT >= 34) startForeground(1, n, ServiceInfo.FOREGROUND_SERVICE_TYPE_SHORT_SERVICE);
        else startForeground(1, n);
        running = this;
        if (wanted) ui.postDelayed(this::stopSelf, STAY);
        else stopSelf();
        return START_NOT_STICKY;
    }

    @Override
    public void onTimeout(int id) {
        stopSelf();
    }

    @Override
    public void onDestroy() {
        running = null;
        ui.removeCallbacksAndMessages(null);
        super.onDestroy();
    }

    @Override
    public IBinder onBind(Intent intent) {
        return null;
    }
}
