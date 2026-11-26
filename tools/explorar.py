#!/usr/bin/env python3
"""Testes guiados do Feature Report 7 (cabo). Manda um pacote por vez, pergunta o que
o teclado fez e grava em captures/explorar-log.txt. Enter vazio = "nada mudou".
Uso: python3 tools/explorar.py [primeiro_teste]"""
import fcntl, glob, os, sys, time

def SFEATURE(n): return (3 << 30) | (n << 16) | (ord('H') << 8) | 0x06

def node():
    for h in glob.glob('/sys/class/hidraw/hidraw*'):
        ue = open(h + '/device/uevent').read()
        if '00001A2C:00007504' in ue and 'input1' in ue: return '/dev/' + os.path.basename(h)
    sys.exit('teclado com fio não encontrado (está na VM?)')

STEADY = [0x07, 0xff, 0xff, 0x00, 0x04, 0x03, 0x00, 0x02]
def pk(**k):
    p = list(STEADY)
    for i, v in k.items(): p[int(i[1:])] = v
    return bytes(p)

TESTES = []
def t(desc, pkt): TESTES.append((desc, pkt))

# byte 6 (sempre 00): cor? em Steady e em Breathing
for v in (1, 2, 3, 4, 5, 6, 7, 8): t(f'Steady, byte6={v}', pk(b6=v))
for v in (1, 2, 3): t(f'Breathing, byte6={v}', pk(b3=2, b6=v))
# byte 7 (sempre 02)
for v in (0, 1, 3, 4): t(f'Steady, byte7={v}', pk(b7=v))
# bytes 1-2 (sempre ff ff): talvez R/G ou máscara
for b1, b2 in ((0xff, 0x00), (0x00, 0xff), (0x00, 0x00), (0x80, 0x80)):
    t(f'Steady, bytes1-2={b1:02x} {b2:02x}', pk(b1=b1, b2=b2))
# modo 01 (Custom: tudo preto) com bytes extras
for v in (1, 2, 3): t(f'Custom(01), byte6={v}', pk(b3=1, b6=v))
t('Custom(01), bytes1-2=ff 00, byte6=ff', pk(b3=1, b1=0xff, b2=0x00, b6=0xff))
# modos acima de 0x13
for m in (0x14, 0x15, 0x16, 0x20): t(f'modo 0x{m:02x}', pk(b3=m))

def main():
    ini = int(sys.argv[1]) if len(sys.argv) > 1 else 0
    fd = os.open(node(), os.O_RDWR)
    def send(p):
        b = bytearray(p); fcntl.ioctl(fd, SFEATURE(len(b)), b)
    log = open(os.path.join(os.path.dirname(__file__), '..', 'captures', 'explorar-log.txt'), 'a')
    log.write(f'\n# {time.strftime("%F %T")}\n')
    try:
        for i, (desc, p) in enumerate(TESTES[ini:], ini):
            send(STEADY); time.sleep(0.3); send(p)
            print(f'\n[{i}/{len(TESTES)-1}] {desc}\n   {p.hex(" ")}')
            r = input('   o que mudou? (Enter = nada, q = sair) > ').strip()
            if r.lower() == 'q': break
            log.write(f'{i}\t{p.hex(" ")}\t{desc}\t{r or "nada"}\n'); log.flush()
    finally:
        send(STEADY); print('\nvoltou para Steady. Log em captures/explorar-log.txt')

main()
