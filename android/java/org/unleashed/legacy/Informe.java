package org.unleashed.legacy;

import android.app.Activity;
import android.app.ActivityManager;
import android.app.ApplicationExitInfo;
import android.content.ContentResolver;
import android.content.ContentValues;
import android.content.Context;
import android.content.Intent;
import android.content.pm.ShortcutInfo;
import android.content.pm.ShortcutManager;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.Icon;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.provider.MediaStore;
import android.view.Gravity;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.io.RandomAccessFile;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.text.SimpleDateFormat;
import java.util.Collections;
import java.util.Date;
import java.util.List;
import java.util.Locale;
import java.util.zip.ZipEntry;
import java.util.zip.ZipOutputStream;

/** Junta los registros en un .zip, lo deja en Descargas/Unleashed Legacy y ayuda a mandarlo. Nada sale del celular si el jugador no lo manda. */
public final class Informe extends Activity {
    static final String CIERRE = "cierre";
    private static final String CARPETA = "Unleashed Legacy", PAGINA = "https://github.com/XperienZ1264/Unleashed-Legacy/issues";
    // Nada de partidas ni de archivos del juego: solo lo que dice que paso y con que ajustes.
    private static final String[] ARCHIVOS = {"registro.txt", "registro-2.txt", "registro-3.txt", "registro-4.txt", "registro-5.txt", "instalacion.txt", "gaps.txt", "opciones-video.ini", "controllers.ini", "modo-partidas.ini"};
    private static final int PRINCIPIO = 512 << 10, FINAL = 3 << 20, CIERRES = 5, TRAZA = 4 << 20, INFORMES = 5;

    private TextView texto;
    private Button comparte;
    private Uri hecho;

    /** Si el juego se cerro solo desde la ultima vez que se miro. Cada cierre se avisa una vez. */
    static boolean huboCierre(Context c) {
        File visto = new File(c.getFilesDir(), "cierre-visto.txt");
        long antes = 0, ultimo = 0;
        boolean primera = !visto.exists(), malo = false;
        try { antes = Long.parseLong(Armado.lee(visto)); } catch (NumberFormatException e) { }
        for (ApplicationExitInfo s : cierres(c)) {
            ultimo = Math.max(ultimo, s.getTimestamp());
            if (!primera && s.getTimestamp() > antes && esMalo(s)) malo = true;
        }
        if (primera || ultimo > antes) try { Files.write(visto.toPath(), Long.toString(ultimo).getBytes(StandardCharsets.UTF_8)); } catch (IOException e) { }
        return malo;
    }
    private static List<ApplicationExitInfo> cierres(Context c) {
        try { return c.getSystemService(ActivityManager.class).getHistoricalProcessExitReasons(null, 0, CIERRES); } catch (RuntimeException e) { return Collections.emptyList(); }
    }
    private static boolean esMalo(ApplicationExitInfo s) {
        switch (s.getReason()) {
            case ApplicationExitInfo.REASON_CRASH: case ApplicationExitInfo.REASON_CRASH_NATIVE: case ApplicationExitInfo.REASON_ANR: case ApplicationExitInfo.REASON_INITIALIZATION_FAILURE: return true;
            case ApplicationExitInfo.REASON_EXIT_SELF: return s.getStatus() != 0;  // El juego se detuvo y dijo por que en el registro.
            // Sin memoria mientras se jugaba; si estaba detras de otra app es lo normal.
            case ApplicationExitInfo.REASON_LOW_MEMORY: case ApplicationExitInfo.REASON_EXCESSIVE_RESOURCE_USAGE: return s.getImportance() <= ActivityManager.RunningAppProcessInfo.IMPORTANCE_FOREGROUND_SERVICE;
            default: return false;
        }
    }

    /** El acceso que sale al dejar apretado el icono: sirve aunque el juego no llegue a abrir. */
    static void acceso(Context c) {
        try {
            Intent i = new Intent(c, Informe.class).setAction(Intent.ACTION_VIEW);
            c.getSystemService(ShortcutManager.class).setDynamicShortcuts(Collections.singletonList(new ShortcutInfo.Builder(c, "informe")
                .setShortLabel(Palabras.di("report")).setIcon(Icon.createWithResource(c, android.R.drawable.ic_menu_share)).setIntent(i).build()));
        } catch (RuntimeException e) { android.util.Log.w("unleashed", "acceso", e); }
    }

