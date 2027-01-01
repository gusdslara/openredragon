# Envio para o OpenRGB oficial

Os MRs do OpenRGB são no GitLab (`CalcProgrammer1/OpenRGB`); o GitHub é só espelho. A versão para envio está na branch `add-redragon-kumara` do fork [gusdslara/OpenRGB](https://github.com/gusdslara/OpenRGB): um commit sobre o `master`, só com `Controllers/RedragonKumaraController`.

## Regra de IA do projeto

O `CONTRIBUTING.md` deles diz que, em regra, envio gerado por IA não é permitido, que a pessoa deve entender e revisar à mão todo o código, e que commit com coautoria de IA pode ser fechado. Este driver foi escrito com IA. MRs que declararam a ajuda e foram testados pelo autor já entraram (!3964, !3862); um cujo autor disse não entender o código foi fechado (!3468). Por isso:

- o texto abaixo declara a ajuda de IA. Não tirar essa parte;
- o MR abre como **Draft** (aprovado pelo Gustavo em 01/01/2027, sem teste no teclado). Só tirar o Draft depois de ler o código inteiro (5 arquivos pequenos) e fazer os testes da lista.

## O que ficou de fora e por quê

| Parte | Motivo |
|---|---|
| Modos Music (captura de áudio) | Nenhum controlador do OpenRGB captura áudio; isso é papel do plugin Effects ou do SDK |
| Direct (barra por fileiras) | `Common-Modes.md` define Direct como cor por LED; aqui só existe um nível |
| Dongle `1a2c:7fff` | O mesmo ID é usado por teclados AULA, Langtu e AOC; não dá para distinguir |
| `MODE_FLAG_AUTOMATIC_SAVE` | A gravação só foi medida no emulador |
| Mouse M813 | Mesmo ID do M914 NIX, e o Direct grava na flash. O caminho seria uma extensão do `AresonController` |

Tudo isso continua na edição completa (branch `redragon-kumara`).

## Testes antes de tirar o Draft (teclado no cabo)

1. Compilar a branch e conferir se o teclado aparece com 22 modos.
2. Passar por todos os modos, com brilho 0 e 4 e velocidade 0 e 4.
3. Escolher Breathing com brilho 1, fechar o OpenRGB, tirar o cabo, desligar a bateria e ligar de novo. Se o efeito voltar, somar `MODE_FLAG_AUTOMATIC_SAVE` aos modos e trocar `@save :x:` por `@save :robot:`.

## Como abrir

1. Criar o fork no GitLab e enviar a branch: `git push git@gitlab.com:<usuario>/OpenRGB.git add-redragon-kumara`.
2. Abrir a issue "New Device" com os descritores e as capturas de [`captures/`](../captures/).
3. Abrir o MR para o `master` com o modelo "New Device" e o texto abaixo. Ao tirar o Draft, atualizar "Testing" e "AI disclosure" só com o que for verdade.

### Título

```
Draft: Add Redragon Kumara Elite Pro (K552-KRS)
```

### Descrição

```markdown
Initial commit for Redragon Kumara Elite Pro (K552-KRS)

Adds a new controller for the wired Redragon Kumara Elite Pro K552-KRS keyboard (`1A2C:7504`).

- 20 hardware effects, a WASD preset and Off, with brightness and speed
- No Direct mode, zones or LEDs: each LED column has a fixed color and I found no command that addresses single keys

**Why:** I own this keyboard and wanted to control its lighting on Linux. The Red Square Keyrox shares the vendor ID but uses a different protocol.

**Protocol:** one 8 byte feature report (ID 7) on interface 1, usage page `0xFF01`:

`07 FF FF <mode> <brightness 0-4> <speed 0-4> <slot> 02`

It was found by capturing the vendor software (K552-KRS v1.0.4.4). Captures, descriptors and notes: https://github.com/gusdslara/openredragon. Rainbow Static (`0x14`), WASD and Off are not in the vendor software; they were found by testing.

**Not included:**

- The 2.4G receiver (`1A2C:7FFF`). It works with the same modes, but other Semico based keyboards use the same ID and strings, so it cannot be told apart.
- Music sync. In the vendor software the PC measures the audio and streams one level, and the firmware draws it as a pulse, a bar of rows or from the center out. I use this in my fork so the keyboard fades with the beat. It captures audio, so I left it out of the device controller. Is there a place where you would accept it?

**Testing:** this is a Draft because this exact branch has not been tested on the keyboard yet. An earlier version of the driver, sending the same packets, was tested on my keyboard on Linux. This branch builds on Ubuntu 24.04 (Qt 6), and its packets were compared with the captures using a simulated HID device. Not tested on Windows or macOS.

**AI disclosure:** the code was written with an AI coding assistant. I have read the AI guidelines: I will review all of it by hand and test it on my keyboard before removing the Draft status. If you would rather not take it on those terms, feel free to close this.
```
