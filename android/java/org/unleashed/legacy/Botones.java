package org.unleashed.legacy;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Typeface;
import android.util.SparseArray;
import android.view.HapticFeedbackConstants;
import android.view.MotionEvent;
import android.view.View;

// Los botones en la pantalla, para jugar sin mando. Se esconden solos cuando hay uno conectado.
final class Botones extends View {
    // Los numeros de SDL_GamepadButton; los gatillos no son botones alli.
    private static final int SUR = 0, ESTE = 1, OESTE = 2, NORTE = 3, ATRAS = 4, START = 6, LB = 9, RB = 10, ARRIBA = 11, ABAJO = 12, IZQUIERDA = 13, DERECHA = 14, LT = 30, RT = 31;
    private static final int[] COLORES = {0xff6fd66f, 0xffff6b6b, 0xff6aa8ff, 0xffffd95a};
    private static final String[][] LETRAS = {{"A", "B", "X", "Y"}, {"\u2715", "\u25cb", "\u25a1", "\u25b3"}, {"B", "A", "Y", "X"}};
    private static final int CADA_MS = 200;

    private static final class Boton {
        final int que; final String texto; float x, y, r;
        Boton(int que, String texto) { this.que = que; this.texto = texto; }
    }
    private static final class Dedo { boolean izquierda, derecha, cruz; float x0, y0, x, y; Boton boton; }

    private final Boton[] botones = {
        new Boton(SUR, null), new Boton(ESTE, null), new Boton(OESTE, null), new Boton(NORTE, null),
        new Boton(LB, "LB"), new Boton(RB, "RB"), new Boton(LT, "LT"), new Boton(RT, "RT"), new Boton(ATRAS, "SELECT"), new Boton(START, "START")};
    private final SparseArray<Dedo> dedos = new SparseArray<>();
    private final Paint lleno = new Paint(Paint.ANTI_ALIAS_FLAG), borde = new Paint(Paint.ANTI_ALIAS_FLAG), letra = new Paint(Paint.ANTI_ALIAS_FLAG);
    private float palancaX, palancaY, palancaR, cruzX, cruzY, cruzR;
    private int estado, apretados;
    private final Runnable mira = new Runnable() {
        @Override public void run() {
            int ahora = Juego.estado();
            if (ahora != estado) {
                if ((ahora & 1) == 0) { dedos.clear(); manda(); }
                estado = ahora;
                invalidate();
            }
            postDelayed(this, CADA_MS);
        }
    };

    Botones(Context context) {
        super(context);
        borde.setStyle(Paint.Style.STROKE);
        letra.setTextAlign(Paint.Align.CENTER);
        letra.setTypeface(Typeface.DEFAULT_BOLD);
    }
    @Override protected void onAttachedToWindow() { super.onAttachedToWindow(); post(mira); }
    @Override protected void onDetachedFromWindow() { removeCallbacks(mira); super.onDetachedFromWindow(); }

    @Override protected void onSizeChanged(int w, int h, int antesW, int antesH) {
        if (w < h) return;
        palancaX = 0.36f * h; palancaY = 0.70f * h; palancaR = 0.16f * h;
        cruzX = 0.19f * h; cruzY = 0.36f * h; cruzR = 0.125f * h;
        float x = w - 0.33f * h, y = 0.68f * h, lejos = 0.14f * h, r = 0.078f * h;
        pon(SUR, x, y + lejos, r); pon(ESTE, x + lejos, y, r); pon(OESTE, x - lejos, y, r); pon(NORTE, x, y - lejos, r);
        pon(LT, 0.13f * h, 0.12f * h, r); pon(LB, 0.32f * h, 0.12f * h, r);
        pon(RT, w - 0.13f * h, 0.30f * h, r); pon(RB, w - 0.32f * h, 0.30f * h, r);
        pon(ATRAS, w / 2f - 0.11f * h, 0.07f * h, 0.05f * h); pon(START, w / 2f + 0.11f * h, 0.07f * h, 0.05f * h);
        borde.setStrokeWidth(0.005f * h);
    }
    private void pon(int que, float x, float y, float r) { for (Boton b : botones) if (b.que == que) { b.x = x; b.y = y; b.r = r; } }

    // El boton mas cercano al dedo, con un margen alrededor.
    private Boton cerca(float x, float y) {
        Boton mejor = null;
        float menos = 1.35f;
        for (Boton b : botones) {
            float lejos = b.r > 0 ? (float) Math.hypot(x - b.x, y - b.y) / b.r : 9;
            if (lejos < menos) { menos = lejos; mejor = b; }
        }
        return mejor;
    }

