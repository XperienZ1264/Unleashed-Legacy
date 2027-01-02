package org.unleashed.legacy;

import android.content.Context;
import android.content.SharedPreferences;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.util.SparseArray;
import android.view.HapticFeedbackConstants;
import android.view.MotionEvent;
import android.view.View;

// Los botones en la pantalla, para jugar sin mando. Se esconden solos cuando hay uno conectado.
final class Botones extends View {
    // Los numeros de SDL_GamepadButton; los gatillos no son botones alli.
    private static final int SUR = 0, ESTE = 1, OESTE = 2, NORTE = 3, ATRAS = 4, START = 6, LB = 9, RB = 10, ARRIBA = 11, ABAJO = 12, IZQUIERDA = 13, DERECHA = 14, LT = 30, RT = 31, CRUZ = 40, PALANCA = 41;
    private static final int[] COLORES = {0xff6fd66f, 0xffff6b6b, 0xff6aa8ff, 0xffffd95a};
    private static final String[][] LETRAS = {{"A", "B", "X", "Y"}, {"\u2715", "\u25cb", "\u25a1", "\u25b3"}, {"B", "A", "Y", "X"}};
    private static final int CADA_MS = 200;
    // En el orden de los idiomas del menu (options_words.h): japones, ingles, frances, aleman, italiano, castellano.
    private static final String[] AYUDA = {"ボタンを指で好きな場所へ動かしてください", "Drag each button wherever you like", "Faites glisser chaque bouton où vous voulez", "Ziehe jede Taste an die gewünschte Stelle", "Trascina ogni tasto dove preferisci", "Arrastra cada botón a donde quieras"};
    private static final String[] LISTO = {"完了", "DONE", "TERMINÉ", "FERTIG", "FATTO", "LISTO"};
    private static final String[] VOLVER = {"元に戻す", "RESET", "RÉINITIALISER", "ZURÜCKSETZEN", "RIPRISTINA", "RESTABLECER"};

    private static final class Boton {
        final int que; final String texto; float x, y, r;
        Boton(int que, String texto) { this.que = que; this.texto = texto; }
    }
    private static final class Dedo { boolean izquierda, derecha, cruz; float x0, y0, x, y; Boton boton; }

