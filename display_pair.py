"""Generate once, then build both ends using the same private header."""
from pathlib import Path
import secrets,ipaddress
pc=ipaddress.IPv4Address((Path(__file__).parent/'SD/cardplay.txt').read_text().splitlines()[2])
key=Path(__file__).with_name('display_key.h')
with key.open('x') as out:
    key.chmod(0o600)
    out.write('#pragma once\n')
    out.write(f'constexpr char displayName[]="CardPlay-{secrets.token_hex(3)}";\n')
    out.write(f'constexpr char displayPSK[]="{secrets.token_hex(24)}";\n')
    out.write(f'constexpr char defaultStation[]="{pc}";\n')
