package org.unleashed.legacy;

/** El lector de la imagen del disco (disco.cpp, con el de Dolphin). */
final class Disco {
    static { System.loadLibrary("disco"); }
    static native int mira(int fd);
    static native int extrae(int fd, String destino);
    static native int avance();  // De 0 a 1000.
    static native void cancela();
}
