"""Build a USB-only ESP32-DAP release from source in a new directory."""
import hashlib
import json
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile

ROOT = Path(__file__).resolve().parents[1]
FLASH_FILES = {
    "0x0": "bootloader/bootloader.bin",
    "0x8000": "partition_table/partition-table.bin",
    "0x10000": "esp32_dap.bin",
}


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def clean_build(src):
    for folder in ("app", "board", "config", "driver", "main"):
        shutil.copytree(ROOT / folder, src / folder)
    for name in ("CMakeLists.txt", "dependencies.lock", "partitions-16MiB.csv",
                 "sdkconfig.defaults", "version.txt"):
        shutil.copyfile(ROOT / name, src / name)
    subprocess.run(["idf.py", "build"], cwd=src, check=True)
    if digest(src / "dependencies.lock") != digest(ROOT / "dependencies.lock"):
        raise SystemExit("Build changed dependencies.lock. Review dependencies first.")


def package_firmware(build, out, version):
    config = json.loads((build / "config/sdkconfig.json").read_text())
    args = json.loads((build / "flasher_args.json").read_text())
    if (config["DAP_ENABLE_WIFI"] is not False or config.get("DAP_AP_PASSWORD")
            or not config["SPIRAM_MODE_OCT"] or args["flash_files"] != FLASH_FILES
            or args["extra_esptool_args"]["chip"] != "esp32s3"
            or args["flash_settings"]["flash_size"] != "16MB"):
        raise SystemExit("Expected the USB-only ESP32-S3 16 MiB release configuration.")

    out.mkdir()
    inputs = []
    for address, name in FLASH_FILES.items():
        shutil.copyfile(build / name, out / Path(name).name)
        inputs.extend([address, name])
    app = (out / "esp32_dap.bin").read_bytes()
    # ESP-IDF app descriptor starts after the 24-byte image and 8-byte segment headers.
    if (app[48:80].rstrip(b"\0") != version.encode()
            or app[80:112].rstrip(b"\0") != b"esp32_dap"
            or b"Wi-Fi disabled" not in app):
        raise SystemExit("Unexpected application name, version or wireless mode.")

    merged = out / "esp32_dap_merged.bin"
    subprocess.run([sys.executable, "-m", "esptool", "--chip", "esp32s3",
                    "merge_bin", "-o", str(merged), *args["write_flash_args"],
                    *inputs], cwd=build, check=True)
    data = merged.read_bytes()
    for address, name in FLASH_FILES.items():
        offset = int(address, 16)
        if not data.startswith((build / name).read_bytes(), offset):
            raise SystemExit(f"Image mismatch at {address}")
    if data[0x9000:0x10000] != b"\xff" * 0x7000 or len(data) != 0x10000 + len(app):
        raise SystemExit("Unexpected data in merged image.")


def copy_notices(src, package):
    for name in ("LICENSE", "THIRD_PARTY_NOTICES.md", "dependencies.lock", "version.txt",
                 "CHANGELOG.md", "SECURITY.md"):
        shutil.copyfile(ROOT / name, package / name)
    shutil.copyfile(ROOT / "docs/FLASH.md", package / "FLASH.md")
    dest = package / "licenses"
    shutil.copytree(ROOT / "licenses", dest)
    project = json.loads((src / "build/project_description.json").read_text())
    idf = Path(project["idf_path"])
    toolchain = Path(project["c_compiler"]).resolve().parents[1] / "share/licenses"
    sources = [
        (idf, "esp-idf", ["LICENSE", "components/freertos/FreeRTOS-Kernel/LICENSE.md",
                         "components/newlib/COPYING.picolibc", "components/newlib/COPYING.NEWLIB",
                         "components/mbedtls/mbedtls/LICENSE", "components/esp_phy/lib/LICENSE"]),
        (src / "managed_components", "components", ["espressif__tinyusb/LICENSE",
         "espressif__mdns/LICENSE", "igrr__rfc2217-server/LICENSE.txt"]),
        (toolchain, "toolchain", ["gcc/COPYING.RUNTIME", "gcc/COPYING3"]),
    ]
    for base, folder, paths in sources:
        for path in paths:
            target = dest / folder / path
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(base / path, target)
            for notice in (base / path).parent.glob("NOTICE*"):
                if notice.is_file():
                    shutil.copyfile(notice, target.parent / notice.name)


def main():
    version = (ROOT / "version.txt").read_text().strip()
    if not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", version):
        raise SystemExit("Expected version.txt in X.Y.Z format.")
    if not shutil.which("idf.py"):
        raise SystemExit("Activate ESP-IDF v5.5.4 before packaging.")
    with tempfile.TemporaryDirectory(prefix="esp32-dap-") as temp:
        src = Path(temp) / "src"
        clean_build(src)
        package = Path(temp) / f"ESP32-DAP-v{version}-usb"
        package.mkdir()
        package_firmware(src / "build", package / "firmware", version)
        copy_notices(src, package)
        checksums = "".join(f"{digest(p)}  {p.relative_to(package).as_posix()}\n"
                            for p in sorted(package.rglob("*")) if p.is_file())
        (package / "SHA256SUMS").write_bytes(checksums.encode())
        archive = ROOT / "dist" / (package.name + ".zip")
        archive.parent.mkdir(exist_ok=True)
        with ZipFile(archive, "w", ZIP_DEFLATED) as z:
            for path in sorted(package.rglob("*")):
                if path.is_file():
                    z.write(path, path.relative_to(package.parent))
        archive.with_suffix(".zip.sha256").write_bytes(
            f"{digest(archive)}  {archive.name}\n".encode())
        print(archive)


if __name__ == "__main__":
    main()
