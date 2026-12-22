package io.github.michelplima.breathoffire

import android.annotation.SuppressLint
import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.view.MotionEvent
import android.view.View
import kotlin.math.abs
import kotlin.math.hypot
import kotlin.math.min

/**
 * Controle de SNES na tela. Toques fora dos botões seguem para o SDL, que os entrega ao jogo como mouse
 * (o recomp aceita mouse nos menus).
 */
@SuppressLint("ViewConstructor")
class ControlesDeToque(context: Context, private val abrirMenu: () -> Unit, private val perguntarSaida: () -> Unit) : View(context) {
    private class Botao(val rotulo: String, val bit: Int) {
        var x = 0f
        var y = 0f
        var raio = 0f
        fun contem(px: Float, py: Float, folga: Float) = hypot(px - x, py - y) <= raio * folga
    }

    private val a = Botao("A", Ponte.A)
    private val b = Botao("B", Ponte.B)
    private val x = Botao("X", Ponte.X)
    private val y = Botao("Y", Ponte.Y)
    private val l = Botao("L", Ponte.L)
    private val r = Botao("R", Ponte.R)
    private val select = Botao("SEL", Ponte.SELECT)
    private val start = Botao("STA", Ponte.START)
    private val menu = Botao("☰", 0)
    private val botoes = listOf(a, b, x, y, l, r, select, start)
    private val direcional = Botao("", 0)

    private var mascara = 0
    private var menuDesde = 0L
    private val saidaPorToqueLongo = Runnable { menuDesde = 0; perguntarSaida() }

    private val fundo = Paint(Paint.ANTI_ALIAS_FLAG)
    private val borda = Paint(Paint.ANTI_ALIAS_FLAG).apply { style = Paint.Style.STROKE; color = Color.argb(130, 255, 255, 255) }
    private val letra = Paint(Paint.ANTI_ALIAS_FLAG).apply { textAlign = Paint.Align.CENTER; color = Color.argb(200, 255, 255, 255) }

    override fun onSizeChanged(w: Int, h: Int, wAnterior: Int, hAnterior: Int) {
        val u = min(h / 100f, w / 170f)
        fun Botao.em(px: Float, py: Float, raio: Float) { x = px; y = py; this.raio = raio * u }
        direcional.em(27 * u, h - 30 * u, 20f)
        val cx = w - 27 * u
        val cy = h - 30 * u
        a.em(cx + 14 * u, cy, 8f)
        b.em(cx, cy + 14 * u, 8f)
        x.em(cx, cy - 14 * u, 8f)
        y.em(cx - 14 * u, cy, 8f)
        l.em(14 * u, 14 * u, 8f)
        r.em(w - 14 * u, 14 * u, 8f)
        // No alto, ao lado de L e R: embaixo ao centro cobririam os textos do jogo
        select.em(32 * u, 12 * u, 6f)
        start.em(w - 32 * u, 12 * u, 6f)
        menu.em(w / 2f, 8 * u, 6f)
        borda.strokeWidth = .5f * u
    }

    fun esconder() {
        if(visibility != VISIBLE) return
        soltarTudo()
        visibility = INVISIBLE
    }

    fun mostrar() {
        if(visibility == VISIBLE) return
        visibility = VISIBLE
        requestLayout() // sem isto a SurfaceView do jogo continua recortando esta área, e nada aparece
    }

    fun soltarTudo() {
        removeCallbacks(saidaPorToqueLongo)
        menuDesde = 0
        aplicar(0)
    }

    @SuppressLint("ClickableViewAccessibility")
    override fun onTouchEvent(e: MotionEvent): Boolean {
        when(e.actionMasked) {
            MotionEvent.ACTION_DOWN -> {
                if(menu.contem(e.x, e.y, 1.3f)) {
                    menuDesde = e.eventTime
                    postDelayed(saidaPorToqueLongo, 800)
                    return true
                }
                // Fora dos botões: devolve o toque para a superfície do SDL
                if(ler(e, -1) == 0 && !direcional.contem(e.x, e.y, 1.3f)) return false
            }
            MotionEvent.ACTION_UP -> {
                removeCallbacks(saidaPorToqueLongo)
                if(menuDesde != 0L) abrirMenu()
                menuDesde = 0
                aplicar(0)
                return true
            }
            MotionEvent.ACTION_CANCEL -> { soltarTudo(); return true }
        }
        aplicar(ler(e, if(e.actionMasked == MotionEvent.ACTION_POINTER_UP) e.actionIndex else -1))
        return true
    }

    private fun ler(e: MotionEvent, saindo: Int): Int {
        var m = 0
        for(i in 0 until e.pointerCount) {
            if(i == saindo) continue
            val px = e.getX(i)
            val py = e.getY(i)
            for(botao in botoes) if(botao.contem(px, py, 1.2f)) m = m or botao.bit
            if(direcional.contem(px, py, 1.4f)) {
                val dx = px - direcional.x
                val dy = py - direcional.y
                val morto = direcional.raio * .22f
                // Diagonal só quando os dois eixos são parecidos: evita andar torto sem querer
                if(abs(dx) > morto && abs(dx) > abs(dy) * .45f) m = m or if(dx < 0) Ponte.ESQUERDA else Ponte.DIREITA
                if(abs(dy) > morto && abs(dy) > abs(dx) * .45f) m = m or if(dy < 0) Ponte.CIMA else Ponte.BAIXO
            }
        }
        return m
    }

    private fun aplicar(nova: Int) {
        if(nova == mascara) return
        mascara = nova
        Ponte.botoes(nova)
        invalidate()
    }

    override fun onDraw(c: Canvas) {
        for(botao in botoes) desenhar(c, botao, mascara and botao.bit != 0)
        desenhar(c, menu, false)
        desenhar(c, direcional, false)
        val d = direcional.raio * .62f
        fun seta(simbolo: String, dx: Float, dy: Float, bit: Int) {
            letra.textSize = direcional.raio * .5f
            letra.alpha = if(mascara and bit != 0) 255 else 140
            c.drawText(simbolo, direcional.x + dx, direcional.y + dy + letra.textSize * .35f, letra)
        }
        seta("▲", 0f, -d, Ponte.CIMA)
        seta("▼", 0f, d, Ponte.BAIXO)
        seta("◀", -d, 0f, Ponte.ESQUERDA)
        seta("▶", d, 0f, Ponte.DIREITA)
    }

    private fun desenhar(c: Canvas, botao: Botao, apertado: Boolean) {
        fundo.color = if(apertado) Color.argb(130, 255, 255, 255) else Color.argb(60, 0, 0, 0)
        c.drawCircle(botao.x, botao.y, botao.raio, fundo)
        c.drawCircle(botao.x, botao.y, botao.raio, borda)
        letra.alpha = 200
        letra.textSize = botao.raio * if(botao.rotulo.length > 1) .6f else .9f
        c.drawText(botao.rotulo, botao.x, botao.y + letra.textSize * .35f, letra)
    }
}
