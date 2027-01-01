package org.unleashed.legacy;
import android.graphics.*;
import java.nio.ByteBuffer;

/** Dibuja textos y letras con las fuentes del sistema; lo llama port/letras.c desde un hilo propio. */
public final class Letras {
    private static Paint brocha(int size, int kind) {
        boolean negrita = (kind & 1) != 0, angosta = (kind & 2) != 0;
        Paint p = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.SUBPIXEL_TEXT_FLAG);
        p.setTypeface(Typeface.create(angosta ? "sans-serif-condensed" : "sans-serif", negrita ? Typeface.BOLD : Typeface.NORMAL));
        p.setTextSize(size); p.setColor(Color.WHITE);
        return p;
    }
    private static byte[] tinta(Bitmap b) {
        ByteBuffer t = ByteBuffer.allocate(b.getRowBytes() * b.getHeight());
        b.copyPixelsToBuffer(t);
        int w = b.getWidth(), h = b.getHeight(), fila = b.getRowBytes();
        byte[] out = new byte[w * h];
        for (int y = 0; y < h; y++) System.arraycopy(t.array(), y * fila, out, y * w, w);
        b.recycle();
        return out;
    }
    public static int ancho(String texto, int size, int kind) { return Math.round(brocha(size, kind).measureText(texto)); }
    /** Los dos primeros numeros de medidas reciben el ancho y el alto. */
    public static byte[] texto(String texto, int size, int kind, int borde, int[] medidas) {
        Paint p = brocha(size, kind);
        Paint.FontMetrics m = p.getFontMetrics();
        medidas[0] = Math.max(1, Math.round(p.measureText(texto)) + borde * 2);
        medidas[1] = (int) Math.ceil(m.descent - m.ascent) + borde * 2;
        Bitmap b = Bitmap.createBitmap(medidas[0], medidas[1], Bitmap.Config.ALPHA_8);
        new Canvas(b).drawText(texto, borde, borde - m.ascent, p);
        return tinta(b);
    }
    /** null con medidas[0] = -1 si la fuente no la tiene; null con 0 si no lleva tinta. */
    public static byte[] letra(int cara, int codigo, int em, float[] lugar, int[] medidas) {
        Paint p = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.SUBPIXEL_TEXT_FLAG);
        boolean inclinada = cara == 2 || cara == 4;
        String nombre = cara == 0 ? "sans-serif" : cara <= 2 ? "sans-serif-condensed" : "serif";
        p.setTypeface(Typeface.create(nombre, cara == 0 ? Typeface.NORMAL : inclinada ? Typeface.BOLD_ITALIC : Typeface.BOLD));
        p.setTextSize(em); p.setColor(Color.WHITE);
        String s = new String(Character.toChars(codigo));
        medidas[0] = -1; medidas[1] = 0;
        if (!p.hasGlyph(s)) return null;
        lugar[0] = p.measureText(s);
        Rect r = new Rect(); p.getTextBounds(s, 0, s.length(), r);
        medidas[0] = 0;
        if (r.isEmpty()) return null;
        r.inset(-1, -1);
        medidas[0] = r.width(); medidas[1] = r.height();
        lugar[1] = r.left; lugar[2] = -r.top;
        Bitmap b = Bitmap.createBitmap(r.width(), r.height(), Bitmap.Config.ALPHA_8);
        new Canvas(b).drawText(s, -r.left, -r.top, p);
        return tinta(b);
    }
}
