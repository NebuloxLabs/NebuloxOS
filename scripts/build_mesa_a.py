"""Build only Mesa in the isolated Variant A directory. No online dependencies."""
import os
import re
import shutil
import subprocess
import sys
import tarfile
from pathlib import Path

WORK = Path(__file__).resolve().parents[1]
SDK = WORK / "sdk"
INPUTS = WORK / "inputs"
EVIDENCE = WORK / "evidence"
MESA = WORK / "src" / "mesa-20.1.0-rc3"
BUILD = WORK / "mesa-build"
PREFIX = WORK / "mesa-install"
PORTS = SDK / "portlibs" / "switch"
HOST = WORK / "host-tools"
MSYS = SDK / "msys2" / "usr" / "bin"
CROSS = SDK / "devkitA64" / "bin"
PY_TOOLS = HOST / "python"
PKGCONFIG = WORK / "mesa-pkgconfig"
PATCHES = ("switch-mesa-20.1.0-5.patch", "gl_XML.py.patch", "glX_XML.py.patch")
PYTHON = Path(sys.executable)

env = os.environ.copy()
for key in ("CC", "CXX", "AR", "AS", "LD", "CFLAGS", "CPPFLAGS", "CXXFLAGS",
            "LDFLAGS", "CPATH", "C_INCLUDE_PATH", "CPLUS_INCLUDE_PATH", "LIBRARY_PATH",
            "PKG_CONFIG_PATH", "BASH_ENV", "ENV", "PYTHONHOME", "PYTHONPATH",
            "GCC_EXEC_PREFIX", "COMPILER_PATH", "CMAKE_PREFIX_PATH", "CMAKE_TOOLCHAIN_FILE"):
    env.pop(key, None)
windows = Path(os.environ["SystemRoot"])
path = [HOST / "usr" / "bin", PY_TOOLS / "bin",
        CROSS, SDK / "tools" / "bin", MSYS, PYTHON.parent, windows / "System32", windows]
env.update(PATH=os.pathsep.join(map(str, path)), DEVKITPRO=SDK.as_posix(),
           DEVKITA64=(SDK / "devkitA64").as_posix(), PKG_CONFIG_LIBDIR=str(PKGCONFIG),
           BISON_PKGDATADIR=(HOST / "usr" / "share" / "bison").as_posix(),
           TMP=str(WORK / "temp"), TEMP=str(WORK / "temp"), LC_ALL="C", TZ="UTC",
           PYTHONNOUSERSITE="1", PYTHONDONTWRITEBYTECODE="1",
           PYTHONPATH=str(PY_TOOLS), SOURCE_DATE_EPOCH="1785513600")


def run(args, cwd=WORK, **kwargs):
    args = list(map(str, args))
    print(">", subprocess.list2cmdline(args), flush=True)
    subprocess.run(args, cwd=cwd, env=env, check=True, **kwargs)


def apply_patch(name):
    command = [MSYS / "patch.exe", "--batch", "--forward", "--fuzz=0", "-p1"]
    for mode in ([*command, "--dry-run"], command):
        with (INPUTS / name).open("rb") as patch:
            run(mode, cwd=MESA, stdin=patch)


