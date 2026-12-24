# SPDX-License-Identifier: GPL-2.0-or-later

"""Stage the OpenSSL 3 library names expected by Qt's Android TLS backend."""

import argparse
from pathlib import Path

try:
    import lief
except ImportError as error:
    raise SystemExit("Install LIEF 0.17.1 in the Python environment used by CMake.") from error


OPENSSL_NAMES = {"libcrypto.so": "libcrypto_3.so", "libssl.so": "libssl_3.so"}


def package_library(source, output_directory):
    library = lief.ELF.parse(source)
    if library is None or library.header.machine_type != lief.ELF.ARCH.AARCH64:
        raise ValueError(f"Expected an AArch64 shared library: {source}")

    renamed = False
    for entry in library.dynamic_entries:
        if entry.tag in (lief.ELF.DynamicEntry.TAG.NEEDED, lief.ELF.DynamicEntry.TAG.SONAME):
            if entry.name in OPENSSL_NAMES:
                entry.name = OPENSSL_NAMES[entry.name]
                renamed = True

    # Android also matches the library filenames in ELF symbol-version requirements.
    for requirement in library.symbols_version_requirement:
        if requirement.name in OPENSSL_NAMES:
            requirement.name = OPENSSL_NAMES[requirement.name]
            renamed = True

    if not renamed:
        return source

    destination = output_directory / OPENSSL_NAMES.get(source.name, source.name)
    library.write(destination)
    return destination


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output_directory", type=Path)
    parser.add_argument("libraries", type=Path, nargs="*")
    args = parser.parse_args()

    missing = OPENSSL_NAMES.keys() - {library.name for library in args.libraries}
    if missing:
        parser.error(f"IWC_ANDROID_PACKAGE_LIBRARIES must include {', '.join(sorted(missing))}")

    args.output_directory.mkdir(parents=True, exist_ok=True)
    packaged = [package_library(source, args.output_directory) for source in args.libraries]
    print(";".join(library.as_posix() for library in packaged))


if __name__ == "__main__":
    main()
