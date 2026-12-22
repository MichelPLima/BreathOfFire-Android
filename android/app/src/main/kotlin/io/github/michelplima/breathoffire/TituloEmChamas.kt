package io.github.michelplima.breathoffire

import android.animation.ValueAnimator
import android.annotation.SuppressLint
import android.content.Context
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.Rect
import android.graphics.Typeface
import android.view.View
import kotlin.math.max
import kotlin.math.min
import kotlin.math.sin
import kotlin.random.Random

/**
 * "Breath of Fire" em chamas, desenhado aqui em baixa resolução (nenhuma arte do jogo): letras com relevo roxo e fogo
 * subindo do topo delas. Fica parado quando o sistema está com as animações desligadas.
 */
@SuppressLint("ViewConstructor")
class TituloEmChamas(c: Context, private val u: Int) : View(c) {
    private var w = 0
    private var h = 0
    private var calor = IntArray(0)
    private var chama = IntArray(0)
    private var fontes = IntArray(0)
    private var letras: Bitmap? = null
    private var fogo: Bitmap? = null
    private val nitido = Paint().apply { isFilterBitmap = false }
    private val destino = Rect()
    private val sorte = Random(7)
    private var ativo = false
    private var tempo = 0

    init {
        contentDescription = c.getString(R.string.app_name)
        importantForAccessibility = IMPORTANT_FOR_ACCESSIBILITY_YES
    }

    private val passo = object : Runnable {
        override fun run() {
            if(!ativo) return
            queimar()
            invalidate()
            postDelayed(this, 50)
        }
    }

    fun animar(liga: Boolean) {
        removeCallbacks(passo)
        ativo = liga && ValueAnimator.areAnimatorsEnabled()
        if(ativo) post(passo)
    }

    override fun onSizeChanged(largura: Int, altura: Int, wAntes: Int, hAntes: Int) {
        w = largura / u
        h = altura / u
        letras = null
        if(w < 60 || h < 24) return
        montar()
        repeat(60) { queimar() }
    }

    private class Trecho(val texto: String, val escala: Float, val azul: Boolean, var x: Float = 0f)

    private fun montar() {
        val trechos = listOf(Trecho("B", 1.3f, false), Trecho("REATH", 1f, false), Trecho("of", 0.72f, true),
            Trecho("F", 1.3f, false), Trecho("IRE", 1f, false))
        val serifa = Typeface.create(Typeface.SERIF, Typeface.BOLD)
        val pincel = Paint().apply { isAntiAlias = false; typeface = serifa; color = Color.WHITE }
        // Maior tamanho que cabe: metade de baixo para as letras, o resto para o fogo
        fun largura(corpo: Float): Float {
            var x = 0f
            for(t in trechos) {
                pincel.textSize = corpo * t.escala
                if(t.azul) x += corpo * 0.1f
                t.x = x
                x += pincel.measureText(t.texto) + if(t.azul) corpo * 0.26f else 1f
            }
            return x
        }
        var corpo = h * 0.62f
        while(corpo > 10f && largura(corpo) > min(w * 0.94f, LARGURA)) corpo -= 0.5f
        val total = largura(corpo)
        val base = h - RELEVO - 2

        // 1 = letra em chamas, 2 = "of"
        val mascara = IntArray(w * h)
        val rascunho = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888)
        val tela = Canvas(rascunho)
        val pontos = IntArray(w * h)
        for(t in trechos) {
            rascunho.eraseColor(0)
            pincel.textSize = corpo * t.escala
            pincel.textSkewX = if(t.azul) -0.25f else 0f
            tela.drawText(t.texto, (w - total) / 2 + t.x, base - if(t.azul) corpo * 0.06f else 0f, pincel)
            rascunho.getPixels(pontos, 0, w, 0, 0, w, h)
            for(i in pontos.indices) if(Color.alpha(pontos[i]) > 127) mascara[i] = if(t.azul) 2 else 1
        }
        rascunho.recycle()