    @Override public boolean onTouchEvent(MotionEvent e) {
        if ((estado & 1) == 0) return false;
        int i = e.getActionIndex(), id = e.getPointerId(i);
        switch (e.getActionMasked()) {
        case MotionEvent.ACTION_DOWN: dedos.clear();
        case MotionEvent.ACTION_POINTER_DOWN: {
            Dedo d = new Dedo();
            d.x = d.x0 = e.getX(i); d.y = d.y0 = e.getY(i);
            d.boton = cerca(d.x, d.y);
            if (d.boton == null) {
                if (Math.hypot(d.x - cruzX, d.y - cruzY) < 1.25f * cruzR) d.cruz = true;
                else if (d.x < 0.45f * getWidth()) d.izquierda = true;
                else d.derecha = true;
                // Cerca de la palanca dibujada, su centro es el de siempre; mas lejos, donde cayo el dedo.
                if (d.izquierda && Math.hypot(d.x - palancaX, d.y - palancaY) < 1.2f * palancaR) { d.x0 = palancaX; d.y0 = palancaY; }
            }
            dedos.put(id, d);
            break;
        }
        case MotionEvent.ACTION_MOVE:
            for (int k = 0; k < e.getPointerCount(); k++) {
                Dedo d = dedos.get(e.getPointerId(k));
                if (d == null) continue;
                d.x = e.getX(k); d.y = e.getY(k);
                if (d.boton != null) { Boton otro = cerca(d.x, d.y); if (otro != null) d.boton = otro; }  // Se puede deslizar de uno a otro.
            }
            break;
        case MotionEvent.ACTION_POINTER_UP: dedos.remove(id); break;
        case MotionEvent.ACTION_UP: case MotionEvent.ACTION_CANCEL: dedos.clear(); break;
        default: return true;
        }
        manda();
        invalidate();
        return true;
    }

    private float palanca(float lejos) { return Math.max(-1, Math.min(1, lejos / palancaR)); }
    private void manda() {
        int ahora = 0;
        float ix = 0, iy = 0, dx = 0, dy = 0;
        for (int k = 0; k < dedos.size(); k++) {
            Dedo d = dedos.valueAt(k);
            if (d.boton != null) ahora |= 1 << d.boton.que;
            else if (d.cruz) ahora |= cruz(d);
            else if (d.izquierda) { ix = palanca(d.x - d.x0); iy = palanca(d.y - d.y0); }
            else { dx = palanca(d.x - d.x0); dy = palanca(d.y - d.y0); }
        }
        if ((ahora & ~apretados) != 0) performHapticFeedback(HapticFeedbackConstants.VIRTUAL_KEY);
        apretados = ahora;
        Juego.toca(ahora & 0x3fffffff, ix, iy, dx, dy, (ahora & 1 << LT) != 0, (ahora & 1 << RT) != 0);
    }
    private int cruz(Dedo d) {
        float x = d.x - cruzX, y = d.y - cruzY;
        if (Math.hypot(x, y) < 0.2f * cruzR) return 0;
        return Math.abs(x) > Math.abs(y) ? 1 << (x < 0 ? IZQUIERDA : DERECHA) : 1 << (y < 0 ? ARRIBA : ABAJO);
    }

    private void circulo(Canvas c, float x, float y, float r, boolean on, int alfa) {
        lleno.setColor(on ? 0xff2f7be0 : 0xff06142c);
        lleno.setAlpha(on ? Math.min(255, alfa + 60) : alfa * 6 / 10);
        borde.setColor(0xffffffff);
        borde.setAlpha(alfa);
        c.drawCircle(x, y, r, lleno);
        c.drawCircle(x, y, r, borde);
    }
    private void texto(Canvas c, String t, float x, float y, float alto, int color, int alfa) {
        letra.setColor(color);
        letra.setAlpha(Math.min(255, alfa + 50));
        letra.setTextSize(alto);
        c.drawText(t, x, y - (letra.ascent() + letra.descent()) / 2, letra);
    }

    @Override protected void onDraw(Canvas c) {
        if ((estado & 1) == 0 || getWidth() < getHeight()) return;
        int alfa = new int[] {70, 130, 205, 205}[estado >> 1 & 3], estilo = Math.min(estado >> 3 & 7, LETRAS.length - 1);
        for (Boton b : botones) {
            circulo(c, b.x, b.y, b.r, (apretados & 1 << b.que) != 0, alfa);
            if (b.que <= NORTE) texto(c, LETRAS[estilo][b.que], b.x, b.y, b.r * 1.05f, estilo == 0 ? COLORES[b.que] : 0xffffffff, alfa);
            else texto(c, b.texto, b.x, b.y, b.r * (b.texto.length() > 2 ? 0.5f : 0.75f), 0xffffffff, alfa);
        }
        circulo(c, cruzX, cruzY, cruzR, false, alfa);
        String[] flechas = {"\u25b2", "\u25bc", "\u25c0", "\u25b6"};
        for (int k = 0; k < 4; k++) {
            float lejos = 0.62f * cruzR, x = cruzX + (k == 2 ? -lejos : k == 3 ? lejos : 0), y = cruzY + (k == 0 ? -lejos : k == 1 ? lejos : 0);
            texto(c, flechas[k], x, y, 0.42f * cruzR, (apretados & 1 << (ARRIBA + k)) != 0 ? 0xff6aa8ff : 0xffffffff, alfa);
        }
        float bx = palancaX, by = palancaY, x = bx, y = by;
        for (int k = 0; k < dedos.size(); k++) {
            Dedo d = dedos.valueAt(k);
            if (!d.izquierda) continue;
            bx = d.x0; by = d.y0;
            float lejos = (float) Math.hypot(d.x - bx, d.y - by), parte = lejos > palancaR ? palancaR / lejos : 1;
            x = bx + (d.x - bx) * parte; y = by + (d.y - by) * parte;
        }
        circulo(c, bx, by, palancaR, false, alfa);
        circulo(c, x, y, palancaR * 0.45f, x != bx || y != by, alfa);
    }
}
