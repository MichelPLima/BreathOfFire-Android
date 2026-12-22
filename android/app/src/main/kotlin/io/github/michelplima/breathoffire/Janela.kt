package io.github.michelplima.breathoffire

import android.annotation.SuppressLint
import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.ColorFilter
import android.graphics.Paint
import android.graphics.PixelFormat
import android.graphics.Typeface
import android.graphics.drawable.Drawable
import android.widget.TextView

/** Cores das janelas do jogo. */
object Cores {
    val FUNDO = Color.rgb(0x14, 0x21, 0x30)
    val CINZA = Color.rgb(0x7B, 0x7B, 0x8A)
    val BRANCO = Color.rgb(0xE7, 0xE7, 0xE7)
    val ROTULO = Color.rgb(0x9C, 0xA6, 0xB8)
    val DOURADO = Color.rgb(0xF0, 0xB8, 0x40)
}

/** Janela do jogo: moldura prateada de 5 pixels sobre azul-marinho. [u] é o lado de um pixel do desenho. */
class Janela(private val u: Int) : Drawable() {
    private val tinta = Paint()

    override fun draw(c: Canvas) {
        var borda = 0
        fun camada(cor: Int, espessura: Int) {
            tinta.color = cor
            val d = borda * u
            c.drawRect((bounds.left + d).toFloat(), (bounds.top + d).toFloat(), (bounds.right - d).toFloat(), (bounds.bottom - d).toFloat(), tinta)
            borda += espessura
        }
        camada(Cores.FUNDO, 1)
        camada(Cores.CINZA, 2)
        camada(Cores.BRANCO, 1)
        camada(Cores.CINZA, 1)
        camada(Cores.FUNDO, 0)
    }

    override fun setAlpha(alpha: Int) {}
    override fun setColorFilter(filtro: ColorFilter?) {}
    @Deprecated("Exigido pela classe base")
    override fun getOpacity() = PixelFormat.OPAQUE
}

/** Texto na fonte de pixels (res/font/pixel.ttf), com cada pixel ocupando [u] x [u]. */
@SuppressLint("ViewConstructor")
open class TextoPixel(c: Context, protected val u: Int, fonte: Typeface) : TextView(c) {
    init {
        typeface = fonte
        includeFontPadding = false
        setTextSize(android.util.TypedValue.COMPLEX_UNIT_PX, 16f * u)
        setTextColor(Cores.BRANCO)
    }
}

/** Opção do menu, com o cursor do jogo quando é a escolhida ([isActivated]). */
@SuppressLint("ViewConstructor")
class Opcao(c: Context, u: Int, fonte: Typeface) : TextoPixel(c, u, fonte) {
    private val tinta = Paint()

    init {
        isFocusable = true
        isClickable = true
        background = null
        defaultFocusHighlightEnabled = false
        gravity = android.view.Gravity.CENTER_VERTICAL
        setPadding(12 * u, 0, 4 * u, 0)
    }

    override fun drawableStateChanged() {
        super.drawableStateChanged()
        setTextColor(if(!isEnabled) Cores.CINZA else if(isPressed) Cores.DOURADO else Cores.BRANCO)
    }

    override fun onDraw(c: Canvas) {
        super.onDraw(c)
        if(!isActivated) return
        tinta.color = if(isPressed) Cores.DOURADO else Cores.BRANCO
        // Triângulo de 6 x 11 pixels, alinhado ao meio das maiúsculas
        val topo = (height / u - 11) / 2 * u
        for(y in 0..10) {
            val largura = 6 - kotlin.math.abs(5 - y)
            c.drawRect(2f * u, (topo + y * u).toFloat(), (2f + largura) * u, (topo + (y + 1) * u).toFloat(), tinta)
        }
    }
}
