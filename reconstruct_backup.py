from pathlib import Path
import base64, hashlib, lzma

ROOT = Path(__file__).resolve().parent
OUT = ROOT / "reconstructed"
OUT.mkdir(exist_ok=True)

def join_b64(rel_dir: str) -> bytes:
    parts = sorted((ROOT / rel_dir).glob("part_*.b64"))
    if not parts:
        raise FileNotFoundError(f"No parts in {rel_dir}")
    text = "".join(p.read_text(encoding="ascii") for p in parts)
    return base64.b64decode("".join(text.split()))

def sha(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()

# 1) release ZIP
zip_bytes = join_b64("binary-backup/release-package")
assert sha(zip_bytes) == "7e3924343a89f54eadcbea663096d4790d21625f8d5ab69d43e653adfd9546ef"
(OUT / "Kitchen_Water_Saver_CE_backup_small_2026-12-10.zip").write_bytes(zip_bytes)

# 2) final sensor STEP
sensor_xz = join_b64("binary-backup/sensor-step")
sensor_step = lzma.decompress(sensor_xz)
assert sha(sensor_step) == "0fc0e28203c56ebcc6249114bef0ef4b443f41ab8cce45e6fd12b10553eaf659"
(OUT / "3D_PCB1_OPRAVA_1_2026-12-10.step").write_bytes(sensor_step)

# 3) controller STEP - pre-final reference only
ctrl_xz = join_b64("binary-backup/controller-prefinal-step")
ctrl_step = lzma.decompress(ctrl_xz)
assert sha(ctrl_step) == "01f870229e6a5de46a98e2096076e56f540a2a15268e9586be6612f42ba44565"
(OUT / "3D_PCB2_OPRAVA_1_2026-12-10_PRE_FINAL_REFERENCE.step").write_bytes(ctrl_step)

print("Backup reconstructed and SHA-256 verified:")
for p in sorted(OUT.iterdir()):
    print(f"  {p.name}: {p.stat().st_size} bytes")