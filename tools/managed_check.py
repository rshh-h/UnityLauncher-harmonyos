"""Read managed Windows game assemblies locally or via hdc. Never load the game."""
import argparse
import base64
import hashlib
import json
from pathlib import Path
import shlex
import subprocess

from dncil.cil.body import CilMethodBody
from dncil.cil.body.reader import CilMethodBodyReaderBytes
from dnfile import dnPE


def read_dll(path, device):
    if not device:
        return path.read_bytes()
    # hdc shell is text-oriented. Keep the assembly in RAM and verify the transfer.
    source = shlex.quote(str(path))
    result = subprocess.run(
        ["hdc", "shell", f"sha256sum {source} && base64 < {source}"],
        check=True, stdout=subprocess.PIPE, timeout=90,
    )
    digest, _, encoded = result.stdout.partition(b"\n")
    data = base64.b64decode(b"".join(encoded.split()), validate=True)
    if not data or hashlib.sha256(data).hexdigest().encode() != digest.split()[0]:
        raise ValueError(f"{path.name} 校验失败")
    return data


def inspect_assembly(name, data):
    pe = dnPE(data=data, clr_lazy_load=True)
    try:
        if not pe.net or not pe.net.mdtables.MethodDef:
            raise ValueError(f"{name} 没有托管方法表")
        tables = pe.net.mdtables
        reader = CilMethodBodyReaderBytes(data)
        count = 0
        size = 0
        for method in tables.MethodDef:
            if not method.Rva or not method.ImplFlags.miIL:
                continue
            reader.seek(pe.get_offset_from_rva(method.Rva))
            body = CilMethodBody(reader)
            if body.code_size:
                count += 1
                size += body.code_size
        return {
            "file": name,
            "sha256": hashlib.sha256(data).hexdigest(),
            "bytes": len(data),
            "il_only": pe.net.Flags.CLR_ILONLY,
            "requires_32bit": pe.net.Flags.CLR_32BITREQUIRED,
            "method_definitions": len(tables.MethodDef),
            "nonempty_il_bodies": count,
            "il_bytes": size,
            "native_imports": sorted({str(row.ImportScope.row.Name) for row in tables.ImplMap or []}),
        }
    finally:
        pe.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--hdc", action="store_true", help="读取唯一连接的鸿蒙设备上的指定文件")
    parser.add_argument("dll", nargs="+", type=Path)
    args = parser.parse_args()
    for path in args.dll:
        report = inspect_assembly(path.name, read_dll(path, args.hdc))
        print(json.dumps(report, ensure_ascii=False), flush=True)


if __name__ == "__main__":
    main()
