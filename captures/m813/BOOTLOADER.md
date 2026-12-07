# M813 RGB PRO preso no bootloader (25a7:fabc) — 28/11/2026

Causa: sondagem de comandos desconhecidos no report 8 (cabo, 25a7:fa7b). Responderam com
byte 2 = 01: 00, 01, 02, 05, 06, 0a, 0b, 0c. Logo após 0x0c o mouse re-enumerou como
25a7:fabc (bootloader CompX CX52850). O modo persiste depois de desligar e religar.
**Nunca mandar 0x0B, 0x0C ou 0x0D para este mouse.** (No VXE R1, mesmo MCU, o comando
de "entrar em update" que vem no cabeçalho do firmware é 08 0D.)

## Bootloader
- if1: usage page FF01 (Input report 7, 48 bytes, status) + FF02 (Feature report 6, 48 bytes, dados).
- Não fala nada espontaneamente; GET_FEATURE 6 devolve zeros.

## Protocolo de gravação (lido do ATK HUB, classe "compx-upgrade-reporting")
Arquivo de firmware "ComUsbUpgradeFile": cabeçalho de 8 KB + imagem a partir de 0x2000.
- 0x004: tamanho do cabeçalho; 0x008: fwLength (LE32)
- 0x057: nome do chip ("CX52850P")
- 0x097/0x0D7: endpoints do bootloader (vid&pid&mi_01&col01 / col02)
- 0x117/0x157: endpoints do app
- 0x196: resetToUpdateModeCmd = [len, feature?, reportId, dados...] (VXE: 11 00 08 0d ...)
- 0x1D6: prepareDownLoadCmd (VXE: 31 01 06 b0 00 ... -> Feature 6, B0 00..., apaga backup e app)
- 0x1E6: dataDownLoadCmd (feature, reportId 6, endereço inicial em [7..10] BE)
- Dados: pacotes Feature 6 de 48 bytes: B1 C0 20 00 AA AA AA AA 00*8 + 32 bytes da imagem
  (último pacote: B1 C1 <len>). Progresso/fim chegam no Input 7 (tarefas eraseBackupArea,
  eraseRunArea, success).
- O bootloader só volta ao app depois de uma gravação completa. Não há "sair" sem firmware.

Recuperação: precisa do arquivo de firmware do M813 PRO (ou da mesma plataforma, boot
vid_25a7&pid_fabc). Backup da config original: config-original.txt.

## Software oficial do M813 RGB PRO (28/11/2026)
`Redragon_M813RGB-PRO_Setup_v1.0_20231206.exe` (Inno Setup 5.3.3, cdn.shopify.com, página internacional
do M813 PRO). É o `OemDrv.exe` da plataforma CompX, igual ao do M693. Cfg.ini: VID 0x25A7, PID 0xFA7B /
PID2 0xFA7C, CID 0x33, MID 0x07, sensor 0x3395, 6 estágios (1000, 2000, 4000, 8000, 13000, 26000),
cores padrão DC = vermelho, azul, verde, amarelo, ciano, magenta, LEDParam=3,10,8,255,0,255.
Não traz firmware nem atualizador (ShowFWUpdate só existe como chave, sem arquivo .bin); não tira o
mouse do bootloader. O pacote `M813-RGB_Gaming_Mouse_..._2972-A_HT560_P3333` é o M813 com fio (Holtek 04d9).

## Tentativa de sair do bootloader sem firmware (28/11/2026, autorizada pelo usuário)
Ferramenta: `tools/mouse_boot.py` (recusa B0). Cabeçalho do firmware VXE R1 (mesmo MCU CX52850P + 3395):
- reset p/ update (app): report 8, cmd `0D` (`08 0d 00.. 40`)
- prepare: Feature 6 `b0 00*12 LL LL LL CC CC CC CC` (tamanho BE de 3 bytes + CRC de 4 bytes); apaga
- data: Feature 6 `b1 c0|c1 len 00 addr(BE32)`, endereço inicial 0x00005000 (banco único)
- status: Input com 1º byte 0x5B (task: 1 eraseBackup, 2 eraseRun, 5 checkRun, 0x88 success; status 0 erase, 1 ok), 0x5A erro
Resultados no fabc: pacote vazio, `b1 c1 00` (fim sem dados) e todos os comandos 01..FF exceto B0,
sem argumentos: nenhuma resposta, nenhum reinício. O bootloader só reage ao fluxo B0 + dados.
Conclusão: não há comando de saída; só firmware completo.
