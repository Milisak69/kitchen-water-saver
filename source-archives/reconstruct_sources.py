#!/usr/bin/env python3
from pathlib import Path
import hashlib, json

ROOT = Path(__file__).resolve().parent
manifest = json.loads((ROOT / 'SOURCE_ARCHIVE_MANIFEST.json').read_text(encoding='utf-8'))

for key, meta in manifest['files'].items():
    src_dir = ROOT / key
    out = src_dir / meta['original_name']
    with out.open('wb') as f:
        for part in meta['parts']:
            p = src_dir / part['name']
            data = p.read_bytes()
            if hashlib.sha256(data).hexdigest() != part['sha256']:
                raise SystemExit(f'Part SHA256 mismatch: {p}')
            f.write(data)
    data = out.read_bytes()
    got = hashlib.sha256(data).hexdigest()
    if got != meta['sha256']:
        raise SystemExit(f'Final SHA256 mismatch: {out}: {got}')
    print(f'OK {out.name}  {len(data)} bytes  SHA256={got}')
