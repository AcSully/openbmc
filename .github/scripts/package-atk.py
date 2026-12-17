"""Stage only the ATK eMMC layout and the binaries in its Binary column."""
import hashlib
import shutil
import sys
from pathlib import Path

LAYOUT = Path(
    "flashlayout_obmc-phosphor-image/optee/"
    "FlashLayout_emmc_stm32mp257d-stm32mp257dak3-mx-optee.tsv"
)


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def flash_files(root):
    layout = root / LAYOUT
    files = {LAYOUT}
    partitions = set()
    for row in layout.read_text(encoding="utf-8-sig").splitlines():
        if not row.strip() or row.lstrip().startswith("#"):
            continue
        fields = row.split("\t")
        if len(fields) < 7 or not fields[6].strip():
            raise ValueError(f"Malformed row in {layout}: {row}")
        binary = fields[6].strip()
        if binary == "none":
            continue
        rel = Path(binary)
        if rel.anchor or ".." in rel.parts or "\\" in binary:
            raise ValueError(f"Invalid binary path: {binary}")
        path = root / rel
        if not path.is_file() or not path.stat().st_size:
            raise ValueError(f"Missing or empty binary: {path}")
        files.add(rel)
        partitions.add(fields[2])
    if not {"bootfs", "rootfs"} <= partitions:
        raise ValueError(f"Missing bootfs or rootfs in {layout}")
    return files


def package(source, output):
    required = flash_files(source)
    output.mkdir(parents=True, exist_ok=False)
    for rel in sorted(required):
        target = output / rel
        target.parent.mkdir(parents=True, exist_ok=True)
        # Materialize Yocto symlinks under the exact names used by the TSV.
        shutil.copyfile(source / rel, target)
        if digest(source / rel) != digest(target):
            raise ValueError(f"Checksum mismatch: {rel}")
        print(rel.as_posix())
    if flash_files(output) != required:
        raise ValueError("Flash layout changed during packaging")
    print(f"Verified {len(required)} eMMC files")


if __name__ == "__main__":
    package(Path(sys.argv[1]), Path(sys.argv[2]))
