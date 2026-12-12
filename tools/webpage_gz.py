#!/usr/bin/env python3
"""Weboberflaeche des Sound Mini komprimieren (v0.21).

Quelle:   firmware/ESP32_Sound_Mini_S3/webpage.h   (RCSOUND_HTML, lesbarer Text)
Erzeugt:  firmware/ESP32_Sound_Mini_S3/webpage_gz.h (RCSOUND_HTML_GZ, gzip)

Die Firmware sendet nur die gzip-Fassung (Content-Encoding: gzip), das
spart rund 50 KB Flash - der C3 ist sonst voll. Nach jeder Aenderung an
webpage.h:  python3 tools/webpage_gz.py   (die CI prueft mit --check).
"""
import gzip, hashlib, os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
SK = os.path.join(HERE, '..', 'firmware', 'ESP32_Sound_Mini_S3')
SRC = os.path.join(SK, 'webpage.h')
DST = os.path.join(SK, 'webpage_gz.h')


def build():
    s = open(SRC, encoding='utf-8').read()
    m = re.search(r'R"HTML\((.*?)\)HTML"', s, re.S)
    html = m.group(1).encode('utf-8')
    gz = gzip.compress(html, compresslevel=9, mtime=0)
    h = hashlib.sha256(html).hexdigest()
    out = ['// webpage_gz.h - ERZEUGT von tools/webpage_gz.py aus webpage.h, nicht von Hand aendern.',
           '// Quelle sha256 %s, %d Bytes, gzip %d Bytes' % (h, len(html), len(gz)),
           '#pragma once', '#include <Arduino.h>', '',
           'static const size_t RCSOUND_HTML_GZ_LEN = %d;' % len(gz),
           'static const uint8_t RCSOUND_HTML_GZ[] PROGMEM = {']
    for i in range(0, len(gz), 20):
        out.append('  ' + ','.join('0x%02x' % b for b in gz[i:i + 20]) + ',')
    out.append('};')
    return '\n'.join(out) + '\n'


if __name__ == '__main__':
    txt = build()
    if '--check' in sys.argv:
        cur = open(DST, encoding='utf-8').read() if os.path.exists(DST) else ''
        if cur != txt:
            print('webpage_gz.h ist nicht aktuell: python3 tools/webpage_gz.py ausfuehren')
            sys.exit(1)
        print('webpage_gz.h aktuell')
    else:
        open(DST, 'w', encoding='utf-8').write(txt)
        print('geschrieben: webpage_gz.h')
