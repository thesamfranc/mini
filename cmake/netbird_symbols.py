"""Keep netbird-lite's private WireGuard ABI separate from microlink's."""
import pathlib
import subprocess
import sys
import tempfile

nm, objcopy, archive = sys.argv[1:]
symbols = subprocess.check_output([nm, '-g', '--defined-only', archive], text=True)
private = set()
for line in symbols.splitlines():
    fields = line.split()
    if len(fields) == 3 and fields[1] in ('T', 'D', 'B', 'R', 'C', 'S', 'G', 'W', 'V'):
        name = fields[2]
        if not name.startswith(('nbl_', 'jetkvm_', '__')):
            private.add(name)
if 'wireguardif_init' not in private:
    raise SystemExit('Missing NetBird WireGuard definitions')
with tempfile.TemporaryDirectory() as tmp:
    mapping = pathlib.Path(tmp) / 'symbols'
    mapping.write_text(''.join(f'{name} jk_nb_{name}\n' for name in sorted(private)))
    subprocess.run([objcopy, '--redefine-syms', mapping, archive], check=True)
