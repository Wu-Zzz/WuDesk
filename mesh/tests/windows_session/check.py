"""Regression test on a disposable Windows desktop with an isolated tailnet."""
import json, os, subprocess, sys, time
from pathlib import Path
if os.getenv("RUNNER_ENVIRONMENT") != "github-hosted" or os.name != "nt":
    raise SystemExit("Requires an isolated Windows runner")
cli = Path(sys.argv[1]) / 'mesh-cli.exe'
def run(*args):
    return subprocess.run([cli, *args], capture_output=True, timeout=40)
def sample(n):
    result=[]
    for _ in range(n):
        time.sleep(2)
        p=run('status','--json')
        result.append(json.loads(p.stdout)['BackendState'] if p.stdout else 'unavailable')
    return result
server = subprocess.Popen([Path('control.exe').resolve()], stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
try:
    time.sleep(2)
    assert server.poll() is None
    up=run('up','--login-server=http://127.0.0.1:17981','--accept-dns=false','--timeout=30s')
    if up.returncode:
        print('Test login failed',up.returncode, 'timeout' in up.stderr.decode(errors='replace'))
        raise SystemExit(1)
    baseline=sample(7)
    print('After login exits, polling only:',baseline,flush=True)
    assert all(state in ('Starting','NoState') for state in baseline[-5:])
    watch=subprocess.Popen([cli.with_name('session-test.exe')],stdout=subprocess.PIPE)
    assert watch.stdout.readline().strip()==b'ready', f'subscription startup failed: {watch.wait(timeout=3)}'
    try:
        states=sample(9)
        print('With a current-user subscription:',states,flush=True)
        assert watch.poll() is None and states[-5:]==['Running']*5
        # Tailscale omits ForceDaemon when false.
        assert not json.loads(run('debug','prefs').stdout).get('ForceDaemon',False)
    finally:
        if watch.poll() is None:watch.terminate()
        watch.wait(timeout=5)
    closed=sample(3)
    print('After subscription closes:',closed)
    assert closed[-1] in ('Starting','NoState')
finally:
    server.terminate()
    server.wait(timeout=5)
