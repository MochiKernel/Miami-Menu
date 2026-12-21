#!/usr/bin/env python3
"""Upload miami-menu.elf to the PS5 and start it through Payload Manager. `send.py log` prints its log.
Usage: PS5=<console ip> python3 -I send.py [log]"""
import ftplib, io, os, sys, time, urllib.request
H = os.environ.get('PS5') or sys.exit('set PS5=<console ip>'); HERE = os.path.dirname(os.path.abspath(__file__))
DIR = '/data/pldmgr/payloads/local/miami-menu'
def ftp():
    f = ftplib.FTP(); f.connect(H, 2121, timeout=15); f.login(); f.voidcmd('TYPE I'); return f
def get(p):
    f = ftp(); size = f.size(p); c = f.transfercmd('RETR ' + p); b = b''
    while len(b) < size:
        x = c.recv(65536)
        if not x: break
        b += x
    c.close(); return b
if sys.argv[1:] != ['log']:
    data = open(os.path.join(HERE, 'miami-menu.elf'), 'rb').read(); dst = DIR + '/miami-menu.elf'
    try: ftp().mkd(DIR)
    except ftplib.all_errors: pass
    ftp().storbinary('STOR ' + dst, io.BytesIO(data)); assert get(dst) == data, 'upload differs'
    r = urllib.request.Request(f'http://{H}:8084/loadpayload:{dst}', data=b'', headers={'X-PLDMGR-Request': '1'}, method='POST')
    print('load:', urllib.request.urlopen(r, timeout=20).read()[:200].decode())
    time.sleep(5)
print(get('/data/vi-lite/sandbox.log').decode(errors='replace'))
