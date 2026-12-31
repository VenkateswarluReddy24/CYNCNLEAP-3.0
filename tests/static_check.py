"""Small regression checks for the published sketch; not a security audit or a compile test."""
from pathlib import Path
import re
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / 'firmware/CYNCNLEAP/CYNCNLEAP.ino').read_text(encoding='utf-8')
example = (root / 'firmware/CYNCNLEAP/config.example.h').read_text()
checks = {
    'private config required': '#include "config.h"' in source,
    'config ignored': '**/config.h' in (root / '.gitignore').read_text(),
    'no example password': '#define CYNCNLEAP_AP_PASSWORD ""' in example,
    'password length enforced': 'sizeof(AP_PASSWORD) >= 13' in source,
    'no literal AP password': not re.search(r'AP_PASSWORD\s*(?:\[\])?\s*=\s*"', source),
    'no password in JSON': not re.search(r'appendJsonPair\s*\([^;]*"password"', source, re.I),
    'no password in frontend': 'wifiPass' not in source and 'w.password' not in source,
    'no unique chip ID': 'getChipId' not in source,
    'no remote restart': 'ESP.restart' not in source and 'handleRestart' not in source,
    'AP failure guarded': 'if (portalReady)' in source and 'WiFi.mode(WIFI_OFF)' in source,
    'null status guarded': 'function updateGauge(status) {\n    if (!status) return;' in source,
    'setup and loop present': 'void setup()' in source and 'void loop()' in source,
}
for name, ok in checks.items():
    print(f'{"PASS" if ok else "FAIL"}: {name}')
assert all(checks.values())
scripts = re.findall(r'<script>(.*?)</script>', source, re.S)
assert len(scripts) == 2, f'Expected two embedded scripts; found {len(scripts)}'
with tempfile.TemporaryDirectory() as directory:
    for index, script in enumerate(scripts, 1):
        path = Path(directory) / f'script{index}.js'
        path.write_text(script, encoding='utf-8')
        subprocess.run(['node', '--check', str(path)], check=True)
        print(f'PASS: embedded script {index} syntax')
print('All static checks passed. Hardware and Arduino build not tested.')