    private final Boton[] botones = {
        new Boton(SUR, null), new Boton(ESTE, null), new Boton(OESTE, null), new Boton(NORTE, null),
        new Boton(LB, "LB"), new Boton(RB, "RB"), new Boton(LT, "LT"), new Boton(RT, "RT"), new Boton(ATRAS, "SELECT"), new Boton(START, "START")};
    private final Boton cruz = new Boton(CRUZ, null), palanca = new Boton(PALANCA, null);
    private final Boton[] piezas = java.util.Arrays.copyOf(botones, botones.length + 2);  // Todo lo que se puede mover.
    private final SharedPreferences sitios;
    private final RectF listo = new RectF(), volver = new RectF();
    private boolean acomoda, enListo, enVolver;
    private Boton llevado;
    private float asaX, asaY;
    private int idioma;
    private final SparseArray<Dedo> dedos = new SparseArray<>();
    private final Paint lleno = new Paint(Paint.ANTI_ALIAS_FLAG), borde = new Paint(Paint.ANTI_ALIAS_FLAG), letra = new Paint(Paint.ANTI_ALIAS_FLAG);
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
        piezas[botones.length] = cruz; piezas[botones.length + 1] = palanca;
        sitios = context.getSharedPreferences("botones", Context.MODE_PRIVATE);
        borde.setStyle(Paint.Style.STROKE);
        letra.setTextAlign(Paint.Align.CENTER);
        letra.setTypeface(Typeface.DEFAULT_BOLD);
    }
    @Override protected void onAttachedToWindow() { super.onAttachedToWindow(); post(mira); }
    @Override protected void onDetachedFromWindow() { removeCallbacks(mira); super.onDetachedFromWindow(); }

    @Override protected void onSizeChanged(int w, int h, int antesW, int antesH) {
        if (w < h) return;
        pon(PALANCA, 0.36f * h, 0.70f * h, 0.16f * h); pon(CRUZ, 0.19f * h, 0.36f * h, 0.125f * h);
        float x = w - 0.33f * h, y = 0.68f * h, lejos = 0.14f * h, r = 0.078f * h;
        pon(SUR, x, y + lejos, r); pon(ESTE, x + lejos, y, r); pon(OESTE, x - lejos, y, r); pon(NORTE, x, y - lejos, r);
        pon(LT, 0.13f * h, 0.12f * h, r); pon(LB, 0.32f * h, 0.12f * h, r);
        pon(RT, w - 0.13f * h, 0.30f * h, r); pon(RB, w - 0.32f * h, 0.30f * h, r);
        pon(ATRAS, w / 2f - 0.11f * h, 0.07f * h, 0.05f * h); pon(START, w / 2f + 0.11f * h, 0.07f * h, 0.05f * h);
        borde.setStrokeWidth(0.005f * h);
        // Los que el jugador movio, guardados en partes del ancho y del alto para servir en otra pantalla.
        for (Boton b : piezas) if (sitios.contains("x" + b.que)) lleva(b, sitios.getFloat("x" + b.que, 0) * w, sitios.getFloat("y" + b.que, 0) * h);
    }
    private void pon(int que, float x, float y, float r) { for (Boton b : piezas) if (b.que == que) { b.x = x; b.y = y; b.r = r; } }
    // Siempre entero dentro de la pantalla.
    private void lleva(Boton b, float x, float y) { b.x = Math.max(b.r, Math.min(getWidth() - b.r, x)); b.y = Math.max(b.r, Math.min(getHeight() - b.r, y)); }

    // Acomodarlos: la fila "Mover botones" de las opciones abre esto sobre el juego, que mientras no recibe toques.
    boolean acomodando() { return acomoda; }
    void acomoda(int idioma) {
        this.idioma = Math.max(0, Math.min(AYUDA.length - 1, idioma));
        acomoda = true; llevado = null; dedos.clear(); manda(); invalidate();
    }
    void termina() { acomoda = false; llevado = null; invalidate(); }
    private void tocaAcomodando(MotionEvent e) {
        float x = e.getX(), y = e.getY();
        switch (e.getActionMasked()) {
        case MotionEvent.ACTION_DOWN: {
            float menos = 1.2f;
            llevado = null; enListo = enVolver = false;
            for (Boton b : piezas) {
                float lejos = (float) Math.hypot(x - b.x, y - b.y) / b.r;
                if (lejos < menos && (lejos <= 1 || !listo.contains(x, y) && !volver.contains(x, y))) { menos = lejos; llevado = b; }
            }
            if (llevado != null) { asaX = llevado.x - x; asaY = llevado.y - y; performHapticFeedback(HapticFeedbackConstants.LONG_PRESS); }
            else { enListo = listo.contains(x, y); enVolver = volver.contains(x, y); }
            break;
        }
        case MotionEvent.ACTION_MOVE: if (llevado != null) lleva(llevado, x + asaX, y + asaY); break;
        case MotionEvent.ACTION_POINTER_UP:  // Si se levanta el que lo llevaba, otro dedo no se lo lleva de un salto.
            if (e.getActionIndex() == 0) suelta();
            break;
        case MotionEvent.ACTION_UP:
            suelta();
            if (enVolver && volver.contains(x, y)) { sitios.edit().clear().apply(); onSizeChanged(getWidth(), getHeight(), 0, 0); }
            if (enListo && listo.contains(x, y)) termina();
            enListo = enVolver = false;
            break;
        case MotionEvent.ACTION_CANCEL: suelta(); enListo = enVolver = false; break;
        default: break;
        }
        invalidate();
    }
    private void suelta() {
        if (llevado != null) sitios.edit().putFloat("x" + llevado.que, llevado.x / getWidth()).putFloat("y" + llevado.que, llevado.y / getHeight()).apply();
        llevado = null;
    }
    private void tablero(Canvas c) {
        float w = getWidth(), h = getHeight(), medio = w / 2, alto = 0.11f * h, ancho = 0.42f * h, y = 0.46f * h, sep = 0.02f * h;
        c.drawColor(0xa0000814);
        letra.setTextSize(0.046f * h);
        float cabe = Math.min(1, 0.9f * h / letra.measureText(AYUDA[idioma]));
        texto(c, AYUDA[idioma], medio, 0.37f * h, 0.046f * h * cabe, 0xffffffff, 255);
        volver.set(medio - ancho - sep, y, medio - sep, y + alto); listo.set(medio + sep, y, medio + ancho + sep, y + alto);
        for (RectF caja : new RectF[] {volver, listo}) {
            boolean on = caja == listo ? enListo : enVolver;
            lleno.setColor(on ? 0xff2f7be0 : 0xff06142c); lleno.setAlpha(230); borde.setColor(0xffffffff); borde.setAlpha(230);
            c.drawRoundRect(caja, alto / 4, alto / 4, lleno); c.drawRoundRect(caja, alto / 4, alto / 4, borde);
            texto(c, caja == listo ? LISTO[idioma] : VOLVER[idioma], caja.centerX(), caja.centerY(), 0.042f * h, 0xffffffff, 255);
        }
    }

    private static boolean dentro(Boton b, float x, float y) { return Math.hypot(x - b.x, y - b.y) <= b.r; }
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
        if (acomoda) { tocaAcomodando(e); return true; }
        if ((estado & 1) == 0) return false;
        int i = e.getActionIndex(), id = e.getPointerId(i);
        switch (e.getActionMasked()) {
        case MotionEvent.ACTION_DOWN: dedos.clear();
        case MotionEvent.ACTION_POINTER_DOWN: {
            Dedo d = new Dedo();
            d.x = d.x0 = e.getX(i); d.y = d.y0 = e.getY(i);
            d.boton = cerca(d.x, d.y);
            // Con los botones movidos, el margen de uno puede caer sobre la cruceta o la palanca: gana lo que esta debajo del dedo.
            if (d.boton != null && !dentro(d.boton, d.x, d.y) && (dentro(cruz, d.x, d.y) || dentro(palanca, d.x, d.y))) d.boton = null;
            if (d.boton == null) {
                if (Math.hypot(d.x - cruz.x, d.y - cruz.y) < 1.25f * cruz.r) d.cruz = true;
                else if (Math.hypot(d.x - palanca.x, d.y - palanca.y) < 1.2f * palanca.r) d.izquierda = true;
                else if (palanca.x < getWidth() / 2f ? d.x < 0.45f * getWidth() : d.x > 0.55f * getWidth()) d.izquierda = true;  // La mitad donde este la palanca.
                else d.derecha = true;
                // Cerca de la palanca dibujada, su centro es el de siempre; mas lejos, donde cayo el dedo.
                if (d.izquierda && Math.hypot(d.x - palanca.x, d.y - palanca.y) < 1.2f * palanca.r) { d.x0 = palanca.x; d.y0 = palanca.y; }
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

    private float palanca(float lejos) { return Math.max(-1, Math.min(1, lejos / palanca.r)); }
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
        float x = d.x - cruz.x, y = d.y - cruz.y;
        if (Math.hypot(x, y) < 0.2f * cruz.r) return 0;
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
        if ((estado & 1) == 0 && !acomoda || getWidth() < getHeight()) return;
        if (acomoda) tablero(c);
        int alfa = acomoda ? 205 : new int[] {70, 130, 205, 205}[estado >> 1 & 3], estilo = Math.min(estado >> 3 & 7, LETRAS.length - 1);
        for (Boton b : botones) {
            circulo(c, b.x, b.y, b.r, b == llevado || (apretados & 1 << b.que) != 0, alfa);
            if (b.que <= NORTE) texto(c, LETRAS[estilo][b.que], b.x, b.y, b.r * 1.05f, estilo == 0 ? COLORES[b.que] : 0xffffffff, alfa);
            else texto(c, b.texto, b.x, b.y, b.r * (b.texto.length() > 2 ? 0.5f : 0.75f), 0xffffffff, alfa);
        }
        circulo(c, cruz.x, cruz.y, cruz.r, llevado == cruz, alfa);
        String[] flechas = {"\u25b2", "\u25bc", "\u25c0", "\u25b6"};
        for (int k = 0; k < 4; k++) {
            float lejos = 0.62f * cruz.r, x = cruz.x + (k == 2 ? -lejos : k == 3 ? lejos : 0), y = cruz.y + (k == 0 ? -lejos : k == 1 ? lejos : 0);
            texto(c, flechas[k], x, y, 0.42f * cruz.r, (apretados & 1 << (ARRIBA + k)) != 0 ? 0xff6aa8ff : 0xffffffff, alfa);
        }
        float bx = palanca.x, by = palanca.y, x = bx, y = by;
        for (int k = 0; k < dedos.size(); k++) {
            Dedo d = dedos.valueAt(k);
            if (!d.izquierda) continue;
            bx = d.x0; by = d.y0;
            float lejos = (float) Math.hypot(d.x - bx, d.y - by), parte = lejos > palanca.r ? palanca.r / lejos : 1;
            x = bx + (d.x - bx) * parte; y = by + (d.y - by) * parte;
        }
        circulo(c, bx, by, palanca.r, llevado == palanca, alfa);
        circulo(c, x, y, palanca.r * 0.45f, x != bx || y != by, alfa);
    }
}
