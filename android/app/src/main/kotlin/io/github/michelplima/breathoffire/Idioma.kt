package io.github.michelplima.breathoffire

import android.content.res.Configuration
import android.content.res.Resources
import android.view.ContextThemeWrapper
import java.util.Locale

/**
 * Idioma das telas do app: português se o do aparelho for pt-BR, inglês para todos os outros. A escolha do próprio
 * Android não serve: ela também usa o português em pt-PT e quando ele é só o segundo idioma do aparelho.
 */
object Idioma {
    /** Chamar em attachBaseContext, antes de qualquer uso dos recursos. */
    fun aplicar(tela: ContextThemeWrapper) {
        val doAparelho = Resources.getSystem().configuration.locales[0]
        val brasileiro = doAparelho.language == "pt" && doAparelho.country == "BR"
        tela.applyOverrideConfiguration(Configuration().apply {
            fontScale = 0f // 0 = não mexer: só o idioma muda
            setLocale(if(brasileiro) doAparelho else Locale.ENGLISH)
        })
    }
}
