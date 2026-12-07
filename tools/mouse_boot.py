"""Bootloader CompX do M813 RGB PRO (25a7:fabc): Feature report 6 (48 bytes) para comandos,
Input report 7 para status (5B task status / 5A erro). NUNCA mandar B0 (apaga o firmware)."""
import fcntl, glob, os, select, sys, time
def SFEATURE(n): return (3 << 30) | (n << 16) | (ord('H') << 8) | 0x06
def node():
    for h in sorted(glob.glob('/sys/class/hidraw/hidraw*')):
        ue = open(h + '/device/uevent').read()
        if '000025A7:0000FABC' in ue and 'input1' in ue: return '/dev/' + os.path.basename(h)
    sys.exit('bootloader 25a7:fabc não encontrado')
class Boot:
    def __init__(self): self.fd = os.open(node(), os.O_RDWR)
    def listen(self, t=1.0):
        out = []; end = time.time() + t
        while time.time() < end:
            if select.select([self.fd], [], [], 0.05)[0]: out.append(os.read(self.fd, 64))
        return out
    def send(self, data, wait=1.0):
        assert data[0] != 0xB0, 'B0 apaga o firmware'
        p = bytearray(49); p[0] = 6; p[1:1 + len(data)] = bytes(data)
        try: fcntl.ioctl(self.fd, SFEATURE(49), p); err = None
        except OSError as e: err = e
        return err, self.listen(wait)
if __name__ == '__main__':
    b = Boot(); data = bytes.fromhex(''.join(sys.argv[1:]))
    print('pendente:', [x.hex(' ') for x in b.listen(0.3)])
    err, r = b.send(data)
    print('envio', data.hex(' '), 'erro:', err)
    for x in r: print(' <-', x.rstrip(b'\0').hex(' '))
