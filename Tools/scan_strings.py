import re, sys, pathlib
pat = re.compile(sys.argv[1].encode(), re.I)
for p in sys.argv[2:]:
    data = pathlib.Path(p).read_bytes()
    found = set()
    for m in re.finditer(rb'[\x20-\x7e]{4,}', data):
        s = m.group().decode('ascii', 'ignore')
        if pat.search(s.encode()):
            found.add(s)
    for m in re.finditer(rb'(?:[\x20-\x7e]\x00){4,}', data):
        s = m.group().decode('utf-16le', 'ignore')
        if pat.search(s.encode()):
            found.add(s)
    print('###', p)
    for s in sorted(found)[:80]:
        print(' ', s[:180])
