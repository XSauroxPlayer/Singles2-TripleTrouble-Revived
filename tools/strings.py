"""ASCII strings of a file with their offsets: python tools/strings.py <file> [min length] > out"""
import re, sys
d = open(sys.argv[1], 'rb').read()
n = int(sys.argv[2]) if len(sys.argv) > 2 else 5
for m in re.finditer(rb'[\x20-\x7e\t]{%d,}' % n, d):
    sys.stdout.write('%x\t%s\n' % (m.start(), m.group().decode('ascii')))
