"""Usage: python check.py scanner-executable test-factory broken-factory"""
import json
import os
import plistlib
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

scanner, factory, broken = sys.argv[1:4]
with tempfile.TemporaryDirectory() as tmp:
    common = Path(tmp) / 'Common Files'
    local = Path(tmp) / 'Local'
    root = common / 'VST3'
    user = local / { 'darwin': 'Library/Audio/Plug-Ins/VST3',
                     'linux': '.vst3' }.get(sys.platform, 'Programs/Common/VST3')
    user.mkdir(parents=True)

    def install(source, folder, name):
        bundle = folder / (name + '.vst3')
        if sys.platform == 'darwin':
            binary = bundle / 'Contents/MacOS/Fixture'
            binary.parent.mkdir(parents=True)
            (bundle / 'Contents/Info.plist').write_bytes(plistlib.dumps({
                'CFBundleExecutable': 'Fixture', 'CFBundlePackageType': 'BNDL',
                'CFBundleIdentifier': 'test.jamtaba.' + name.replace(' ', '')}))
        elif name == 'Two FX':
            relative = 'x86_64-linux/Two FX.so' if sys.platform == 'linux' else 'x86_64-win/Two FX.vst3'
            binary = bundle / 'Contents' / relative
            binary.parent.mkdir(parents=True)
        else:
            binary = bundle
        shutil.copy(source, binary)

    install(factory, root, 'Two FX')
    install(factory, user, 'User FX')
    install(broken, root, 'Broken')
    install(broken, root, 'JamTabaRevival')
    shutil.copy(broken, root / 'Legacy.dll')
    (root / 'Empty.vst3').mkdir()
    # Only Windows can redirect both system and user roots into this sandbox.
    cases = [[root, user, root]]
    if sys.platform == 'win32':
        cases.append([])
    for args in cases:
        result = subprocess.run([scanner, '--vst3-list', *args],
                                env=dict(os.environ, HOME=str(local), CommonProgramFiles=str(common),
                                         LOCALAPPDATA=str(local)),
                                check=True, stdout=subprocess.PIPE, timeout=60)
        rows = [json.loads(line[8:]) for line in result.stdout.splitlines()
                if line.startswith(b'JT-VST3 ')]
        assert len(rows)==3, rows
        by_name = {Path(row['module']).name: row for row in rows}
        assert by_name['Broken.vst3']['error']=='probe'
        for name in ('Two FX.vst3', 'User FX.vst3'):
            classes = by_name[name]['classes']
            assert [(c['classId'], c['name'], c['vendor']) for c in classes] == [
                ('01'*16, 'Echo', 'Test Vendor'), ('02'*16, 'Delay', 'Test Vendor'),
                ('03'*16, 'Keys', 'Test Vendor')]
            assert [c['instrument'] for c in classes] == [False, False, True]
print('VST3 discovery and process isolation checks passed')
