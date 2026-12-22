package io.github.michelplima.breathoffire

/** Funções nativas de android/native/bof_android.c. A libmain.so já foi carregada pela SDLActivity. */
object Ponte {
    // Ordem de bits da engine (SNES_PAD_*, snes_overlay_draw.h)
    const val B = 1 shl 0
    const val Y = 1 shl 1
    const val SELECT = 1 shl 2
    const val START = 1 shl 3
    const val CIMA = 1 shl 4
    const val BAIXO = 1 shl 5
    const val ESQUERDA = 1 shl 6
    const val DIREITA = 1 shl 7
    const val A = 1 shl 8
    const val X = 1 shl 9
    const val L = 1 shl 10
    const val R = 1 shl 11

    @JvmStatic external fun botoes(mascara: Int)
    @JvmStatic external fun sair()
    @JvmStatic external fun encerrar()
}
