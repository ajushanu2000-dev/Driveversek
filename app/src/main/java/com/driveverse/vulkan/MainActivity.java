package com.driveverse.vulkan;

import android.app.NativeActivity;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.Shader;
import android.graphics.Typeface;
import android.graphics.drawable.ColorDrawable;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.view.Display;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.SurfaceControl;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.widget.PopupWindow;

import java.text.NumberFormat;
import java.util.Locale;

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
    private PopupWindow hudPopup;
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
                if (nativeLibraryLoaded && !nativeAttached) {
                    nativeAttached = nativeAttach();
                }
                HudView view = hudView;
                if (view != null) view.invalidate();
            } catch (Throwable ignored) {
                nativeAttached = false;
            } finally {
                if (!destroyed) hudHandler.postDelayed(this, 33L);
            }
        }
    };

    @Override
    public void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        try {
            getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
            requestHighRefreshRate();
            hideSystemBars();
            hudView = new HudView();
            hudHandler.post(hudRefresh);
        } catch (Throwable ignored) {
            hudView = null;
        }
    }

    private void requestHighRefreshRate() {
        Display display = getWindowManager().getDefaultDisplay();
        if (display != null) {
            Display.Mode fastestMode = null;
            for (Display.Mode mode : display.getSupportedModes()) {
                if (fastestMode == null || mode.getRefreshRate() > fastestMode.getRefreshRate()) {
                    fastestMode = mode;
                }
            }
            if (fastestMode != null) {
                WindowManager.LayoutParams attributes = getWindow().getAttributes();
                attributes.preferredDisplayModeId = fastestMode.getModeId();
                attributes.preferredRefreshRate = 120.0f;
                getWindow().setAttributes(attributes);
            }
        }
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            getWindow().getDecorView().post(this::requestSurfaceFrameRate);
        }
    }

        private Surface activeSurface;

    @Override
    public void surfaceCreated(android.view.SurfaceHolder holder) {
        super.surfaceCreated(holder);
        activeSurface = holder != null ? holder.getSurface() : null;
        requestSurfaceFrameRate();
    }

    private void requestSurfaceFrameRate() {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.R || activeSurface == null || !activeSurface.isValid()) return;
        try {
            activeSurface.setFrameRate(120.0f, Surface.FRAME_RATE_COMPATIBILITY_FIXED_SOURCE);
        } catch (Throwable ignored) {}
    }
    

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus && !destroyed) {
            hideSystemBars();
            showHudPopupIfNeeded();
            requestSurfaceFrameRate();
        }
    }

    private void hideSystemBars() {
        try {
            View decor = getWindow().getDecorView();
            decor.setSystemUiVisibility(
                    View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                            | View.SYSTEM_UI_FLAG_FULLSCREEN
                            | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                            | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                            | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                            | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN);
        } catch (Throwable ignored) {
        }
    }

    private void showHudPopupIfNeeded() {
        try {
            if (destroyed || hudView == null) return;
            if (hudPopup != null && hudPopup.isShowing()) return;
            View decor = getWindow().getDecorView();
            if (decor == null || decor.getWindowToken() == null) return;
            hudPopup = new PopupWindow(
                    hudView,
                    ViewGroup.LayoutParams.MATCH_PARENT,
                    ViewGroup.LayoutParams.MATCH_PARENT,
                    false);
            hudPopup.setTouchable(true);
            hudPopup.setFocusable(false);
            hudPopup.setClippingEnabled(false);
            hudPopup.setBackgroundDrawable(new ColorDrawable(Color.TRANSPARENT));
            hudPopup.showAtLocation(decor, Gravity.NO_GRAVITY, 0, 0);
        } catch (Throwable ignored) {
            try {
                if (hudView != null && hudView.getParent() == null) {
                    getWindow().addContentView(hudView, new ViewGroup.LayoutParams(
                            ViewGroup.LayoutParams.MATCH_PARENT,
                            ViewGroup.LayoutParams.MATCH_PARENT));
                }
            } catch (Throwable ignored2) {
            }
        }
    }

    @Override
    protected void onDestroy() {
        destroyed = true;
        hudHandler.removeCallbacks(hudRefresh);
        try {
            if (hudPopup != null && hudPopup.isShowing()) {
                hudPopup.dismiss();
            }
        } catch (Throwable ignored) {
        } finally {
            hudPopup = null;
        }
        try {
            if (nativeLibraryLoaded && nativeAttached) nativeDetach();
        } catch (Throwable ignored) {
        } finally {
            nativeAttached = false;
            hudView = null;
        }
        super.onDestroy();
    }

    private void updateHud(boolean driving, int speedKmh, int fuelPercent,
                           float steeringAngleDegrees, String gear, long cashInr,
                           float fps, int drawCalls, int triangles,
                           boolean nearCar, boolean nearLift, boolean lightsOn,
                           boolean phoneOpen, int phonePage, String primary,
                           String secondary, String tertiary, String status) {
        try {
            HudState next = new HudState(driving, speedKmh, fuelPercent,
                    fps, drawCalls, triangles, steeringAngleDegrees, gear, cashInr,
                    nearCar, nearLift, lightsOn, phoneOpen, phonePage,
                    primary, secondary, tertiary, status);
            HudView view = hudView;
            if (view != null) {
                view.post(() -> {
                    try {
                        if (!destroyed) view.update(next);
                    } catch (Throwable ignored) {
                    }
                });
            }
        } catch (Throwable ignored) {
        }
    }

    private final class HudView extends View {
        private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint border = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint text = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint subText = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint icon = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final RectF rect = new RectF();
        private final NumberFormat inrFormat = NumberFormat.getIntegerInstance(new Locale("en", "IN"));
        private final float density = getResources().getDisplayMetrics().density;

        private volatile HudState state = HudState.empty();
        private int joystickPointerId = -1;
        private float joystickOffsetX = 0.0f;
        private float joystickOffsetY = 0.0f;

        HudView() {
            super(MainActivity.this);
            setClickable(true);

            fill.setStyle(Paint.Style.FILL);
            border.setStyle(Paint.Style.STROKE);
            border.setStrokeWidth(Math.max(1.2f, density * 1.15f));

            text.setColor(Color.WHITE);
            text.setTextAlign(Paint.Align.CENTER);
            text.setTypeface(Typeface.create("sans-serif-medium", Typeface.BOLD));

            subText.setColor(Color.argb(0xCC, 0xCB, 0xD5, 0xE1));
            subText.setTextAlign(Paint.Align.CENTER);
            subText.setTypeface(Typeface.create("sans-serif", Typeface.NORMAL));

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

        private String formatCash(long cashInr) {
            try {
                return "₹ " + inrFormat.format(Math.max(0L, cashInr));
            } catch (Throwable ignored) {
                return "INR " + Math.max(0L, cashInr);
            }
        }
                @Override
        protected void onDraw(Canvas canvas) {
            super.onDraw(canvas);
            HudState current = state;
            if (getWidth() <= 0 || getHeight() <= 0) return;

            final float width = getWidth();
            final float height = getHeight();
            final float shortSide = Math.min(width, height);
            final float baseTextSize = Math.max(density * 12.5f, Math.min(density * 20.0f, shortSide * 0.028f));
            text.setTextSize(baseTextSize);
            subText.setTextSize(baseTextSize * 0.78f);

            if (current.phoneOpen) {
                drawPhoneModal(canvas, current, width, height, shortSide, baseTextSize);
                return;
            }

            if (current.driving) {
                drawCashAndFps(canvas, current, width, height, shortSide, baseTextSize);
                float pillW = width * 0.40f;
                float pillH = height * 0.098f;
                float pillX = width * 0.46f;
                float pillY = height * 0.91f;
                drawGlassCard(canvas, pillX, pillY, pillW, pillH, shortSide * 0.032f,
                        Color.argb(0xCC, 0x0B, 0x13, 0x26),
                        Color.argb(0xC0, 0x11, 0x1D, 0x35),
                        Color.argb(0x66, 0x38, 0xBD, 0xF8));

                float badgeX = pillX;
                drawGlassCard(canvas, badgeX, pillY, pillW * 0.12f, pillH * 0.68f, shortSide * 0.018f,
                        Color.argb(0xD8, 0x02, 0x84, 0xC7),
                        Color.argb(0xD8, 0x03, 0x69, 0xA1),
                        Color.argb(0x99, 0x7D, 0xD3, 0xFC));

                text.setTextSize(baseTextSize * 1.12f);
                text.setColor(Color.WHITE);
                label(canvas, current.speedKmh + " KM/H", pillX - pillW * 0.32f, pillY, text);

                text.setTextSize(baseTextSize * 1.05f);
                label(canvas, current.gear == null ? "G1" : current.gear, badgeX, pillY, text);

                text.setTextSize(baseTextSize * 0.96f);
                text.setColor(Color.rgb(0x6E, 0xE7, 0xB7));
                label(canvas, "FUEL " + current.fuelPercent + "%",
                        pillX + pillW * 0.32f, pillY, text);
                text.setColor(Color.WHITE);
                text.setTextSize(baseTextSize);

                drawPhoneButton(canvas, width * 0.95f, height * 0.075f, shortSide);
                drawSteeringWheel(canvas, width, height, shortSide,
                        current.steeringAngleDegrees);

                drawPedal(canvas, width * 0.75f, height * 0.85f, width * 0.13f, height * 0.18f,
                        shortSide, "GAS",
                        Color.argb(0xD8, 0x10, 0xB9, 0x81),
                        Color.argb(0xD8, 0x04, 0x78, 0x57),
                        Color.argb(0x99, 0x6E, 0xE7, 0xB7));
                drawPedal(canvas, width * 0.91f, height * 0.85f, width * 0.13f, height * 0.18f,
                        shortSide, "BRAKE / REV",
                        Color.argb(0xD8, 0xEF, 0x44, 0x44),
                        Color.argb(0xD8, 0xB9, 0x1C, 0x1C),
                        Color.argb(0x99, 0xFC, 0xA5, 0xA5));

                String[] actions = {"EXIT", "CAM", current.lightsOn ? "LIGHTS ON" : "LIGHTS", "HORN"};
                float[] centers = {0.56f, 0.67f, 0.78f, 0.89f};
                text.setTextSize(baseTextSize * 0.84f);
                for (int i = 0; i < actions.length; i++) {
                    boolean active = (i == 2 && current.lightsOn);
                    drawGlassCard(canvas, width * centers[i], height * 0.245f,
                            width * 0.10f, height * 0.076f, shortSide * 0.022f,
                            active ? Color.argb(0xD8, 0xD9, 0x77, 0x06) : Color.argb(0xBF, 0x0F, 0x17, 0x2A),
                            active ? Color.argb(0xD8, 0xB4, 0x53, 0x09) : Color.argb(0xBF, 0x1E, 0x29, 0x3B),
                            active ? Color.argb(0xBB, 0xFD, 0xE6, 0x8A) : Color.argb(0x55, 0xE2, 0xE8, 0xF0));
                    label(canvas, actions[i], width * centers[i], height * 0.245f, text);
                }
                text.setTextSize(baseTextSize);
            } else {
                drawCashAndFps(canvas, current, width, height, shortSide, baseTextSize);

                drawPhoneButton(canvas, width * 0.95f, height * 0.075f, shortSide);
                drawJoystick(canvas, width, height, shortSide, "MOVE");

                text.setTextSize(baseTextSize * 0.90f);
                if (current.nearCar) {
                    drawActionPill(canvas, width * 0.85f, height * 0.45f, width * 0.22f,
                            height * 0.082f, shortSide, "ENTER CAR",
                            Color.argb(0xD8, 0x02, 0x84, 0xC7),
                            Color.argb(0xD8, 0x03, 0x69, 0xA1),
                            Color.argb(0x99, 0x7D, 0xD3, 0xFC));
                    drawActionPill(canvas, width * 0.85f, height * 0.56f, width * 0.22f,
                            height * 0.082f, shortSide, "HAND-IK DOOR",
                            Color.argb(0xCC, 0x0F, 0x17, 0x2A),
                            Color.argb(0xCC, 0x1E, 0x29, 0x3B),
                            Color.argb(0x66, 0x38, 0xBD, 0xF8));
                }
                if (current.nearLift) {
                    drawActionPill(canvas, width * 0.85f, height * 0.67f, width * 0.22f,
                            height * 0.082f, shortSide, "ASK LIFT",
                            Color.argb(0xD8, 0x05, 0x96, 0x69),
                            Color.argb(0xD8, 0x04, 0x78, 0x57),
                            Color.argb(0x99, 0x6E, 0xE7, 0xB7));
                }
                text.setTextSize(baseTextSize);
            }
        }

        private void drawCashAndFps(Canvas canvas, HudState current, float width, float height,
                                    float shortSide, float baseTextSize) {
            drawGlassCard(canvas, width * 0.145f, height * 0.075f,
                    width * 0.24f, height * 0.092f, shortSide * 0.032f,
                    Color.argb(0xCC, 0x0B, 0x13, 0x26),
                    Color.argb(0xBF, 0x13, 0x22, 0x3A),
                    Color.argb(0x66, 0x34, 0xD3, 0x99));
            text.setColor(Color.rgb(0x6E, 0xE7, 0xB7));
            text.setTextSize(baseTextSize * 0.94f);
            label(canvas, formatCash(current.cashInr), width * 0.145f, height * 0.075f, text);

            drawGlassCard(canvas, width * 0.345f, height * 0.075f,
                    width * 0.12f, height * 0.078f, shortSide * 0.026f,
                    Color.argb(0xCC, 0x0B, 0x13, 0x26),
                    Color.argb(0xBF, 0x13, 0x22, 0x3A),
                    Color.argb(0x66, 0x38, 0xBD, 0xF8));
            text.setColor(Color.rgb(0x7D, 0xD3, 0xFC));
            text.setTextSize(baseTextSize * 0.78f);
            label(canvas, String.format(Locale.US, "%.0f FPS", current.fps),
                    width * 0.345f, height * 0.075f, text); drawGlassCard(canvas, width * 0.515f, height * 0.075f, width * 0.20f, height * 0.078f, shortSide * 0.026f, Color.argb(0xCC, 0x0B, 0x13, 0x26), Color.argb(0xBF, 0x13, 0x22, 0x3A), Color.argb(0x66, 0x94, 0xA3, 0xB8)); text.setColor(Color.rgb(0xE2, 0xE8, 0xF0)); text.setTextSize(baseTextSize * 0.68f); String statsText = current.triangles >= 1000 ? String.format(Locale.US, "DC %d | %.1fk \u0394", current.drawCalls, current.triangles / 1000.0f) : String.format(Locale.US, "DC %d | %d \u0394", current.drawCalls, current.triangles); label(canvas, statsText, width * 0.515f, height * 0.075f, text);
            text.setColor(Color.WHITE);
            text.setTextSize(baseTextSize);
        }

        private void drawSteeringWheel(Canvas canvas, float width, float height,
                                       float shortSide, float angleDegrees) {
            float centerX = width * 0.14f;
            float centerY = height * 0.78f;
            float radius = shortSide * 0.105f;
            float angle = Math.max(-135.0f, Math.min(135.0f, angleDegrees));
            canvas.save();
            canvas.rotate(angle, centerX, centerY);
            fill.setColor(Color.argb(0xB8, 0x0F, 0x17, 0x2A));
            canvas.drawCircle(centerX, centerY, radius, fill);
            icon.setStrokeWidth(Math.max(3.0f, density * 3.2f));
            canvas.drawCircle(centerX, centerY, radius * 0.82f, icon);
            canvas.drawLine(centerX, centerY, centerX, centerY - radius * 0.80f, icon);
            canvas.drawLine(centerX, centerY, centerX - radius * 0.68f,
                    centerY + radius * 0.46f, icon);
            canvas.drawLine(centerX, centerY, centerX + radius * 0.68f,
                    centerY + radius * 0.46f, icon);
            fill.setColor(Color.argb(0xDC, 0x69, 0xD2, 0xE7));
            canvas.drawCircle(centerX, centerY, radius * 0.12f, fill);
            canvas.restore();
            icon.setStrokeWidth(Math.max(2.0f, density * 2.0f));
            label(canvas, "STEER", centerX, centerY + radius * 1.22f, subText);
        }

        private void drawGlassCard(Canvas canvas, float cx, float cy, float w, float h, float r,
                                   int topColor, int bottomColor, int strokeColor) {
            float l = cx - w * 0.5f;
            float t = cy - h * 0.5f;
            float ri = cx + w * 0.5f;
            float b = cy + h * 0.5f;
            rect.set(l, t, ri, b);
            fill.setShader(new LinearGradient(l, t, l, b, topColor, bottomColor, Shader.TileMode.CLAMP));
            canvas.drawRoundRect(rect, r, r, fill);
            fill.setShader(null);
            border.setColor(strokeColor);
            canvas.drawRoundRect(rect, r, r, border);
        }

        private void drawJoystick(Canvas canvas, float width, float height,
                                  float shortSide, String title) {
            float cx = width * 0.14f;
            float cy = height * 0.78f;
            float radius = shortSide * 0.132f;

            fill.setShader(new LinearGradient(cx, cy - radius, cx, cy + radius,
                    Color.argb(0x78, 0x10, 0x14, 0x1E),
                    Color.argb(0x98, 0x0A, 0x0D, 0x14),
                    Shader.TileMode.CLAMP));
            canvas.drawCircle(cx, cy, radius, fill);
            fill.setShader(null);

            float prevStrokeWidth = border.getStrokeWidth(); border.setStrokeWidth(2.5f); border.setColor(Color.argb(0x55, 0xFF, 0xFF, 0xFF));
            canvas.drawCircle(cx, cy, radius, border);
            border.setStrokeWidth(1.5f); border.setColor(Color.argb(0x28, 0xFF, 0xFF, 0xFF));
            canvas.drawCircle(cx, cy, radius * 0.48f, border); fill.setColor(Color.argb(0x66, 0xE2, 0xE8, 0xF0)); canvas.drawCircle(cx, cy - radius * 0.74f, 3.5f, fill); canvas.drawCircle(cx, cy + radius * 0.74f, 3.5f, fill); canvas.drawCircle(cx - radius * 0.74f, cy, 3.5f, fill); canvas.drawCircle(cx + radius * 0.74f, cy, 3.5f, fill);

            float thumbX = cx + joystickOffsetX * radius * 0.62f;
            float thumbY = cy + joystickOffsetY * radius * 0.62f;
            float thumbR = radius * 0.32f; fill.setColor(Color.argb(0x50, 0x00, 0x00, 0x00)); canvas.drawCircle(thumbX, thumbY + 3.0f, thumbR + 4.0f, fill);

            fill.setShader(new LinearGradient(thumbX, thumbY - thumbR, thumbX, thumbY + thumbR,
                    Color.argb(0xE8, 0xF8, 0xFA, 0xFC),
                    Color.argb(0xD8, 0xCB, 0xD5, 0xE1),
                    Shader.TileMode.CLAMP));
            canvas.drawCircle(thumbX, thumbY, thumbR, fill);
            fill.setShader(null);
            border.setStrokeWidth(2.0f); border.setColor(Color.argb(0xAA, 0xFF, 0xFF, 0xFF));
            canvas.drawCircle(thumbX, thumbY, thumbR, border); border.setStrokeWidth(prevStrokeWidth);

            label(canvas, title, cx, cy + radius * 1.26f, subText);
        }

        private void drawPedal(Canvas canvas, float x, float y, float w, float h,
                               float shortSide, String title,
                               int topColor, int bottomColor, int strokeColor) {
            drawGlassCard(canvas, x, y, w, h, shortSide * 0.026f, topColor, bottomColor, strokeColor);
            label(canvas, title, x, y, text);
        }

        private void drawActionPill(Canvas canvas, float x, float y, float w, float h,
                                    float shortSide, String title,
                                    int topColor, int bottomColor, int strokeColor) {
            drawGlassCard(canvas, x, y, w, h, shortSide * 0.024f, topColor, bottomColor, strokeColor);
            label(canvas, title, x, y, text);
        }

        private void drawPhoneButton(Canvas canvas, float x, float y, float shortSide) {
            float diameter = shortSide * 0.092f;
            drawGlassCard(canvas, x, y, diameter, diameter, diameter * 0.5f,
                    Color.argb(0xD8, 0x0F, 0x17, 0x2A),
                    Color.argb(0xD8, 0x1E, 0x29, 0x3B),
                    Color.argb(0x99, 0x38, 0xBD, 0xF8));

            float bodyW = diameter * 0.30f;
            float bodyH = diameter * 0.52f;
            rect.set(x - bodyW * 0.5f, y - bodyH * 0.5f, x + bodyW * 0.5f, y + bodyH * 0.5f);
            icon.setColor(Color.rgb(0xE0, 0xF2, 0xFE));
            canvas.drawRoundRect(rect, diameter * 0.055f, diameter * 0.055f, icon);
            canvas.drawLine(x - bodyW * 0.18f, y - bodyH * 0.34f,
                    x + bodyW * 0.18f, y - bodyH * 0.34f, icon);
            fill.setColor(Color.rgb(0x38, 0xBD, 0xF8));
            canvas.drawCircle(x, y + bodyH * 0.36f, diameter * 0.026f, fill);
                }
                private void drawPhoneModal(Canvas canvas, HudState current, float width,
                                    float height, float shortSide, float baseTextSize) {
            canvas.drawColor(Color.argb(0x99, 0x02, 0x06, 0x17));
            float modalW = width * 0.76f;
            float modalH = height * 0.80f;
            drawGlassCard(canvas, width * 0.50f, height * 0.50f, modalW, modalH,
                    shortSide * 0.038f,
                    Color.argb(0xEB, 0x0F, 0x17, 0x2A),
                    Color.argb(0xF0, 0x09, 0x0E, 0x1A),
                    Color.argb(0x88, 0x38, 0xBD, 0xF8));

            text.setTextSize(baseTextSize * 1.15f);
            text.setColor(Color.rgb(0x7D, 0xD3, 0xFC));
            label(canvas, "DRIVEVERSE MOBILE", width * 0.44f, height * 0.15f, text);

            drawGlassCard(canvas, width * 0.84f, height * 0.15f, shortSide * 0.068f, shortSide * 0.068f,
                    shortSide * 0.034f,
                    Color.argb(0xCC, 0x99, 0x1B, 0x1B),
                    Color.argb(0xCC, 0x7F, 0x1D, 0x1D),
                    Color.argb(0x99, 0xFC, 0xA5, 0xA5));
            text.setColor(Color.WHITE);
            text.setTextSize(baseTextSize);
            label(canvas, "X", width * 0.84f, height * 0.15f, text);

            String[] tabs = {"STOCK", "BANK", "RTO", "GARAGE"};
            float[] tabX = {0.27f, 0.42f, 0.57f, 0.72f};
            text.setTextSize(baseTextSize * 0.90f);
            for (int i = 0; i < tabs.length; i++) {
                boolean active = (i == current.phonePage);
                drawGlassCard(canvas, width * tabX[i], height * 0.265f,
                        width * 0.13f, height * 0.080f, shortSide * 0.018f,
                        active ? Color.argb(0xEE, 0x02, 0x84, 0xC7) : Color.argb(0xB8, 0x1E, 0x29, 0x3B),
                        active ? Color.argb(0xEE, 0x03, 0x69, 0xA1) : Color.argb(0xB8, 0x0F, 0x17, 0x2A),
                        active ? Color.argb(0xCC, 0x7D, 0xD3, 0xFC) : Color.argb(0x44, 0x94, 0xA3, 0xB8));
                label(canvas, tabs[i], width * tabX[i], height * 0.265f, text);
            }

            drawGlassCard(canvas, width * 0.50f, height * 0.46f,
                    width * 0.64f, height * 0.26f, shortSide * 0.022f,
                    Color.argb(0x99, 0x1E, 0x29, 0x3B),
                    Color.argb(0x99, 0x0F, 0x17, 0x2A),
                    Color.argb(0x44, 0x64, 0x74, 0x8B));

            String heading = current.phonePage == 0 ? "10-YEAR STOCK MARKET  •  36 TICKERS"
                    : current.phonePage == 1 ? "DRIVEVERSE BANK & LOANS"
                    : current.phonePage == 2 ? "RTO VEHICLE REGISTRATION"
                    : "33-VEHICLE GARAGE";
            text.setTextSize(baseTextSize * 0.92f);
            text.setColor(Color.rgb(0x38, 0xBD, 0xF8));
            label(canvas, heading, width * 0.50f, height * 0.358f, text);

            text.setColor(Color.WHITE);
            text.setTextSize(baseTextSize * 1.02f);
            label(canvas, current.primary, width * 0.50f, height * 0.425f, text);
            text.setColor(Color.rgb(0x6E, 0xE7, 0xB7));
            label(canvas, current.secondary, width * 0.50f, height * 0.495f, text);
            text.setColor(Color.rgb(0xCB, 0xD5, 0xE1));
            text.setTextSize(baseTextSize * 0.92f);
            label(canvas, current.tertiary, width * 0.50f, height * 0.560f, text);
            text.setColor(Color.WHITE);

            if (current.phonePage == 0 || current.phonePage == 3) {
                drawActionPill(canvas, width * 0.34f, height * 0.655f,
                        width * 0.25f, height * 0.085f, shortSide,
                        current.phonePage == 0 ? "PREV" : "PREV CAR",
                        Color.argb(0xCC, 0x1E, 0x29, 0x3B),
                        Color.argb(0xCC, 0x0F, 0x17, 0x2A),
                        Color.argb(0x66, 0x94, 0xA3, 0xB8));
                drawActionPill(canvas, width * 0.66f, height * 0.655f,
                        width * 0.25f, height * 0.085f, shortSide,
                        current.phonePage == 0 ? "NEXT" : "NEXT CAR",
                        Color.argb(0xCC, 0x1E, 0x29, 0x3B),
                        Color.argb(0xCC, 0x0F, 0x17, 0x2A),
                        Color.argb(0x66, 0x94, 0xA3, 0xB8));
                drawActionPill(canvas, width * 0.34f, height * 0.765f,
                        width * 0.25f, height * 0.085f, shortSide,
                        current.phonePage == 0 ? "BUY 10" : "SELECT / DRIVE",
                        Color.argb(0xE0, 0x05, 0x96, 0x69),
                        Color.argb(0xE0, 0x04, 0x78, 0x57),
                        Color.argb(0xAA, 0x6E, 0xE7, 0xB7));
                if (current.phonePage == 0) {
                    drawActionPill(canvas, width * 0.66f, height * 0.765f,
                            width * 0.25f, height * 0.085f, shortSide, "SELL 10",
                            Color.argb(0xE0, 0xDC, 0x26, 0x26),
                            Color.argb(0xE0, 0x99, 0x1B, 0x1B),
                            Color.argb(0xAA, 0xFC, 0xA5, 0xA5));
                }
            } else {
                drawActionPill(canvas, width * 0.50f, height * 0.735f,
                        width * 0.52f, height * 0.095f, shortSide,
                        current.phonePage == 1 ? "TAKE ₹5,00,000 LOAN" : "REGISTER VEHICLE",
                        Color.argb(0xE0, 0x02, 0x84, 0xC7),
                        Color.argb(0xE0, 0x03, 0x69, 0xA1),
                        Color.argb(0xAA, 0x7D, 0xD3, 0xFC));
            }

            if (current.status != null && !current.status.isEmpty()) {
                text.setColor(Color.rgb(0xFD, 0xE0, 0x47));
                text.setTextSize(baseTextSize * 0.88f);
                label(canvas, current.status, width * 0.50f, height * 0.855f, text);
                text.setColor(Color.WHITE);
            }
            text.setTextSize(baseTextSize);
        }

        private void label(Canvas canvas, String value, float x, float y, Paint paint) {
            Paint.FontMetrics metrics = paint.getFontMetrics();
            canvas.drawText(value == null ? "" : value, x,
                    y - (metrics.ascent + metrics.descent) * 0.5f, paint);
        }

        @Override
        public boolean onTouchEvent(MotionEvent event) {
            try {
                updateJoystickVisual(event);
                int action = event.getActionMasked();
                if (action == MotionEvent.ACTION_MOVE) {
                    for (int i = 0; i < event.getPointerCount(); i++) {
                        forwardTouch(action, event, i);
                    }
                } else {
                    forwardTouch(action, event, event.getActionIndex());
                }
            } catch (Throwable ignored) {
            }
            return true;
        }

        private void updateJoystickVisual(MotionEvent event) {
            if (getWidth() <= 0 || getHeight() <= 0 || state.phoneOpen) {
                joystickPointerId = -1;
                joystickOffsetX = 0.0f;
                joystickOffsetY = 0.0f;
                return;
            }
            float cx = getWidth() * 0.14f;
            float cy = getHeight() * 0.78f;
            float radius = Math.min(getWidth(), getHeight()) * 0.132f;
            int action = event.getActionMasked();
            int idx = event.getActionIndex();
            int pid = event.getPointerId(idx);

            if (action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_POINTER_DOWN) {
                float dx = event.getX(idx) - cx;
                float dy = event.getY(idx) - cy;
                if (dx * dx + dy * dy <= radius * radius * 2.2f) {
                    joystickPointerId = pid;
                    setJoystickOffset(dx, dy, radius);
                }
            } else if (action == MotionEvent.ACTION_MOVE && joystickPointerId != -1) {
                int pIdx = event.findPointerIndex(joystickPointerId);
                if (pIdx >= 0) {
                    setJoystickOffset(event.getX(pIdx) - cx, event.getY(pIdx) - cy, radius);
                }
            } else if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_POINTER_UP
                    || action == MotionEvent.ACTION_CANCEL) {
                if (action == MotionEvent.ACTION_CANCEL || pid == joystickPointerId) {
                    joystickPointerId = -1;
                    joystickOffsetX = 0.0f;
                    joystickOffsetY = 0.0f;
                    postInvalidateOnAnimation();
                }
            }
        }

        private void setJoystickOffset(float dx, float dy, float radius) {
            float len = (float) Math.hypot(dx, dy);
            float scale = len > radius ? (radius / len) : 1.0f;
            joystickOffsetX = (dx * scale) / Math.max(1.0f, radius);
            joystickOffsetY = (dy * scale) / Math.max(1.0f, radius);
            postInvalidateOnAnimation();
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
        final int fuelPercent;
        final float fps; final int drawCalls; final int triangles;
        final float steeringAngleDegrees;
        final String gear;
        final long cashInr;
        final boolean nearCar;
        final boolean nearLift;
        final boolean lightsOn;
        final boolean phoneOpen;
        final int phonePage;
        final String primary;
        final String secondary;
        final String tertiary;
        final String status;

        HudState(boolean driving, int speedKmh, int fuelPercent, float fps, int drawCalls, int triangles,
                 float steeringAngleDegrees, String gear, long cashInr,
                 boolean nearCar, boolean nearLift, boolean lightsOn,
                 boolean phoneOpen, int phonePage, String primary, String secondary,
                 String tertiary, String status) {
            this.driving = driving;
            this.speedKmh = speedKmh;
            this.fuelPercent = fuelPercent;
            this.fps = fps; this.drawCalls = drawCalls; this.triangles = triangles;
            this.steeringAngleDegrees = steeringAngleDegrees;
            this.gear = gear;
            this.cashInr = cashInr;
            this.nearCar = nearCar;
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
            return new HudState(false, 0, 0, 0.0f, 0, 0, 0.0f, "G1", 2500000L,
                    false, false, false,
                    false, 0, "", "", "", "");
        }

        @Override
        public boolean equals(Object other) {
            if (!(other instanceof HudState)) return false;
            HudState value = (HudState) other;
            return driving == value.driving && speedKmh == value.speedKmh
                    && fuelPercent == value.fuelPercent
                    && Float.compare(fps, value.fps) == 0 && drawCalls == value.drawCalls && triangles == value.triangles
                    && Float.compare(steeringAngleDegrees, value.steeringAngleDegrees) == 0
                    && cashInr == value.cashInr && nearCar == value.nearCar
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
