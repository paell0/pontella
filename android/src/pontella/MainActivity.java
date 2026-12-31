package pontella.viewer;

import android.app.Activity;
import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Path;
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
    private CursorLayer cursor;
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
        cursor = new CursorLayer(this);
        root.addView(cursor, new FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));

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
        viewer = new Viewer(this, this);
        setContentView(root);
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
        if (!on) cursor.set(0, 0, false);
    }
    @Override public void cursor(int x, int y, boolean visible) { cursor.set(x, y, visible); }
    @Override public int width() { return width; }
    @Override public int height() { return height; }

    @Override public void surfaceCreated(SurfaceHolder h) { if (viewer != null) viewer.setSurface(h.getSurface()); }
    @Override public void surfaceChanged(SurfaceHolder h, int f, int w, int ht) { if (viewer != null) viewer.setSurface(h.getSurface()); }
    @Override public void surfaceDestroyed(SurfaceHolder h) { if (viewer != null) viewer.setSurface(null); }

    private final class CursorLayer extends View {
        private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint edge = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Path arrow = new Path();
        private int x, y;
        private boolean visible;

        CursorLayer(Context ctx) {
            super(ctx);
            fill.setColor(Color.WHITE);
            fill.setStyle(Paint.Style.FILL);
            edge.setColor(Color.BLACK);
            edge.setStyle(Paint.Style.STROKE);
            edge.setStrokeWidth(2f);
            setWillNotDraw(false);
        }

        void set(int nx, int ny, boolean on) {
            x = nx; y = ny; visible = on;
            invalidate();
        }

        @Override protected void onDraw(Canvas c) {
            if (!visible || width <= 0 || height <= 0) return;
            float sx = getWidth() / (float) width, sy = getHeight() / (float) height;
            float px = x * sx, py = y * sy;
            arrow.reset();
            arrow.moveTo(px, py);
            arrow.lineTo(px, py + 18);
            arrow.lineTo(px + 5, py + 14);
            arrow.lineTo(px + 9, py + 22);
            arrow.lineTo(px + 12, py + 20);
            arrow.lineTo(px + 8, py + 13);
            arrow.lineTo(px + 14, py + 13);
            arrow.close();
            c.drawPath(arrow, fill);
            c.drawPath(arrow, edge);
        }
    }
}
