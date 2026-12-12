"""Run only in an isolated hosted Windows job. No real user profiles or login."""
import ctypes,io,json,os,re,subprocess,time,zipfile,shutil
from pathlib import Path
import win32gui,win32con,win32api,win32clipboard
from PIL import Image
assert os.environ.get('RUNNER_ENVIRONMENT')=='github-hosted' and os.name=='nt'
here=Path(__file__).resolve().parent
sdk=Path(os.environ['ANDROID_HOME'])
bt=sdk/'build-tools/35.0.0'
android=sdk/'platforms/android-35/android.jar'
def run(*args,timeout=120):
    p=subprocess.run(list(map(str,args)),capture_output=True,timeout=timeout)
    if p.returncode: raise RuntimeError(f'{Path(args[0]).name} failed: {(p.stderr+p.stdout).decode(errors="replace")[:490]}')
    return p.stdout.decode(errors='replace')
def adb(*args):return run('adb',*args,timeout=200)
def until(check,limit=60):
    end=time.monotonic()+limit
    while time.monotonic()<end:
        v=check()
        if v:return v
        time.sleep(1)
    raise RuntimeError('No response: '+check.__name__)
def key(k):
    win32api.keybd_event(k,0,0,0)
    win32api.keybd_event(k,0,win32con.KEYEVENTF_KEYUP,0)
def click(x,y):
    win32api.SetCursorPos((x,y));time.sleep(.3)
    win32api.mouse_event(2,0,0,0,0);time.sleep(.12);win32api.mouse_event(4,0,0,0,0)
def copy_test_field(win,y):
    win32clipboard.OpenClipboard()
    try:win32clipboard.EmptyClipboard()
    finally:win32clipboard.CloseClipboard()
    left,top=win32gui.ClientToScreen(win,(0,0))
    _,_,width,height=win32gui.GetClientRect(win)
    scale=ctypes.windll.user32.GetDpiForWindow(win)/96
    click(left+round(width/2-44*scale),top+round(y*scale))
    time.sleep(.7)
    win32clipboard.OpenClipboard()
    try:return win32clipboard.GetClipboardData(13) if win32clipboard.IsClipboardFormatAvailable(13) else ''
    finally:
        win32clipboard.EmptyClipboard()
        win32clipboard.CloseClipboard()
def get_local_test_code():
    win=until(lambda:win32gui.FindWindow(None,'WuDesk'))
    time.sleep(5)
    win=win32gui.FindWindow(None,'WuDesk')
    win32gui.ShowWindow(win,win32con.SW_RESTORE)
    win32gui.SetForegroundWindow(win)
    for _ in range(4):key(27);time.sleep(.4)
    print('Checking the disposable Windows IP and copy buttons', win32gui.GetClientRect(win),flush=True)
    for top in [0,28,32,0,28,40,12]:
        addr=copy_test_field(win,top+150)
        if ':52888' in addr or re.fullmatch(r'\d+\.\d+\.\d+\.\d+',addr):
            code=copy_test_field(win,top+218)
            if code and 6<=len(code.strip())<=10 and code!=addr and code.strip().isalnum():return code.strip()
    raise RuntimeError('IP mode copy control not ready')
def adb_frame():
    frame=Image.open(io.BytesIO(subprocess.check_output(['adb','exec-out','screencap','-p'],timeout=50))).convert('RGB')
    return frame
def has_color(img,blue):
    pixels=list(img.resize((48,48)).getdata())
    return sum(1 for r,g,b in pixels if (b>150 and r<90 and g<125 if blue else g>148 and r<120 and b<135))>125
