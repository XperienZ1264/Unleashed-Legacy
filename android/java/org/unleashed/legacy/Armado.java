package org.unleashed.legacy;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.content.pm.ServiceInfo;
import android.os.Build;
import android.os.IBinder;
import android.os.ParcelFileDescriptor;
import android.os.PowerManager;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.io.PrintWriter;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.security.MessageDigest;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.Map;
import java.util.concurrent.atomic.AtomicInteger;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

/** Arma el juego en el propio aparato, con el disco del jugador: lo extrae, lo traduce a C y lo compila. Lo ya hecho no se repite. */
public final class Armado extends Service {
    static final long DISCO = 3700000000L, TRABAJO = 700000000L;
    // Los tres archivos con el codigo del juego, como estan en el disco para el que se hizo el port.
    private static final String[][] CONOCIDOS = {
        {"sys/main.dol", "a44f4904ad3f18eadf3edaff493d53336b784d2ed14868496f025a1cc1e8edca"},
        {"files/moduleA.rso", "e95eba0b435f3934c309cc7e1c5f2308c9f85f2de5b1d5bbc27ef8f344e06da0"},
        {"files/ProjectSWA_R.sel", "2d7cc903ee097d754515f352f9ea9119face743b1cbff2741807ad448e5cb4b1"}};
    static final String[] MALES = {null, "bad_file", "bad_game", "bad_region", "bad_revision", "bad_contents", "cancelled"};

    static ParcelFileDescriptor imagen;
    static volatile String paso = "", mal;
    static volatile boolean trabajando, listo;
    private static volatile int desde, hasta;
    private static final AtomicInteger hechos = new AtomicInteger();
    private static volatile int total;
    private static volatile boolean leyendo;
    private PrintWriter registro;

    static int avance() {
        int parte = leyendo ? Disco.avance() : total > 0 ? (int) (1000L * hechos.get() / total) : 0;
        return desde + (hasta - desde) * parte / 1000;
    }

    static File datos(Context c) { return c.getExternalFilesDir(null); }
    static File juego(Context c) { return new File(c.getFilesDir(), "libtitle.so"); }
    static boolean hayDisco(Context c) { return new File(datos(c), "DATA/listo.txt").exists(); }
    static String version(Context c) {
        try (InputStream in = c.getAssets().open("version.txt")) { return new String(in.readAllBytes(), StandardCharsets.UTF_8).trim(); } catch (IOException e) { return "?"; }
    }
    static boolean instalado(Context c) { return hayDisco(c) && juego(c).exists() && mismo(version(c), lee(new File(c.getFilesDir(), "listo.txt"))); }
    // El juego armado sirve mientras no cambie lo que lo arma (la suma de kit.zip), aunque la app sea otra.
    static boolean mismo(String una, String otra) { return una.contains(" ") && una.substring(una.lastIndexOf(' ')).equals(otra.substring(Math.max(0, otra.lastIndexOf(' ')))); }
    static String lee(File f) { try { return new String(Files.readAllBytes(f.toPath()), StandardCharsets.UTF_8).trim(); } catch (IOException e) { return ""; } }

    @Override public IBinder onBind(Intent i) { return null; }

    @Override public int onStartCommand(Intent intent, int flags, int id) {
        NotificationManager avisos = getSystemService(NotificationManager.class);
        avisos.createNotificationChannel(new NotificationChannel("armado", "Unleashed Legacy", NotificationManager.IMPORTANCE_LOW));
        Notification aviso = new Notification.Builder(this, "armado").setSmallIcon(android.R.drawable.stat_sys_download).setContentTitle("Unleashed Legacy")
            .setContentText(Palabras.di("step_wait")).setContentIntent(PendingIntent.getActivity(this, 0, new Intent(this, Inicio.class), PendingIntent.FLAG_IMMUTABLE)).build();
        if (Build.VERSION.SDK_INT >= 29) startForeground(1, aviso, ServiceInfo.FOREGROUND_SERVICE_TYPE_DATA_SYNC); else startForeground(1, aviso);
        if (!trabajando) {
            trabajando = true; listo = false; mal = null;
            new Thread(this::trabaja, "armado").start();
        }
        return START_NOT_STICKY;
    }

