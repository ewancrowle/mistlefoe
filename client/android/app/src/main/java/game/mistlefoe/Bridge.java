package game.mistlefoe;

import android.content.Context;
import android.content.SharedPreferences;
import android.os.Handler;
import android.os.Looper;
import android.view.Surface;
import java.nio.charset.StandardCharsets;
import java.util.concurrent.ConcurrentHashMap;
import java.util.concurrent.TimeUnit;
import java.util.function.Consumer;
import okhttp3.OkHttpClient;
import okhttp3.Request;
import okhttp3.Response;
import okhttp3.WebSocket;
import okhttp3.WebSocketListener;

/**
 * The line between the game (platform_android.cpp) and Android. The game outlives
 * the activity, so this is static. The game calls it from its own thread.
 */
final class Bridge {
    static {
        System.loadLibrary("mistlefoe");
    }

    // --- implemented by the game
    static native void attached();
    static native void surface(Surface surface);  // null: gone, and it waits until the game has let go
    static native void screen(float density, int left, int top, int right, int bottom);
    static native void touch(int action, int id, float x, float y);
    static native boolean key(int code, boolean down);
    static native void controller(boolean on, boolean playstation);
    static native boolean controllerButton(int code, boolean down);
    static native void controllerAxes(float lx, float ly, float rx, float ry, float lt, float rt, float hatX, float hatY);
    static native void back();
    static native void link(byte[] code);
    static native void fieldText(byte[] id, byte[] text);
    static native void fieldState(byte[] id, boolean focused, boolean enter);
    static native void socketEvent(int id, int what, byte[] text);

    private static final Handler ui = new Handler(Looper.getMainLooper());
    private static final ConcurrentHashMap<Integer, WebSocket> sockets = new ConcurrentHashMap<>();
    private static SharedPreferences settings;
    private static OkHttpClient http;
    private static MainActivity activity;  // main thread only
    private static volatile String room = "", server = BuildConfig.SERVER;
    static boolean playing;  // main thread only

    /** Main thread. The first activity also brings the room and server it was started with. */
    static void attach(MainActivity a, String startRoom, String startServer) {
        activity = a;
        if (settings == null) {
            settings = a.getApplicationContext().getSharedPreferences("mistlefoe", Context.MODE_PRIVATE);
            // Pings notice when a phone has changed networks.
            http = new OkHttpClient.Builder().pingInterval(15, TimeUnit.SECONDS).build();
            room = startRoom;
            if (startServer != null) server = startServer;
        } else if (!startRoom.isEmpty()) {
            link(utf8(startRoom));
        }
        attached();
    }

    static void detach(MainActivity a) {
        if (activity == a) activity = null;
    }

    static byte[] utf8(String s) {
        return s.getBytes(StandardCharsets.UTF_8);
    }

    private static String string(byte[] b) {
        return new String(b, StandardCharsets.UTF_8);
    }

    private static void onActivity(Consumer<MainActivity> f) {
        ui.post(() -> {
            if (activity != null) f.accept(activity);
        });
    }

    // --- called by the game
    static byte[] load(byte[] key) {
        return utf8(settings.getString(string(key), ""));
    }

    static void save(byte[] key, byte[] value) {
        settings.edit().putString(string(key), string(value)).apply();
    }

    static byte[] server() {
        return utf8(server);
    }

    static byte[] launchRoom() {
        return utf8(room);
    }

    static byte[] invite(byte[] code) {
        return utf8("https://" + BuildConfig.SITE + "/?room=" + string(code));
    }

    static void copy(byte[] text) {
        onActivity(a -> a.copy(string(text)));
    }

    static void share(byte[] text) {
        onActivity(a -> a.share(string(text)));
    }

    static void playing(boolean on) {
        ui.post(() -> {
            playing = on;
            if (activity != null) activity.showPlaying();
        });
    }

    static void placeField(byte[] id, int x, int y, int w, int h, byte[] text, int max, boolean upper) {
        onActivity(a -> a.placeField(string(id), x, y, w, h, text == null ? null : string(text), max, upper));
    }

    static void openField(byte[] id) {
        onActivity(a -> a.openField(string(id)));
    }

    static void hideField(byte[] id) {
        onActivity(a -> a.hideField(string(id)));
    }

    static void blur() {
        onActivity(MainActivity::blur);
    }

    static void leave() {
        onActivity(a -> a.moveTaskToBack(true));
    }

    static void failed() {
        onActivity(MainActivity::failed);
    }

    // --- websocket
    static void connect(int id, byte[] url) {
        try {
            sockets.put(id, http.newWebSocket(new Request.Builder().url(string(url)).build(), new Listener(id)));
        } catch (IllegalArgumentException e) {  // not an address
            socketEvent(id, 2, null);
        }
    }

    static void send(int id, byte[] text) {
        WebSocket s = sockets.get(id);
        if (s != null) s.send(string(text));
    }

    static void close(int id) {
        WebSocket s = sockets.remove(id);
        if (s != null && !s.close(1000, null)) s.cancel();
    }

    private static final class Listener extends WebSocketListener {
        private final int id;

        Listener(int id) {
            this.id = id;
        }

        @Override
        public void onOpen(WebSocket s, Response r) {
            socketEvent(id, 0, null);
        }

        @Override
        public void onMessage(WebSocket s, String text) {
            socketEvent(id, 1, utf8(text));
        }

        @Override
        public void onClosing(WebSocket s, int code, String reason) {
            s.close(1000, null);
            socketEvent(id, 2, null);
        }

        @Override
        public void onFailure(WebSocket s, Throwable t, Response r) {
            socketEvent(id, 2, null);
        }
    }

    private Bridge() {}
}
