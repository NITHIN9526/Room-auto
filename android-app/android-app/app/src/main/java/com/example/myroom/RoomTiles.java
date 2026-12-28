package com.example.myroom;

import android.graphics.drawable.Icon;
import android.os.Handler;
import android.os.Looper;
import android.service.quicksettings.Tile;
import android.service.quicksettings.TileService;

import org.json.JSONObject;

import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.util.Scanner;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/** One Quick Settings tile per relay. */
public abstract class RoomTiles extends TileService {

    private static final ExecutorService IO = Executors.newSingleThreadExecutor();
    private final Handler main = new Handler(Looper.getMainLooper());

    protected abstract int channel();

    @Override
    public void onStartListening() {
        request("/status");
    }

    @Override
    public void onClick() {
        Runnable toggle = () -> request("/toggle?ch=" + channel());
        if (isLocked()) unlockAndRun(toggle);   // no switching from the lock screen
        else toggle.run();
    }

    private void request(String path) {
        // Same address the app saves under "Set ESP32 address"
        String ip = getSharedPreferences("myroom", MODE_PRIVATE).getString("ip", "");
        if (ip.isEmpty()) {
            show("Set IP in app", Tile.STATE_INACTIVE);
            return;
        }
        IO.execute(() -> {
            HttpURLConnection c = null;
            try {
                c = (HttpURLConnection) new URL("http://" + ip + path).openConnection();
                c.setConnectTimeout(3000);
                c.setReadTimeout(3000);
                try (InputStream in = c.getInputStream();
                     Scanner s = new Scanner(in, "UTF-8").useDelimiter("\\A")) {
                    JSONObject j = new JSONObject(s.next());
                    boolean on = j.getJSONArray("sw").getBoolean(channel());
                    String name = j.getString("n" + channel());
                    main.post(() -> show(name, on ? Tile.STATE_ACTIVE : Tile.STATE_INACTIVE));
                }
            } catch (Exception e) {
                android.util.Log.e("RoomTiles", "Failed: http://" + ip + path, e);
                // Still tappable, so a tap retries
                main.post(() -> show("Room offline", Tile.STATE_INACTIVE));
            } finally {
                if (c != null) c.disconnect();
            }
        });
    }

    private void show(String label, int state) {
        Tile tile = getQsTile();
        if (tile == null) return;
        tile.setLabel(label);
        tile.setState(state);
        tile.setIcon(Icon.createWithResource(this, R.drawable.ic_tile));
        tile.updateTile();
    }

    public static class Light extends RoomTiles   { protected int channel() { return 0; } }
    public static class Fan extends RoomTiles     { protected int channel() { return 1; } }
    public static class Terrace extends RoomTiles { protected int channel() { return 2; } }
    public static class Plug extends RoomTiles    { protected int channel() { return 3; } }
}