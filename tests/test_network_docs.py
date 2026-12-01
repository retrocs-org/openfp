# SPDX-License-Identifier: MIT
"""Run marked networking examples against the actual server and replay tool."""
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import time

root, server, match = map(lambda s: Path(s).resolve(), sys.argv[1:])
doc = (root / 'docs/NETWORK.md').read_text()
header = (root / 'src/common/net.h').read_text()
protocol = int(re.search(r'^#define NET_PROTOCOL\s+(\d+)', header, re.M)[1])
oldest = int(re.search(r'^#define NET_PROTOCOL_OLDEST\s+(\d+)', header, re.M)[1])
assert f'current wire protocol is {protocol}; the oldest supported protocol is {oldest}.' in doc
examples = dict(re.findall(r'<!-- network-smoke: ([\w-]+) -->\s*```sh\n(.*?)```', doc, re.S))
assert set(examples) == {'private-check', 'private-run', 'versions', 'replay'}
with tempfile.TemporaryDirectory(prefix='ofp-network-docs-') as folder:
    work = Path(folder)
    (work / 'build-server').mkdir()
    for name, binary in [('ofp_server', server), ('ofp_match', match)]:
        (work / 'build-server' / name).symlink_to(binary)
    def run(name):
        result = subprocess.run(['sh', '-eu', '-c', examples[name]], cwd=work,
                                capture_output=True, text=True, timeout=20)
        assert result.returncode == 0, (name, result.stdout, result.stderr)
        assert 'unknown setting' not in result.stderr, result.stderr
        return result.stdout + result.stderr
    checked = run('private-check')
    assert 'afk_lobby      180 s' in checked and 'afk_match      0 s' in checked
    version = run('versions')
    assert f'network protocol {protocol} (oldest {oldest})' in version
    # Only the runtime's port differs, to allow parallel CI jobs; all documented
    # flags, settings and the actual startup command are exercised unchanged.
    config = work / 'server-private.cfg'
    config.write_text(config.read_text().replace('port = 29870', 'port = 0'))
    log_path = work / 'server-output.log'
    with log_path.open('w') as output:
        proc = subprocess.Popen(['sh', '-eu', '-c', 'exec ' + examples['private-run'].strip()],
                                cwd=work, stdin=subprocess.PIPE, stdout=output,
                                stderr=subprocess.STDOUT, text=True)
        try:
            deadline = time.monotonic() + 10
            while time.monotonic() < deadline:
                if 'listening on UDP port' in log_path.read_text() or proc.poll() is not None:
                    break
                time.sleep(.02)
            assert proc.poll() is None and 'listening on UDP port' in log_path.read_text()
            proc.stdin.write('status\nhealth\n'); proc.stdin.flush()
            proc.terminate()
            proc.communicate(timeout=5)
            log = log_path.read_text()
            assert proc.returncode == 0, (proc.returncode, log)
            assert 'unknown setting' not in log
        finally:
            if proc.poll() is None:
                proc.kill(); proc.communicate()
    run('replay')
    assert (work / 'network-smoke.ofprep').is_file()
print('Network docs: protocols, private configuration/startup, versions and replay commands passed')
