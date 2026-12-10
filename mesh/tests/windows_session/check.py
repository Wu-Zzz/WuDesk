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
    gui = os.getenv('WUDESK_SESSION_UI') == '1'
    if gui:
        import ctypes
        sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
        from windows_login_ui import RapidOCR, find_button, click, key, win32gui, win32con
        ctypes.windll.user32.SetProcessDPIAware()
        ocr=RapidOCR()
        watch=subprocess.Popen([cli.with_name('WuDesk.exe')])
        for _ in range(45):
            window=win32gui.FindWindow(None,'WuDesk')
            if window and win32gui.IsWindowVisible(window):break
            time.sleep(1)
        else:
            raise RuntimeError('No WuDesk window')
        win32gui.ShowWindow(window,win32con.SW_RESTORE)
        win32gui.SetForegroundWindow(window)
        time.sleep(3)
        for _ in range(3):
            key(win32con.VK_ESCAPE)
            time.sleep(0.5)
        startup = sample(4)
        assert startup[-2:] == ['Running']*2, 'Profile did not recover until opening the device panel'
        print('Bundled network profile active before opening the device panel.', flush=True)
        point=find_button(ocr,window,False)
        assert point, 'Device button missing'
        click(point)
    else:
        watch=subprocess.Popen([cli.with_name('session-test.exe')],stdout=subprocess.PIPE)
        assert watch.stdout.readline().strip()==b'ready', f'subscription startup failed: {watch.wait(timeout=3)}'
    try:
        states=sample(9)
        print('With a current-user subscription:',states,flush=True)
        assert watch.poll() is None and states[-5:]==['Running']*5
        if gui:
            from windows_login_ui import ImageGrab, np
            image=ImageGrab.grab(win32gui.GetWindowRect(window)).convert("RGB")
            rows,_=ocr(np.array(image)[:,:,::-1].copy())
            labels="".join(row[1] for row in rows or []).replace(" ","")
            assert '已连接' in labels and '台设备' in labels and '在线' in labels, 'Missing connected device summary'
            print('Packaged WuDesk showed connected on a one-device network.')
            def read_window():
                bounds=win32gui.GetWindowRect(window)
                image=ImageGrab.grab(bounds).convert('RGB')
                items,_=ocr(np.array(image)[:,:,::-1].copy())
                return [(label.replace(' ','').lower(),(bounds[0]+round(sum(x for x,_ in box)/4),
                         bounds[1]+round(sum(y for _,y in box)/4))) for box,label,_ in items or []]
            def press_label(name):
                matches=[point for text,point in read_window() if name in text]
                assert matches, 'Missing control: '+name
                click(matches[0])
                time.sleep(1)
            press_label('关闭')
            assert not any('台设备' in text or '刷新' in text for text,_ in read_window()), 'Panel did not close'
            assert sample(7)==['Running']*7, 'Closing the panel dropped the current profile'
            print('Session remained running for 14 seconds with the device panel closed.')
            press_label('ip连接')
            press_label('切换ip')
            ip=next(v for v in json.loads(run('status','--json').stdout)['TailscaleIPs'] if ':' not in v)
            choices=read_window()
            assert not any('169.254.' in text for text,_ in choices)
            rows=[pt for text,pt in choices if 'tailscale' in text and ip in text]
            assert rows, 'System tunnel was not labeled in the IP menu'
            click(rows[0])
            time.sleep(1)
            assert any(ip in text for text,_ in read_window()), 'Selected IP not displayed'
            assert sample(2)==['Running']*2
            print('Selected the real tunnel address from the IP menu, session remained running.')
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
