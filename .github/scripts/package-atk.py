"""Stage a portable ATK deployment and verify the standalone eMMC archive."""
import hashlib
import re
import shutil
import sys
import tarfile
import tempfile
from pathlib import Path

PACKAGE = "atk-stm32mp257d-emmc-flash.tar.xz"


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def flash_files(root):
    layouts = sorted(root.glob("flashlayout_obmc-phosphor-image/**/FlashLayout_emmc_*.tsv"))
    if not layouts:
        raise ValueError("No eMMC flash layout found")
    files = set()
    for layout in layouts:
        files.add(layout.relative_to(root))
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


def package(source, output, commit):
    required = flash_files(source)
    output.mkdir(parents=True, exist_ok=False)
    # Prefer stable Yocto aliases over timestamped files, including kernel images.
    paths = [p for p in source.rglob("*") if not p.is_dir()]
    stable = {str(p) for p in paths}
    aliases = {p.resolve(strict=True) for p in paths if p.is_symlink()}
    for path in paths:
        rel = path.relative_to(source)
        if rel.as_posix() in {PACKAGE, "ci-build-info.txt", "SHA256SUMS"}:
            continue
        if rel not in required and re.search(r"-\d{14}(?=\.|$)", path.name):
            if path.resolve() in aliases or re.sub(r"-\d{14}(?=\.|$)", "", str(path)) in stable:
                continue
        target = output / rel
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(path, target)

    archive = output / PACKAGE
    with tarfile.open(archive, "w:xz", preset=2) as tar:
        for rel in sorted(required):
            tar.add(output / rel, arcname=rel.as_posix(), recursive=False)

    with tempfile.TemporaryDirectory() as temp, tarfile.open(archive) as tar:
        members = tar.getmembers()
        if any(not m.isfile() for m in members) or len(members) != len(required):
            raise ValueError("Unexpected links or duplicate entries in flash archive")
        tar.extractall(temp, filter="data")
        if flash_files(Path(temp)) != required:
            raise ValueError("Flash layout changed during packaging")
        for rel in required:
            if digest(Path(temp) / rel) != digest(output / rel):
                raise ValueError(f"Archive checksum mismatch: {rel}")

    (output / "ci-build-info.txt").write_text(
        f"commit={commit}\nmachine=atk-stm32mp257d\nimage=obmc-phosphor-image\n"
        f"flash_package={PACKAGE}\n", encoding="utf-8", newline="\n")
    with (output / "SHA256SUMS").open("w", encoding="utf-8", newline="\n") as sums:
        for path in sorted(output.rglob("*")):
            if path.is_file() and path != output / "SHA256SUMS":
                print(f"{digest(path)}  {path.relative_to(output).as_posix()}", file=sums)
    print(f"Verified {len(required)} files in {archive}")


if __name__ == "__main__":
    package(Path(sys.argv[1]), Path(sys.argv[2]), sys.argv[3])
