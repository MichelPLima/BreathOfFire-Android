package io.github.michelplima.breathoffire

import android.app.Activity
import android.app.PendingIntent
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.content.pm.PackageInstaller
import android.os.Build
import org.json.JSONObject
import java.io.File
import java.io.IOException
import java.net.HttpURLConnection
import java.net.URL
import java.security.MessageDigest

/**
 * Atualização pelo próprio app: procura a última versão publicada no GitHub do port, baixa o APK quando a pessoa pede e
 * o entrega ao instalador do Android, que pede a confirmação e só aceita um APK com a mesma assinatura.
 */
object Atualizacao {
    class Versao(val nome: String, val url: String, val tamanho: Long, val sha256: String)

    class Falha(val mensagem: Int) : Exception()

    /** A última versão, se for mais nova que a instalada. Usa a rede: não chame da thread da tela. */
    fun procurar(): Versao? {
        val conexao = abrir("https://api.github.com/repos/${BuildConfig.REPOSITORIO}/releases/latest")
        val json = try {
            if(conexao.responseCode == 404) return null // nada publicado ainda
            if(conexao.responseCode != 200) throw IOException("HTTP ${conexao.responseCode}")
            JSONObject(conexao.inputStream.bufferedReader().use { it.readText() })
        } finally { conexao.disconnect() }
        val nome = json.getString("tag_name").removePrefix("v")
        if(!maisNova(nome, BuildConfig.VERSION_NAME)) return null
        val arquivos = json.getJSONArray("assets")
        val apk = (0 until arquivos.length()).map(arquivos::getJSONObject).firstOrNull { it.getString("name").endsWith(".apk") } ?: return null
        // O GitHub calcula o SHA-256 de cada arquivo publicado
        val sha = apk.optString("digest").removePrefix("sha256:")
        val url = apk.getString("browser_download_url")
        if(sha.length != 64 || !url.startsWith("https://github.com/${BuildConfig.REPOSITORIO}/")) throw IOException("release")
        return Versao(nome, url, apk.getLong("size"), sha)
    }

    /** Compara os números em ordem: 0.3.13-android.2 é mais nova que 0.3.13-android.1, e 0.10.0 que 0.9.0. */
    fun maisNova(a: String, b: String): Boolean {
        val (x, y) = listOf(a, b).map { v -> Regex("\\d+").findAll(v).map { it.value.toLong() }.toList() }
        for(i in 0 until maxOf(x.size, y.size)) {
            val d = x.getOrElse(i) { 0 }.compareTo(y.getOrElse(i) { 0 })
            if(d != 0) return d > 0
        }
        return false
    }

    /** Baixa e confere o APK. Se ele já estiver baixado, por exemplo depois de cancelar a instalação, só confere. */
    fun baixar(c: Context, v: Versao, progresso: (Int) -> Unit): File {
        val apk = File(c.cacheDir, "atualizacao/${v.sha256}.apk")
        if(apk.length() == v.tamanho && resumo(apk) == v.sha256) return apk
        apk.parentFile!!.deleteRecursively()
        apk.parentFile!!.mkdirs()
        if(apk.parentFile!!.usableSpace < v.tamanho * 3) throw Falha(R.string.atualizar_espaco)
        val conexao = abrir(v.url)
        try {
            if(conexao.responseCode != 200) throw IOException("HTTP ${conexao.responseCode}")
            conexao.inputStream.use { entrada -> apk.outputStream().use { saida ->
                val parte = ByteArray(128 * 1024)
                var total = 0L
                while(true) {
                    val n = entrada.read(parte)
                    if(n < 0) break
                    total += n
                    if(total > v.tamanho) break
                    saida.write(parte, 0, n)
                    progresso((total * 100 / v.tamanho).toInt())
                }
            } }
        } finally { conexao.disconnect() }
        if(apk.length() != v.tamanho || resumo(apk) != v.sha256) {
            apk.delete()
            throw Falha(R.string.atualizar_corrompida)
        }
        return apk
    }

    /**
     * Abre a confirmação do Android. [aviso] recebe a mensagem se a instalação não for adiante; se for, o Android encerra
     * o app e troca a versão, com os saves no lugar.
     */
    fun instalar(a: Activity, apk: File, aviso: (Int) -> Unit) {
        val instalador = a.packageManager.packageInstaller
        instalador.mySessions.forEach { instalador.abandonSession(it.sessionId) } // sobras de tentativas anteriores
        val id = instalador.createSession(PackageInstaller.SessionParams(PackageInstaller.SessionParams.MODE_FULL_INSTALL).apply {
            setAppPackageName(a.packageName)
            setSize(apk.length())
        })
        // Uma ação por tentativa: o aviso de cancelamento de uma sobra não pode chegar a esta
        val acao = "${a.packageName}.ATUALIZACAO.$id"
        val app = a.applicationContext
        val receptor = object : BroadcastReceiver() {
            override fun onReceive(c: Context, i: Intent) {
                when(i.getIntExtra(PackageInstaller.EXTRA_STATUS, PackageInstaller.STATUS_FAILURE)) {
                    PackageInstaller.STATUS_PENDING_USER_ACTION -> {
                        @Suppress("DEPRECATION")
                        val confirmar = i.getParcelableExtra<Intent>(Intent.EXTRA_INTENT)
                        if(confirmar != null) return a.startActivity(confirmar)
                        aviso(R.string.atualizar_falhou)
                    }
                    PackageInstaller.STATUS_SUCCESS -> {}
                    PackageInstaller.STATUS_FAILURE_ABORTED -> aviso(R.string.atualizar_cancelada)
                    PackageInstaller.STATUS_FAILURE_STORAGE -> aviso(R.string.atualizar_espaco)
                    else -> aviso(R.string.atualizar_falhou)
                }
                app.unregisterReceiver(this)
            }
        }
        if(Build.VERSION.SDK_INT >= 33) app.registerReceiver(receptor, IntentFilter(acao), Context.RECEIVER_NOT_EXPORTED)
        else @Suppress("UnspecifiedRegisterReceiverFlag") app.registerReceiver(receptor, IntentFilter(acao))

        instalador.openSession(id).use { sessao ->
            sessao.openWrite("base.apk", 0, apk.length()).use { saida ->
                apk.inputStream().use { it.copyTo(saida, 128 * 1024) }
                sessao.fsync(saida)
            }
            val mutavel = if(Build.VERSION.SDK_INT >= 31) PendingIntent.FLAG_MUTABLE else 0 // o Android anexa o resultado
            sessao.commit(PendingIntent.getBroadcast(app, id, Intent(acao).setPackage(a.packageName),
                PendingIntent.FLAG_UPDATE_CURRENT or mutavel).intentSender)
        }
    }

    private fun abrir(url: String) = (URL(url).openConnection() as HttpURLConnection).apply {
        connectTimeout = 10_000
        readTimeout = 30_000
        setRequestProperty("User-Agent", "android-port-updater")
    }

    private fun resumo(f: File): String {
        val md = MessageDigest.getInstance("SHA-256")
        f.inputStream().use { e ->
            val parte = ByteArray(128 * 1024)
            while(true) { val n = e.read(parte); if(n < 0) break; md.update(parte, 0, n) }
        }
        return md.digest().joinToString("") { "%02x".format(it) }
    }
}
