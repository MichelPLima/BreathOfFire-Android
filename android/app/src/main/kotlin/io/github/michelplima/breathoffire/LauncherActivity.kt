package io.github.michelplima.breathoffire

import android.app.Activity
import android.content.Context
import android.content.Intent
import android.content.res.Configuration
import android.graphics.Color
import android.graphics.Point
import android.hardware.input.InputManager
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.text.Spannable
import android.text.style.ForegroundColorSpan
import android.view.Gravity
import android.view.InputDevice
import android.view.KeyEvent
import android.view.View
import android.view.ViewGroup.LayoutParams.MATCH_PARENT
import android.view.ViewGroup.LayoutParams.WRAP_CONTENT
import android.view.WindowInsets
import android.view.WindowInsetsController
import android.view.WindowManager
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import java.util.Locale
import kotlin.concurrent.thread
import kotlin.math.max

/**
 * Tela inicial, no estilo dos menus do jogo: importa a ROM e traduções, abre o jogo, exporta o log e atualiza o app. As opções do jogo
 * ficam no menu dele. Tudo é desenhado em "pixels" de [u] x [u] pixels da tela.
 */
class LauncherActivity : Activity() {
    private var u = 4
    private lateinit var titulo: TituloEmChamas
    private lateinit var fala: TextView
    private lateinit var opcoes: List<Opcao>
    private lateinit var valorRom: TextView
    private lateinit var valorIdioma: TextView
    private lateinit var valorControle: TextView
    private var escolhida = 0
    private var visivel = false
    private var teclaApertada = false
    private var ocupado = false

    private var nova: Atualizacao.Versao? = null

    private val jogar get() = opcoes[0]
    private val opcaoAtualizar get() = opcoes.last()

    private val controles = object : InputManager.InputDeviceListener {
        override fun onInputDeviceAdded(id: Int) = atualizar()
        override fun onInputDeviceRemoved(id: Int) = atualizar()
        override fun onInputDeviceChanged(id: Int) {}
    }

    override fun attachBaseContext(base: Context) {
        super.attachBaseContext(base)
        Idioma.aplicar(this)
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        window.attributes.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES
        montar()
        if(savedInstanceState == null) buscarVersao(true)
        escolher(if(Arquivos.temRom(this)) 0 else 1)
    }

    override fun onConfigurationChanged(nova: Configuration) {
        super.onConfigurationChanged(nova)
        // Também acontece ao voltar do seletor de arquivos, se ele girou a tela: o aviso na caixa continua
        val aviso = fala.text.toString()
        montar()
        atualizar()
        escolher(escolhida)
        falar(aviso)
        titulo.animar(visivel)
    }

    override fun onResume() {
        super.onResume()
        visivel = true
        getSystemService(InputManager::class.java).registerInputDeviceListener(controles, null)
        atualizar()
        titulo.animar(true)
    }

    override fun onPause() {
        visivel = false
        teclaApertada = false
        titulo.animar(false)
        getSystemService(InputManager::class.java).unregisterInputDeviceListener(controles)
        super.onPause()
    }

    override fun onWindowFocusChanged(temFoco: Boolean) {
        super.onWindowFocusChanged(temFoco)
        if(temFoco) telaCheia()
    }

    private fun telaCheia() {
        if(Build.VERSION.SDK_INT >= 30) {
            window.setDecorFitsSystemWindows(false)
            window.insetsController?.apply {
                hide(WindowInsets.Type.systemBars())
                systemBarsBehavior = WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
            }
        } else {
            @Suppress("DEPRECATION")
            window.decorView.systemUiVisibility = View.SYSTEM_UI_FLAG_FULLSCREEN or View.SYSTEM_UI_FLAG_HIDE_NAVIGATION or
                View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY or View.SYSTEM_UI_FLAG_LAYOUT_STABLE or
                View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN or View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
        }
    }

    /** Tamanho da janela, com as barras do sistema (que ficam escondidas). */
    private fun tamanho(): Point {
        if(Build.VERSION.SDK_INT >= 30) return windowManager.currentWindowMetrics.bounds.let { Point(it.width(), it.height()) }
        @Suppress("DEPRECATION")
        return Point().also { windowManager.defaultDisplay.run { if(isInMultiWindowMode) getSize(it) else getRealSize(it) } }
    }

