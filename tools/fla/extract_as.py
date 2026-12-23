import olefile, re, sys
ole = olefile.OleFileIO(sys.argv[1])
pat = re.compile(rb'(?:[\x09\x0a\x0d\x20-\x7e]\x00){40,}')
out = open(sys.argv[2], 'w'); n = 0
for e in ole.listdir():
    name = '/'.join(e); data = ole.openstream(e).read()
    for m in pat.finditer(data):
        s = m.group().decode('utf-16le')
        if any(k in s for k in ('_root', 'onClipEvent', 'gotoAndStop', 'function', '_parent', 'on (', 'var ', '=')):
            out.write(f'\n===== {name} @{m.start()}\n{s}\n'); n += 1
print(n)
