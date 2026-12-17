package org.flxtr.android;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.util.SparseIntArray;
import android.view.MotionEvent;
import android.view.View;

/** Two-thumb pad. Pointer IDs retain ownership as fingers cross or lift. */
final class RetroTouchPad extends View {
    interface Listener { void onMask(int mask); }
    private static final int MOVE = -2;
    private final SparseIntArray fingers = new SparseIntArray();
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final float[] x = new float[16], y = new float[16], r = new float[16];
    private final String[] labels = new String[16];
    private final Listener listener;
    private final boolean playStation, fourButtons, shoulders, triggers, mana;
    private float stickX, stickY, stickRadius, knobX, knobY;
    private int direction, mask;

    RetroTouchPad(Context context, String core, Listener listener) {
        super(context);
        this.listener = listener;
        playStation = core.equals("pcsx_rearmed") || core.equals("ppsspp");
        mana = core.equals("som_ai");
        fourButtons = playStation || mana || core.equals("snes9x");
        shoulders = !core.equals("gambatte") && !core.equals("fceumm");
        triggers = playStation || mana;
        labels[0] = playStation ? "×" : mana ? "ATTACK" : "B";
        labels[8] = playStation ? "○" : "A";
        labels[1] = playStation ? "□" : "Y";
        labels[9] = playStation ? "△" : "X";
        labels[2] = "SELECT"; labels[3] = "START";
        labels[10] = "L"; labels[11] = "R"; labels[12] = "L2"; labels[13] = mana ? "AI" : "R2";
        labels[14] = "L3"; labels[15] = "R3";
        setContentDescription("Virtual controller");
    }

    @Override protected void onSizeChanged(int width, int height, int oldWidth, int oldHeight) {
        release();
        float density = getResources().getDisplayMetrics().density;
        float u = Math.min(density, Math.min(width / 346f, height / 240f));
        stickRadius = 56 * u;
        stickX = 74 * u;
        stickY = height - 77 * u;
        put(0, width - 57*u, height - 65*u, 35*u);
        put(8, width - 116*u, height - 107*u, 23*u);
        if (fourButtons) {
            put(1, width - 121*u, height - 50*u, 21*u);
            put(9, width - 52*u, height - 129*u, 20*u);
        }
        if (shoulders) {
            put(10, 35*u, height - 164*u, 21*u);
            put(11, width - 28*u, height - 181*u, 21*u);
        }
        if (triggers) {
            put(12, 85*u, height - 164*u, 21*u);
            put(13, width - 80*u, height - 181*u, 21*u);
        }
        if (mana) {
            put(14, 135*u, height - 164*u, 19*u);
            put(15, width - 129*u, height - 181*u, 19*u);
        }
        put(2, width/2f - 27*u, height - 24*u, 21*u);
        put(3, width/2f + 24*u, height - 24*u, 21*u);
    }

    private void put(int bit, float cx, float cy, float radius) {
        x[bit] = cx; y[bit] = cy; r[bit] = radius;
    }

    private int hit(float px, float py) {
        if (Math.hypot(px-stickX, py-stickY) <= stickRadius*1.12f
                && fingers.indexOfValue(MOVE) < 0) return MOVE;
        for (int bit = 0; bit < r.length; bit++)
            if (r[bit] > 0 && Math.hypot(px-x[bit], py-y[bit]) <= r[bit]) return bit;
        return -1;
    }

    private void move(float px, float py) {
        float dx = px-stickX, dy = py-stickY;
        float distance = (float)Math.hypot(dx, dy);
        direction = 0;
        if (distance > stickRadius * .22f) {
            if (Math.abs(dx) >= distance * .383f) direction |= 1 << (dx < 0 ? 6 : 7);
            if (Math.abs(dy) >= distance * .383f) direction |= 1 << (dy < 0 ? 4 : 5);
        }
        float scale = distance > stickRadius*.6f ? stickRadius*.6f/distance : 1;
        knobX = dx*scale; knobY = dy*scale;
    }

    @Override public boolean onTouchEvent(MotionEvent event) {
        int action = event.getActionMasked();
        if (action == MotionEvent.ACTION_CANCEL) {
            release();
            return true;
        }
        int index = event.getActionIndex(), id = event.getPointerId(index);
        if (action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_POINTER_DOWN) {
            if (action == MotionEvent.ACTION_DOWN) release();
            int target = hit(event.getX(index), event.getY(index));
            if (target == -1 && action == MotionEvent.ACTION_DOWN) return false;
            if (target != -1) fingers.put(id, target);
        } else if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_POINTER_UP) {
            if (fingers.get(id, -1) == MOVE) { direction = 0; knobX = knobY = 0; }
            fingers.delete(id);
        }
        for (int i = 0; i < event.getPointerCount(); i++)
            if (fingers.get(event.getPointerId(i), -1) == MOVE) move(event.getX(i), event.getY(i));
        publish();
        return true;
    }

    void release() {
        fingers.clear();
        knobX = knobY = 0;
        direction = 0;
        publish();
    }

    private void publish() {
        mask = direction;
        for (int i=0; i<fingers.size(); i++) {
            int bit = fingers.valueAt(i);
            if (bit >= 0) mask |= 1 << bit;
        }
        listener.onMask(mask);
        invalidate();
    }

    private void disc(Canvas canvas,float cx,float cy,float radius,boolean pressed,boolean primary) {
        paint.setColor(pressed ? 0xe7eabc66 : primary ? 0xc0834830 : 0xb8212a32);
        canvas.drawCircle(cx,cy,radius,paint);
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(radius*.065f);
        paint.setColor(pressed ? 0xffffe7ae : 0xc9d9ac71);
        canvas.drawCircle(cx,cy,radius,paint);
        paint.setStyle(Paint.Style.FILL);
    }

    @Override protected void onDraw(Canvas canvas) {
        if (stickRadius <= 0) return;
        disc(canvas,stickX,stickY,stickRadius,false,false);
        paint.setColor(0xaaf9deaa);
        for (int i=0; i<4; i++) {
            double angle = i*Math.PI/2;
            canvas.drawCircle(stickX+(float)Math.cos(angle)*stickRadius*.78f,
                    stickY+(float)Math.sin(angle)*stickRadius*.78f,stickRadius*.043f,paint);
        }
        disc(canvas,stickX+knobX,stickY+knobY,stickRadius*.38f,direction!=0,false);
        paint.setTextAlign(Paint.Align.CENTER);
        paint.setFakeBoldText(true);
        for (int bit=0; bit<r.length; bit++) if (r[bit] > 0) {
            boolean pressed = (mask & (1<<bit)) != 0;
            disc(canvas,x[bit],y[bit],r[bit],pressed,bit==0);
            paint.setColor(pressed ? Color.BLACK : 0xffffedd2);
            paint.setTextSize(r[bit] * (labels[bit].length()>2 ? .43f : .78f));
            canvas.drawText(labels[bit], x[bit], y[bit]-(paint.ascent()+paint.descent())*.5f,paint);
        }
    }
}
