package com.example.myroom;

import android.app.Activity;
import android.app.AlertDialog;
import android.app.TimePickerDialog;
import android.content.SharedPreferences;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.Gravity;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.util.Scanner;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

public class MainActivity extends Activity {
    private static final int BG = Color.parseColor("#12171C");
    private static final int CARD = Color.parseColor("#1C252D");
    private static final int ACCENT = Color.parseColor("#26A269");
    private static final int MUTED = Color.parseColor("#8D99A5");
    private final String[] defaults = {"Room light", "Fan", "Terrace light", "Plug socket"};
    private final TextView[] names = new TextView[4];
    private final TextView[] times = new TextView[4];
    private final android.widget.Switch[] toggles = new android.widget.Switch[4];
    private TextView manual, auto, hint;
    private final boolean[] on = new boolean[4];
    private final Handler ui = new Handler(Looper.getMainLooper());
    private final ExecutorService net = Executors.newSingleThreadExecutor();
    private SharedPreferences prefs;
    private TextView temp, hum, status;
    private JSONObject last = new JSONObject();

    private final Runnable poll = new Runnable() {
        @Override public void run() {
            send("/status", "GET");
            ui.postDelayed(this, 2000);
        }
    };

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        prefs = getSharedPreferences("myroom", MODE_PRIVATE);
        LinearLayout page = row(LinearLayout.VERTICAL);
        page.setPadding(dp(10), dp(16), dp(10), dp(16));

        LinearLayout head = row(LinearLayout.HORIZONTAL);
        head.setGravity(Gravity.CENTER_VERTICAL);
        head.addView(bold("Room", 30), new LinearLayout.LayoutParams(0, -2, 1));
        status = text("Connecting...", 14, MUTED);
        head.addView(status);
        page.addView(head);

        LinearLayout sensors = row(LinearLayout.HORIZONTAL);
        sensors.setBackground(shape(CARD));
        sensors.setPadding(dp(14), dp(14), dp(14), dp(14));
        temp = sensor(sensors, "Temperature");
        hum = sensor(sensors, "Humidity");
        add(page, sensors, -1, 0);

        for (int r = 0; r < 2; r++) {
            LinearLayout line = row(LinearLayout.HORIZONTAL);
            for (int c = 0; c < 2; c++) {
                final int i = r * 2 + c;
                LinearLayout tile = row(LinearLayout.VERTICAL);
                tile.setBackground(shape(CARD));
                tile.setPadding(dp(16), dp(16), dp(16), dp(16));
                tile.addView(new Icon(this, i), new LinearLayout.LayoutParams(dp(44), dp(44)));
                names[i] = bold("", 18);
                tile.addView(names[i]);
                toggles[i] = new android.widget.Switch(this);
                toggles[i].setTextColor(MUTED);
                toggles[i].setClickable(false);
                tile.addView(toggles[i], new LinearLayout.LayoutParams(-2, -2));
                times[i] = text("", 12, MUTED);
                tile.addView(times[i]);
                tile.setOnClickListener(v -> send("/toggle?ch=" + i, "POST"));
                tile.setOnLongClickListener(v -> { menu(i); return true; });
                add(line, tile, 0, 1);
                paint(i);
            }
            page.addView(line);
        }

        LinearLayout mode = row(LinearLayout.HORIZONTAL);
        mode.setBackground(shape(CARD));
        mode.setGravity(Gravity.CENTER_VERTICAL);
        mode.setPadding(dp(14), dp(14), dp(14), dp(14));
        LinearLayout words = row(LinearLayout.VERTICAL);
        words.addView(bold("Fan mode", 18));
        hint = text("Fan follows its switch", 13, MUTED);
        words.addView(hint);
        mode.addView(words, new LinearLayout.LayoutParams(0, -2, 1));
        manual = bold("Manual", 15);
        auto = bold("Auto", 15);
        manual.setPadding(dp(12), dp(10), dp(12), dp(10));
        auto.setPadding(dp(12), dp(10), dp(12), dp(10));
        manual.setOnClickListener(v -> send("/set?auto=0", "POST"));
        auto.setOnClickListener(v -> fanDialog());
        mode.addView(manual);
        mode.addView(auto);
        add(page, mode, -1, 0);
        fanMode(false);

        TextView setup = text("Set ESP32 address", 14, MUTED);
        setup.setGravity(Gravity.CENTER);
        setup.setPadding(0, dp(18), 0, dp(18));
        setup.setOnClickListener(v -> ask("ESP32 IP address", "ip", prefs.getString("ip", "")));
        page.addView(setup);