    private fun montar() {
        val tela = tamanho()
        // Pelo menos 230 x 400 "pixels" do desenho na tela
        u = max(1, minOf(tela.y / 230, tela.x / 400))
        val fonte = resources.getFont(R.font.pixel)

        fun janela(orientacao: Int) = LinearLayout(this).apply {
            orientation = orientacao
            background = Janela(u)
            setPadding(12 * u, 9 * u, 12 * u, 9 * u)
        }

        titulo = TituloEmChamas(this, u)

        val menu = janela(LinearLayout.VERTICAL)
        opcoes = listOf<Pair<Int, () -> Unit>>(
            R.string.jogar to { startActivity(Intent(this, GameActivity::class.java)) },
            R.string.importar_rom to { abrirArquivo(PEDIDO_ROM) },
            R.string.importar_ips to { abrirArquivo(PEDIDO_IPS) },
            R.string.salvar_log to { salvarLog() },
            R.string.atualizar to { atualizarApp() },
        ).mapIndexed { i, (rotulo, acao) ->
            Opcao(this, u, fonte).apply {
                id = View.generateViewId()
                setText(rotulo)
                // Voltar à mesma opção (por exemplo, do seletor de arquivos) não apaga o aviso que está na caixa
                setOnFocusChangeListener { _, temFoco -> if(temFoco && i != escolhida) escolher(i) }
                setOnClickListener {
                    escolher(i)
                    acao()
                }
                menu.addView(this, LinearLayout.LayoutParams(MATCH_PARENT, ALTURA_OPCAO * u))
            }
        }
        // O cursor dá a volta, como no jogo
        opcoes.last().nextFocusDownId = jogar.id
        jogar.nextFocusUpId = opcoes.last().id

        val estado = janela(LinearLayout.VERTICAL)
        fun linha(rotulo: Int): TextView {
            val linha = LinearLayout(this).apply { gravity = Gravity.CENTER_VERTICAL }
            linha.addView(TextoPixel(this, u, fonte).apply { setText(rotulo); setTextColor(Cores.ROTULO) },
                LinearLayout.LayoutParams(68 * u, WRAP_CONTENT))
            val valor = TextoPixel(this, u, fonte)
            linha.addView(valor, LinearLayout.LayoutParams(0, WRAP_CONTENT, 1f))
            estado.addView(linha, LinearLayout.LayoutParams(MATCH_PARENT, ALTURA_OPCAO * u))
            return valor
        }
        valorRom = linha(R.string.estado_rom)
        valorIdioma = linha(R.string.estado_idioma)
        valorControle = linha(R.string.estado_controle)
        linha(R.string.estado_versao).text = BuildConfig.VERSION_NAME

        val meio = LinearLayout(this)
        meio.addView(menu, LinearLayout.LayoutParams(WRAP_CONTENT, WRAP_CONTENT))
        meio.addView(estado, LinearLayout.LayoutParams(0, MATCH_PARENT, 1f).apply { marginStart = 4 * u })

        val dialogo = janela(LinearLayout.VERTICAL)
        fala = TextoPixel(this, u, fonte).apply {
            setLines(3)
            gravity = Gravity.TOP
            accessibilityLiveRegion = View.ACCESSIBILITY_LIVE_REGION_POLITE
        }
        dialogo.addView(fala, LinearLayout.LayoutParams(MATCH_PARENT, WRAP_CONTENT))

        val coluna = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER
            setPadding(0, 4 * u, 0, 6 * u)
        }
        fun largura(livre: Int) = minOf(livre - 8 * u, 440 * u)
        coluna.addView(titulo, LinearLayout.LayoutParams(MATCH_PARENT, (tela.y / u - ALTURA_RESTO).coerceIn(40, 110) * u).apply { bottomMargin = 4 * u })
        coluna.addView(meio, LinearLayout.LayoutParams(largura(tela.x), WRAP_CONTENT))
        coluna.addView(dialogo, LinearLayout.LayoutParams(largura(tela.x), WRAP_CONTENT).apply { topMargin = 4 * u })

