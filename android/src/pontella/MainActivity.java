package pontella;

import android.app.Activity;
import android.graphics.Color;
import android.os.Bundle;
import android.util.DisplayMetrics;
import android.view.Gravity;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.TextView;

public class MainActivity extends Activity implements Viewer.Ui, SurfaceHolder.Callback {
    private Viewer viewer;
    private TextView status, code, peer;
    private LinearLayout prompt, home;
    private SurfaceView surface;
    private int width = 1280, height = 800;

    @Override protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON | WindowManager.LayoutParams.FLAG_FULLSCREEN);
        DisplayMetrics m = new DisplayMetrics();
        getWindowManager().getDefaultDisplay().getMetrics(m);
        try { getWindowManager().getDefaultDisplay().getRealMetrics(m); } catch (Throwable ignored) {}
        width = m.widthPixels;
        height = m.heightPixels;

        FrameLayout root = new FrameLayout(this);
        root.setBackgroundColor(Color.BLACK);
        surface = new SurfaceView(this);
        surface.getHolder().addCallback(this);
        root.addView(surface, new FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));

        home = new LinearLayout(this);
        home.setOrientation(LinearLayout.VERTICAL);
        home.setGravity(Gravity.CENTER);
        home.setBackgroundColor(0xE0000000);
        status = label(28);
        home.addView(status);
        TextView hint = label(18);
        hint.setText("Open Pontella on the computer, pair, then choose Use and Extend.");
        home.addView(hint);
        root.addView(home, new FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));

        prompt = new LinearLayout(this);
        prompt.setOrientation(LinearLayout.VERTICAL);
        prompt.setGravity(Gravity.CENTER);
        prompt.setBackgroundColor(0xF0000000);
        prompt.setVisibility(View.GONE);
        peer = label(22);
        code = label(48);
        prompt.addView(peer);
        prompt.addView(code);
        TextView ask = label(18);
        ask.setText("Is this the same number as on the computer?");
        prompt.addView(ask);
        LinearLayout row = new LinearLayout(this);
        row.setGravity(Gravity.CENTER);
        Button no = new Button(this); no.setText("No, cancel");
        Button yes = new Button(this); yes.setText("Yes, it matches");
        no.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { if (viewer != null) viewer.confirm(false); } });
        yes.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { if (viewer != null) viewer.confirm(true); } });
        row.addView(no); row.addView(yes);
        prompt.addView(row);
        root.addView(prompt, new FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));
        setContentView(root);

        viewer = new Viewer(this, this);
        try { viewer.start(); }
        catch (Exception e) { status.setText("Could not start: " + e.getMessage()); }
    }

    private TextView label(int sp) {
        TextView t = new TextView(this);
        t.setTextColor(Color.WHITE);
        t.setTextSize(sp);
        t.setGravity(Gravity.CENTER);
        t.setPadding(24, 16, 24, 16);
        return t;
    }

    @Override protected void onDestroy() {
        if (viewer != null) viewer.stop();
        super.onDestroy();
    }

    @Override public void status(String text) {
        status.setText(text == null ? "" : text);
        home.setVisibility(text == null || text.isEmpty() ? View.GONE : View.VISIBLE);
    }
    @Override public void code(String name, String digits) {
        peer.setText("Pair with “" + name + "”");
        code.setText(digits.substring(0, 3) + " " + digits.substring(3));
        prompt.setVisibility(View.VISIBLE);
        home.setVisibility(View.GONE);
    }
    @Override public void hidePrompt() { prompt.setVisibility(View.GONE); }
    @Override public void picture(boolean on) {
        home.setVisibility(on ? View.GONE : View.VISIBLE);
        if (!on) status.setText("Waiting for a computer…");
    }
    @Override public int width() { return width; }
    @Override public int height() { return height; }

    @Override public void surfaceCreated(SurfaceHolder h) { if (viewer != null) viewer.setSurface(h.getSurface()); }
    @Override public void surfaceChanged(SurfaceHolder h, int f, int w, int ht) { if (viewer != null) viewer.setSurface(h.getSurface()); }
    @Override public void surfaceDestroyed(SurfaceHolder h) { if (viewer != null) viewer.setSurface(null); }
}
