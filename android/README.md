# Breath of Fire Recomp para Android

Port do [BreathOfFireSNESRecomp](https://github.com/rages4calm/BreathOfFireSNESRecomp) para Android (arm64, Android 10+).
O app não leva ROM nem código derivado dela: cada pessoa usa a própria ROM.

| Build | Como roda o jogo | Para quem |
|---|---|---|
| `release` | Interpreta a ROM importada no app | Todo mundo: é o APK dos releases |
| `debug` | Código nativo gerado da sua ROM, mais rápido | Só para quem compilou |

## Estado

**O jogo roda no Android**, testado em emulador (Android x86_64) com a ROM original: abertura, título, partida nova,
diálogos, andar pelo mapa em widescreen, menu de opções, toque, segundo plano, saída e save (inclusive com o app morto à
força). Nenhum dispatch miss nas partidas testadas.

Também testado em um Odin2 Portal (Android 13, arm64): 60 qps com som e sem falhas de áudio depois da abertura, controle
físico, menu, tradução PT-BR (Hexagon v1.1) e saída pelo botão Voltar.

O APK público (interpretado) também roda a 60 qps no Odin2 Portal e usa cerca de 40% de um núcleo. Preso só nos núcleos
econômicos do aparelho, não manteve os 60: celulares básicos podem ficar lentos.

Falta testar: batalhas e o resto da história, e outros aparelhos.

**Emulador lento com áudio (6 a 12 qps) é normal:** a engine lê o relógio a cada acesso ao chip de som, e no emulador do
Android Studio cada leitura leva cerca de 25 µs. Com `EnableAudio = 0` no `config.ini` ele roda a 60 qps. Com um relógio
rápido injetado para teste, rodou a 60 qps com áudio.

## Tela inicial

Imita as janelas do jogo, mas não leva arte dele: molduras e título em chamas são desenhados em código (`Janela.kt`,
`TituloEmChamas.kt`), e a fonte `res/font/pixel.ttf` vem dos desenhos de domínio público da engine. Para gerá-la de novo:
`python android/tools/gerar_fonte.py`.

Português se o idioma do aparelho for pt-BR, inglês em todos os outros (`Idioma.kt`).

## Compilar

Precisa de: Android SDK 36, NDK 28.2.13676358, CMake 3.31.6 (SDK Manager), JDK 17+, Python 3.11+, Rust e a ROM
**Breath of Fire (USA)** original (SHA-256 em `rom_identity.txt`).

1. Submódulos, se clonou sem eles: `git submodule update --init --recursive`
2. Gerar o código do jogo, na raiz do repositório, pelo Git Bash:

   ```sh
   python snesrecomp/tools/build_native_analyzer.py        # uma vez, e quando o submódulo snesrecomp mudar
   bash tools/regen.sh --rom "/caminho/Breath of Fire (USA).sfc"
   ```

   A saída vai para `src/gen/` (fora do git). Repita quando `recomp/` ou o submódulo mudarem.
3. Compilar e instalar, nesta pasta:

   ```sh
   ./gradlew installDebug
   ```

Sem o passo 2 o build também termina, mas o APK só serve para testar compilação, launcher e SDL: o jogo não abre
e o launcher avisa. O APK de debug já usa código nativo otimizado (`-O3`).

**Não distribua o APK de debug**: ele contém código derivado da ROM. A licença do projeto (PolyForm Noncommercial) também
proíbe uso comercial.

### APK público

```sh
python android/tools/gerar_interpretado.py --rom "/caminho/Breath of Fire (USA).sfc"   # na raiz do repositório
cd android && ./gradlew assembleRelease
```

O build `release` nunca usa `src/gen/`. O script pede a ROM porque o gerador da engine confere a identidade dela, e para
com erro se sobrar alguma rotina do jogo na saída.

Os dois builds usam a chave de debug deste PC (`~/.android/debug.keystore`). **Guarde uma cópia dela:** com outra chave, o
Android não atualiza o app já instalado, e desinstalar apaga os saves.

## Atualização pelo app

Ao abrir, o launcher pergunta ao GitHub (`releases/latest`) se há versão nova e avisa. O download só começa quando a
pessoa escolhe **Atualizar agora**. O app confere o SHA-256 publicado pelo GitHub e entrega o APK ao instalador do Android,
que na primeira vez pede permissão para instalar por este app. Os saves ficam no lugar. Código: `Atualizacao.kt`.

Para publicar uma versão: suba `versionCode` e `versionName` em `app/build.gradle.kts` e crie um release normal (nem rascunho
nem pré-release), com a tag `v<versão>` e um único `.apk`. Para testar a busca, compile com uma versão menor:
`./gradlew assembleRelease -PversaoTeste=0.0.1`.

Atualizar pelo app troca um build `debug` pelo público, que roda interpretado.

## Usar

- No launcher: **Importar ROM**, depois **Jogar**. **Importar tradução** (.ips) aceita os patches de
  [docs/LANGUAGES.md](../docs/LANGUAGES.md); o idioma é escolhido no menu do jogo.
- Menu do jogo: **Select+L** no controle, **☰** na tela ou o botão **Voltar** do Android.
- As opções são gravadas assim que mudam. **Map window** (Field Guide em outra janela) não existe no Android: o SDL só
  permite uma janela, e com ela ligada o jogo fechava ao abrir.
- Sair: segure **☰** ou **Voltar**.
- No controle, os botões seguem a posição do SNES: o A do jogo é o botão da direita, e o B é o de baixo.
- Os controles de toque somem quando um controle físico é usado e voltam ao tocar na tela.
- Saves, `config.ini` e logs: `Android/data/io.github.michelplima.breathoffire/files/`. Desinstalar o app apaga essa
  pasta.

## Como funciona

| Onde | O quê |
|---|---|
| `../CMakeLists.txt` | Bloco `if(ANDROID)`: gera `libmain.so` em vez do executável |
| `../src/bof_ap.c`, `../src/bof_confirm.c` | Só includes que faltavam fora do Windows |
| `../src/main.c` | Chama `BofAndroidAfterFrame()` a cada quadro |
| `native/bof_android.c` | JNI (toque, sair), tela cheia, gravação imediata do save e encerramento do processo |
| `app/build.gradle.kts` | Baixa o SDL3 na versão e SHA-256 que a engine fixa; lê a identidade da ROM de `rom_identity.txt` |
| `app/src/main/kotlin/` | `LauncherActivity`, `GameActivity` (SDLActivity, processo `:jogo`), `ControlesDeToque` |

O submódulo `snesrecomp` não é alterado: ele já tem o host Android (`android_host.c`, `android_present.c`).

**Save:** a engine só grava `saves/save.srm` ao fechar normalmente. O Android mata apps em segundo plano, então
`bof_android.c` compara a SRAM a cada quadro e grava cerca de 1/3 de segundo depois que o jogo termina de salvar.

## O que falta em relação ao PC

| Recurso | Situação | Caminho |
|---|---|---|
| Shaders (CRT, xBRZ…), prévia lado a lado, captura de tela | Fora | O apresentador OpenGL da engine é só desktop; portar `opengl.c`/`glsl_shader.c` para GLES 3 |
| Archipelago | Desligado (`BOF_ARCHIPELAGO=OFF`) | O libcurl usa Schannel (Windows); trocar por mbedTLS e revisar `bof_ws.c`/`bof_ap_net.c` |
| RetroAchievements | Compila, sem rede | Ligar um backend HTTP (libcurl ou JNI) em `ra_http.c` |
| Leitura de diálogos (TTS) | Fora | Usar o `TextToSpeech` do Android em `bof_tts.c` |
| UI de batalha do GBA | Sem seletor de ROM | Importar no launcher e gravar o caminho na configuração de `bof_gbaui.c` |
| Companion Launcher | Não portado (C#/Windows) | O menu dentro do jogo cobre quase tudo |

## Atualizar com o upstream

```sh
git fetch upstream
git merge upstream/main
git submodule update --init --recursive
```

Depois, repita os passos 2 e 3.
