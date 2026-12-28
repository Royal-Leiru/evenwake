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
import android.text.Layout;
import android.text.StaticLayout;
import android.text.TextPaint;
import android.text.TextUtils;
import android.view.GestureDetector;
import android.view.MotionEvent;
import android.view.ScaleGestureDetector;
import android.view.SurfaceView;
import android.view.View;

import java.util.ArrayList;
import java.util.List;

/**
 * Evenwake's bottom screen (the Thor's lower screen while a game runs; Prefs.bottomScreen turns it on and off, ThorLowerScreen shows it).
 * Ocarina of Time has a map and its quests: Native.bottomMap gives the area's own picture, or a dungeon's floor with only the rooms the player has been in, read from the player's game while
 * it runs; Native.bottomText the quests that are open; around both stand the hearts, the magic, the rupees, the item on ZR, the Gold Skulltulas and the Pieces of Heart (Native.bottomStatus).
 * What the host cannot tell is said to be missing, never guessed. Live, in every game: a part of the running picture, enlarged, moved with a finger, sized with two.
 * All sampling is on one background thread; nothing here writes to the game.
 */
final class BottomScreen extends View {
    interface Host { void off(); void apps(); }

    private static final int BG = 0xFF17130D, INK = 0xFF0C0A07, CARD = 0xE61B1712, TAB = 0xFF221E18, LINE = 0xFF423725, GOLD = 0xFFF7C06A, ON_GOLD = 0xFF3A2206, TEXT = 0xFFF8F2E8, DIM = 0xFFC4B8A4, RED = 0xFFF0524F, GREEN = 0xFF8FEB96;
    private static final int MAP = 0, QUESTS = 1, LIVE = 2, APPS = 3, OFF = 4;
    private static final int[] TAB_NAME = {R.string.bottom_map, R.string.bottom_quests, R.string.bottom_live, R.string.bottom_apps, R.string.game_off};
    private static final int COPY_MS = 50, STATUS_MS = 200, FPS_MS = 1000;   // 20 pictures of the part, 5 readings of the game data, 1 of the frame rate a second
    /** Native.bottomStatus (oot_bottom.c): life in quarter hearts, -1 for what is not known, the map position in 1/10000, the heading in 1/10 degrees, a dungeon's floors from the lowest */
    static final int S_LIFE = 0, S_LIFE_MAX = 1, S_MAGIC = 2, S_MAGIC_MAX = 3, S_RUPEES = 4, S_ITEM = 5, S_ITEM_COUNT = 6, S_TOKENS = 7, S_PIECES = 8, S_U = 9, S_V = 10, S_YAW = 11, S_MAP = 12, S_MAP_SERIAL = 13, S_FLOOR = 14,
            S_FLOORS = 15, S_FLOOR_FIRST = 16, S_FLOOR_BEEN = 17, S_QUESTS = 18, S_N = 19;
    private static final int ALL_TOKENS = 100, PIECES_A_HEART = 4, TOKEN_ICON = 200, NO_MAP = 0, DUNGEON = 2;
    /** Native.bottomMarks: five numbers each; the kinds that are not one of the game's icon numbers */
    private static final int M_N = 5, M_BOSS = 0, M_CHEST = 100, M_LOCK = 101, M_BOSS_LOCK = 102, M_TOKEN = 103, M_HEART = 104, M_DUNGEON = 105, MARKS_EVERY = 5;

    private final SurfaceView game;
    private final Host host;
    private final String id;
    private final SharedPreferences prefs;
    private final TextPaint paint = new TextPaint(Paint.ANTI_ALIAS_FLAG);
    private final Paint picture = new Paint(Paint.FILTER_BITMAP_FLAG | Paint.ANTI_ALIAS_FLAG);
    private final Typeface medium = Typeface.create("sans-serif-medium", Typeface.NORMAL);
    private final Handler ui = new Handler(Looper.getMainLooper());
    private HandlerThread thread;
    private Handler worker;
    private final RectF panel = new RectF(), tmp = new RectF();
    private final RectF[] card = {new RectF(), new RectF(), new RectF()};
    private final List<RectF> tabRects = new ArrayList<>();
    private final Path shape = new Path(), clip = new Path();
    private float unit = 1;   // the layout's measure: a 1047th of the screen's width, or a 912th of its height where that is less
    private int[] tabs = {LIVE, APPS, OFF};
    private int tab = LIVE;
    // the live part: its centre and width as shares of the running picture (the height follows the panel's shape)
    private volatile float cx, cy, cw;
    private Bitmap shown, spare;
    private boolean asked;   // the worker's: the host makes pictures of the part
    private static final float MOST = 620;   // the live picture's longer side in pixels at most (vka_pane.c: 640)
    private final int[] status = new int[S_N];
    private boolean known;
    private volatile float fps, presented;
    private Bitmap area, itemIcon, tokenIcon;   // the map; the pictures of the item on ZR and of the token
    private int[] exits = {}, marks = {};
    private String place = "";
    private String[] quests = {};
    private float questScroll, questHeight;
    private volatile int look = -1;             // the dungeon floor looked at, -1 the player's own
    private float zoom = 1.6f, panX, panY;      // the map picture: 1 fits it whole; pan in panel pixels, 0 follows the player
    private boolean pulled;                     // the player moved the map by hand: it stays there until a double tap or another floor
    private float[] drawn = {0, 0, 1, 1};       // the part of the map picture that something is drawn on: left, top, right, bottom as shares of it

