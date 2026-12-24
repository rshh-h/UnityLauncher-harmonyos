"""Prepare a local debug build from installed Unity Android support modules."""
import argparse
import hashlib
from pathlib import Path
import re
import shutil

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'launcher/entry/src/main/resources/rawfile/players'


def stage(version, android, mono_profile=None):
    if not re.fullmatch(r'\d+\.\d+\.\d+[abfp]\d+', version):
        raise ValueError('需要完整 Unity 版本')
    base = android / 'Variations/il2cpp'
    engine = (base / 'Release/Libs/arm64-v8a/libunity.so').read_bytes()
    if (engine[:5] != b'\x7fELF\x02' or engine[18:20] != b'\xb7\0'
            or (version.encode() + b'\0') not in engine):
        raise ValueError(f'{version} 的版本字符串或 ARM64 架构不符')
    managed = base / 'Managed'
    modules = sorted(managed.glob('UnityEngine*.dll'))
    if not (managed / 'UnityEngine.CoreModule.dll').is_file():
        raise ValueError('缺少 UnityEngine.CoreModule.dll')
    resources = android / 'Data/Resources/unity default resources'
    if not resources.is_file():
        resources = android / 'Data/unity default resources'  # Unity 2017
    if not resources.is_file():
        raise ValueError('缺少 unity default resources')
    if version.startswith(('2017.4.', '2019.4.')) and mono_profile is None:
        raise ValueError('旧版核心库与运行时不兼容，请用 --mono-profile 指定配套的 4.x 类库目录')
    profile = mono_profile or android / 'unityjit-linux'
    if mono_profile is None and not (profile / 'mscorlib.dll').is_file():
        profile = android / 'unityjit'
    if not (profile / 'mscorlib.dll').is_file():
        raise ValueError('缺少 Mono 基础类库，请先运行 player-bcl 或指定 --mono-profile')
    path = OUT / version
    path.mkdir(parents=True, exist_ok=True)
    if set(p.name for p in path.glob('*.dll')) - set(p.name for p in modules):
        raise ValueError(f'发现遗留模块，请核查 {path}')
    for src in modules:
        shutil.copyfile(src, path / src.name)
    (path / 'libunity.so').write_bytes(engine)
    shutil.copyfile(resources, path / 'unity default resources')
    bcl = path / 'Bcl'
    bcl.mkdir(exist_ok=True)
    # The runtime's mscorlib can change without a change of the Unity player.
    stamp = 'core-' + hashlib.sha256((profile / 'mscorlib.dll').read_bytes()).hexdigest()
    for old in bcl.glob('core-*'):
        old.unlink()
    for src in profile.glob('*.dll'):
        if src.stem in ('mscorlib', 'netstandard', 'System') or src.stem.startswith(('System.', 'Mono.', 'Microsoft.')):
            shutil.copyfile(src, bcl / src.name)
    (bcl / stamp).write_text(stamp)
    print(version, len(modules), 'modules, libunity SHA-256', hashlib.sha256(engine).hexdigest())


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('version')
    parser.add_argument('android_player', type=Path)
    parser.add_argument('--mono-profile', type=Path, help='与 HAP 中 ARM64 Mono 配套的 4.x 类库目录')
    args = parser.parse_args()
    stage(args.version, args.android_player, args.mono_profile)
