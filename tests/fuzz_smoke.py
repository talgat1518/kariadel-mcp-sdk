"""Reproducible random malformed-frame tests, no external files."""
import random,sys,subprocess,json
from pathlib import Path
exe=Path(sys.argv[1]).resolve()
rng=random.Random(7122026)
frames=[]
for i in range(3000):
    n=rng.randrange(1,400)
    raw=bytes(rng.randrange(0,256) for _ in range(n)).replace(b'\n',b' ')
    frames.append(raw)
frames += [b'{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"fuzz","version":"1"}}}',b'{"jsonrpc":"2.0","method":"notifications/initialized"}',b'{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"ping"}}']
p=subprocess.run([str(exe)],input=b'\n'.join(frames)+b'\n',capture_output=True,timeout=30,check=True)
rows=[json.loads(row) for row in p.stdout.splitlines()]
assert rows[-1]['result']['structuredContent']['ok']
assert all('result' in r or 'error' in r for r in rows)
print(f'3000 randomized malformed frames passed; process responsive, {len(rows)} valid JSON responses')