        ScrollView scroll = new ScrollView(this);
        scroll.setBackgroundColor(BG);
        scroll.setFitsSystemWindows(true);
        scroll.addView(page);
        setContentView(scroll);
        getWindow().getDecorView().setBackgroundColor(BG);
    }

    @Override protected void onResume() { super.onResume(); ui.post(poll); }
    @Override protected void onPause() { super.onPause(); ui.removeCallbacks(poll); }

    private void send(String path, String method) {
        final String ip = prefs.getString("ip", "");
        if (ip.isEmpty()) { status.setText("Set the ESP32 address to connect"); return; }
        net.execute(() -> {
            try {
                HttpURLConnection h = (HttpURLConnection) new URL("http://" + ip + path).openConnection();
                h.setConnectTimeout(1500);
                h.setReadTimeout(1500);
                h.setRequestMethod(method);
                if (method.equals("POST")) {
                    h.setDoOutput(true);
                    h.getOutputStream().close();
                }
                try (InputStream in = h.getInputStream()) {
                    JSONObject d = new JSONObject(new Scanner(in, "UTF-8").useDelimiter("\\A").next());
                    ui.post(() -> show(d));
                }
            } catch (Exception e) {
                ui.post(() -> { status.setTextColor(MUTED); status.setText("Offline"); });
            }
        });
    }

    private void show(JSONObject d) {
        temp.setText(d.isNull("temp") ? "--" : d.optDouble("temp") + " °C");
        hum.setText(d.isNull("hum") ? "--" : d.optInt("hum") + " %");
        JSONArray sw = d.optJSONArray("sw");
        for (int i = 0; sw != null && i < 4; i++) {
            on[i] = sw.optBoolean(i);
            paint(i);
        }
        last = d;
        for (int i = 0; i < 4; i++) paint(i);
        fanMode(d.optBoolean("auto"));
        status.setText("● Connected");
        status.setTextColor(ACCENT);
    }

    private void fanMode(boolean isAuto) {
        manual.setBackground(isAuto ? null : shape(BG));
        auto.setBackground(isAuto ? shape(BG) : null);
        hint.setText(isAuto ? "On at " + last.optDouble("fanOn") + "°, off at " + last.optDouble("fanOff") + "°"
                : "Fan follows its switch");
    }

    private String name(int i) { return last.optString("n" + i, defaults[i]); }

    private void paint(int i) {
        names[i].setText(name(i));
        int dark = Color.parseColor("#2A1B00");
        LinearLayout tile = (LinearLayout) names[i].getParent();
        tile.setBackground(shape(on[i] ? Color.parseColor("#F2A516") : CARD));
        android.view.View icon = tile.getChildAt(0);
        icon.setBackground(shape(on[i] ? Color.parseColor("#66FFFFFF") : BG));
        icon.setSelected(on[i]);
        icon.invalidate();
        names[i].setTextColor(on[i] ? dark : Color.WHITE);
        toggles[i].setTextColor(on[i] ? dark : MUTED);
        times[i].setTextColor(on[i] ? dark : MUTED);
        toggles[i].setThumbTintList(android.content.res.ColorStateList.valueOf(Color.WHITE));
        toggles[i].setTrackTintList(android.content.res.ColorStateList.valueOf(on[i] ? dark : MUTED));
        toggles[i].setChecked(on[i]);
        toggles[i].setText(on[i] ? "On  " : "Off  ");
        times[i].setText((timer("On ", "on" + i) + timer("  Off ", "off" + i)).trim());
    }

    private void ask(String title, String key, String current) {
        EditText in = new EditText(this);
        in.setSingleLine(true);
        in.setText(current);
        new AlertDialog.Builder(this)
                .setTitle(title)
                .setView(in)
                .setPositiveButton("Save", (dialog, w) -> {
                    String v = in.getText().toString().trim();
                    if (key.equals("ip")) v = v.replace("http://", "").replace("/", "");
                    if (v.isEmpty()) return;
                    if (key.equals("ip")) prefs.edit().putString(key, v).apply();
                    else {
                        try {
                            send("/set?" + key + "=" + java.net.URLEncoder.encode(v, "UTF-8"), "POST");
                        } catch (java.io.UnsupportedEncodingException e) {
                            status.setText("Could not rename");
                        }
                    }
                    for (int i = 0; i < 4; i++) paint(i);
                })
                .setNegativeButton("Cancel", null)
                .show();
    }

    private String timer(String label, String key) {
        String t = last.optString(key, "");
        return t.isEmpty() ? "" : label + t;
    }

    private void menu(int i) {
        String[] items = {"Rename", "Set on time", "Set off time", "Clear timers"};
        new AlertDialog.Builder(this).setTitle(name(i)).setItems(items, (d, w) -> {
            if (w == 0) ask("Rename switch", "name" + i, name(i));
            else if (w == 3) send("/set?on" + i + "=&off" + i + "=", "POST");
            else {
                String key = (w == 1 ? "on" : "off") + i;
                new TimePickerDialog(this, (p, h, m) ->
                        send("/set?" + key + "=" + String.format(java.util.Locale.US, "%02d:%02d", h, m), "POST"),
                        12, 0, true).show();
            }
        }).show();
    }

    private void fanDialog() {
        LinearLayout box = row(LinearLayout.VERTICAL);
        box.setPadding(dp(20), 0, dp(20), 0);
        EditText hi = number("Turn on at °C", last.optDouble("fanOn", 30), box);
        EditText lo = number("Turn off at °C", last.optDouble("fanOff", 28), box);
        new AlertDialog.Builder(this).setTitle("Fan temperature control").setView(box)
                .setPositiveButton("Turn auto on", (d, w) -> {
                    try {
                        float h = Float.parseFloat(hi.getText().toString());
                        float l = Float.parseFloat(lo.getText().toString());
                        if (h > l) send("/set?auto=1&fanOn=" + h + "&fanOff=" + l, "POST");
                        else status.setText("On temperature must be higher than off");
                    } catch (NumberFormatException e) {
                        status.setText("Enter both temperatures");
                    }
                })
                .setNegativeButton("Turn auto off", (d, w) -> send("/set?auto=0", "POST"))
                .show();
    }

    private EditText number(String label, double value, LinearLayout box) {
        box.addView(text(label, 14, Color.GRAY));
        EditText e = new EditText(this);
        e.setInputType(android.text.InputType.TYPE_CLASS_NUMBER | android.text.InputType.TYPE_NUMBER_FLAG_DECIMAL);
        e.setText(String.valueOf(value));
        box.addView(e);
        return e;
    }

    private int dp(int v) { return Math.round(v * getResources().getDisplayMetrics().density); }

    private LinearLayout row(int orientation) {
        LinearLayout l = new LinearLayout(this);
        l.setOrientation(orientation);
        return l;
    }

    private TextView text(String s, int size, int color) {
        TextView t = new TextView(this);
        t.setText(s);
        t.setTextSize(size);
        t.setTextColor(color);
        t.setPadding(dp(6), dp(4), dp(6), dp(4));
        return t;
    }

    private GradientDrawable shape(int color) {
        GradientDrawable g = new GradientDrawable();
        g.setColor(color);
        g.setCornerRadius(dp(20));
        g.setStroke(dp(1), Color.parseColor("#2C3842"));
        return g;
    }

    private TextView bold(String s, int size) {
        TextView t = text(s, size, Color.WHITE);
        t.setTypeface(Typeface.DEFAULT_BOLD);
        return t;
    }

    private TextView sensor(LinearLayout parent, String label) {
        LinearLayout box = row(LinearLayout.VERTICAL);
        TextView value = bold("--", 34);
        box.addView(value);
        box.addView(text(label, 14, MUTED));
        parent.addView(box, new LinearLayout.LayoutParams(0, -2, 1));
        return value;
    }

    private void add(LinearLayout parent, android.view.View v, int width, int weight) {
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(width, -2, weight);
        if (weight == 1) p.height = -1;
        p.setMargins(dp(6), dp(6), dp(6), dp(6));
        parent.addView(v, p);
    }

    // line icons: 0 and 2 bulb, 1 fan, 3 plug
    private static class Icon extends android.view.View {
        private final int type;
        private final android.graphics.Paint p = new android.graphics.Paint(1);

        Icon(android.content.Context c, int type) {
            super(c);
            this.type = type;
            p.setColor(Color.WHITE);
            p.setStyle(android.graphics.Paint.Style.STROKE);
            p.setStrokeWidth(1.6f);
        }

        @Override
        protected void onDraw(android.graphics.Canvas c) {
            p.setColor(isSelected() ? Color.parseColor("#2A1B00") : Color.WHITE);
            c.translate(getWidth() * 0.2f, getHeight() * 0.2f);
            c.scale(getWidth() * 0.6f / 24f, getHeight() * 0.6f / 24f);
            if (type == 1) {
                for (int k = 0; k < 3; k++) {
                    c.drawOval(10, 3, 14, 10.5f, p);
                    c.rotate(120, 12, 12);
                }
                c.drawCircle(12, 12, 1.5f, p);
            } else if (type == 3) {
                c.drawLine(9, 3, 9, 8, p);
                c.drawLine(15, 3, 15, 8, p);
                c.drawRoundRect(7, 8, 17, 16, 3, 3, p);
                c.drawLine(12, 16, 12, 21, p);
            } else {
                c.drawCircle(12, 10, 6, p);
                c.drawLine(10, 18, 14, 18, p);
                c.drawLine(10.5f, 21, 13.5f, 21, p);
            }
        }
    }

}