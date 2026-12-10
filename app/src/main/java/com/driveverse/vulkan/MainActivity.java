package com.driveverse.vulkan;

import android.app.NativeActivity;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.RectF;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowManager;

public final class MainActivity extends NativeActivity {
    private static volatile boolean nativeLibraryLoaded;

    static {
        try {
            System.loadLibrary("driveverse_vulkan");
            nativeLibraryLoaded = true;
        } catch (Throwable ignored) {
            nativeLibraryLoaded = false;
        }
    }

    private final Handler hudHandler = new Handler(Looper.getMainLooper());
    private HudView hudView;
    private volatile boolean destroyed;
    private boolean nativeAttached;

    private native boolean nativeAttach();
    private native void nativeDetach();
    private native void nativeTouch(int action, float x, float y, int pointerId);
    private final Runnable hudRefresh = new Runnable() {
        @Override
        public void run() {
            try {
                if (destroyed) return;
                if (nativeLibraryLoaded && !nativeAttached) nativeAttached = nativeAttach();
                HudView view = hudView;
                if (view != null) view.invalidate();
            } catch (Throwable ignored) {
                nativeAttached = false;
            } finally {
                if (!destroyed) hudHandler.postDelayed(this, 50L);
            }
        }
    };

    @Override
    public void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        try {
            getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
            hudView = new HudView();
            getWindow().getDecorView().post(() -> {
                try {
                    if (!destroyed && hudView != null) {
                        getWindow().addContentView(hudView, new ViewGroup.LayoutParams(
                                ViewGroup.LayoutParams.MATCH_PARENT,
                                ViewGroup.LayoutParams.MATCH_PARENT));
                    }
                } catch (Throwable ignored) {
                    hudView = null;
                }
            });
            hudHandler.post(hudRefresh);
        } catch (Throwable ignored) {
            hudView = null;
        }
    }

    @Override
    protected void onDestroy() {
        destroyed = true;
        hudHandler.removeCallbacks(hudRefresh);
        try {
            if (nativeLibraryLoaded && nativeAttached) nativeDetach();
        } catch (Throwable ignored) {
            // Native teardown must not prevent the Activity from finishing.
        } finally {
            nativeAttached = false;
            hudView = null;
        }
        super.onDestroy();
    }

    private void updateHud(boolean driving, int speedKmh, String gear, long cashInr,
                           boolean nearVehicle, boolean nearLift, boolean lightsOn,
                           boolean phoneOpen, int phonePage, String primary,
                           String secondary, String tertiary, String status) {
        try {
            HudState next = new HudState(driving, speedKmh, gear, cashInr,
                    nearVehicle, nearLift, lightsOn, phoneOpen, phonePage,
                    primary, secondary, tertiary, status);
            HudView view = hudView;
            if (view != null) view.post(() -> {
                try {
                    if (!destroyed) view.update(next);
                } catch (Throwable ignored) {
                    // A UI update failure must not escape through JNI.
                }
            });
        } catch (Throwable ignored) {
            // A malformed HUD update must not escape through JNI.
        }
    }

    private final class HudView extends View {
        private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint border = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint text = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint icon = new Paint(Paint.ANTI_ALIAS_FLAG);
        private volatile HudState state = HudState.empty();
        private final float density = getResources().getDisplayMetrics().density;

        HudView() {
            super(MainActivity.this);
            setClickable(true);
            fill.setColor(Color.argb(0xB8, 0x0F, 0x17, 0x2A));
            fill.setStyle(Paint.Style.FILL);
            border.setColor(Color.argb(0x29, 255, 255, 255));
            border.setStyle(Paint.Style.STROKE);
            border.setStrokeWidth(Math.max(1.0f, density));
            text.setColor(Color.WHITE);
            text.setTextAlign(Paint.Align.CENTER);
            text.setTypeface(android.graphics.Typeface.create("sans-serif-medium",
                    android.graphics.Typeface.NORMAL));
            icon.setColor(Color.WHITE);
            icon.setStyle(Paint.Style.STROKE);
            icon.setStrokeWidth(Math.max(2.0f, density * 2.0f));
            icon.setStrokeCap(Paint.Cap.ROUND);
            icon.setStrokeJoin(Paint.Join.ROUND);
        }

        void update(HudState next) {
            if (!next.equals(state)) {
                state = next;
                postInvalidateOnAnimation();
            }
        }

        @Override
        protected void onDraw(Canvas canvas) {
            super.onDraw(canvas);
            HudState current = state;
            if (getWidth() <= 0 || getHeight() <= 0) return;
            float width = getWidth();
            float height = getHeight();
            float shortSide = Math.min(width, height);
            text.setTextSize(Math.max(density * 13.0f, Math.min(density * 22.0f,
                    shortSide * 0.022f)));

            if (current.phoneOpen) {
                drawPhone(canvas, current, width, height, shortSide);
                return;
            }

            if (current.driving) {
                pill(canvas, width * 0.48f, height * 0.075f, width * 0.59f,
                        height * 0.095f, shortSide * 0.026f);
                label(canvas, "SPEED " + current.speedKmh + " KM/H   " + current.gear
                        + "   INR " + current.cashInr, width * 0.48f, height * 0.075f);
                phoneButton(canvas, width * 0.95f, height * 0.075f, shortSide);
                drawJoystick(canvas, width, height, shortSide, "STEER");
                drawPedal(canvas, width * 0.75f, height * 0.85f, width * 0.13f,
                        height * 0.18f, shortSide, "GAS", Color.rgb(27, 128, 79));
                drawPedal(canvas, width * 0.91f, height * 0.85f, width * 0.13f,
                        height * 0.18f, shortSide, "BRAKE / REV", Color.rgb(175, 55, 55));
                String[] actions = {"EXIT", "CAM", current.lightsOn ? "LIGHTS ON" : "LIGHTS",
                        "HORN"};
                float[] centers = {0.56f, 0.67f, 0.78f, 0.89f};
                for (int i = 0; i < actions.length; i++) {
                    pill(canvas, width * centers[i], height * 0.245f, width * 0.10f,
                            height * 0.075f, shortSide * 0.018f);
                    label(canvas, actions[i], width * centers[i], height * 0.245f);
                }
            } else {
                pill(canvas, width * 0.145f, height * 0.075f, width * 0.23f,
                        height * 0.09f, shortSide * 0.025f);
                label(canvas, "INR " + current.cashInr, width * 0.145f, height * 0.075f);
                phoneButton(canvas, width * 0.95f, height * 0.075f, shortSide);
                drawJoystick(canvas, width, height, shortSide, "MOVE");
                if (current.nearVehicle) {
                    drawAction(canvas, width * 0.85f, height * 0.45f, width,
                            height, shortSide, "ENTER");
                    drawAction(canvas, width * 0.85f, height * 0.56f, width,
                            height, shortSide, "HAND-IK DOOR");
                }
                if (current.nearLift) {
                    drawAction(canvas, width * 0.85f, height * 0.67f, width,
                            height, shortSide, "LIFT");
                }
            }
        }

        private void drawJoystick(Canvas canvas, float width, float height,
                                  float shortSide, String title) {
            float x = width * 0.14f;
            float y = height * 0.78f;
            float radius = shortSide * 0.125f;
            fill.setColor(Color.argb(0xB8, 0x0F, 0x17, 0x2A));
            canvas.drawCircle(x, y, radius, fill);
            canvas.drawCircle(x, y, radius, border);
            canvas.drawCircle(x, y, radius * 0.43f, border);
            fill.setColor(Color.argb(0xDC, 0x69, 0xD2, 0xE7));
            canvas.drawCircle(x, y, radius * 0.17f, fill);
            fill.setColor(Color.argb(0xB8, 0x0F, 0x17, 0x2A));
            label(canvas, title, x, y + radius * 1.28f);
        }

        private void drawPedal(Canvas canvas, float x, float y, float w, float h,
                               float shortSide, String title, int accent) {
            rounded(canvas, x - w * 0.5f, y - h * 0.5f, x + w * 0.5f,
                    y + h * 0.5f, shortSide * 0.02f, fill);
            border(canvas, x - w * 0.5f, y - h * 0.5f, x + w * 0.5f,
                    y + h * 0.5f, shortSide * 0.02f);
            fill.setColor(accent);
            canvas.drawRoundRect(new RectF(x - w * 0.5f, y - h * 0.5f,
                    x + w * 0.5f, y + h * 0.5f), shortSide * 0.02f,
                    shortSide * 0.02f, fill);
            fill.setColor(Color.argb(0xB8, 0x0F, 0x17, 0x2A));
            label(canvas, title, x, y);
        }

        private void drawAction(Canvas canvas, float x, float y, float width,
                                float height, float shortSide, String title) {
            pill(canvas, x, y, width * 0.22f, height * 0.075f, shortSide * 0.018f);
            label(canvas, title, x, y);
        }

        private void phoneButton(Canvas canvas, float x, float y, float shortSide) {
            float diameter = shortSide * 0.085f;
            pill(canvas, x, y, diameter, diameter, diameter * 0.5f);
            float bodyW = diameter * 0.30f;
            float bodyH = diameter * 0.52f;
            RectF body = new RectF(x - bodyW * 0.5f, y - bodyH * 0.5f,
                    x + bodyW * 0.5f, y + bodyH * 0.5f);
            canvas.drawRoundRect(body, diameter * 0.045f, diameter * 0.045f, icon);
            canvas.drawLine(x - bodyW * 0.18f, y - bodyH * 0.34f,
                    x + bodyW * 0.18f, y - bodyH * 0.34f, icon);
            canvas.drawCircle(x, y + bodyH * 0.37f, diameter * 0.018f, fill);
        }

        private void drawPhone(Canvas canvas, HudState current, float width,
                               float height, float shortSide) {
            canvas.drawColor(Color.argb(0x72, 0, 0, 0));
            float left = width * 0.12f;
            float top = height * 0.10f;
            float right = width * 0.88f;
            float bottom = height * 0.90f;
            rounded(canvas, left, top, right, bottom, shortSide * 0.035f, fill);
            border(canvas, left, top, right, bottom, shortSide * 0.035f);
            label(canvas, "DRIVEVERSE", width * 0.44f, height * 0.15f);
            label(canvas, "X", width * 0.84f, height * 0.15f);

            String[] tabs = {"STOCK", "BANK", "RTO", "GARAGE"};
            float[] tabX = {0.27f, 0.42f, 0.57f, 0.72f};
            for (int i = 0; i < tabs.length; i++) {
                if (i == current.phonePage) {
                    fill.setColor(Color.argb(0xE8, 0x25, 0x68, 0x7A));
                } else {
                    fill.setColor(Color.argb(0xB8, 0x0F, 0x17, 0x2A));
                }
                rounded(canvas, width * (tabX[i] - 0.065f), height * 0.225f,
                        width * (tabX[i] + 0.065f), height * 0.305f,
                        shortSide * 0.014f, fill);
                border(canvas, width * (tabX[i] - 0.065f), height * 0.225f,
                        width * (tabX[i] + 0.065f), height * 0.305f,
                        shortSide * 0.014f);
                label(canvas, tabs[i], width * tabX[i], height * 0.265f);
            }

            String heading = current.phonePage == 0 ? "STOCK MARKET  /  36 TICKERS"
                    : current.phonePage == 1 ? "BANK AND LOANS"
                    : current.phonePage == 2 ? "RTO REGISTRATION" : "33-CAR GARAGE";
            label(canvas, heading, width * 0.50f, height * 0.355f);
            label(canvas, current.primary, width * 0.50f, height * 0.425f);
            label(canvas, current.secondary, width * 0.50f, height * 0.495f);
            label(canvas, current.tertiary, width * 0.50f, height * 0.565f);

            if (current.phonePage == 0 || current.phonePage == 3) {
                drawPhoneAction(canvas, width * 0.34f, height * 0.655f,
                        width * 0.25f, height * 0.085f,
                        current.phonePage == 0 ? "PREV" : "PREV CAR", shortSide);
                drawPhoneAction(canvas, width * 0.66f, height * 0.655f,
                        width * 0.25f, height * 0.085f,
                        current.phonePage == 0 ? "NEXT" : "NEXT CAR", shortSide);
                drawPhoneAction(canvas, width * 0.34f, height * 0.765f,
                        width * 0.25f, height * 0.085f,
                        current.phonePage == 0 ? "BUY 10" : "SELECT", shortSide);
                if (current.phonePage == 0) {
                    drawPhoneAction(canvas, width * 0.66f, height * 0.765f,
                            width * 0.25f, height * 0.085f, "SELL 10", shortSide);
                }
            } else {
                drawPhoneAction(canvas, width * 0.50f, height * 0.735f,
                        width * 0.52f, height * 0.095f,
                        current.phonePage == 1 ? "TAKE INR 5,00,000 LOAN" : "REGISTER VEHICLE",
                        shortSide);
            }
            if (current.status != null && !current.status.isEmpty()) {
                label(canvas, current.status, width * 0.50f, height * 0.855f);
            }
        }

        private void drawPhoneAction(Canvas canvas, float x, float y, float w,
                                     float h, String title, float shortSide) {
            pill(canvas, x, y, w, h, shortSide * 0.016f);
            label(canvas, title, x, y);
        }

        private void pill(Canvas canvas, float x, float y, float w, float h, float radius) {
            rounded(canvas, x - w * 0.5f, y - h * 0.5f, x + w * 0.5f,
                    y + h * 0.5f, radius, fill);
            border(canvas, x - w * 0.5f, y - h * 0.5f, x + w * 0.5f,
                    y + h * 0.5f, radius);
        }

        private void rounded(Canvas canvas, float left, float top, float right,
                             float bottom, float radius, Paint paint) {
            canvas.drawRoundRect(new RectF(left, top, right, bottom), radius, radius, paint);
        }

        private void border(Canvas canvas, float left, float top, float right,
                            float bottom, float radius) {
            canvas.drawRoundRect(new RectF(left, top, right, bottom), radius, radius, border);
        }

        private void label(Canvas canvas, String value, float x, float y) {
            Paint.FontMetrics metrics = text.getFontMetrics();
            canvas.drawText(value == null ? "" : value, x,
                    y - (metrics.ascent + metrics.descent) * 0.5f, text);
        }

        @Override
        public boolean onTouchEvent(MotionEvent event) {
            try {
                int action = event.getActionMasked();
                if (action == MotionEvent.ACTION_MOVE) {
                    for (int i = 0; i < event.getPointerCount(); i++) {
                        forwardTouch(action, event, i);
                    }
                } else {
                    forwardTouch(action, event, event.getActionIndex());
                }
            } catch (Throwable ignored) {
                // Ignore transient UI/JNI failures rather than crashing the Activity.
            }
            return true;
        }

        private void forwardTouch(int action, MotionEvent event, int index) {
            try {
                if (!nativeLibraryLoaded || !nativeAttached) return;
                float width = Math.max(1.0f, getWidth());
                float height = Math.max(1.0f, getHeight());
                nativeTouch(action, event.getX(index) / width, event.getY(index) / height,
                        event.getPointerId(index));
            } catch (Throwable ignored) {
                nativeAttached = false;
            }
        }
    }

    private static final class HudState {
        final boolean driving;
        final int speedKmh;
        final String gear;
        final long cashInr;
        final boolean nearVehicle;
        final boolean nearLift;
        final boolean lightsOn;
        final boolean phoneOpen;
        final int phonePage;
        final String primary;
        final String secondary;
        final String tertiary;
        final String status;

        HudState(boolean driving, int speedKmh, String gear, long cashInr,
                 boolean nearVehicle, boolean nearLift, boolean lightsOn,
                 boolean phoneOpen, int phonePage, String primary, String secondary,
                 String tertiary, String status) {
            this.driving = driving;
            this.speedKmh = speedKmh;
            this.gear = gear;
            this.cashInr = cashInr;
            this.nearVehicle = nearVehicle;
            this.nearLift = nearLift;
            this.lightsOn = lightsOn;
            this.phoneOpen = phoneOpen;
            this.phonePage = phonePage;
            this.primary = primary;
            this.secondary = secondary;
            this.tertiary = tertiary;
            this.status = status;
        }

        static HudState empty() {
            return new HudState(false, 0, "G1", 0, false, false, false,
                    false, 0, "", "", "", "");
        }

        @Override
        public boolean equals(Object other) {
            if (!(other instanceof HudState)) return false;
            HudState value = (HudState) other;
            return driving == value.driving && speedKmh == value.speedKmh
                    && cashInr == value.cashInr && nearVehicle == value.nearVehicle
                    && nearLift == value.nearLift && lightsOn == value.lightsOn
                    && phoneOpen == value.phoneOpen && phonePage == value.phonePage
                    && equalsString(gear, value.gear) && equalsString(primary, value.primary)
                    && equalsString(secondary, value.secondary)
                    && equalsString(tertiary, value.tertiary)
                    && equalsString(status, value.status);
        }

        private static boolean equalsString(String left, String right) {
            return left == null ? right == null : left.equals(right);
        }
    }
}