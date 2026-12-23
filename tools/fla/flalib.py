# flalib.py: library of a binary FLA: "Symbol N"/"Media N" -> item name (from the Contents stream)
import olefile, re, sys
def library(fla):
    o = olefile.OleFileIO(fla); d = o.openstream(['Contents']).read()
    pat = re.compile(rb'\xff\xfe\xff(.)((?:[\x20-\x7e]\x00)+?)\xff\xfe\xff(.)', re.S)
    lib = {}
    for m in re.finditer(rb'(?:S\x00y\x00m\x00b\x00o\x00l\x00|M\x00e\x00d\x00i\x00a\x00) \x00(?:[0-9]\x00)+\xff\xfe\xff', d):
        key = m.group()[:-3].decode('utf-16le'); p = m.end(); n = d[p]
        name = d[p + 1:p + 1 + 2 * n].decode('utf-16le', 'replace')
        lib.setdefault(key, name)
    return lib
if __name__ == '__main__':
    for k, v in sorted(library(sys.argv[1]).items(), key=lambda kv: (kv[0].split()[0], int(kv[0].split()[1]))): print(f'{k}\t{v}')
