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
        print('Test login failed',up.returncode,up.stderr.decode(errors='replace')[:160])
        raise SystemExit(1)
    print('After login exits, polling only:',sample(7),flush=True)
    watch=subprocess.Popen([cli,'debug','watch-ipn','--peer-changes=false','--peer-patches=false'],
                            stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,creationflags=subprocess.CREATE_NO_WINDOW)
    try:
        states=sample(9)
        print('With a current-user subscription:',states,flush=True)
        assert watch.poll() is None and states[-5:]==['Running']*5
        assert not json.loads(run('debug','prefs').stdout)['ForceDaemon']
    finally:
        if watch.poll() is None:watch.terminate()
        watch.wait(timeout=5)
    print('After subscription closes:',sample(3))
finally:
    server.terminate()
    server.wait(timeout=5)