    private void trabaja() {
        PowerManager.WakeLock despierto = getSystemService(PowerManager.class).newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "unleashed:armado");
        despierto.acquire(3 * 3600 * 1000L);
        long inicio = System.currentTimeMillis();
        try {
            registro = new PrintWriter(new FileOutputStream(new File(datos(this), "instalacion.txt")), true);
            di("Unleashed Legacy " + version(this) + ", " + Build.MANUFACTURER + " " + Build.MODEL + ", Android " + Build.VERSION.RELEASE + ", " + Build.SOC_MODEL);
            arma(inicio);
            di("listo en " + (System.currentTimeMillis() - inicio) / 1000 + " s");
            listo = true;
        } catch (Mal e) { mal = e.clave; di("SE DETUVO: " + e.clave + " " + e.getMessage());
        } catch (Throwable e) { mal = "tool_failed"; di("SE DETUVO: " + e);
        } finally {
            if (registro != null) registro.close();
            try { if (imagen != null) imagen.close(); } catch (IOException e) { }
            imagen = null;
            trabajando = false;
            if (despierto.isHeld()) despierto.release();
            stopForeground(STOP_FOREGROUND_REMOVE);
            stopSelf();
        }
    }

    private void arma(long inicio) throws Exception {
        File data = new File(datos(this), "DATA"), kit = new File(getFilesDir(), "kit"), obra = new File(getFilesDir(), "obra");
        File hecho = new File(getFilesDir(), "listo.txt");
        String version = version(this);
        if (!hayDisco(this)) {
            paso("step_extract", 0, 150);
            if (imagen == null) throw new Mal("bad_file", "sin imagen");
            File nuevo = new File(datos(this), "DATA-nuevo");
            borra(nuevo);
            if (!nuevo.mkdirs()) throw new Mal("no_space", "no se pudo crear " + nuevo);
            leyendo = true;
            int r = Disco.extrae(imagen.getFd(), nuevo.getPath());
            leyendo = false;
            if (r != 0) { borra(nuevo); throw new Mal(r == 5 && nuevo.getUsableSpace() < 50000000L ? "no_space" : MALES[r], "el lector dijo " + r); }
            di("disco leido a los " + (System.currentTimeMillis() - inicio) / 1000 + " s");
            paso("step_check", 150, 160);
            try {
                for (String[] c : CONOCIDOS) if (!c[1].equals(suma(new File(nuevo, c[0])))) throw new Mal("bad_contents", c[0]);
            } catch (IOException e) { borra(nuevo); throw new Mal("bad_contents", e.toString()); } catch (Mal e) { borra(nuevo); throw e; }
            borra(data);
            if (!nuevo.renameTo(data)) throw new IOException("no se pudo dejar DATA en su lugar");
            escribe(new File(data, "listo.txt"), "RSVE8P\n");
        }
        if (getFilesDir().getUsableSpace() < TRABAJO) throw new Mal("no_space", "para compilar");

        hecho.delete();
        if (!version.equals(lee(new File(obra, "version.txt")))) {
            borra(obra);
            obra.mkdirs();
            escribe(new File(obra, "version.txt"), version);
        }
        paso("step_translate", 160, 250);
        borra(kit);
        desempaca("kit.zip", kit);
        File generado = new File(obra, "build/generated"), objetos = new File(obra, "build/obj"), traducido = new File(obra, "traducido.txt");
        if (!traducido.exists()) {
            borra(generado);
            generado.mkdirs();
            hechos.set(0);
            total = 840;
            Thread mira = new Thread(() -> { try { while (true) { String[] n = generado.list(); hechos.set(Math.min(total, n == null ? 0 : n.length)); Thread.sleep(500); } } catch (InterruptedException e) { } });
            mira.start();
            int r;
            try {
                r = corre(obra, "libpython_exe.so", kit + "/arma.py", kit.getPath(), data + "/sys", obra.getPath());
            } finally { mira.interrupt(); mira.join(); }
            if (r != 0) throw new Mal("tool_failed", "traducir: " + r);
            escribe(traducido, "si");
            di("traducido a los " + (System.currentTimeMillis() - inicio) / 1000 + " s");
        }
        paso("step_compile", 250, 985);
        objetos.mkdirs();
        compila(kit, generado, objetos);
        di("compilado a los " + (System.currentTimeMillis() - inicio) / 1000 + " s");

        paso("step_place", 985, 1000);
        File nuevo = new File(obra, "libtitle.so");
        List<String> orden = new ArrayList<>(Arrays.asList("ld.lld", "-shared", "-z", "max-page-size=16384", "-soname", "libtitle.so", "-o", nuevo.getPath(), kit + "/lib/crtbegin_so.o"));
        StringBuilder lista = new StringBuilder();
        for (File o : ordenados(objetos, ".o")) lista.append(o).append('\n');
        escribe(new File(obra, "lista.rsp"), lista.toString());
        orden.addAll(Arrays.asList("@" + obra + "/lista.rsp", getApplicationInfo().nativeLibraryDir + "/libmain.so", kit + "/lib/libm.so", kit + "/lib/libc.so", kit + "/lib/libdl.so", kit + "/lib/libbuiltins.a", kit + "/lib/crtend_so.o"));
        int r = corre(obra, "libllvm.so", orden.toArray(new String[0]));
        if (r != 0) throw new Mal("tool_failed", "enlazar: " + r);
        juego(this).delete();
        if (!nuevo.renameTo(juego(this))) throw new IOException("no se pudo dejar el juego en su lugar");
        // Los ajustes que el jugador ya tenga quedan como estan.
        pone(new File(kit, "ajustes"), datos(this));
        escribe(hecho, version);
        borra(obra);
        borra(kit);
    }

    private void compila(File kit, File generado, File objetos) throws Exception {
        List<File> cola = new ArrayList<>();
        File[] fuentes = ordenados(generado, ".c");
        // El avance va por tamano: los archivos largos tardan mucho mas que los cortos.
        int suma = 0;
        for (File f : fuentes) suma += (int) f.length();
        hechos.set(0);
        total = suma;
        for (File f : fuentes) if (new File(objetos, objeto(f)).exists()) hechos.addAndGet((int) f.length()); else cola.add(f);
        cola.sort((a, b) -> Long.compare(b.length(), a.length()));  // Los largos primero, asi no queda uno solo al final.
        android.app.ActivityManager.MemoryInfo memoria = new android.app.ActivityManager.MemoryInfo();
        getSystemService(android.app.ActivityManager.class).getMemoryInfo(memoria);
        int hilos = (int) Math.max(1, Math.min(Runtime.getRuntime().availableProcessors(), (memoria.availMem - memoria.threshold) / 300000000L));
        di(cola.size() + " archivos para compilar, de a " + hilos);
        String banderas = lee(new File(kit, "banderas.txt"));
        AtomicInteger siguiente = new AtomicInteger();
        String[] fallo = new String[1];
        Thread[] obreros = new Thread[hilos];
        for (int i = 0; i < hilos; i++) (obreros[i] = new Thread(() -> {
            int n;
            while (fallo[0] == null && (n = siguiente.getAndIncrement()) < cola.size()) {
                File f = cola.get(n), o = new File(objetos, objeto(f)), medio = new File(objetos, objeto(f) + ".medio");
                int r = -1;
                // Android puede cerrar un programa que trabaja mucho: se prueba de nuevo, y al final con menos optimizacion.
                for (int vez = 0; vez < 4 && r != 0; vez++) {
                    List<String> orden = new ArrayList<>(Arrays.asList("clang"));
                    orden.addAll(Arrays.asList(banderas.split("\\s+")));
                    orden.addAll(Arrays.asList(vez < 3 ? "-O2" : "-O1", "-resource-dir", kit + "/clang", "-isystem", kit + "/include", "-isystem", kit + "/include/aarch64-linux-android", "-c", f.getPath(), "-o", medio.getPath()));
                    try { r = corre(generado, "libllvm.so", orden.toArray(new String[0])); } catch (Exception e) { di(e.toString()); }
                    if (r != 0) di(f.getName() + ": " + r + ", vez " + (vez + 1));
                }
                if (r == 0 && medio.renameTo(o)) hechos.addAndGet((int) f.length()); else fallo[0] = f.getName();
            }
        }, "obrero")).start();
        for (Thread t : obreros) t.join();
        if (fallo[0] != null) throw new Mal("tool_failed", "compilar " + fallo[0]);
    }

    private static String objeto(File f) { return f.getName().replace(".c", ".o"); }

    /** Corre uno de los programas que trae la app y deja lo que dice en el registro. */
    private int corre(File donde, String programa, String... valores) throws Exception {
        String lib = getApplicationInfo().nativeLibraryDir, kit = getFilesDir() + "/kit";
        List<String> orden = new ArrayList<>(Arrays.asList(lib + "/" + programa));
        if (programa.startsWith("libpython")) orden.addAll(Arrays.asList("-B", "-X", "utf8"));
        orden.addAll(Arrays.asList(valores));
        ProcessBuilder p = new ProcessBuilder(orden).directory(donde).redirectErrorStream(true);
        Map<String, String> e = p.environment();
        e.put("LD_LIBRARY_PATH", lib);
        e.put("TMPDIR", getCacheDir().getPath());
        e.put("PYTHONHOME", kit);
        e.put("PYTHONPATH", kit + "/py/python314.zip:" + kit + "/py");
        Process h = p.start();
        h.getOutputStream().close();
        try (java.io.BufferedReader r = new java.io.BufferedReader(new java.io.InputStreamReader(h.getInputStream(), StandardCharsets.UTF_8))) {
            for (String l; (l = r.readLine()) != null; ) di(l);
        }
        return h.waitFor();
    }

    private void paso(String clave, int a, int b) { paso = clave; total = 0; hechos.set(0); desde = a; hasta = b; di("== " + clave); }
    private synchronized void di(String texto) { android.util.Log.i("unleashed", texto); if (registro != null) registro.println(texto); }

    private static File[] ordenados(File carpeta, String fin) {
        File[] f = carpeta.listFiles((d, n) -> n.endsWith(fin));
        if (f == null) return new File[0];
        Arrays.sort(f);
        return f;
    }
    static void borra(File f) { File[] hijos = f.listFiles(); if (hijos != null && !Files.isSymbolicLink(f.toPath())) for (File h : hijos) borra(h); f.delete(); }
    private static void escribe(File f, String texto) throws IOException { Files.write(f.toPath(), texto.getBytes(StandardCharsets.UTF_8)); }
    private static void pone(File de, File a) throws IOException {
        File[] hijos = de.listFiles();
        if (hijos == null) return;
        a.mkdirs();
        for (File h : hijos) { File t = new File(a, h.getName()); if (h.isDirectory()) pone(h, t); else if (!t.exists()) Files.copy(h.toPath(), t.toPath()); }
    }
    private void desempaca(String nombre, File donde) throws IOException {
        byte[] trozo = new byte[1 << 16];
        try (ZipInputStream z = new ZipInputStream(getAssets().open(nombre))) {
            for (ZipEntry e; (e = z.getNextEntry()) != null; ) {
                File f = new File(donde, e.getName());
                if (!f.getCanonicalPath().startsWith(donde.getCanonicalPath() + "/")) throw new IOException(e.getName());
                f.getParentFile().mkdirs();
                try (OutputStream s = new FileOutputStream(f)) { for (int n; (n = z.read(trozo)) > 0; ) s.write(trozo, 0, n); }
            }
        }
    }
    private static String suma(File f) throws Exception {
        MessageDigest d = MessageDigest.getInstance("SHA-256");
        byte[] trozo = new byte[1 << 16];
        try (InputStream in = new FileInputStream(f)) { for (int n; (n = in.read(trozo)) > 0; ) d.update(trozo, 0, n); }
        StringBuilder s = new StringBuilder();
        for (byte b : d.digest()) s.append(String.format("%02x", b));
        return s.toString();
    }
    private static final class Mal extends Exception { final String clave; Mal(String clave, String detalle) { super(detalle); this.clave = clave; } }
}
