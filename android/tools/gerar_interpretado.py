"""Gera as tabelas do APK público (build "release"), que não leva código derivado da ROM.

    python android/tools/gerar_interpretado.py --rom "/caminho/Breath of Fire (USA).sfc"

Usa o gerador da engine com todas as rotinas em `emit = false`: nenhuma é traduzida para C, e o jogo roda no
interpretador, direto da ROM que cada pessoa importa. Sobram os endereços dos ganchos do port, que já são públicos em
recomp/. A tabela de laços de espera sai vazia, porque lista instruções da ROM; a engine só a usa para ganhar tempo.

A saída fica em android/.cache/interpretado/src/gen (fora do git). Repita quando recomp/ ou o snesrecomp mudarem.
"""
import argparse
import re
import shutil
import subprocess
import sys
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[2]
DESTINO = RAIZ / "android/.cache/interpretado"


def trocar(texto, padrao, novo, onde):
    texto, n = re.subn(padrao, novo, texto, flags=re.S | re.M)
    if n != 1:
        sys.exit(f"{onde}: esperava 1 ocorrência de /{padrao}/, achei {n}. O gerador da engine mudou?")
    return texto


def conferir(gen):
    """O APK público depende disto: nenhum corpo de rotina e nenhuma tabela com dados da ROM."""
    for c in sorted(gen.glob("*.c")):
        t = c.read_text(encoding="utf-8")
        if re.search(r"^RecompReturn \w+\(CpuState \*cpu\)\s*\{", t, re.M):
            sys.exit(f"{c.name}: tem rotina do jogo traduzida")
        if c.stat().st_size > 64 * 1024:
            sys.exit(f"{c.name}: {c.stat().st_size} bytes, grande demais para tabelas vazias")
    if (gen / "source_reads_v2.c").read_text(encoding="utf-8").count("source_nodes, 0u,") != 1:
        sys.exit("source_reads_v2.c: a tabela de trechos da ROM não está vazia")


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--rom", type=Path, required=True)
    rom = p.parse_args().rom.resolve()

    shutil.rmtree(DESTINO, ignore_errors=True)
    shutil.copytree(RAIZ / "recomp", DESTINO / "recomp", ignore=shutil.ignore_patterns("funcs.h"))
    shutil.copy(RAIZ / "rom_identity.txt", DESTINO)
    simbolos = DESTINO / "recomp/symbols.toml"
    simbolos.write_text(re.sub(r"^emit = true", "emit = false", simbolos.read_text(encoding="utf-8"), flags=re.M),
                        encoding="utf-8")
    subprocess.run([sys.executable, RAIZ / "snesrecomp/tools/regen_project.py", "--project-root", DESTINO, "--rom", rom],
                   check=True)

    gen = DESTINO / "src/gen"
    tabela = gen / "dispatch_v2.c"
    t = tabela.read_text(encoding="utf-8")
    t = trocar(t, r"^static const IdleLoopStep k_idle_loop_steps\[\] = \{.*?^\};\n", "", tabela.name)
    t = trocar(t, r"^static const IdleLoopEntry k_idle_loop_entries\[\] = \{.*?^\};\n", "", tabela.name)
    t = trocar(t, r"^const IdleLoopTable g_idle_loops = \{.*?^\};", "const IdleLoopTable g_idle_loops = { 0 };", tabela.name)
    tabela.write_text(t, encoding="utf-8")
    conferir(gen)
    print(f"Pronto, sem código da ROM: {gen}")


if __name__ == "__main__":
    main()