    BottomScreen(Context c, SurfaceView game, String id, Host host) {
        super(c);
        this.game = game; this.id = id; this.host = host;
        prefs = Prefs.of(c);
        float[] f = part(id);
        cx = prefs.getFloat(key("x"), f[0]); cy = prefs.getFloat(key("y"), f[1]); cw = prefs.getFloat(key("w"), f[2]);
        setBackgroundColor(BG);
        setFocusable(false);
        paint.setTypeface(medium);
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
            boolean wanted = tab == LIVE;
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

    private static Bitmap bitmap(int[] px) { return px != null && px.length > 2 && px.length == 2 + px[0] * px[1] ? Bitmap.createBitmap(px, 2, px[0], px[0], px[1], Bitmap.Config.ARGB_8888) : null; }
    private static Bitmap icon(int which) {
        Bitmap b = which < 0 ? null : bitmap(Native.bottomIcon(which));
        return b == null || b.getWidth() <= 160 ? b : Bitmap.createScaledBitmap(b, 160, 160 * b.getHeight() / b.getWidth(), true);
    }
    /** The part of a map picture something is drawn on */
    private static float[] extent(int[] px) {
        int w = px[0], h = px[1], l = w, t = h, r = 0, b = 0;
        for (int y = 0; y < h; y += 4) for (int x = 0, at = 2 + y * w; x < w; x += 4) if (px[at + x] >>> 24 > 40) { if (x < l) l = x; if (x > r) r = x; if (y < t) t = y; if (y > b) b = y; }
        return r <= l || b <= t ? new float[] {0, 0, 1, 1} : new float[] {l / (float) w, t / (float) h, (r + 4) / (float) w, (b + 4) / (float) h};
    }
    private static String words(int what) { byte[] b = Native.bottomText(what); return b == null ? "" : new String(b, java.nio.charset.StandardCharsets.UTF_8); }

    private final Runnable read = new Runnable() {
        private final int[] now = new int[S_N];
        private int mapSerial, mapFloor = -2, questSerial, item = -2, floor = -1, scene = -1;   // what the pictures and texts on the screen were made for
        private Bitmap map, itemPicture, token;
        private int[] ways = {}, signs = {};
        private int turn;
        private float[] part = {0, 0, 1, 1};
        private String name = "";
        private String[] open = {};
        @Override public void run() {
            Handler h = worker;
            boolean ok = Native.bottomStatus(now) > 0;
            boolean fresh = false;
            if (ok) {
                if (now[S_FLOOR] != floor || now[S_MAP] != scene) { floor = now[S_FLOOR]; scene = now[S_MAP]; look = -1; follow(); }   // the player went to another floor: the map follows
                int at = look;
                if (now[S_MAP_SERIAL] != mapSerial || at != mapFloor) {
                    mapSerial = now[S_MAP_SERIAL]; mapFloor = at; fresh = true;
                    int[] px = now[S_MAP] == NO_MAP ? null : Native.bottomMap(at);
                    map = bitmap(px);
                    if (map != null) part = extent(px);
                    ways = map == null ? new int[0] : Native.bottomExits(at);
                    String was = name; name = words(1); if (!name.equals(was)) follow();
                }
                if (fresh || turn++ % MARKS_EVERY == 0) {   // once a second: a chest is opened, a shop met without another map
                    int[] s = map == null ? new int[0] : Native.bottomMarks(at);
                    if (!java.util.Arrays.equals(s, signs)) { signs = s; fresh = true; }
                }
                if (now[S_QUESTS] != questSerial) { questSerial = now[S_QUESTS]; String q = words(0); open = q.isEmpty() ? new String[0] : q.split("\n"); fresh = true; }
                if (now[S_ITEM] != item) { item = now[S_ITEM]; itemPicture = icon(item); fresh = true; }
                if (token == null) { token = icon(TOKEN_ICON); fresh = true; }
            }
            Bitmap m = map, i = itemPicture, t = token; int[] v = now.clone(), w = ways, s = signs; float[] d = part; String n = name; String[] q = open; boolean made = fresh;
            ui.post(() -> {
                boolean change = made || ok != known || !java.util.Arrays.equals(v, status);
                known = ok;
                System.arraycopy(v, 0, status, 0, S_N);
                area = m; itemIcon = i; tokenIcon = t; exits = w; marks = s; drawn = d; place = n; quests = q;
                if (ok && tabs.length == 3) { tabs = new int[] {MAP, QUESTS, LIVE, APPS, OFF}; tab = Math.max(MAP, Math.min(LIVE, prefs.getInt(key("tab"), MAP))); layoutTabs(); change = true; }
                if (change) invalidate();
            });
            again(h, this, STATUS_MS);
        }
        private void follow() { ui.post(() -> { pulled = false; panX = panY = 0; }); }   // another place or floor: the map follows the player again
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

    private float u(float v) { return v * unit; }

    @Override protected void onSizeChanged(int w, int h, int ow, int oh) { layoutTabs(); }

    private void layoutTabs() {
        float w = getWidth(), h = getHeight();
        if (w <= 0 || h <= 0) return;
        unit = Math.min(w / 1047f, h / 912f);
        panel.set(u(22), u(18), w - u(22), h - u(30));
        float right = w - u(27), top = u(112);
        float[] tall = {140, 152, 152};
        for (int i = 0; i < 3; i++) { card[i].set(right - u(120), top, right, top + u(tall[i])); top += u(tall[i] + 14); }
        tabRects.clear();
        float each = (w - u(20)) / tabs.length;
        for (int i = 0; i < tabs.length; i++) tabRects.add(new RectF(u(10) + i * each, panel.bottom - u(64), u(10) + (i + 1) * each, panel.bottom));
    }
    private float tabsTop() { return panel.bottom - u(78); }

    private void text(Canvas c, String s, float x, float y, float size, int color, Paint.Align a) {
        paint.setStyle(Paint.Style.FILL); paint.setTextAlign(a); paint.setTextSize(u(size)); paint.setColor(color);
        c.drawText(s, x, y, paint);
    }
    private void shaded(Canvas c, String s, float x, float y, float size, int color, Paint.Align a) {   // readable on a bright map too
        paint.setStyle(Paint.Style.STROKE); paint.setStrokeJoin(Paint.Join.ROUND); paint.setStrokeWidth(u(size * 0.24f)); paint.setTextAlign(a); paint.setTextSize(u(size)); paint.setColor(0xE6120E08);
        c.drawText(s, x, y, paint); paint.setStrokeJoin(Paint.Join.MITER);
        text(c, s, x, y, size, color, a);
    }
    private void round(Canvas c, RectF r, float radius, int color) { paint.setStyle(Paint.Style.FILL); paint.setColor(color); c.drawRoundRect(r, u(radius), u(radius), paint); }
    private void edge(Canvas c, RectF r, float radius, float width, int color) { paint.setStyle(Paint.Style.STROKE); paint.setStrokeWidth(u(width)); paint.setColor(color); c.drawRoundRect(r, u(radius), u(radius), paint); }
    private StaticLayout lines(String s, float size, int color, float width, Layout.Alignment a, int most) {
        TextPaint p = new TextPaint(paint); p.setStyle(Paint.Style.FILL); p.setTextAlign(Paint.Align.LEFT); p.setTextSize(u(size)); p.setColor(color);
        return StaticLayout.Builder.obtain(s, 0, s.length(), p, Math.max(1, (int) width)).setAlignment(a).setMaxLines(most).setEllipsize(TextUtils.TruncateAt.END).build();
    }

    @Override protected void onDraw(Canvas c) {
        c.save();
        clip.reset(); clip.addRoundRect(panel, new float[] {u(24), u(24), u(24), u(24), 0, 0, 0, 0}, Path.Direction.CW);
        c.clipPath(clip);
        c.drawColor(INK);
        if (tab == LIVE) live(c);
        else if (known && tab == MAP) map(c);
        else if (known) quests(c);
        c.restore();
        paint.setStyle(Paint.Style.STROKE); paint.setStrokeWidth(u(3)); paint.setColor(LINE); c.drawPath(clip, paint);
        if (known) {
            float y = hearts(c, u(52), u(37), u(46)) + u(14);
            y = magic(c, y); rupees(c, y);
            if (tab != LIVE) cards(c);
        }
        if (fps > 0) shaded(c, Math.round(fps) + (Math.abs(presented - fps) > 2 ? " \u2192 " + Math.round(presented) : "") + " fps", getWidth() - u(36), u(54), 27, GREEN, Paint.Align.RIGHT);
        tabs(c);
    }

    /** The raised tabs: each a trapezoid over its right neighbour's edge, the open one higher and gold; from the last to the first, the open one on top */
    private void tabs(Canvas c) {
        paint.setStyle(Paint.Style.FILL); paint.setColor(BG); c.drawRect(0, panel.bottom, getWidth(), getHeight(), paint);
        int open = 0;
        for (int i = tabs.length - 1; i >= 0; i--) if (tabs[i] == tab) open = i; else tab(c, i, false);
        tab(c, open, true);
        paint.setStyle(Paint.Style.STROKE); paint.setStrokeWidth(u(3)); paint.setColor(LINE); c.drawLine(0, panel.bottom, getWidth(), panel.bottom, paint);
    }
    private void tab(Canvas c, int i, boolean on) {
        RectF r = tabRects.get(i); float t = r.top - (on ? u(13) : 0), s = u(26), k = u(9);
        shape.reset(); shape.moveTo(r.left - u(8), r.bottom); shape.lineTo(r.left + s - k / 2, t + k); shape.quadTo(r.left + s, t, r.left + s + k, t);
        shape.lineTo(r.right - s + u(8), t); shape.quadTo(r.right - s + u(8) + k, t, r.right - s + u(8) + k * 1.4f, t + k); shape.lineTo(r.right + u(10), r.bottom); shape.close();
        paint.setShadowLayer(u(8), 0, u(2), 0xB0000000);
        paint.setStyle(Paint.Style.FILL); paint.setColor(on ? GOLD : TAB); c.drawPath(shape, paint); paint.clearShadowLayer();
        paint.setStyle(Paint.Style.STROKE); paint.setStrokeWidth(u(2.5f)); paint.setColor(on ? 0xFFFFDC9C : 0xFF4A4335); c.drawPath(shape, paint);
        String s1 = getContext().getString(TAB_NAME[tabs[i]]);
        paint.setTextSize(u(28)); float room = r.width() - u(44), w = paint.measureText(s1);
        text(c, s1, r.centerX(), (t + r.bottom) / 2 + u(10), w > room ? 28 * room / w : 28, on ? ON_GOLD : tabs[i] == OFF ? DIM : TEXT, Paint.Align.CENTER);
    }

    private void cards(Canvas c) {
        for (RectF r : card) { round(c, r, 15, CARD); edge(c, r, 15, 3, LINE); }
        RectF r = card[0];
        tmp.set(r.centerX() - u(20), r.top + u(10), r.centerX() + u(20), r.top + u(36)); round(c, tmp, 5, 0xFFD9D4CB); text(c, "ZR", tmp.centerX(), tmp.bottom - u(5), 21, 0xFF26221C, Paint.Align.CENTER);
        int n = status[S_ITEM_COUNT]; boolean counted = n >= 0;
        if (itemIcon != null) image(c, itemIcon, r.centerX(), r.top + u(counted ? 70 : 84), u(counted ? 64 : 82)); else text(c, "\u2013", r.centerX(), r.top + u(92), 34, DIM, Paint.Align.CENTER);
        if (counted) text(c, Integer.toString(n), r.centerX(), r.bottom - u(13), 27, n > 0 ? TEXT : RED, Paint.Align.CENTER);
        r = card[1]; label(c, R.string.bottom_skulltulas, r);
        if (tokenIcon != null) image(c, tokenIcon, r.centerX(), r.top + u(86), u(54));
        text(c, status[S_TOKENS] < 0 ? "\u2013" : status[S_TOKENS] + "/" + ALL_TOKENS, r.centerX(), r.bottom - u(13), 25, GREEN, Paint.Align.CENTER);
        r = card[2]; label(c, R.string.bottom_heart_pieces, r);
        heart(c, r.centerX() - u(20), r.top + u(66), u(40), Math.max(0, status[S_PIECES]) / (float) PIECES_A_HEART);
        text(c, status[S_PIECES] < 0 ? "\u2013" : status[S_PIECES] + "/" + PIECES_A_HEART, r.centerX(), r.bottom - u(13), 25, GREEN, Paint.Align.CENTER);
    }
    private void label(Canvas c, int name, RectF r) {
        StaticLayout l = lines(getContext().getString(name), 19, TEXT, r.width() - u(8), Layout.Alignment.ALIGN_CENTER, 2);
        c.save(); c.translate(r.left + u(4), r.top + u(32) - l.getHeight() / 2f); l.draw(c); c.restore();
    }
    private void image(Canvas c, Bitmap b, float x, float y, float size) {
        float k = size / Math.max(b.getWidth(), b.getHeight()), w = b.getWidth() * k / 2, h = b.getHeight() * k / 2;
        tmp.set(x - w, y - h, x + w, y + h); c.drawBitmap(b, null, tmp, picture);
    }

    private void live(Canvas c) {
        if (shown == null) return;
        float k = Math.min(panel.width() / shown.getWidth(), panel.height() / shown.getHeight());
        tmp.set(0, 0, shown.getWidth() * k, shown.getHeight() * k);
        tmp.offset(panel.centerX() - tmp.width() / 2, panel.centerY() - tmp.height() / 2);
        c.drawBitmap(shown, null, tmp, picture);
    }

    private float middleX() { return (panel.left + card[0].left) / 2; }
    private float middleY() { return (panel.top + tabsTop()) / 2; }
    private float mapScale() {   // a map with little on it so far is drawn up to half as large again
        float whole = Math.min(panel.width() / area.getWidth(), panel.height() / area.getHeight()), wide = (drawn[2] - drawn[0]) * area.getWidth() * whole * 1.6f, high = (drawn[3] - drawn[1]) * area.getHeight() * whole * 1.6f;
        return whole * zoom * Math.max(1, Math.min(1.5f, 0.75f * Math.min((card[0].left - panel.left) / wide, (tabsTop() - panel.top) / high)));
    }

    /** The map's scale and its left upper corner: moved by hand; another floor, whole; else the player in the middle, as far as the drawn part fills the place between the cards and the tabs */
    private float[] view() {
        float k = mapScale(), w = area.getWidth(), h = area.getHeight(), wide = card[0].left - panel.left, high = tabsTop() - panel.top;
        if (pulled) return new float[] {k, middleX() - w * k / 2 + panX, middleY() - h * k / 2 + panY};
        if (look >= 0) k = Math.min(k * 1.4f, 0.94f * Math.min(wide / ((drawn[2] - drawn[0]) * w), high / ((drawn[3] - drawn[1]) * h)));
        boolean follow = look < 0 && status[S_U] >= 0;
        return new float[] {k, along(follow ? status[S_U] / 10000f : -1, drawn[0], drawn[2], w * k, panel.left, wide), along(follow ? status[S_V] / 10000f : -1, drawn[1], drawn[3], h * k, panel.top, high)};
    }
    private float along(float at, float from, float to, float size, float start, float room) {
        float middle = start + room / 2, gap = u(40);
        if (at < 0 || (to - from) * size <= room - 2 * gap) return middle - (from + to) / 2 * size;   // all of it fits
        return Math.max(start + room - gap - to * size, Math.min(start + gap - from * size, middle - at * size));
    }
    /** From "follows the player" to a fixed place, without a jump */
    private void pull() {
        if (pulled || area == null) return;
        float[] at = view();
        zoom *= at[0] / mapScale();
        panX = at[1] + area.getWidth() * at[0] / 2 - middleX(); panY = at[2] + area.getHeight() * at[0] / 2 - middleY();
        pulled = true;
    }

    private void map(Canvas c) {
        if (area == null) {   // the game has no picture of this place, or what has been found of it cannot be told
            text(c, place, middleX(), middleY() - u(14), 34, GOLD, Paint.Align.CENTER);
            StaticLayout l = lines(getContext().getString(R.string.bottom_no_map), 27, DIM, card[0].left - panel.left - u(120), Layout.Alignment.ALIGN_CENTER, 3);
            c.save(); c.translate(panel.left + u(60), middleY() + u(12)); l.draw(c); c.restore();
            return;
        }
        float[] at = view();
        float w = area.getWidth() * at[0], h = area.getHeight() * at[0], x = at[1], y = at[2], pu = status[S_U] / 10000f, pv = status[S_V] / 10000f;
        boolean here = status[S_U] >= 0;
        tmp.set(x, y, x + w, y + h);
        c.drawBitmap(area, null, tmp, picture);
        for (int i = 0; i + 2 < exits.length; i += 3) exit(c, x + exits[i] / 10000f * w, y + exits[i + 1] / 10000f * h, exits[i + 2]);
        int floor = look < 0 ? status[S_FLOOR] : look;
        for (int i = 0; i + M_N <= marks.length; i += M_N) if (status[S_MAP] != DUNGEON || marks[i + 4] == floor) mark(c, marks[i], x + marks[i + 1] / 10000f * w, y + marks[i + 2] / 10000f * h, marks[i + 3] == 1);
        if (here && (look < 0 || look == status[S_FLOOR])) {
            boolean off = status[S_MAP] == DUNGEON && area.getPixel(Math.min(area.getWidth() - 1, (int) (pu * area.getWidth())), Math.min(area.getHeight() - 1, (int) (pv * area.getHeight()))) >>> 24 < 40;   // a boss's room is not on the picture
            c.save();
            c.translate(x + pu * w, y + pv * h);
            c.rotate(status[S_YAW] / 10f);
            shape.reset(); shape.moveTo(0, -u(30)); shape.lineTo(u(21), u(24)); shape.lineTo(0, u(12)); shape.lineTo(-u(21), u(24)); shape.close();
            if (!off) { paint.setStyle(Paint.Style.FILL); paint.setColor(GOLD); c.drawPath(shape, paint); }
            paint.setStyle(Paint.Style.STROKE); paint.setStrokeWidth(u(5)); paint.setColor(off ? GOLD : ON_GOLD); c.drawPath(shape, paint);
            c.restore();
        }
        if (status[S_MAP] == DUNGEON) for (int i = 0; i < status[S_FLOORS]; i++) {
            RectF r = floorRect(i); int f = status[S_FLOOR_FIRST] + i; boolean seen = i == (look < 0 ? status[S_FLOOR] : look), been = been(i);
            round(c, r, 10, seen ? GOLD : CARD); edge(c, r, 10, 2.5f, i == status[S_FLOOR] ? GOLD : LINE);
            text(c, f < 0 ? "B" + -f : f + 1 + "F", r.centerX(), r.centerY() + u(9), 25, seen ? ON_GOLD : been ? TEXT : 0x60C4B8A4, Paint.Align.CENTER);
            for (int m = 0; m + M_N <= marks.length; m += M_N) if (marks[m] == M_BOSS && marks[m + 4] == i) boss(c, r.right + u(22), r.centerY(), u(15));
        }
    }
    private boolean been(int floor) { return floor == status[S_FLOOR] || (status[S_FLOOR_BEEN] >= 0 && (status[S_FLOOR_BEEN] >> floor & 1) != 0); }
    /** A dungeon's floors, the highest on top, under the rupees */
    private RectF floorRect(int i) { float t = u(200) + (status[S_LIFE_MAX] > 40 ? u(48) : 0) + (status[S_FLOORS] - 1 - i) * u(54); return new RectF(u(44), t, u(114), t + u(46)); }
    /** A way out, as the game marks it: two chevrons, up when not turned */
    private void exit(Canvas c, float x, float y, int turn) {
        c.save(); c.translate(x, y); c.rotate(turn);
        shape.reset();
        for (int i = 0; i < 2; i++) { float o = u(6) - i * u(11); shape.moveTo(-u(13), o + u(6)); shape.lineTo(0, o - u(6)); shape.lineTo(u(13), o + u(6)); }
        paint.setStyle(Paint.Style.STROKE); paint.setStrokeWidth(u(10)); paint.setColor(0xFFFFF0CC); c.drawPath(shape, paint);
        paint.setStrokeWidth(u(5)); paint.setColor(0xFF6A2F12); c.drawPath(shape, paint);
        c.restore();
    }

    /** Something the game marks on its own map, drawn with shapes of our own and the system's symbols; a tick for what is opened or taken */
    private void mark(Canvas c, int kind, float x, float y, boolean done) {
        float s = u(15);
        switch (kind) {
            case M_BOSS: boss(c, x, y, u(19)); return;
            case M_CHEST:
                tmp.set(x - s, y - s * .75f, x + s, y + s * .75f);
                round(c, tmp, 5, done ? 0xFF8A6A4C : 0xFFE8842B); edge(c, tmp, 5, 3, ON_GOLD);
                paint.setStrokeWidth(u(3)); c.drawLine(tmp.left, y - s * .1f, tmp.right, y - s * .1f, paint);
                tmp.set(x - u(3.5f), y - u(4), x + u(3.5f), y + u(4)); round(c, tmp, 2, 0xFFFFE9B0);
                break;
            case M_LOCK: case M_BOSS_LOCK:
                shape.reset(); shape.moveTo(x, y - s); shape.lineTo(x + s, y); shape.lineTo(x, y + s); shape.lineTo(x - s, y); shape.close();
                fill(c, kind == M_LOCK ? 0xFF4DAA63 : 0xFFD8432F, 0xFFFFF0CC);
                paint.setStyle(Paint.Style.FILL); paint.setColor(0xFF1B1712); c.drawCircle(x, y - u(2.5f), u(3.6f), paint); c.drawRect(x - u(1.6f), y - u(1), x + u(1.6f), y + u(7), paint);
                return;
            case M_TOKEN: skull(c, x, y, u(11), 0xFFE2B33C); break;
            case M_HEART: heart(c, x - u(12), y - u(12), u(24), 1); break;
            case M_DUNGEON:
                shape.reset(); shape.moveTo(x - s, y + s); shape.lineTo(x - s, y - u(1)); shape.arcTo(x - s, y - s * 1.1f, x + s, y + s * .9f, 180, 180, false); shape.lineTo(x + s, y + s); shape.close();
                fill(c, 0xFF2A1D12, 0xFFFFF0CC);
                return;
            default:
                String sign = sign(kind);
                if (sign == null) return;
                paint.setStyle(Paint.Style.FILL); paint.setColor(0xFFFFF0CC); c.drawCircle(x, y, u(20), paint);
                paint.setStyle(Paint.Style.STROKE); paint.setStrokeWidth(u(3)); paint.setColor(0xFF6A2F12); c.drawCircle(x, y, u(20), paint);
                text(c, sign, x, y + u(9), 25, TEXT, Paint.Align.CENTER);
                return;
        }
        if (!done) return;
        shape.reset(); shape.moveTo(x + u(4), y - u(11)); shape.lineTo(x + u(10), y - u(5)); shape.lineTo(x + u(20), y - u(18));
        paint.setStyle(Paint.Style.STROKE); paint.setStrokeWidth(u(8)); paint.setColor(ON_GOLD); c.drawPath(shape, paint);
        paint.setStrokeWidth(u(4)); paint.setColor(0xFFFFFFFF); c.drawPath(shape, paint);
    }
    private void fill(Canvas c, int color, int line) {
        paint.setStyle(Paint.Style.FILL); paint.setColor(color); c.drawPath(shape, paint);
        paint.setStyle(Paint.Style.STROKE); paint.setStrokeWidth(u(3)); paint.setColor(line); c.drawPath(shape, paint);
    }
    private void skull(Canvas c, float x, float y, float r, int color) {
        shape.reset(); shape.addCircle(x, y - r * .2f, r, Path.Direction.CW); shape.addRect(x - r * .5f, y + r * .5f, x + r * .5f, y + r * 1.15f, Path.Direction.CW);
        paint.setStyle(Paint.Style.STROKE); paint.setStrokeWidth(u(4)); paint.setColor(ON_GOLD); c.drawPath(shape, paint);
        paint.setStyle(Paint.Style.FILL); paint.setColor(color); c.drawPath(shape, paint);
        paint.setColor(0xFF1B1712); c.drawCircle(x - r * .4f, y - r * .1f, r * .26f, paint); c.drawCircle(x + r * .4f, y - r * .1f, r * .26f, paint);
    }
    private void boss(Canvas c, float x, float y, float r) {   // a red skull with horns
        for (int side = -1; side <= 1; side += 2) {
            shape.reset(); shape.moveTo(x + side * r * .35f, y - r * .8f); shape.quadTo(x + side * r * 1.1f, y - r * .7f, x + side * r * .95f, y - r * 1.5f); shape.quadTo(x + side * r * 1.6f, y - r * .6f, x + side * r * .8f, y - r * .1f); shape.close();
            fill(c, RED, ON_GOLD);
        }
        skull(c, x, y, r * .85f, RED);
    }
    /** A place's symbol, by the game's icon number */
    private static String sign(int kind) {
        switch (kind) {
            case 1: return "\uD83C\uDFAD";                             // the mask shop
            case 3: return "\u2694\uFE0F";                             // the training ground
            case 4: return "\uD83D\uDCA3";                             // Bombchus
            case 5: return "\uD83D\uDC7B";                             // the race under the graveyard
            case 6: return "\uD83D\uDC38";                             // the frogs
            case 7: return "\uD83C\uDFF9";                             // archery on horseback
            case 8: return "\uD83D\uDC14";                             // the Cuccos
            case 9: return "\uD83C\uDFC7";                             // the horse race
            case 11: return "\uD83E\uDDDA";                            // a Great Fairy
            case 13: case 14: case 15: case 18: case 19: return "\uD83D\uDECD\uFE0F";   // shops
            case 16: case 17: case 29: return "\uD83E\uDDEA";          // potions
            case 20: case 21: return "\uD83C\uDFAF";                   // shooting
            case 22: return "\uD83C\uDFB3";                            // bowling
            case 23: return "\uD83C\uDFB2";                            // the game of chests
            case 24: return "\uD83D\uDD77\uFE0F";                      // the House of Skulltula
            case 26: return "\u26CF\uFE0F";                            // digging
            case 27: return "\uD83E\uDD3F";                            // diving
            case 28: return "\uD83C\uDFA3";                            // fishing
            case 30: return "\uD83C\uDFFA";                            // the shop of bottled things
            case 32: return "\uD83C\uDFC3";                            // the running man
            case 33: return "\uD83C\uDFAA";                            // the forest stage
            case 34: return "\uD83C\uDF31";                            // beans
            case 35: case 36: case 37: case 38: return "\uD83D\uDD28"; // the carpenters
            default: return kind > 0 && kind < 64 ? "\uD83D\uDC64" : null;   // someone met
        }
    }

    private void quests(Canvas c) {
        float left = panel.left + u(26), right = card[0].left - u(22), top = u(188) + (status[S_LIFE_MAX] > 40 ? u(48) : 0), bottom = tabsTop() - u(8), y = top - questScroll;
        if (quests.length == 0) {
            StaticLayout l = lines(getContext().getString(R.string.bottom_no_quests), 29, DIM, right - left, Layout.Alignment.ALIGN_CENTER, 3);
            c.save(); c.translate(left, (top + bottom - l.getHeight()) / 2); l.draw(c); c.restore();
            questHeight = 0; return;
        }
        c.save(); c.clipRect(left - u(4), top - u(2), right + u(4), bottom);
        for (String q : quests) {
            int cut = q.indexOf('\t');
            StaticLayout name = lines(cut < 0 ? q : q.substring(0, cut), 29, GOLD, right - left - u(44), Layout.Alignment.ALIGN_NORMAL, 2);
            StaticLayout next = lines(cut < 0 ? "" : q.substring(cut + 1), 25, TEXT, right - left - u(44), Layout.Alignment.ALIGN_NORMAL, 8);
            float h = name.getHeight() + next.getHeight() + u(38);
            if (y + h > top && y < bottom) {
                tmp.set(left, y, right, y + h); round(c, tmp, 15, CARD); edge(c, tmp, 15, 2.5f, LINE);
                c.save(); c.translate(left + u(22), y + u(15)); name.draw(c); c.translate(0, name.getHeight() + u(8)); next.draw(c); c.restore();
            }
            y += h + u(12);
        }
        c.restore();
        questHeight = Math.max(0, y + questScroll - u(12) - bottom);
        if (questScroll > questHeight) { questScroll = questHeight; invalidate(); }
    }

    /** One heart, the share of it that is full from the left */
    private void heart(Canvas c, float l, float t, float size, float part) {
        shape.reset();
        shape.moveTo(l + size * .5f, t + size * .92f);
        shape.cubicTo(l - size * .32f, t + size * .38f, l + size * .16f, t - size * .16f, l + size * .5f, t + size * .24f);
        shape.cubicTo(l + size * .84f, t - size * .16f, l + size * 1.32f, t + size * .38f, l + size * .5f, t + size * .92f);
        shape.close();
        paint.setStyle(Paint.Style.FILL); paint.setColor(0xE63A1512); c.drawPath(shape, paint);
        if (part > 0) { c.save(); c.clipRect(l - size * .1f, t - size * .1f, l + size * Math.min(1.1f, part >= 1 ? 1.1f : part), t + size); paint.setColor(RED); c.drawPath(shape, paint); c.restore(); }
        paint.setStyle(Paint.Style.STROKE); paint.setStrokeWidth(u(3)); paint.setColor(0xFFFFE2C8); c.drawPath(shape, paint);
    }
    /** Hearts in quarters, ten a row, over the picture; returns where they end */
    private float hearts(Canvas c, float x, float y, float size) {
        int max = Math.max(0, Math.min(80, status[S_LIFE_MAX])), n = (max + 3) / 4;
        for (int i = 0; i < n; i++) heart(c, x + i % 10 * size * 1.13f, y + i / 10 * size * 1.05f, size, (status[S_LIFE] - 4 * i) / 4f);
        return y + (n + 9) / 10 * size * 1.05f;
    }
    private float magic(Canvas c, float y) {
        int max = status[S_MAGIC_MAX];
        if (max <= 0) return y;
        tmp.set(u(53), y, u(235), y + u(19));
        round(c, tmp, 9, 0xF0141210);
        tmp.inset(u(4), u(4)); tmp.right = tmp.left + tmp.width() * Math.max(0, Math.min(1, status[S_MAGIC] / (float) max));
        round(c, tmp, 6, GREEN);
        return y + u(19);
    }
    private void rupees(Canvas c, float y) {
        shaded(c, "\u25C6", u(53), y + u(44), 27, GREEN, Paint.Align.LEFT);
        shaded(c, String.valueOf(status[S_RUPEES]), u(87), y + u(46), 38, GREEN, Paint.Align.LEFT);
    }

    // ---- Touch ----

    private final ScaleGestureDetector pinch = new ScaleGestureDetector(getContext(), new ScaleGestureDetector.SimpleOnScaleGestureListener() {
        @Override public boolean onScale(ScaleGestureDetector g) {
            if (tab == MAP) {
                if (look >= 0) pull();
                float was = zoom; zoom = Math.max(0.8f, Math.min(8f, zoom * g.getScaleFactor()));
                if (pulled) { panX *= zoom / was; panY *= zoom / was; }
            }
            else if (tab == LIVE) { cw = Math.max(0.08f, Math.min(1f, cw / g.getScaleFactor())); saved = false; }
            invalidate();
            return true;
        }
    });
    private boolean saved = true;
    private final GestureDetector finger = new GestureDetector(getContext(), new GestureDetector.SimpleOnGestureListener() {
        @Override public boolean onDown(MotionEvent e) { return true; }
        @Override public boolean onSingleTapUp(MotionEvent e) {
            for (int i = 0; i < tabs.length; i++) if (tabRects.get(i).contains(e.getX(), e.getY())) {
                performHapticFeedback(android.view.HapticFeedbackConstants.VIRTUAL_KEY);
                if (tabs[i] == OFF) host.off();
                else if (tabs[i] == APPS) host.apps();
                else { tab = tabs[i]; prefs.edit().putInt(key("tab"), tab).apply(); invalidate(); }
                return true;
            }
            if (tab == MAP && known && area != null && status[S_MAP] == DUNGEON) for (int i = 0; i < status[S_FLOORS]; i++) if (floorRect(i).contains(e.getX(), e.getY()) && been(i)) { look = i == status[S_FLOOR] ? -1 : i; pulled = false; panX = panY = 0; invalidate(); return true; }
            return true;
        }
        @Override public boolean onDoubleTap(MotionEvent e) {
            if (!onPanel(e)) return true;
            if (tab == MAP) { zoom = 1.6f; panX = panY = 0; pulled = false; look = -1; }
            else if (tab == LIVE) { float[] f = part(id); cx = f[0]; cy = f[1]; cw = f[2]; saved = false; save(); }
            invalidate();
            return true;
        }
        @Override public boolean onScroll(MotionEvent a, MotionEvent b, float dx, float dy) {
            if (a == null || !onPanel(a)) return true;
            if (tab == QUESTS) questScroll = Math.max(0, Math.min(questHeight, questScroll + dy));
            else if (tab == MAP) {
                if (area == null) return true;
                pull();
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
        private boolean onPanel(MotionEvent e) { return panel.contains(e.getX(), e.getY()) && e.getY() < tabsTop(); }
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