        val topo = max(0, mascara.indexOfFirst { it == 1 } / w)
        val cores = IntArray(w * h)
        for(y in 0 until h) for(x in 0 until w) {
            val m = mascara[y * w + x]
            if(m == 0) continue
            for(d in RELEVO downTo 1) if(y + d < h) {
                val i = (y + d) * w + x
                if(mascara[i] == 0) cores[i] = if(m == 2) Color.rgb(0x2C, 0x3C, 0x58) else if(d == RELEVO) ROXO_ESCURO else ROXO
            }
        }
        // Contorno claro em volta das letras, como no letreiro do jogo
        for(y in 1 until h - 1) for(x in 1 until w - 1) {
            val i = y * w + x
            if(mascara[i] == 0 && (mascara[i - 1] == 1 || mascara[i + 1] == 1 || mascara[i + w] == 1 || mascara[i - w] == 1)) cores[i] = CONTORNO
        }
        for(i in mascara.indices) when(mascara[i]) {
            1 -> cores[i] = degrade((i / w - topo).toFloat() / max(1, base - topo))
            2 -> cores[i] = Color.rgb(0xA8, 0xC0, 0xD8)
        }
        letras = Bitmap.createBitmap(cores, w, h, Bitmap.Config.ARGB_8888)

        fontes = mascara.indices.filter { i -> mascara[i] == 1 && i >= w && mascara[i - w] == 0 && i / w < topo + (base - topo) * 0.6f }.toIntArray()
        calor = IntArray(w * h)
        chama = IntArray(w * h)
        fogo = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888)
    }

    /** Um passo do fogo: cada ponto recebe a média do calor logo abaixo e esfria ao acaso. */
    private fun queimar() {
        val mapa = fogo ?: return
        if(fontes.isEmpty()) return
        tempo++
        for(i in fontes) {
            // Labaredas: a força varia ao longo do letreiro e com o tempo
            val x = i % w
            val onda = sin(x * 0.47f + tempo * 0.21f) + sin(x * 0.29f - tempo * 0.16f)
            calor[i] = (MAXIMO * (0.8f + 0.1f * onda)).toInt()
        }
        // Embaixo da última fonte não há fogo, e as colunas das pontas ficam sempre frias
        val calor = calor
        val chama = chama
        val fim = fontes.last() / w
        for(y in 1..fim) for(i in y * w + 1 until (y + 1) * w - 1) {
            val soma = calor[i - 1] + 2 * calor[i] + calor[i + 1]
            val novo = if(soma == 0) 0 else max(0, soma / 4 - sorte.nextInt(ESFRIA))
            calor[i - w] = novo
            chama[i - w] = PALETA[novo * 12 / MAXIMO * 3]
        }
        mapa.setPixels(chama, 0, w, 0, 0, w, fim)
    }

    override fun onDraw(c: Canvas) {
        val frente = letras ?: return
        destino.set(0, 0, w * u, h * u)
        c.drawBitmap(fogo!!, null, destino, nitido)
        c.drawBitmap(frente, null, destino, nitido)
    }

    private companion object {
        const val RELEVO = 4
        const val LARGURA = 430f
        const val MAXIMO = 360
        const val ESFRIA = 21
        val ROXO = Color.rgb(0x8A, 0x4C, 0xC8)
        val ROXO_ESCURO = Color.rgb(0x50, 0x28, 0x80)
        val CONTORNO = Color.rgb(0xF4, 0xE4, 0xF8)

        fun mistura(a: Int, b: Int, t: Float): Int {
            fun canal(x: Int, y: Int) = (x + (y - x) * t).toInt()
            return Color.argb(canal(Color.alpha(a), Color.alpha(b)), canal(Color.red(a), Color.red(b)),
                canal(Color.green(a), Color.green(b)), canal(Color.blue(a), Color.blue(b)))
        }

        fun rampa(cores: IntArray, t: Float): Int {
            val p = t.coerceIn(0f, 0.999f) * (cores.size - 1)
            return mistura(cores[p.toInt()], cores[p.toInt() + 1], p - p.toInt())
        }

        fun degrade(t: Float) = rampa(intArrayOf(Color.rgb(0xFF, 0xE0, 0x50), Color.rgb(0xF8, 0x98, 0x20), Color.rgb(0xC8, 0x48, 0x10), Color.rgb(0x70, 0x18, 0x08)), t)

        val PALETA = IntArray(37) { rampa(intArrayOf(0, Color.argb(150, 0x60, 0x10, 0x04), Color.rgb(0xB8, 0x30, 0x08),
            Color.rgb(0xF0, 0x78, 0x10), Color.rgb(0xFF, 0xD0, 0x40)), it / 36f) }
    }
}
