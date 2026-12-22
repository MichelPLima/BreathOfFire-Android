import java.net.URI
import java.security.MessageDigest

plugins {
    id("com.android.application")
}

val raiz = rootProject.layout.projectDirectory.dir("..").asFile
val cache = rootProject.layout.projectDirectory.dir(".cache").asFile

// Fonte única de cada dado: o próprio upstream. Nada aqui precisa mudar quando ele atualizar.
fun lerChave(arquivo: File, padrao: String) =
    Regex(padrao).find(arquivo.readText())?.groupValues?.get(1)?.trim()
        ?: throw GradleException("Não achei /$padrao/ em $arquivo (submódulos inicializados?)")

val runnerCmake = raiz.resolve("snesrecomp/runner/runner.cmake")
if(!runnerCmake.isFile) throw GradleException("Submódulos ausentes. Rode: git submodule update --init --recursive")
val versaoSdl = lerChave(runnerCmake, """SNESRECOMP_SDL3_FETCH_VERSION "([^"]+)"""")
val shaSdl = lerChave(runnerCmake, """SNESRECOMP_SDL3_FETCH_SHA256\s+"([0-9a-f]{64})"""")
val pastaSdl = cache.resolve("SDL3-$versaoSdl")

val identidade = raiz.resolve("rom_identity.txt")
val romSha256 = lerChave(identidade, """(?m)^expected_sha256\s*=\s*(\S+)""")
val romArquivo = lerChave(identidade, """(?m)^rom_file\s*=\s*(.+)$""")
val romTamanho = lerChave(identidade, """(?m)^rom_size\s*=\s*(\d+)""")

// src/gen é gerado da ROM de cada um (tools/regen.sh) e nunca vai para o git. Sem ele, o build ainda compila a
// engine e o host inteiros, mas o APK não roda o jogo ("setup host" do snesrecomp).
val temCodigoGerado = providers.provider { raiz.resolve("src/gen").listFiles { f -> f.extension == "c" }?.isNotEmpty() == true }.get()
if(!temCodigoGerado) logger.warn("AVISO: src/gen vazio. O APK vai compilar, mas NÃO roda o jogo. Veja android/README.md, passo 2.")

android {
    namespace = "io.github.michelplima.breathoffire"
    compileSdk = 36
    ndkVersion = "28.2.13676358"

    defaultConfig {
        applicationId = "io.github.michelplima.breathoffire"
        minSdk = 29 // a engine usa timespec_get (bionic do Android 10)
        targetSdk = 36
        versionCode = 1
        versionName = raiz.resolve("VERSION").readText().trim() + "-android.1"

        buildConfigField("String", "ROM_SHA256", "\"$romSha256\"")
        buildConfigField("String", "ROM_ARQUIVO", "\"$romArquivo\"")
        buildConfigField("int", "ROM_TAMANHO", romTamanho)
        buildConfigField("boolean", "TEM_JOGO", "$temCodigoGerado")

        // -Pabis=x86_64 para o emulador
        ndk { abiFilters += (findProperty("abis") as String? ?: "arm64-v8a").split(",") }
        externalNativeBuild {
            cmake {
                targets("BreathOfFireSNESRecomp")
                arguments(
                    "-DANDROID_STL=c++_static",
                    // Sempre otimizado, também no APK de debug: o código recompilado em -O0 não chega a 60 fps
                    "-DCMAKE_BUILD_TYPE=Release",
                    // Perfil "release" da engine = -O3 (o padrão dela, "quick", é -O1)
                    "-DSNESRECOMP_BUILD_PROFILE=release",
                    "-DSNESRECOMP_SDL3_SOURCE_DIR=${pastaSdl.invariantSeparatorsPath}",
                    "-DSNESRECOMP_SETUP_HOST=${if(temCodigoGerado) "OFF" else "ON"}",
                    // O cliente Archipelago usa libcurl com Schannel (só Windows)
                    "-DBOF_ARCHIPELAGO=OFF",
                )
            }
        }
    }

    externalNativeBuild {
        cmake {
            path = raiz.resolve("CMakeLists.txt")
            version = "3.31.6"
        }
    }

    buildFeatures { buildConfig = true }

    // As classes Java do SDL têm que ser da mesma versão da biblioteca nativa: saem do mesmo tarball
    sourceSets.getByName("main").java.directories.add(pastaSdl.resolve("android-project/app/src/main/java").path)

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
}

/** Baixa o SDL3 na versão fixada pela engine, confere o SHA-256 e extrai em android/.cache/. */
abstract class PrepararSdl : DefaultTask() {
    @get:Input abstract val url: Property<String>
    @get:Input abstract val sha256: Property<String>
    @get:Internal abstract val pasta: DirectoryProperty
    @get:Inject abstract val fs: FileSystemOperations
    @get:Inject abstract val arquivos: ArchiveOperations

    @TaskAction
    fun preparar() {
        val destino = pasta.get().asFile
        val carimbo = destino.resolve(".verificado")
        if(carimbo.isFile && carimbo.readText() == sha256.get()) return
        val tar = destino.resolveSibling("${destino.name}.tar.gz")
        tar.parentFile.mkdirs()
        URI(url.get()).toURL().openStream().use { e -> tar.outputStream().use { e.copyTo(it) } }
        val hash = MessageDigest.getInstance("SHA-256").digest(tar.readBytes()).joinToString("") { "%02x".format(it) }
        if(hash != sha256.get()) throw GradleException("SHA-256 do SDL3 não confere: $hash")
        fs.sync {
            from(arquivos.tarTree(arquivos.gzip(tar)))
            into(destino.parentFile.resolve("extraindo"))
        }
        fs.sync {
            from(destino.parentFile.resolve("extraindo/${destino.name}"))
            into(destino)
        }
        fs.delete { delete(destino.parentFile.resolve("extraindo"), tar) }
        carimbo.writeText(sha256.get())
    }
}

val prepararSdl = tasks.register<PrepararSdl>("prepararSdl") {
    url = "https://github.com/libsdl-org/SDL/releases/download/release-$versaoSdl/SDL3-$versaoSdl.tar.gz"
    sha256 = shaSdl
    pasta = pastaSdl
    outputs.upToDateWhen { false } // a própria tarefa confere o carimbo
}
tasks.configureEach {
    if(name == "preBuild" || name.startsWith("configureCMake")) dependsOn(prepararSdl)
}
