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

// debug = uso próprio: src/gen, o jogo traduzido da ROM de cada um (tools/regen.sh).
// release = o APK público: só as tabelas sem código da ROM (tools/gerar_interpretado.py), nunca src/gen.
// Nenhum dos dois vai para o git. Sem eles, o build ainda compila a engine e o host inteiros, mas o APK não roda o jogo
// ("setup host" do snesrecomp).
val pastasGen = mapOf("debug" to raiz.resolve("src/gen"), "release" to cache.resolve("interpretado/src/gen"))
fun temCodigo(pasta: File) = providers.provider { pasta.listFiles { f -> f.extension == "c" }?.isNotEmpty() == true }.get()

android {
    namespace = "io.github.michelplima.breathoffire"
    compileSdk = 36
    ndkVersion = "28.2.13676358"

    defaultConfig {
        applicationId = "io.github.michelplima.breathoffire"
        minSdk = 29 // a engine usa timespec_get (bionic do Android 10)
        targetSdk = 36
        // A cada release: versionCode + 1, e o número depois de "android." + 1 (volta a 1 quando VERSION muda).
        // -PversaoTeste=0.0.1 faz um APK "antigo", para testar a atualização pelo app
        versionCode = 2
        versionName = findProperty("versaoTeste") as String? ?: (raiz.resolve("VERSION").readText().trim() + "-android.2")
        buildConfigField("String", "REPOSITORIO", "\"MichelPLima/BreathOfFire-Android\"") // onde o app procura atualizações

        buildConfigField("String", "ROM_SHA256", "\"$romSha256\"")
        buildConfigField("String", "ROM_ARQUIVO", "\"$romArquivo\"")
        buildConfigField("int", "ROM_TAMANHO", romTamanho)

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

    buildTypes {
        for((tipo, pasta) in pastasGen) getByName(tipo) {
            val temJogo = temCodigo(pasta)
            if(!temJogo) logger.warn("AVISO: $pasta vazio. O APK $tipo vai compilar, mas NÃO roda o jogo. Veja android/README.md.")
            buildConfigField("boolean", "TEM_JOGO", "$temJogo")
            externalNativeBuild {
                cmake {
                    arguments(
                        "-DBOF_GEN_DIR=${pasta.invariantSeparatorsPath}",
                        "-DSNESRECOMP_SETUP_HOST=${if(temJogo) "OFF" else "ON"}",
                    )
                }
            }
        }
        // A mesma chave do debug: um APK atualiza o outro sem desinstalar, o que apagaria os saves
        getByName("release") { signingConfig = signingConfigs.getByName("debug") }
    }

    buildFeatures { buildConfig = true }

    // As classes Java do SDL têm que ser da mesma versão da biblioteca nativa: saem do mesmo tarball
    sourceSets.getByName("main").java.directories.add(pastaSdl.resolve("android-project/app/src/main/java").path)

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
}

dependencies { testImplementation("junit:junit:4.13.2") }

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

// As licenças da engine, do SDL e do que vai dentro deles acompanham o APK, em assets/licencas
val licencas = tasks.register<Sync>("licencas") {
    dependsOn(prepararSdl)
    into(layout.buildDirectory.dir("licencas"))
    from(raiz) {
        include("LICENSE", "snesrecomp/LICENSE", "snesrecomp/THIRD_PARTY_ATTRIBUTION.md")
        include("snesrecomp/third_party/*/LICENSE*", "snesrecomp/lib/*/LICENSE*")
        include("snesrecomp/external/shared-cores/*/LICENSE*", "snesrecomp/external/shared-cores/*/LICENSE*/**", "snesrecomp/external/shared-cores/*/licenses/**")
        into("licencas")
    }
    from(pastaSdl) { include("LICENSE.txt"); into("licencas/SDL3") }
    includeEmptyDirs = false
}
android.sourceSets.getByName("main").assets.directories.add(layout.buildDirectory.dir("licencas").get().asFile.path)

tasks.configureEach {
    if(name == "preBuild" || name.startsWith("configureCMake")) dependsOn(prepararSdl)
    if(name == "preBuild") dependsOn(licencas)
}
