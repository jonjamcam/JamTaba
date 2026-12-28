"""Usage: python check.py scanner-executable test-factory broken-factory"""
import json
import os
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
    user = local / 'Programs/Common/VST3'
    user.mkdir(parents=True)
    binary = root / 'Two FX.vst3/Contents/x86_64-win/Two FX.vst3'
    binary.parent.mkdir(parents=True)
    shutil.copy(factory, binary)
    shutil.copy(factory, user / 'User FX.vst3')
    shutil.copy(broken, root / 'Broken.vst3')
    shutil.copy(broken, root / 'JamTabaRevival.vst3')
    shutil.copy(broken, root / 'Legacy.dll')
    (root / 'Empty.vst3').mkdir()
    for args in ([], [root, user, root]):
        result = subprocess.run([scanner, '--vst3-list', *args],
                                env=dict(os.environ, CommonProgramFiles=str(common),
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
                ('01'*16, 'Echo', 'Test Vendor'), ('02'*16, 'Delay', 'Test Vendor')]
print('VST3 discovery and process isolation checks passed')