def verify_touch():
    import tkinter as tk
    window=tk.Tk()
    window.attributes('-fullscreen',True)
    window.attributes('-topmost',True)
    window.configure(bg='#1646dc')
    hits=[]
    def changed(event):
        hits.append(event.time)
        window.configure(bg='#18bc41')
    window.bind('<Button-1>',changed)
    def shown(blue):
        window.update()
        return has_color(adb_frame(),blue)
    until(lambda:shown(True),70)
    print('Android received the Windows test surface',flush=True)
    assert not hits
    for attempt in range(3):
        im=adb_frame()
        adb('shell','input','tap',str(im.width//2),str(im.height//2))
        for _ in range(30):
            window.update()
            if hits:break
            time.sleep(.3)
        if hits:break
    assert hits,'Windows received no touch click'
    until(lambda:shown(False),90)
    window.destroy()
    print('PASS Windows mouse click received and resulting green frame decoded on Android',flush=True)
def sign(apk,out):
    run('java','-jar',bt/'lib/apksigner.jar','sign','--ks','disposable.p12','--ks-pass','pass:android','--out',out,apk)
def main():
    ctypes.windll.user32.SetProcessDPIAware()
    app=Path(os.environ['ProgramFiles'])/'WuDesk'
    cache=Path(os.environ['LOCALAPPDATA'])/'WuDesk/cache'
    cache.mkdir(parents=True,exist_ok=True)
    (cache/'config.ini').write_text('[Settings]\nlanguage=0\nlast_presented_release=1.7.10-2\nenable_ip_direct=true\nconnection_mode=ip\n')
    control=subprocess.Popen(['control.exe'],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
    time.sleep(2)
    assert control.poll() is None
    ports=run('powershell','-NoProfile','-Command',f'(Get-NetTCPConnection -State Listen -OwningProcess {control.pid}).LocalPort').split()

    cli=app/'mesh-cli.exe'
    run(cli,'up','--login-server=http://127.0.0.1:17981','--accept-dns=false','--timeout=30s')
    host=subprocess.Popen([app/'WuDesk.exe'],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
    def live():
        s=json.loads(run(cli,'status','--json'))
        return s['TailscaleIPs'][0] if s['BackendState']=='Running' else None
    ip=until(live)
    assert ip.startswith('100.64.')
    print('Disposable Windows host ready on the isolated tailnet',flush=True)
    assert adb('shell','getprop','ro.kernel.qemu').strip()=='1'
    package='io.github.wuzzz.crossdeskmesh'
    run('keytool','-genkeypair','-keystore','disposable.p12','-alias','qa','-keyalg','RSA','-validity','1','-storepass','android','-dname','CN=Ephemeral')
    Path('classes').mkdir()
    run('javac','-proc:none','-encoding','UTF-8','-source','8','-target','8','-classpath',android,'-d','classes',here/'NotificationProbe.java')
    run(bt/'d8.bat','--lib',android,'--min-api','26','--output','.',*Path('classes').rglob('*.class'))
    run(bt/'aapt2.exe','link','-I',android,'--manifest',here/'AndroidManifest.xml','-o','probe.apk')
    with zipfile.ZipFile('probe.apk','a') as z:z.write('classes.dex')
    sign('probe.apk','test.apk')
    sign('bundle/WuDesk-Android-arm64-unsigned.apk','client.apk')
    for apk in ('client.apk','test.apk'):
        print('Installing',apk,flush=True)
        for attempt in range(3):
            try:
                until(lambda: 'package:android' in adb('shell','pm','list','packages','--user','0','android'),180)
                if 'package:'+({'client.apk':package,'test.apk':'test.wudesk.notification'}[apk]) in adb('shell','pm','list','packages','--user','0'):
                    result='Success'
                    break
                if attempt==1:
                    result=run('adb','install','--no-incremental','--streaming','-r','--user','0',apk,timeout=600)
                else:
                    result=run('adb','install','--no-incremental','--no-streaming','-r','--user','0',apk,timeout=600)
                if 'Success' in result:break
                print(result[:200])
            except Exception as err:
                print('Installation error',str(err)[:450],flush=True)
                time.sleep(18)
        else: raise RuntimeError('package service did not finish installation')
        print('Installed',apk,flush=True)
        assert 'Success' in result,result[-150:]
    package='io.github.wuzzz.crossdeskmesh'
    adb('shell','appops','set',package,'ACTIVATE_VPN','allow')
    adb('shell','settings','put','system','screen_off_timeout','1800000')
    code=get_local_test_code()
    for port in ports:adb('reverse','tcp:'+port,'tcp:'+port)
    adb('logcat','-c')
    import threading
    proc=subprocess.Popen(['adb','logcat','-v','raw','-s','WuDeskTest:I','AndroidRuntime:E','libc:F','ActivityManager:W','Watchdog:E'],stdout=subprocess.PIPE,stderr=subprocess.DEVNULL)
    records=[]
    def monitor():
        with open('test-stages.txt','w') as f:
            for raw in proc.stdout:
                line=raw.decode(errors='replace').strip()
                if re.fullmatch(r'(INSTRUMENTATION|HOME_[A-Z]+|START_[A-Z]+|CONNECT_SENT|READY [0-9]+|WD-IP-[A-Z_]+|SESSION FAILED|VPN_READY 100[.0-9]+|FAILED [a-z A-Z0-9]+)',line):
                    val=line
                else:
                    match=re.search(r'(?:[a-zA-Z0-9_.]+Exception|[a-zA-Z0-9_.]+Error|Fatal signal [0-9]+|ANR in [a-zA-Z.]+|WATCHDOG KILLING SYSTEM PROCESS)',line)
                    if not match:continue
                    val=match.group()
                if val in records:continue
                records.append(val)
                print('Emulator:',val,flush=True)
                print(val,file=f,flush=True)
    threading.Thread(target=monitor,daemon=True).start()
    print('Launching the Android controller',flush=True)
    probe=subprocess.Popen(['adb','shell','am','instrument','-w','-e','peer',ip,'-e','testCode',code,'test.wudesk.notification/.NotificationProbe'],stdout=subprocess.PIPE,stderr=subprocess.PIPE)
    def ready():
        if any('FAILED' in r for r in records) or probe.poll() is not None: raise RuntimeError('Driver failed '+str(records[-5:]))
        return any(re.fullmatch('READY [1-9][0-9]{2,}',r) for r in records)
    until(ready,640)
    print('Connected, VPN running, video decoder has frames',flush=True)
    verify_touch()
    peers=json.loads(run(cli,'status','--json'))['Peer']
    assert any(p.get('CurAddr') and p.get('RxBytes',0)>0 for p in peers.values())
    print('PASS Windows observed direct WireGuard traffic',flush=True)
if __name__=='__main__':main()
