package org.unleashed.legacy;

import android.app.Activity;
import android.content.Intent;
import android.database.Cursor;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.net.Uri;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.ParcelFileDescriptor;
import android.view.Gravity;
import android.view.View;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.TextView;

/** Lo primero que se ve: si el juego ya esta armado entra directo; si no, pide la imagen del disco y lo arma. */
public final class Inicio extends Activity {
    private final Handler reloj = new Handler(Looper.getMainLooper());
    private TextView texto, detalle;
    private ProgressBar barra;
    private Button boton, informe;
    private boolean mirando;

    @Override protected void onCreate(Bundle antes) {
        super.onCreate(antes);
        Informe.acceso(this);
        boolean cierre = Informe.huboCierre(this);
        if (Armado.instalado(this)) {
            if (cierre) { startActivity(new Intent(this, Informe.class).putExtra(Informe.CIERRE, true)); finish(); } else juega();
            return;
        }
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        int p = (int) (getResources().getDisplayMetrics().density * 16);
        LinearLayout todo = new LinearLayout(this);
        todo.setOrientation(LinearLayout.VERTICAL);
        todo.setGravity(Gravity.CENTER);
        todo.setPadding(p * 2, p, p * 2, p);
        ImageView dibujo = new ImageView(this);
        dibujo.setImageResource(getResources().getIdentifier("anillo", "drawable", getPackageName()));
        if (getResources().getIdentifier("anillo", "drawable", getPackageName()) == 0) dibujo.setImageDrawable(getApplicationInfo().loadIcon(getPackageManager()));
        todo.addView(dibujo, new LinearLayout.LayoutParams(p * 6, p * 6));
        todo.addView(letra(this, "UNLEASHED LEGACY", 24, Color.WHITE, true));
        texto = letra(this, "", 16, 0xffd5def5, false);
        todo.addView(texto);
        barra = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        barra.setMax(1000);
        LinearLayout.LayoutParams b = new LinearLayout.LayoutParams(p * 26, p / 2);
        b.topMargin = p;
        todo.addView(barra, b);
        detalle = letra(this, "", 14, 0xff9fb0d8, false);
        todo.addView(detalle);
        boton = boton(this);
        LinearLayout.LayoutParams d = new LinearLayout.LayoutParams(-2, -2);
        d.topMargin = p;
        todo.addView(boton, d);
        informe = boton(this);
        informe.setText(Palabras.di("report"));
        informe.setOnClickListener(v -> startActivity(new Intent(this, Informe.class)));
        todo.addView(informe, d);
        ScrollView marco = new ScrollView(this);
        marco.setFillViewport(true);
        marco.setBackground(new GradientDrawable(GradientDrawable.Orientation.TOP_BOTTOM, new int[] {0xff1a2c66, 0xff0a1230}));
        marco.addView(todo);
        setContentView(marco);
    }

    static Button boton(android.content.Context c) {
        int p = (int) (c.getResources().getDisplayMetrics().density * 16);
        Button b = new Button(c);
        b.setTextSize(16);
        b.setTextColor(0xff101c40);
        b.setTypeface(Typeface.DEFAULT_BOLD);
        b.setAllCaps(false);
        GradientDrawable fondo = new GradientDrawable();
        fondo.setColor(0xffffc233);
        fondo.setCornerRadius(p * 2);
        b.setBackground(fondo);
        b.setPadding(p * 2, p / 2, p * 2, p / 2);
        return b;
    }

    static TextView letra(android.content.Context c, String que, int grande, int color, boolean gruesa) {
        TextView t = new TextView(c);
        t.setText(que);
        t.setTextSize(grande);
        t.setTextColor(color);
        t.setGravity(Gravity.CENTER);
        if (gruesa) t.setTypeface(Typeface.DEFAULT_BOLD);
        t.setPadding(0, (int) (c.getResources().getDisplayMetrics().density * 8), 0, 0);
        return t;
    }

    @Override protected void onResume() { super.onResume(); mirando = texto != null; if (mirando) mira(); }
    @Override protected void onPause() { super.onPause(); mirando = false; reloj.removeCallbacksAndMessages(null); }

    private void mira() {
        if (!mirando) return;
        boolean va = Armado.trabajando;
        barra.setVisibility(va ? View.VISIBLE : View.INVISIBLE);
        boton.setVisibility(va ? View.GONE : View.VISIBLE);
        if (va) {
            int n = Armado.avance();
            barra.setProgress(n);
            texto.setText(Palabras.di(Armado.paso) + "… " + n / 10 + " %");
            detalle.setText(Palabras.di("step_wait"));
        } else if (Armado.listo && Armado.instalado(this)) {
            texto.setText(Palabras.di("done"));
            detalle.setText("");
            boton.setText(Palabras.di("play"));
            boton.setOnClickListener(v -> juega());
        } else {
            boolean hay = Armado.hayDisco(this);
            texto.setText(Palabras.di(hay ? "again" : "welcome"));
            detalle.setText(Armado.mal == null ? "" : Palabras.di(Armado.mal));
            detalle.setTextColor(Armado.mal == null ? 0xff9fb0d8 : 0xffffb0a0);
            boton.setText(Palabras.di(hay ? "go_on" : "choose"));
            boton.setOnClickListener(v -> { if (hay) empieza(); else elige(); });
        }
        informe.setVisibility(!va && Armado.mal != null ? View.VISIBLE : View.GONE);  // Solo si algo fallo.
        if (va) detalle.setTextColor(0xff9fb0d8);
        reloj.postDelayed(this::mira, 400);
    }

    private void elige() {
        Intent pide = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*");
        try { startActivityForResult(pide, 1); } catch (android.content.ActivityNotFoundException e) { Armado.mal = "bad_file"; }
    }

    @Override protected void onActivityResult(int cual, int como, Intent dato) {
        super.onActivityResult(cual, como, dato);
        Uri uri = como == RESULT_OK && dato != null ? dato.getData() : null;
        if (uri == null) return;
        Armado.mal = null;
        try {
            ParcelFileDescriptor f = getContentResolver().openFileDescriptor(uri, "r");
            if (f == null) { Armado.mal = "bad_file"; return; }
            int r = Disco.mira(f.getFd());
            if (r == 0 && Armado.datos(this).getUsableSpace() < Armado.DISCO + Armado.TRABAJO) { Armado.mal = "no_space"; f.close(); return; }
            if (r != 0) { Armado.mal = Armado.MALES[r]; f.close(); return; }
            Armado.imagen = f;
            empieza();
        } catch (Exception e) { android.util.Log.e("unleashed", "imagen", e); Armado.mal = "bad_file"; }
    }

    private void empieza() { Armado.mal = null; startForegroundService(new Intent(this, Armado.class)); }
    private void juega() { startActivity(new Intent(this, Juego.class)); finish(); }
}
