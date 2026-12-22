package io.github.michelplima.breathoffire

import android.content.Context
import android.net.Uri
import java.io.File
import java.io.IOException
import java.security.MessageDigest

/**
 * Pasta de dados do jogo: Android/data/<app>/files. É a "pasta do executável" para a engine (config.ini, saves/, logs/,
 * languages/, packs/, music/), acessível por USB para backup dos saves.
 */
object Arquivos {
    fun pasta(c: Context): File = c.getExternalFilesDir(null) ?: c.filesDir

    fun rom(c: Context) = File(pasta(c), BuildConfig.ROM_ARQUIVO)

    /** Só existe depois de conferida: a cópia é feita num temporário e renomeada. */
    fun temRom(c: Context) = rom(c).length() == BuildConfig.ROM_TAMANHO.toLong()

    /** Copia a ROM se for a original (com ou sem cabeçalho de copiador de 512 bytes). Falso se for outra. */
    fun importarRom(c: Context, uri: Uri): Boolean {
        val lido = ler(c, uri, BuildConfig.ROM_TAMANHO + 512) ?: return false
        val rom = when(lido.size) {
            BuildConfig.ROM_TAMANHO -> lido
            BuildConfig.ROM_TAMANHO + 512 -> lido.copyOfRange(512, lido.size)
            else -> return false
        }
        val hash = MessageDigest.getInstance("SHA-256").digest(rom).joinToString("") { "%02x".format(it) }
        if(hash != BuildConfig.ROM_SHA256) return false
        gravar(rom(c), rom)
        return true
    }

    /** A engine escolhe o idioma pelo conteúdo do patch, então o nome do arquivo é livre. */
    fun importarIps(c: Context, uri: Uri): Boolean {
        val ips = ler(c, uri, 8 * 1024 * 1024) ?: return false
        if(ips.size < 8 || String(ips, 0, 5, Charsets.US_ASCII) != "PATCH") return false
        val hash = MessageDigest.getInstance("SHA-256").digest(ips).take(4).joinToString("") { "%02x".format(it) }
        gravar(File(pasta(c), "languages/$hash.ips"), ips)
        return true
    }

    /** Código do idioma escolhido no menu do jogo (language.txt); inglês se não houver tradução importada. */
    fun idioma(c: Context): String {
        val temIps = File(pasta(c), "languages").listFiles { f -> f.name.endsWith(".ips", true) }?.isNotEmpty() == true
        val escolhido = File(pasta(c), "language.txt")
        return if(temIps && escolhido.isFile) escolhido.readText().trim().ifEmpty { "en" } else "en"
    }

    fun ultimoLog(c: Context): File? =
        File(pasta(c), "logs").listFiles { f -> f.name.startsWith("session-") }?.maxByOrNull { it.lastModified() }

    /** Lê até [limite] bytes; nulo se o arquivo for maior. */
    private fun ler(c: Context, uri: Uri, limite: Int): ByteArray? {
        val entrada = c.contentResolver.openInputStream(uri) ?: throw IOException("openInputStream")
        return entrada.use {
            val saida = java.io.ByteArrayOutputStream()
            val parte = ByteArray(64 * 1024)
            while(true) {
                val n = it.read(parte)
                if(n < 0) break
                saida.write(parte, 0, n)
                if(saida.size() > limite) return null
            }
            saida.toByteArray()
        }
    }

    private fun gravar(destino: File, dados: ByteArray) {
        destino.parentFile?.mkdirs()
        val temp = File(destino.path + ".parte")
        temp.writeBytes(dados)
        if(!temp.renameTo(destino)) throw IOException(destino.name)
    }
}