def prepare():
    if MESA.exists() or HOST.exists():
        raise SystemExit("Preparation requires a fresh working tree.")
    HOST.mkdir()
    with tarfile.open(INPUTS / "mesa-20.1.0-rc3.tar.xz") as source:
        source.extractall(MESA.parent, filter="data")
    for patch in PATCHES:
        apply_patch(patch)
    for package in ("bison-3.8.2-5-x86_64.pkg.tar.zst", "flex-2.6.4-4-x86_64.pkg.tar.zst"):
        run([windows / "System32" / "tar.exe", "-xf", INPUTS / package, "-C", HOST])
    wheels = sorted(INPUTS.glob("*.whl"))
    if len(wheels) != 5:
        raise SystemExit("Expected the five pinned local wheels.")
    pip_env = {**env, "PIP_CONFIG_FILE": os.devnull, "PYTHONPATH": ""}
    command = [PYTHON, "-m", "pip", "--isolated", "install", "--no-index",
               "--no-deps", "--no-compile", "--no-cache-dir", "--disable-pip-version-check",
               "--target", PY_TOOLS, *wheels]
    print(">", subprocess.list2cmdline(list(map(str, command))), flush=True)
    subprocess.run(list(map(str, command)), cwd=WORK, env=pip_env, check=True)
    # The historical Meson file imports distutils on Python 3.13.
    (PY_TOOLS / "sitecustomize.py").write_text("import setuptools\n", encoding="ascii")
    PKGCONFIG.mkdir()
    for entry in (PORTS / "lib" / "pkgconfig").glob("*.pc"):
        config = entry.read_text(encoding="utf-8")
        config = config.replace("$(DEVKITPRO)", SDK.as_posix()).replace(
            "/opt/devkitpro", SDK.as_posix())
        config = re.sub(r"""(-[IL])(\$\{[^}]+\}(?:/[^\s"']*)?)""", r'\1"\2"', config)
        (PKGCONFIG / entry.name).write_text(config, encoding="utf-8")
    compile_args = [
        "-D__SWITCH__", "-I" + (PORTS / "include").as_posix(), "-isystem",
        (SDK / "libnx" / "include").as_posix(), "-march=armv8-a+crc+crypto",
        "-mtune=cortex-a57", "-mtp=soft", "-fPIC", "-ftls-model=local-exec",
        "-O2", "-ffunction-sections", "-fdata-sections",
    ]
    link_args = ["-L" + (SDK / "libnx" / "lib").as_posix(),
                 "-L" + (PORTS / "lib").as_posix(), "-lnx"]
    config = f"""[binaries]
c = '{(CROSS / "aarch64-none-elf-gcc.exe").as_posix()}'
cpp = '{(CROSS / "aarch64-none-elf-g++.exe").as_posix()}'
ar = '{(CROSS / "aarch64-none-elf-gcc-ar.exe").as_posix()}'
strip = '{(CROSS / "aarch64-none-elf-strip.exe").as_posix()}'
pkg-config = '{(MSYS / "pkg-config.exe").as_posix()}'
python = '{PYTHON.as_posix()}'

[host_machine]
system = 'horizon'
cpu_family = 'aarch64'
cpu = 'cortex-a57'
endian = 'little'

[built-in options]
c_args = {compile_args!r}
cpp_args = {compile_args!r}
c_link_args = {link_args!r}
cpp_link_args = {link_args!r}
"""
    (EVIDENCE / "mesa-cross.ini").write_text(config, encoding="utf-8")
    run([CROSS / "aarch64-none-elf-gcc.exe", "--version"])
    run([MSYS / "pkg-config.exe", "--cflags", "--libs", "libdrm_nouveau"])
    run([HOST / "usr" / "bin" / "bison.exe", "--version"])
    run([HOST / "usr" / "bin" / "flex.exe", "--version"])


def configure():
    run([PYTHON, "-m", "mesonbuild.mesonmain", "setup", BUILD, MESA,
         "--cross-file", EVIDENCE / "mesa-cross.ini", "--buildtype=plain",
         "--default-library=static", "--prefix", PREFIX, "--libdir", "lib",
         "--wrap-mode=nodownload", "-Db_ndebug=true"])


def build():
    ninja = PY_TOOLS / "bin" / "ninja.exe"
    run([ninja, "-j", "6", "-C", BUILD])
    run([ninja, "-C", BUILD, "install"])


def finalize_metadata():
    egl = PREFIX / "lib" / "pkgconfig" / "egl.pc"
    contents = egl.read_text(encoding="utf-8")
    if len(re.findall(r"(?<!\S)-lEGL(?!\S)", contents)) != 1 or "-ldrm_nouveau" in contents:
        raise SystemExit("Unexpected egl.pc format.")
    egl.write_text(re.sub(r"(?<!\S)-lEGL(?!\S)", "-lEGL -ldrm_nouveau", contents),
                   encoding="utf-8")
    cmake = PREFIX / "lib" / "cmake" / "OpenGL" / "OpenGLConfig.cmake"
    cmake.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(INPUTS / cmake.name, cmake)


def main():
    for step in sys.argv[1:]:
        if step == "prepare":
            prepare()
        elif step == "configure":
            configure()
        elif step == "compat":
            apply_patch("mesa-newlib-timespec.patch")
        elif step == "build":
            build()
        elif step == "metadata":
            finalize_metadata()
        else:
            raise SystemExit(f"Unknown build step: {step}")


if __name__ == "__main__":
    main()
