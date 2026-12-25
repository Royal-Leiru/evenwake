package dev.nxnative.android;

import android.content.Context;
import android.content.SharedPreferences;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.Rect;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.Looper;
import android.os.SystemClock;
import android.view.GestureDetector;
import android.view.MotionEvent;
import android.view.ScaleGestureDetector;
import android.view.SurfaceView;
import android.view.View;

import java.util.ArrayList;
import java.util.List;

/**
 * Evenwake's bottom screen (the Thor's lower screen while a game runs; Prefs.bottomScreen turns it on and off, ThorLowerScreen shows it).
 * Map: where the host knows the game's area maps (Native.bottomMap: Ocarina of Time), the area's own picture, read from the player's game while it runs, with the player on
 * it; else a part of the running picture, enlarged (the game's own minimap to begin with). Live: that enlarged part in every game, moved with a finger, sized with two.
 * Items: Ocarina of Time's counts from its game data (Native.bottomStatus). All sampling is on one background thread; nothing here writes to the game.
 */
final class BottomScreen extends View {
    interface Host { void off(); void apps(); }

    private static final int BG = 0xFF17130D, CARD = 0xFF252017, LINE = 0xFF423725, GOLD = 0xFFF7C06A, ON_GOLD = 0xFF3A2206, TEXT = 0xFFF8F2E8, DIM = 0xFFC4B8A4, RED = 0xFFF0524F, GREEN = 0xFF6BEE9E;
    private static final int MAP = 0, ITEMS = 1, LIVE = 2;
    private static final int COPY_MS = 50, STATUS_MS = 200, FPS_MS = 1000;   // 20 pictures of the part, 5 readings of the game data, 1 of the frame rate a second
    /** Native.bottomStatus: life and most life in quarter hearts, magic and most magic, rupees, then the counts of ICON / NAME in order; position on the map picture in 1/10000, heading in 1/10 degrees */
    static final int S_LIFE = 0, S_LIFE_MAX = 1, S_MAGIC = 2, S_MAGIC_MAX = 3, S_RUPEES = 4, S_COUNTS = 5, S_U = 13, S_V = 14, S_YAW = 15, S_N = 16;
    private static final String[] ICON = {"\uD83C\uDFF9", "\uD83D\uDCA3", "\uD83E\uDDE8", "\uD83C\uDF30", "\uD83C\uDF31", "\uD83E\uDEB5", "\uD83E\uDED8", "\uD83D\uDD77\uFE0F"};
    private static final int[] NAME = {R.string.bottom_arrows, R.string.bottom_bombs, R.string.bottom_bombchus, R.string.bottom_nuts, R.string.bottom_seeds, R.string.bottom_sticks, R.string.bottom_beans, R.string.bottom_tokens};