        setContentView(ScrollView(this).apply {
            setBackgroundColor(Color.BLACK)
            isFillViewport = true
            isVerticalScrollBarEnabled = false
            isFocusable = false
            setOnApplyWindowInsetsListener { v, bordas ->
                val corte = bordas.displayCutout
                @Suppress("DEPRECATION")
                v.setPadding(max(bordas.systemWindowInsetLeft, corte?.safeInsetLeft ?: 0), max(bordas.systemWindowInsetTop, corte?.safeInsetTop ?: 0),
                    max(bordas.systemWindowInsetRight, corte?.safeInsetRight ?: 0), max(bordas.systemWindowInsetBottom, corte?.safeInsetBottom ?: 0))
                // O furo da câmera tira largura das janelas
                for(janela in listOf(meio, dialogo)) {
                    janela.layoutParams.width = largura(tela.x - v.paddingLeft - v.paddingRight)
                    janela.requestLayout()
                }
                bordas
            }
            addView(coluna)
            // Do toque para o controle, o cursor continua onde estava
            viewTreeObserver.addOnTouchModeChangeListener { toque -> if(!toque) opcoes[escolhida].requestFocus() }
        })
        telaCheia()
    }

    private fun atualizar() {
        val pronta = Arquivos.temRom(this)
        jogar.isEnabled = pronta && BuildConfig.TEM_JOGO && !ocupado
        opcoes.drop(1).forEach { it.isEnabled = !ocupado }
        opcaoAtualizar.setText(if(nova == null) R.string.atualizar else R.string.atualizar_agora)
        valorRom.setText(if(pronta) R.string.rom_ok else R.string.rom_falta)
        valorRom.setTextColor(if(pronta) Cores.BRANCO else Cores.DOURADO)
        valorIdioma.text = Locale.forLanguageTag(Arquivos.idioma(this)).let {
            val daTela = resources.configuration.locales[0]
            it.getDisplayName(daTela).replaceFirstChar { letra -> letra.titlecase(daTela) }
        }
        val temControle = InputDevice.getDeviceIds().any { id ->
            InputDevice.getDevice(id)?.let { !it.isVirtual && it.supportsSource(InputDevice.SOURCE_GAMEPAD) } == true
        }
        valorControle.setText(if(temControle) R.string.controle_fisico else R.string.controle_toque)
    }

    /** Põe o cursor na opção [i] e a explica na caixa de diálogo. */
    private fun escolher(i: Int) {
        escolhida = i
        opcoes.forEachIndexed { n, o -> o.isActivated = n == i }
        opcoes[i].requestFocus()
        if(ocupado) return
        nova?.takeIf { i == opcoes.lastIndex }?.let { return falar(getString(R.string.atualizar_ha, it.nome, emMega(it))) }
        falar(getString(when {
            !BuildConfig.TEM_JOGO -> R.string.sem_jogo
            i == 0 -> R.string.sobre_jogar
            i == 1 -> R.string.aviso_rom
            i == 2 -> R.string.sobre_ips
            i == opcoes.lastIndex -> R.string.sobre_atualizar
            else -> R.string.sobre_log
        }))
    }

    /** Escreve letra por letra, como os diálogos do jogo. O texto já entra inteiro, para a leitura de tela e a quebra de linha. */
    private fun falar(texto: String) {
        if(fala.text.toString() == texto) return
        fala.setText(texto, TextView.BufferType.SPANNABLE)
        if(!android.animation.ValueAnimator.areAnimatorsEnabled()) return
        val alvo = fala
        val trecho = alvo.text as Spannable
        val oculto = ForegroundColorSpan(Color.TRANSPARENT)
        trecho.setSpan(oculto, 0, trecho.length, Spannable.SPAN_EXCLUSIVE_EXCLUSIVE)
        alvo.post(object : Runnable {
            var n = 0
            override fun run() {
                if(alvo.text !== trecho) return
                n += 2
                if(n >= trecho.length) return trecho.removeSpan(oculto)
                trecho.setSpan(oculto, n, trecho.length, Spannable.SPAN_EXCLUSIVE_EXCLUSIVE)
                alvo.postDelayed(this, 16)
            }
        })
    }

    /** No jogo quem confirma é o botão da direita, e no Android é o de baixo: aqui os dois confirmam, e o Start também. */
    override fun dispatchKeyEvent(evento: KeyEvent): Boolean {
        when(evento.keyCode) {
            KeyEvent.KEYCODE_BUTTON_A, KeyEvent.KEYCODE_BUTTON_B, KeyEvent.KEYCODE_BUTTON_START -> {}
            else -> return super.dispatchKeyEvent(evento)
        }
        val opcao = opcoes[escolhida]
        if(evento.action == KeyEvent.ACTION_DOWN) {
            if(evento.repeatCount == 0) teclaApertada = true
        } else if(teclaApertada) {
            // Só vale se o botão também foi apertado aqui, e não na tela de onde se voltou
            teclaApertada = false
            if(!evento.isCanceled && opcao.isEnabled) opcao.performClick()
        }
        return true
    }

    /** Pergunta ao GitHub se há versão nova. A busca feita ao abrir o app é calada: só fala se houver. */
    private fun buscarVersao(calada: Boolean) {
        if(!calada) {
            ocupado = true
            atualizar()
            falar(getString(R.string.atualizar_buscando))
        }
        thread {
            val achada = runCatching { Atualizacao.procurar() }
            runOnUiThread {
                if(isDestroyed) return@runOnUiThread
                if(!calada) ocupado = false
                nova = achada.getOrNull() ?: nova
                atualizar()
                val v = nova
                if(v != null) { if(!ocupado) falar(getString(R.string.atualizar_ha, v.nome, emMega(v))) }
                else if(!calada) falar(getString(if(achada.isSuccess) R.string.atualizar_em_dia else R.string.atualizar_sem_rede))
            }
        }
    }

    private fun emMega(v: Atualizacao.Versao) = ((v.tamanho + 999_999) / 1_000_000).toInt()

    private fun atualizarApp() {
        val v = nova ?: return buscarVersao(false)
        ocupado = true
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        atualizar()
        fala.text = getString(R.string.atualizar_baixando, 0)
        thread {
            var ultimo = 0
            val apk = runCatching {
                Atualizacao.baixar(this, v) { porcento ->
                    if(porcento != ultimo) {
                        ultimo = porcento
                        runOnUiThread { if(ocupado) fala.text = getString(R.string.atualizar_baixando, porcento) }
                    }
                }
            }
            val pronta = apk.mapCatching { arquivo ->
                runOnUiThread { fala.text = getString(R.string.atualizar_confirme) }
                Atualizacao.instalar(this, arquivo) { aviso -> falar(getString(aviso)) }
            }
            runOnUiThread {
                ocupado = false
                window.clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
                atualizar()
                pronta.exceptionOrNull()?.let {
                    falar(getString((it as? Atualizacao.Falha)?.mensagem ?: if(apk.isFailure) R.string.atualizar_sem_rede else R.string.atualizar_falhou))
                }
            }
        }
    }

    private fun abrirArquivo(pedido: Int) = startActivityForResult(
        Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*"), pedido)

    private fun salvarLog() {
        val log = Arquivos.ultimoLog(this) ?: return falar(getString(R.string.sem_log))
        startActivityForResult(Intent(Intent.ACTION_CREATE_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE)
            .setType("text/plain").putExtra(Intent.EXTRA_TITLE, "bof-android-${log.nameWithoutExtension}.txt"), PEDIDO_LOG)
    }

    @Deprecated("API antiga da plataforma; evita depender do AndroidX só por isto")
    override fun onActivityResult(pedido: Int, resultado: Int, dados: Intent?) {
        super.onActivityResult(pedido, resultado, dados)
        val uri = dados?.data
        if(resultado != RESULT_OK || uri == null) return
        thread {
            var aceita = false
            val texto = try {
                getString(executar(pedido, uri).also { aceita = it == R.string.rom_importada })
            } catch(e: Exception) {
                getString(R.string.erro_arquivo, e.message ?: e.javaClass.simpleName)
            }
            runOnUiThread {
                atualizar()
                // Com a ROM no lugar, o próximo passo é jogar
                if(aceita && jogar.isEnabled) escolher(0)
                falar(texto)
            }
        }
    }

    private fun executar(pedido: Int, uri: Uri): Int = when(pedido) {
        PEDIDO_ROM -> if(Arquivos.importarRom(this, uri)) R.string.rom_importada else R.string.rom_errada
        PEDIDO_IPS -> if(Arquivos.importarIps(this, uri)) R.string.ips_ok else R.string.ips_errado
        else -> {
            val log = Arquivos.ultimoLog(this)
            if(log == null) R.string.sem_log else {
                contentResolver.openOutputStream(uri)!!.use { s -> log.inputStream().use { it.copyTo(s) } }
                R.string.log_ok
            }
        }
    }

    private companion object {
        const val PEDIDO_ROM = 1
        const val PEDIDO_IPS = 2
        const val PEDIDO_LOG = 3
        const val ALTURA_OPCAO = 20
        /** Tudo menos o título: janelas, caixa de diálogo e margens. */
        const val ALTURA_RESTO = 190
    }
}