    @Override protected void onCreate(Bundle antes) {
        super.onCreate(antes);
        int p = (int) (getResources().getDisplayMetrics().density * 16);
        boolean cierre = getIntent().getBooleanExtra(CIERRE, false);
        LinearLayout todo = new LinearLayout(this);
        todo.setOrientation(LinearLayout.VERTICAL);
        todo.setGravity(Gravity.CENTER);
        todo.setPadding(p * 2, p, p * 2, p);
        todo.addView(Inicio.letra(this, Palabras.di(cierre ? "crashed" : "report"), 22, 0xffffffff, true));
        todo.addView(Inicio.letra(this, Palabras.di("report_about"), 15, 0xffd5def5, false));
        texto = Inicio.letra(this, Palabras.di("report_making"), 14, 0xff9fb0d8, false);
        todo.addView(texto);
        comparte = boton(todo, "report_send", v -> manda());
        comparte.setEnabled(false);
        comparte.setAlpha(0.5f);
        boton(todo, "report_page", v -> abre());
        // Desde el menu del juego se vuelve a el; si no, se empieza.
        boton(todo, cierre ? "play" : "report_back", v -> { if (cierre) startActivity(new Intent(this, Juego.class)); finish(); });
        ScrollView marco = new ScrollView(this);
        marco.setFillViewport(true);
        marco.setBackground(new GradientDrawable(GradientDrawable.Orientation.TOP_BOTTOM, new int[] {0xff1a2c66, 0xff0a1230}));
        marco.addView(todo);
        setContentView(marco);
        new Thread(this::prepara, "informe").start();
    }

    private Button boton(LinearLayout todo, String clave, android.view.View.OnClickListener que) {
        Button b = Inicio.boton(this);
        b.setText(Palabras.di(clave));
        b.setOnClickListener(que);
        LinearLayout.LayoutParams d = new LinearLayout.LayoutParams(-2, -2);
        d.topMargin = (int) (getResources().getDisplayMetrics().density * 12);
        todo.addView(b, d);
        return b;
    }

    private void prepara() {
        String nombre = "unleashed-legacy-" + new SimpleDateFormat("yyyy-MM-dd-HHmmss", Locale.ROOT).format(new Date()) + ".zip";
        Uri uri = null;
        try { uri = guarda(nombre); } catch (Exception e) { android.util.Log.e("unleashed", "informe", e); }
        Uri listo = uri;
        runOnUiThread(() -> {
            if (isDestroyed()) return;
            hecho = listo;
            texto.setText(listo == null ? Palabras.di("report_failed") : Palabras.di("report_saved") + "\n" + Environment.DIRECTORY_DOWNLOADS + "/" + CARPETA + "/" + nombre);
            comparte.setEnabled(listo != null);
            comparte.setAlpha(listo == null ? 0.5f : 1);
        });
    }

    private Uri guarda(String nombre) throws IOException {
        ContentResolver donde = getContentResolver();
        ContentValues v = new ContentValues();
        v.put(MediaStore.MediaColumns.DISPLAY_NAME, nombre);
        v.put(MediaStore.MediaColumns.MIME_TYPE, "application/zip");
        v.put(MediaStore.MediaColumns.RELATIVE_PATH, Environment.DIRECTORY_DOWNLOADS + "/" + CARPETA);
        v.put(MediaStore.MediaColumns.IS_PENDING, 1);
        Uri uri = donde.insert(MediaStore.Downloads.EXTERNAL_CONTENT_URI, v);
        if (uri == null) throw new IOException("sin lugar en Descargas");
        try {
            OutputStream s = donde.openOutputStream(uri);
            if (s == null) throw new IOException("no se pudo escribir");
            try (ZipOutputStream z = new ZipOutputStream(s)) { llena(z); }
            v.clear();
            v.put(MediaStore.MediaColumns.IS_PENDING, 0);
            donde.update(uri, v, null, null);
            limpia(donde);
            return uri;
        } catch (IOException | RuntimeException e) { donde.delete(uri, null, null); throw e; }
    }

    /** Quedan los ultimos informes; Android solo deja ver y borrar los que hizo esta app. */
    private static void limpia(ContentResolver donde) {
        String[] que = {MediaStore.MediaColumns._ID};
        try (android.database.Cursor c = donde.query(MediaStore.Downloads.EXTERNAL_CONTENT_URI, que, MediaStore.MediaColumns.RELATIVE_PATH + " = ? AND " + MediaStore.MediaColumns.DISPLAY_NAME + " LIKE ?",
                new String[] {Environment.DIRECTORY_DOWNLOADS + "/" + CARPETA + "/", "unleashed-legacy-%.zip"}, MediaStore.MediaColumns.DISPLAY_NAME + " DESC")) {
            for (int i = 0; c != null && c.moveToNext(); i++) if (i >= INFORMES) donde.delete(android.content.ContentUris.withAppendedId(MediaStore.Downloads.EXTERNAL_CONTENT_URI, c.getLong(0)), null, null);
        } catch (RuntimeException e) { android.util.Log.w("unleashed", "limpia", e); }
    }

