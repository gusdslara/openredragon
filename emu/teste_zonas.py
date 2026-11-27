#!/usr/bin/env python3
"""Testes do emulador e do patch de zonas, rodando o firmware de verdade instrução por instrução.

    python3 emu/teste_zonas.py

Primeiro confere o firmware ORIGINAL contra o que foi medido no teclado real pela webcam
(README: brilho, barra do Music 2, dimmer do Music 0); depois confere a imagem com patch.
"""
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import k552  # noqa: E402
import patch_zonas  # noqa: E402

falhas = 0
INDICADOR = 19      # canal que, com cabo, o firmware usa para o LED de modo (pisca sozinho)


def confere(nome, ok, detalhe=""):
    global falhas
    falhas += not ok
    print(("  ok    " if ok else "  FALHA ") + nome + (f"  {detalhe}" if detalhe and not ok else ""))


def mede(k, n=150_000):
    k.brilho()
    k.roda(n)
    return [round(v, 2) for v in k.brilho()]


def perto(medido, esperado, tol=0.06):
    return all(abs(m - e) <= tol for i, (m, e) in enumerate(zip(medido, esperado)) if i != INDICADOR)


def duty(valor):
    """PWM do firmware: 42 passos, limiar de 0x7E descendo de 3 em 3; aceso enquanto valor >= limiar."""
    if valor & 0x80:
        valor ^= 0xFF
    return sum(valor >= t for t in range(0x7E, 0, -3)) / 42


def liga(imagem):
    k = k552.K552(imagem)
    k.liga()
    d = k.enumera()
    k.roda(500_000)
    return k, d


def comum(k, d, nome):
    print(f"\n== {nome}: comandos originais ==")
    confere("enumeração USB (VID 1A2C, descritores HID de 65 e 205 bytes)",
            d["dispositivo"][8:10] == b"\x2c\x1a" and len(d["hid0"]) == 65 and len(d["hid1"]) == 205)
    confere("descritores HID iguais aos capturados do teclado real",
            all((pathlib.Path(__file__).parent.parent / f"captures/descriptors/0003_00001A2C_00007504_if{i}.bin").read_bytes()
                == d[f"hid{i}"] for i in (0, 1)))
    for brilho, esp in ((4, 1.0), (2, 0.64), (0, 0.33)):
        k.modo(0, brilho)
        k.roda(300_000)
        b = mede(k)
        confere(f"Steady brilho {brilho}: ~{esp:.0%} em todas as zonas", perto(b, [esp] * 21), b)
    k.modo(0, 4)
    for nivel, fileiras in ((0x00, 0), (0x10, 1), (0x20, 2), (0x30, 3), (0x40, 4), (0x50, 5), (0x64, 6)):
        k.music(2, nivel)
        esp = [0.0] * 21
        for linha in k552.GRADE[6 - fileiras:]:
            for z in linha:
                esp[z] = 1.0
        b = mede(k)
        confere(f"Music 2 nível {nivel:02x}: {fileiras} fileira(s) de baixo para cima", perto(b, esp), b)
    for nivel in (0x20, 0x80, 0xC0):
        k.music(0, nivel)
        b = mede(k)
        confere(f"Music 0 nível {nivel:02x}: dimmer em {duty(nivel):.0%}", perto(b, [duty(nivel)] * 21), b)


def main():
    original = k552.IMAGEM
    if not original.exists():
        sys.exit("falta emu/fw/k552krs.bin: rode python3 emu/extrair_fw.py")
    com_patch, _ = patch_zonas.aplica(original.read_bytes())
    patch_zonas.SAIDA.write_bytes(com_patch)

    k, d = liga(original)
    comum(k, d, "firmware original")
    print("\n== firmware original: comandos novos são ignorados ==")
    k.modo(0, 4)
    k.roda(300_000)
    antes = k.zonas_ram()
    confere("07 A0 aceito pelo USB sem efeito", k.feature(patch_zonas.empacota([3, 0] * 11)) is True and k.zonas_ram() == antes)

    k, d = liga(patch_zonas.SAIDA)
    comum(k, d, "firmware com patch")
    print("\n== firmware com patch: zonas ==")
    k.modo(0, 4)
    k.roda(300_000)
    escritas = k.eeprom_escritas
    for nome, niveis in (("xadrez", [3, 0] * 11), ("degraus 0-3", [i % 4 for i in range(21)]),
                         ("uma zona só (10)", [3 if i == 10 else 0 for i in range(21)]), ("tudo apagado", [0] * 21)):
        niveis = niveis[:21]
        confere(f"07 A0 {nome}: pacote aceito", k.feature(patch_zonas.empacota(niveis)) is True)
        esp_ram = bytes(patch_zonas.NIVEIS[v] for v in niveis)
        confere(f"07 A0 {nome}: RAM das zonas", k.zonas_ram() == esp_ram, k.zonas_ram().hex())
        b = mede(k)
        confere(f"07 A0 {nome}: brilho medido nos pinos", perto(b, [duty(v) for v in esp_ram]), b)
    quadro = [0] * 21
    for ini in range(0, 21, 5):
        vals = [(ini + j) * 6 for j in range(5)]
        k.feature([7, 0xA1, ini] + vals)
        for j, v in enumerate(vals):
            if ini + j < 21:
                quadro[ini + j] = v
    confere("07 A1 em 5 pacotes: rampa crua nas 21 zonas", k.zonas_ram() == bytes(quadro), k.zonas_ram().hex())
    b = mede(k)
    confere("07 A1: brilho medido nos pinos", perto(b, [duty(v) for v in quadro]), b)
    vizinhos = bytes(k.ram[0x98:0xA0]) + bytes(k.ram[0xB5:0xBD])
    k.feature([7, 0xA1, 19, 0x11, 0x22, 0x33, 0x44, 0x55])
    confere("07 A1 no fim da faixa: não escreve fora de A0..B4",
            k.zonas_ram()[19:] == b"\x11\x22" and bytes(k.ram[0x98:0xA0]) + bytes(k.ram[0xB5:0xBD]) == vizinhos)
    k.feature([7, 0xA1, 31, 1, 2, 3, 4, 5])
    confere("07 A1 com índice inválido (31): nada escrito",
            k.zonas_ram()[19:] == b"\x11\x22" and bytes(k.ram[0x98:0xA0]) + bytes(k.ram[0xB5:0xBD]) == vizinhos)
    confere("nenhuma escrita na EEPROM pelos comandos de zona", k.eeprom_escritas == escritas)
    k.feature(patch_zonas.empacota([3, 0] * 11))
    k.roda(8_000_000)
    confere("sem pacotes novos o efeito normal volta sozinho (mesmo temporizador do Music)",
            k.zonas_ram() == b"\x80" * 21, k.zonas_ram().hex())
    k.feature(patch_zonas.empacota([3, 0] * 11))
    k.modo(0, 4)
    k.roda(400_000)
    confere("comando de modo depois das zonas: Steady volta", k.zonas_ram() == b"\x80" * 21, k.zonas_ram().hex())
    print(f"\n{'TUDO OK' if not falhas else f'{falhas} FALHA(S)'}")
    sys.exit(bool(falhas))


if __name__ == "__main__":
    main()
