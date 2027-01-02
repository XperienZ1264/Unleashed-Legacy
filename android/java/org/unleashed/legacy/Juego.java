package org.unleashed.legacy;

import android.content.Context;
import android.os.Bundle;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.ViewGroup;
import org.libsdl.app.SDLActivity;
import org.libsdl.app.SDLSurface;

public final class Juego extends SDLActivity {
    // La ventana donde dibuja el juego, o null cuando Android la quita (glfw_sdl.c).
    static native void ventana(Surface surface);
    // Lo que tocan los dedos (tactil.c): botones por su numero en SDL, palancas de -1 a 1 y gatillos.
    static native void toca(int botones, float izqX, float izqY, float derX, float derY, boolean lt, boolean rt);
    // Si se muestran (1), cuanto (2 bits) y con que simbolos (3 bits).
    static native int estado();

    // La fila "Informe de errores" de las opciones (options_menu.c). La pantalla es de la app publica; la de pruebas no la tiene.
    private static final int INFORME = COMMAND_USER;
    // La fila "Mover botones", con el idioma del menu.
    private static final int MOVER = COMMAND_USER + 1;
    private Botones botones;
    @Override protected boolean onUnhandledMessage(int command, Object param) {
        if (command == MOVER && botones != null) { botones.acomoda(param instanceof Integer ? (Integer) param : 1); return true; }
        if (command != INFORME) return super.onUnhandledMessage(command, param);
        try { startActivity(new android.content.Intent().setClassName(this, "org.unleashed.legacy.Informe")); } catch (android.content.ActivityNotFoundException e) { android.util.Log.w("unleashed", "sin informe"); }
        return true;
    }

    @Override protected String[] getLibraries() { return new String[] {"SDL3", "main"}; }

    @Override protected SDLSurface createSDLSurface(Context context) { return new Pantalla(context); }

    @Override protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        if (mLayout != null) mLayout.addView(botones = new Botones(this), new ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
    }

    // Con los botones a medio acomodar, "atras" termina de acomodarlos.
    @Override public boolean dispatchKeyEvent(android.view.KeyEvent e) {
        if (botones == null || !botones.acomodando() || e.getKeyCode() != android.view.KeyEvent.KEYCODE_BACK) return super.dispatchKeyEvent(e);
        if (e.getAction() == android.view.KeyEvent.ACTION_UP) botones.termina();
        return true;
    }

    private static final class Pantalla extends SDLSurface {
        Pantalla(Context context) { super(context); }
        @Override public void surfaceCreated(SurfaceHolder holder) { ventana(holder.getSurface()); super.surfaceCreated(holder); }
        @Override public void surfaceDestroyed(SurfaceHolder holder) { ventana(null); super.surfaceDestroyed(holder); }
    }
}
