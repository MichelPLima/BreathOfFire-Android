package io.github.michelplima.breathoffire

import android.app.AlertDialog
import android.content.Context
import android.os.Bundle
import android.system.Os
import android.view.InputDevice
import android.view.KeyEvent
import android.view.MotionEvent
import android.view.View
import android.view.WindowManager
import android.widget.RelativeLayout
import org.libsdl.app.SDLActivity

/** O jogo: SDLActivity + controles de toque. O SDL cuida de vídeo, áudio, controle físico e pausa em segundo plano. */
class GameActivity : SDLActivity() {
    private var toque: ControlesDeToque? = null

    // O SDL3 vai estático dentro da libmain.so (é assim que a engine o compila)
    override fun getLibraries() = arrayOf("main")

    override fun getArguments() = arrayOf(Arquivos.rom(this).path)

    override fun attachBaseContext(base: Context) {
        super.attachBaseContext(base)
        Idioma.aplicar(this)
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        // Lido pelo host_paths.c antes de tudo: onde ficam config.ini, saves/ e logs/
        Os.setenv("SNESRECOMP_DATA_DIR", Arquivos.pasta(this).path, true)
        super.onCreate(savedInstanceState)
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        window.attributes = window.attributes.apply {
            layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES
        }
        val layout = mLayout ?: return // o SDL já mostrou o erro de carregamento
        toque = ControlesDeToque(this, ::abrirMenu, ::perguntarSaida).also {
            layout.addView(it, RelativeLayout.LayoutParams(RelativeLayout.LayoutParams.MATCH_PARENT, RelativeLayout.LayoutParams.MATCH_PARENT))
            it.visibility = if(temControleFisico()) View.INVISIBLE else View.VISIBLE
        }
    }

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        if(hasFocus) telaCheia()
    }

    override fun onPause() {
        toque?.soltarTudo()
        super.onPause()
    }

    override fun onDestroy() {
        super.onDestroy() // espera a thread do jogo terminar
        // O host conta com o fim do processo: guarda estado global que a próxima partida não pode herdar
        if(isFinishing) Ponte.encerrar()
    }

    // A orientação é a do manifesto; sem isto o SDL a troca conforme o tamanho da janela
    override fun setOrientationBis(w: Int, h: Int, resizable: Boolean, hint: String?) = Unit

    override fun dispatchKeyEvent(evento: KeyEvent): Boolean {
        val doControle = evento.isFromSource(InputDevice.SOURCE_GAMEPAD) || evento.isFromSource(InputDevice.SOURCE_JOYSTICK)
        // Em portáteis como o Odin, o Voltar físico vem do próprio controle. Só é do jogo se o controle o usa como Select
        val voltarEhSelect = doControle && evento.device?.hasKeys(KeyEvent.KEYCODE_BUTTON_SELECT)?.get(0) == false
        if(evento.keyCode == KeyEvent.KEYCODE_BACK && !voltarEhSelect) {
            // Voltar: toque curto abre o menu do jogo; segurar pergunta se quer sair
            if(evento.action == KeyEvent.ACTION_DOWN && evento.repeatCount == 0) evento.startTracking()
            if(evento.action == KeyEvent.ACTION_DOWN && evento.isLongPress) perguntarSaida()
            else if(evento.action == KeyEvent.ACTION_UP && !evento.isCanceled &&
                evento.eventTime - evento.downTime < 500) abrirMenu()
            return true
        }
        if(doControle) toque?.esconder()
        return super.dispatchKeyEvent(evento)
    }

    override fun dispatchGenericMotionEvent(evento: MotionEvent): Boolean {
        if(evento.isFromSource(InputDevice.SOURCE_JOYSTICK) &&
            (Math.abs(evento.x) > .5f || Math.abs(evento.y) > .5f || evento.getAxisValue(MotionEvent.AXIS_HAT_X) != 0f ||
                evento.getAxisValue(MotionEvent.AXIS_HAT_Y) != 0f)) toque?.esconder()
        return super.dispatchGenericMotionEvent(evento)
    }

    override fun dispatchTouchEvent(evento: MotionEvent): Boolean {
        if(evento.actionMasked == MotionEvent.ACTION_DOWN && evento.isFromSource(InputDevice.SOURCE_TOUCHSCREEN)) toque?.visibility = View.VISIBLE
        return super.dispatchTouchEvent(evento)
    }

    /** O menu de opções do jogo é aberto por Esc no host. */
    private fun abrirMenu() {
        onNativeKeyDown(KeyEvent.KEYCODE_ESCAPE)
        // Um quadro depois, para o host ver a tecla pressionada
        window.decorView.postDelayed({ onNativeKeyUp(KeyEvent.KEYCODE_ESCAPE) }, 50)
    }

    private var perguntando = false

    private fun perguntarSaida() {
        if(perguntando) return
        perguntando = true
        toque?.soltarTudo()
        AlertDialog.Builder(this)
            .setTitle(R.string.sair_pergunta)
            .setMessage(R.string.sair_aviso)
            .setPositiveButton(R.string.sair) { _, _ -> Ponte.sair() }
            .setNegativeButton(R.string.continuar, null)
            .setOnDismissListener { perguntando = false; telaCheia() }
            .show()
    }

    private fun temControleFisico() = InputDevice.getDeviceIds().any { id ->
        val d = InputDevice.getDevice(id)
        d != null && !d.isVirtual && d.supportsSource(InputDevice.SOURCE_GAMEPAD)
    }

    @Suppress("DEPRECATION") // WindowInsetsController só existe a partir do Android 11 (minSdk é 29)
    private fun telaCheia() {
        window.decorView.systemUiVisibility = View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY or View.SYSTEM_UI_FLAG_FULLSCREEN or
            View.SYSTEM_UI_FLAG_HIDE_NAVIGATION or View.SYSTEM_UI_FLAG_LAYOUT_STABLE or
            View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN or View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
    }
}