    private final SurfaceView game;
    private final Host host;
    private final String id;
    private final SharedPreferences prefs;
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG), picture = new Paint(Paint.FILTER_BITMAP_FLAG | Paint.ANTI_ALIAS_FLAG);
    private final Handler ui = new Handler(Looper.getMainLooper());
    private HandlerThread thread;
    private Handler worker;
    private final RectF panel = new RectF(), tmp = new RectF(), offButton = new RectF(), appsButton = new RectF();
    private final List<RectF> tabRects = new ArrayList<>();
    private final Path arrow = new Path();
    private final float d;
    private int[] tabs = {LIVE};
    private int tab = LIVE;
    // the live part: its centre and width as shares of the running picture (the height follows the panel's shape)
    private volatile float cx, cy, cw;
    private Bitmap shown, spare;
    private boolean asked;   // the worker's: the host makes pictures of the part
    private static final float MOST = 620;   // the live picture's longer side in pixels at most (vka_pane.c: 640)
    private final int[] status = new int[S_N], seen = new int[S_N];
    private boolean known, seenKnown;
    private volatile float fps, presented;
    private Bitmap area;       // the area's map; replaced when the host has another
    private int areaSerial;
    private float zoom = 1.6f, panX, panY;   // the map picture: 1 fits it whole; pan in panel pixels, 0 follows the player
    private boolean pulled;    // the player moved the map by hand: it stays there until a double tap

    BottomScreen(Context c, SurfaceView game, String id, Host host) {
        super(c);
        this.game = game; this.id = id; this.host = host;
        prefs = Prefs.of(c);
        d = getResources().getDisplayMetrics().density;
        float[] f = part(id);
        cx = prefs.getFloat(key("x"), f[0]); cy = prefs.getFloat(key("y"), f[1]); cw = prefs.getFloat(key("w"), f[2]);
        setBackgroundColor(BG);
        setFocusable(false);
        paint.setTypeface(Typeface.create("sans-serif-medium", Typeface.NORMAL));
    }

    private String key(String k) { return Prefs.gameKey("bottom_" + k, id); }

    /** Where a game keeps its own minimap: centre x, centre y and width, as shares of the picture; the whole picture where it has none */
    private static float[] part(String id) {
        switch (id) {
            case "0400486024DEC000": return new float[] {0.862f, 0.862f, 0.25f};   // Ocarina of Time: bottom right
            case "0400C3F00006E000": return new float[] {0.865f, 0.56f, 0.27f};    // Mario Kart World: the course map, right side
            default: return new float[] {0.5f, 0.5f, 1f};
        }
    }

    // ---- Sampling ----

    void start() {
        if (thread != null) return;
        thread = new HandlerThread("bottom-screen", android.os.Process.THREAD_PRIORITY_BACKGROUND);
        thread.start();
        worker = new Handler(thread.getLooper());
        worker.post(copy); worker.post(read); worker.post(rate);
    }

    void stop() {
        if (thread == null) return;
        worker.removeCallbacksAndMessages(null);
        thread.quitSafely();
        thread = null; worker = null;
        Native.pane(0, 0, 0, 0, 0, 0, 0, null); asked = false;
    }

    private void again(Handler h, Runnable r, long ms) { if (h != null && h == worker) h.postDelayed(r, ms); }

    private java.nio.ByteBuffer pixels;
    private int mostW, mostH;
    private final Runnable copy = new Runnable() {
        @Override public void run() {
            Handler h = worker;
            again(h, this, COPY_MS);
            boolean wanted = tab == LIVE || (tab == MAP && area == null);
            if (h == null || !wanted || panel.isEmpty()) { if (asked) { asked = false; Native.pane(0, 0, 0, 0, 0, 0, 0, null); } return; }
            if (pixels == null) { float k = MOST / Math.max(panel.width(), panel.height()); mostW = (int) (panel.width() * k); mostH = (int) (panel.height() * k); pixels = java.nio.ByteBuffer.allocateDirect(mostW * mostH * 4); }
            RectF p = source(game.getWidth(), game.getHeight());
            asked = true;
            int got = Native.pane(p.left, p.top, p.width(), p.height(), mostW, mostH, 1000 / COPY_MS, pixels);
            if (got == 0) return;
            int w = got >> 16, hh = got & 0xffff;
            Bitmap b; synchronized (BottomScreen.this) { b = spare; spare = null; }
            if (b == null || b.getWidth() != w || b.getHeight() != hh) b = Bitmap.createBitmap(w, hh, Bitmap.Config.ARGB_8888);
            pixels.rewind(); b.copyPixelsFromBuffer(pixels);
            Bitmap to = b;
            ui.post(() -> { synchronized (BottomScreen.this) { spare = shown; shown = to; } invalidate(); });
        }
    };

    /** The live part as shares of the picture: the panel's shape, kept inside the picture */
    private RectF source(int gw, int gh) {
        if (cw >= 1f || gw <= 0 || gh <= 0) return new RectF(0, 0, 1, 1);   // the whole picture, letterboxed when drawn
        float w = Math.min(cw, panel.width() / panel.height() * gh / gw), hh = w * gw / gh * panel.height() / panel.width();
        float l = Math.max(0, Math.min(1 - w, cx - w / 2)), t = Math.max(0, Math.min(1 - hh, cy - hh / 2));
        return new RectF(l, t, l + w, t + hh);
    }

    private final Runnable read = new Runnable() {
        private final int[] now = new int[S_N];
        @Override public void run() {
            Handler h = worker;
            boolean ok = Native.bottomStatus(now) > 0;
            int serial = ok ? Native.bottomMapSerial() : 0;
            Bitmap next = null;
            if (serial != 0 && serial != areaSerial) {
                int[] px = Native.bottomMap();
                if (px != null && px.length > 2 && px.length == 2 + px[0] * px[1]) next = Bitmap.createBitmap(px, 2, px[0], px[0], px[1], Bitmap.Config.ARGB_8888);
            }
            Bitmap map = next; int[] v = now.clone();
            ui.post(() -> {
                boolean change = ok != known || !java.util.Arrays.equals(v, status);
                known = ok;
                System.arraycopy(v, 0, status, 0, S_N);
                if (serial != areaSerial) { areaSerial = serial; area = map; pulled = false; panX = panY = 0; change = true; }
                if (ok && tabs.length == 1) { tabs = new int[] {MAP, ITEMS, LIVE}; tab = Math.max(0, Math.min(LIVE, prefs.getInt(key("tab"), MAP))); requestLayout(); layoutTabs(); change = true; }
                if (change) invalidate();
            });
            again(h, this, STATUS_MS);
        }
    };

    private final Runnable rate = new Runnable() {
        private final float[] f = new float[7];
        @Override public void run() {
            Handler h = worker;
            if (android.system.Os.getenv("NX_BUILD_TAG") != null && Native.fps(f)) { fps = f[0]; presented = f[1]; ui.post(BottomScreen.this::invalidate); }
            again(h, this, FPS_MS);
        }
    };

    // ---- Layout and drawing ----

    private float dp(float v) { return v * d; }

    @Override protected void onSizeChanged(int w, int h, int ow, int oh) { layoutTabs(); }

    private void layoutTabs() {
        float m = dp(12), top = dp(10), hh = dp(42);
        tabRects.clear();
        float x = m;
        for (int ignored : tabs) { tabRects.add(new RectF(x, top, x + dp(78), top + hh)); x += dp(84); }
        offButton.set(getWidth() - m - dp(72), top, getWidth() - m, top + hh);
        appsButton.set(offButton.left - dp(80), top, offButton.left - dp(8), top + hh);
        panel.set(m, top + hh + dp(10), getWidth() - m, getHeight() - dp(16));
    }

    private void text(Canvas c, String s, float x, float y, float size, int color, Paint.Align a) {
        paint.setStyle(Paint.Style.FILL); paint.setTextAlign(a); paint.setTextSize(dp(size)); paint.setColor(color);
        c.drawText(s, x, y, paint);
    }
    private void round(Canvas c, RectF r, float radius, int color) { paint.setStyle(Paint.Style.FILL); paint.setColor(color); c.drawRoundRect(r, dp(radius), dp(radius), paint); }

    @Override protected void onDraw(Canvas c) {
        for (int i = 0; i < tabs.length; i++) {
            RectF r = tabRects.get(i); boolean on = tabs[i] == tab;
            round(c, r, 21, on ? GOLD : CARD);
            text(c, getContext().getString(tabs[i] == MAP ? R.string.bottom_map : tabs[i] == ITEMS ? R.string.bottom_items : R.string.bottom_live), r.centerX(), r.centerY() + dp(6), 16, on ? ON_GOLD : TEXT, Paint.Align.CENTER);
        }
        round(c, appsButton, 21, CARD);
        text(c, getContext().getString(R.string.bottom_apps), appsButton.centerX(), appsButton.centerY() + dp(6), 16, TEXT, Paint.Align.CENTER);
        round(c, offButton, 21, CARD);
        text(c, getContext().getString(R.string.game_off), offButton.centerX(), offButton.centerY() + dp(6), 16, DIM, Paint.Align.CENTER);
        if (fps > 0) text(c, Math.round(fps) + (Math.abs(presented - fps) > 2 ? " \u2192 " + Math.round(presented) : "") + " fps", appsButton.left - dp(10), offButton.centerY() + dp(6), 16, GREEN, Paint.Align.RIGHT);
        if (tab == ITEMS) { items(c); return; }
        c.save();
        tmp.set(panel);
        arrow.reset(); arrow.addRoundRect(tmp, dp(18), dp(18), Path.Direction.CW);
        c.clipPath(arrow);
        c.drawColor(0xFF0E0B07);
        if (tab == MAP && area != null) map(c); else live(c);
        c.restore();
        paint.setStyle(Paint.Style.STROKE); paint.setStrokeWidth(dp(2)); paint.setColor(LINE); c.drawRoundRect(panel, dp(18), dp(18), paint);
        if (known) { hearts(c, panel.left + dp(14), panel.top + dp(14), dp(24)); magic(c); rupees(c); }
    }

    private void live(Canvas c) {
        if (shown == null) return;
        float k = Math.min(panel.width() / shown.getWidth(), panel.height() / shown.getHeight());
        tmp.set(0, 0, shown.getWidth() * k, shown.getHeight() * k);
        tmp.offset(panel.centerX() - tmp.width() / 2, panel.centerY() - tmp.height() / 2);
        c.drawBitmap(shown, null, tmp, picture);
    }

    private void map(Canvas c) {
        float k = Math.min(panel.width() / area.getWidth(), panel.height() / area.getHeight()) * zoom, w = area.getWidth() * k, h = area.getHeight() * k;
        boolean here = status[S_U] >= 0;
        float u = here ? status[S_U] / 10000f : 0.5f, v = here ? status[S_V] / 10000f : 0.5f;
        float x = panel.centerX() - (pulled ? 0.5f : u) * w + panX, y = panel.centerY() - (pulled ? 0.5f : v) * h + panY;
        tmp.set(x, y, x + w, y + h);
        c.drawBitmap(area, null, tmp, picture);
        if (!here) return;
        c.save();
        c.translate(x + u * w, y + v * h);
        c.rotate(status[S_YAW] / 10f);
        arrow.reset(); arrow.moveTo(0, -dp(15)); arrow.lineTo(dp(11), dp(12)); arrow.lineTo(0, dp(6)); arrow.lineTo(-dp(11), dp(12)); arrow.close();
        paint.setStyle(Paint.Style.FILL); paint.setColor(GOLD); c.drawPath(arrow, paint);
        paint.setStyle(Paint.Style.STROKE); paint.setStrokeWidth(dp(2.5f)); paint.setColor(ON_GOLD); c.drawPath(arrow, paint);
        c.restore();
    }

    /** Hearts in quarters, ten a row, over the picture */
    private float hearts(Canvas c, float x, float y, float size) {
        int max = Math.max(0, Math.min(80, status[S_LIFE_MAX])), n = (max + 3) / 4, life = status[S_LIFE];
        for (int i = 0; i < n; i++) {
            float l = x + i % 10 * size * 1.12f, t = y + i / 10 * size * 1.05f;
            arrow.reset();
            arrow.moveTo(l + size * .5f, t + size * .92f);
            arrow.cubicTo(l - size * .32f, t + size * .38f, l + size * .16f, t - size * .16f, l + size * .5f, t + size * .24f);
            arrow.cubicTo(l + size * .84f, t - size * .16f, l + size * 1.32f, t + size * .38f, l + size * .5f, t + size * .92f);
            arrow.close();
            paint.setStyle(Paint.Style.FILL); paint.setColor(0xCC3A1512); c.drawPath(arrow, paint);
            float part = Math.max(0, Math.min(1, (life - 4 * i) / 4f));
            if (part > 0) { c.save(); c.clipRect(l, t, l + size * part, t + size); paint.setColor(RED); c.drawPath(arrow, paint); c.restore(); }
            paint.setStyle(Paint.Style.STROKE); paint.setStrokeWidth(dp(1.5f)); paint.setColor(0xFFFFE2C8); c.drawPath(arrow, paint);
        }
        return y + (n + 9) / 10 * size * 1.05f;
    }

    private void magic(Canvas c) {
        int max = status[S_MAGIC_MAX];
        if (max <= 0) return;
        float y = panel.top + dp(18) + (status[S_LIFE_MAX] > 40 ? 2 : 1) * dp(26);
        tmp.set(panel.left + dp(14), y, panel.left + dp(150), y + dp(12));
        round(c, tmp, 6, 0xCC10240F);
        tmp.right = tmp.left + tmp.width() * Math.max(0, Math.min(1, status[S_MAGIC] / (float) max));
        round(c, tmp, 6, GREEN);
    }

    private void rupees(Canvas c) {
        String s = "\u25C6 " + status[S_RUPEES];
        paint.setTextSize(dp(20));
        float w = paint.measureText(s) + dp(24);
        tmp.set(panel.right - dp(12) - w, panel.top + dp(12), panel.right - dp(12), panel.top + dp(46));
        round(c, tmp, 17, 0xCC17130D);
        text(c, s, tmp.centerX(), tmp.centerY() + dp(7), 20, GREEN, Paint.Align.CENTER);
    }

    private void items(Canvas c) {
        float y = Math.max(hearts(c, panel.left + dp(4), panel.top + dp(6), dp(32)) + dp(12), panel.top + dp(50));
        text(c, "\u25C6 " + status[S_RUPEES], panel.right - dp(6), panel.top + dp(32), 24, GREEN, Paint.Align.RIGHT);
        if (status[S_MAGIC_MAX] > 0) {
            tmp.set(panel.left + dp(4), y, panel.right - dp(4), y + dp(14)); round(c, tmp, 7, 0xFF10240F);
            tmp.right = tmp.left + tmp.width() * Math.max(0, Math.min(1, status[S_MAGIC] / (float) status[S_MAGIC_MAX])); round(c, tmp, 7, GREEN);
            y += dp(26);
        }
        int cols = 4; float g = dp(10), w = (panel.width() - g * (cols - 1)) / cols, h = (panel.bottom - y - g) / 2;
        for (int i = 0; i < ICON.length; i++) {
            float l = panel.left + i % cols * (w + g), t = y + i / cols * (h + g); int n = status[S_COUNTS + i];
            tmp.set(l, t, l + w, t + h); round(c, tmp, 16, CARD);
            paint.setAlpha(255);
            float mid = tmp.centerX(), cyy = tmp.centerY();
            text(c, ICON[i], mid, cyy - dp(14), 34, n > 0 ? TEXT : 0x66F8F2E8, Paint.Align.CENTER);
            text(c, String.valueOf(Math.max(0, n)), mid, cyy + dp(24), 26, n > 0 ? GOLD : DIM, Paint.Align.CENTER);
            text(c, getContext().getString(NAME[i]), mid, cyy + dp(46), 13, DIM, Paint.Align.CENTER);
        }
    }

    // ---- Touch ----

    private final ScaleGestureDetector pinch = new ScaleGestureDetector(getContext(), new ScaleGestureDetector.SimpleOnScaleGestureListener() {
        @Override public boolean onScale(ScaleGestureDetector g) {
            if (tab == MAP && area != null) zoom = Math.max(1f, Math.min(8f, zoom * g.getScaleFactor()));
            else { cw = Math.max(0.08f, Math.min(1f, cw / g.getScaleFactor())); saved = false; }
            invalidate();
            return true;
        }
    });
    private boolean saved = true;
    private final GestureDetector finger = new GestureDetector(getContext(), new GestureDetector.SimpleOnGestureListener() {
        @Override public boolean onDown(MotionEvent e) { return true; }
        @Override public boolean onSingleTapUp(MotionEvent e) {
            for (int i = 0; i < tabs.length; i++) if (tabRects.get(i).contains(e.getX(), e.getY())) {
                tab = tabs[i]; prefs.edit().putInt(key("tab"), tab).apply(); performHapticFeedback(android.view.HapticFeedbackConstants.VIRTUAL_KEY); invalidate(); return true;
            }
            if (offButton.contains(e.getX(), e.getY())) host.off();
            else if (appsButton.contains(e.getX(), e.getY())) host.apps();
            return true;
        }
        @Override public boolean onDoubleTap(MotionEvent e) {
            if (!panel.contains(e.getX(), e.getY())) return true;
            if (tab == MAP && area != null) { zoom = 1.6f; panX = panY = 0; pulled = false; }
            else { float[] f = part(id); cx = f[0]; cy = f[1]; cw = f[2]; saved = false; save(); }
            invalidate();
            return true;
        }
        @Override public boolean onScroll(MotionEvent a, MotionEvent b, float dx, float dy) {
            if (tab == ITEMS || a == null || !panel.contains(a.getX(), a.getY())) return true;
            if (tab == MAP && area != null) {
                if (!pulled) {   // from "follows the player" to a fixed place, without a jump
                    float k = Math.min(panel.width() / area.getWidth(), panel.height() / area.getHeight()) * zoom;
                    if (status[S_U] >= 0) { panX = (0.5f - status[S_U] / 10000f) * area.getWidth() * k; panY = (0.5f - status[S_V] / 10000f) * area.getHeight() * k; }
                    pulled = true;
                }
                panX -= dx; panY -= dy;
            } else {
                float half = cw / 2;
                cx = Math.max(half, Math.min(1 - half, cx + dx / panel.width() * cw));
                cy = Math.max(0, Math.min(1, cy + dy / panel.width() * cw * 16 / 9));
                saved = false;
            }
            invalidate();
            return true;
        }
        @Override public void onLongPress(MotionEvent e) { host.apps(); }
    });

    private void save() { if (!saved) { saved = true; prefs.edit().putFloat(key("x"), cx).putFloat(key("y"), cy).putFloat(key("w"), cw).apply(); } }

    @Override public boolean onTouchEvent(MotionEvent e) {
        pinch.onTouchEvent(e);
        if (!pinch.isInProgress()) finger.onTouchEvent(e);
        if (e.getActionMasked() == MotionEvent.ACTION_UP) save();
        return true;
    }
}
