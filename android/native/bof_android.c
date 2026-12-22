/*
 * Ponte do app Android com o host do snesrecomp.
 *
 * 1. Entrada e saída: a Activity (thread de UI) entrega os botões de toque e o pedido de saída ao
 *    android_host.c da engine, que os consome na thread de emulação.
 * 2. Save: a engine só grava saves/save.srm no encerramento limpo. O Android mata apps em segundo plano sem
 *    aviso, então o save dentro do jogo se perderia. Aqui a SRAM é comparada com a última cópia a cada quadro e
 *    gravada quando fica estável, pela mesma rotina atômica (com .bak) da engine.
 * 3. Opções: pelo mesmo motivo, o config.ini é gravado assim que o menu do jogo muda algo nele.
 * 4. Encerramento: ver Encerrar().
 */
#include <jni.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "common_rtl.h"
#include "desktop/android_host.h"
#include "desktop/config.h"
#include "desktop/host_api.h"
#include "bof_android.h"

/* Quadros sem mudança antes de gravar: não pega o jogo no meio da escrita de um slot. */
enum { kQuadrosEstaveis = 20 };

void BofAndroidAfterFrame(void)
{
    static uint8 *copia;
    static int tamanho, parados;
    static int pendente;

    /* A config padrão da engine é "em janela", e o SDL então mostra as barras do sistema por cima do jogo. */
    if (!snesrecomp_get_fullscreen()) snesrecomp_set_fullscreen(1);

    /* Opções mudadas no menu: sem isto o config.ini só seria gravado numa saída limpa. */
    if (g_config_dirty) {
        g_config_dirty = false;
        WriteConfigFile(NULL);   /* NULL = config.ini da pasta de dados, como no encerramento da engine */
        fprintf(stderr, "[android] config.ini: gravado\n");
    }

    if (!g_sram || g_sram_size <= 0) return;
    if (tamanho != g_sram_size) {
        free(copia);
        copia = malloc((size_t)g_sram_size);
        tamanho = copia ? g_sram_size : 0;
        pendente = 0;
        if (copia) memcpy(copia, g_sram, (size_t)tamanho);
        return;
    }
    if (memcmp(copia, g_sram, (size_t)tamanho)) {
        memcpy(copia, g_sram, (size_t)tamanho);
        pendente = 1;
        parados = 0;
        return;
    }
    if (!pendente || ++parados < kQuadrosEstaveis) return;
    pendente = 0;
    fprintf(stderr, "[android] save.srm: %s\n", RtlWriteSram() ? "gravado" : "FALHOU");
}

JNIEXPORT void JNICALL
Java_io_github_michelplima_breathoffire_Ponte_botoes(JNIEnv *env, jclass classe, jint mascara)
{
    (void)env; (void)classe;
    snesrecomp_android_input((uint32_t)mascara);
}

JNIEXPORT void JNICALL
Java_io_github_michelplima_breathoffire_Ponte_sair(JNIEnv *env, jclass classe)
{
    (void)env; (void)classe;
    snesrecomp_android_quit();
}

/* Encerra o processo :jogo rodando só os atexit() da libmain.so (fim do log, relatório de erro). O exit() da libc
 * destruiria também as bibliotecas do sistema com a thread de UI ainda ativa, e o app cairia; o System.exit() do
 * Android não roda nenhum deles nem descarrega o stdio. */
extern void *__dso_handle;
extern void __cxa_finalize(void *dso);

static _Noreturn void Encerrar(int codigo)
{
    __cxa_finalize(&__dso_handle);
    fflush(NULL);
    _exit(codigo);
}

/* Todo exit() da engine cai aqui (-Wl,--wrap=exit no CMakeLists.txt): Die() e outros erros fatais, na thread do jogo. */
_Noreturn void __wrap_exit(int codigo)
{
    Encerrar(codigo);
}

/* Fim normal: o SDL_main já retornou e a Activity está fechando. */
JNIEXPORT void JNICALL
Java_io_github_michelplima_breathoffire_Ponte_encerrar(JNIEnv *env, jclass classe)
{
    (void)env; (void)classe;
    Encerrar(0);
}