    private void llena(ZipOutputStream z) throws IOException {
        entrada(z, "aparato.txt", aparato().getBytes(StandardCharsets.UTF_8));
        for (String n : ARCHIVOS) {
            File f = new File(Armado.datos(this), n);
            if (f.exists()) try { entrada(z, n, recorta(f, PRINCIPIO, FINAL)); } catch (IOException e) { entrada(z, n + ".error.txt", e.toString().getBytes(StandardCharsets.UTF_8)); }
        }
        int i = 0;
        for (ApplicationExitInfo s : cierres(this)) {
            i++;
            try (InputStream t = s.getTraceInputStream()) {
                if (t != null) entrada(z, "cierre-" + i + (s.getReason() == ApplicationExitInfo.REASON_CRASH_NATIVE ? ".pb" : ".txt"), t.readNBytes(TRAZA));
            } catch (IOException | RuntimeException e) { }
        }
        entrada(z, "android.txt", sistema());
    }
    private static void entrada(ZipOutputStream z, String nombre, byte[] que) throws IOException { z.putNextEntry(new ZipEntry(nombre)); z.write(que); z.closeEntry(); }

    /** De un registro largo, el principio (el aparato y los ajustes) y el final (lo que paso). */
    static byte[] recorta(File f, int principio, int fin) throws IOException {
        try (RandomAccessFile r = new RandomAccessFile(f, "r")) {
            long largo = r.length();
            if (largo <= principio + fin) { byte[] todo = new byte[(int) largo]; r.readFully(todo); return todo; }
            byte[] medio = ("\n\n[... " + (largo - principio - fin) + " bytes ...]\n\n").getBytes(StandardCharsets.UTF_8), todo = new byte[principio + medio.length + fin];
            r.readFully(todo, 0, principio);
            System.arraycopy(medio, 0, todo, principio, medio.length);
            r.seek(largo - fin);
            r.readFully(todo, principio + medio.length, fin);
            return todo;
        }
    }

    /** Lo que Android anoto de esta app (de las demas no deja ver nada): alli escriben los controladores graficos. */
    private static byte[] sistema() {
        try {
            Process p = new ProcessBuilder("logcat", "-d", "-v", "threadtime", "-t", "4000").redirectErrorStream(true).start();
            p.getOutputStream().close();
            try (InputStream s = p.getInputStream()) { return s.readNBytes(FINAL); }
        } catch (IOException e) { return e.toString().getBytes(StandardCharsets.UTF_8); }
    }

    private String aparato() {
        ActivityManager.MemoryInfo m = new ActivityManager.MemoryInfo();
        getSystemService(ActivityManager.class).getMemoryInfo(m);
        android.util.DisplayMetrics d = getResources().getDisplayMetrics();
        StringBuilder s = new StringBuilder();
        s.append("Unleashed Legacy ").append(Armado.version(this)).append('\n')
            .append(Build.MANUFACTURER).append(' ').append(Build.MODEL).append(" (").append(Build.DEVICE).append(")\n")
            .append(Build.SOC_MANUFACTURER).append(' ').append(Build.SOC_MODEL).append(", ").append(Build.HARDWARE).append(", ").append(Runtime.getRuntime().availableProcessors()).append(" nucleos\n")
            .append("Android ").append(Build.VERSION.RELEASE).append(" (API ").append(Build.VERSION.SDK_INT).append("), ").append(Build.DISPLAY).append(", parche ").append(Build.VERSION.SECURITY_PATCH).append('\n')
            .append("memoria: ").append(m.totalMem >> 20).append(" MB, libres ").append(m.availMem >> 20).append(" MB\n")
            .append("espacio libre: ").append(getFilesDir().getUsableSpace() >> 20).append(" MB\n")
            .append("pantalla: ").append(d.widthPixels).append('x').append(d.heightPixels).append('\n')
            .append("juego armado: ").append(Armado.instalado(this) ? "si" : "no").append("\n\nultimos cierres:\n");
        for (ApplicationExitInfo c : cierres(this)) s.append(new SimpleDateFormat("yyyy-MM-dd HH:mm:ss", Locale.ROOT).format(new Date(c.getTimestamp()))).append(esMalo(c) ? " FALLO " : " ")
            .append("razon ").append(c.getReason()).append(", estado ").append(c.getStatus()).append(", importancia ").append(c.getImportance()).append(", memoria ").append(c.getPss() >> 10).append(" MB, ").append(c.getDescription()).append('\n');
        return s.toString();
    }

    private void manda() {
        if (hecho == null) return;
        Intent i = new Intent(Intent.ACTION_SEND).setType("application/zip").putExtra(Intent.EXTRA_STREAM, hecho).putExtra(Intent.EXTRA_SUBJECT, "Unleashed Legacy " + Armado.version(this)).addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
        i.setClipData(android.content.ClipData.newRawUri("", hecho));
        startActivity(Intent.createChooser(i, Palabras.di("report_send")));
    }
    private void abre() { try { startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(PAGINA))); } catch (android.content.ActivityNotFoundException e) { texto.setText(PAGINA); } }
}
