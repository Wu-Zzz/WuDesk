"""Exercise the two real WuDesk controls on a clean Windows CI desktop."""
import ctypes
import os
from pathlib import Path
import subprocess
import sys
import time
from urllib.parse import urlsplit

import numpy as np
from PIL import ImageGrab
from rapidocr_onnxruntime import RapidOCR
import win32api
import win32clipboard
import win32con
import win32gui


def key(code):
    win32api.keybd_event(code, 0, 0, 0)
    win32api.keybd_event(code, 0, win32con.KEYEVENTF_KEYUP, 0)


def click(point):
    win32api.SetCursorPos(point)
    time.sleep(0.3)
    win32api.mouse_event(win32con.MOUSEEVENTF_LEFTDOWN, 0, 0)
    time.sleep(0.12)
    win32api.mouse_event(win32con.MOUSEEVENTF_LEFTUP, 0, 0)


def find_button(ocr, window, login):
    left, top, right, bottom = win32gui.GetWindowRect(window)
    image = ImageGrab.grab((left, top, right, bottom)).convert('RGB')
    rows, _ = ocr(np.array(image)[:, :, ::-1].copy())
    for box, label, _ in rows or []:
        text = label.lower().replace(' ', '')
        labels = ('连接tailscale', '連接tailscale') if login else ('tailscale设备', 'tailscale設備')
        if any(name in text for name in labels):
            return left + round(sum(x for x, _ in box) / 4), top + round(sum(y for _, y in box) / 4)
    return None


def check_browser():
    window = win32gui.GetForegroundWindow()
    if not window or win32gui.GetClassName(window) not in ('Chrome_WidgetWin_1', 'MozillaWindowClass'):
        return False
    win32api.keybd_event(win32con.VK_CONTROL, 0, 0, 0)
    try:
        key(ord('L'))
        time.sleep(0.25)
        key(ord('C'))
    finally:
        win32api.keybd_event(win32con.VK_CONTROL, 0, win32con.KEYEVENTF_KEYUP, 0)
    time.sleep(0.25)
    win32clipboard.OpenClipboard()
    try:
        if not win32clipboard.IsClipboardFormatAvailable(win32con.CF_UNICODETEXT):
            return False
        url = urlsplit(win32clipboard.GetClipboardData(win32con.CF_UNICODETEXT))
        expected = url.scheme == 'https' and url.hostname in ('login.tailscale.com', 'console.tailscale.com')
        return expected and 'tailscale' in win32gui.GetWindowText(window).lower()
    finally:
        win32clipboard.EmptyClipboard()
        win32clipboard.CloseClipboard()


def main():
    if os.environ.get('GITHUB_ACTIONS') != 'true':
        raise RuntimeError('This test requires a disposable Windows CI desktop')
    ctypes.windll.user32.SetProcessDPIAware()
    app = Path(sys.argv[1])
    edge = Path(os.environ['ProgramFiles(x86)']) / 'Microsoft/Edge/Application/msedge.exe'
    if edge.is_file():
        subprocess.Popen([edge, '--no-first-run', '--no-default-browser-check', 'about:blank'])
        time.sleep(4)
    ocr = RapidOCR()
    subprocess.Popen([app / 'WuDesk.exe'])
    for _ in range(40):
        window = win32gui.FindWindow(None, 'WuDesk')
        if window and win32gui.IsWindowVisible(window):
            break
        time.sleep(1)
    else:
        raise RuntimeError('No interactive WuDesk window on the runner')
    win32gui.ShowWindow(window, win32con.SW_RESTORE)
    win32gui.SetForegroundWindow(window)
    time.sleep(3)
    for _ in range(3):
        key(win32con.VK_ESCAPE)
        time.sleep(0.5)
    for login in [False, True]:
        for _ in range(10):
            point = find_button(ocr, window, login)
            if point:
                click(point)
                time.sleep(1)
                break
            time.sleep(1)
        else:
            raise RuntimeError('Tailscale button not found in WuDesk')
    for _ in range(45):
        time.sleep(1)
        if check_browser():
            print('The installed app opened a Tailscale HTTPS page in the foreground browser.')
            return
    # Report only the final visible failure, never the screen or sign-in link.
    if win32gui.GetForegroundWindow() == window:
        rows, _ = ocr(np.array(ImageGrab.grab(win32gui.GetWindowRect(window)).convert('RGB'))[:, :, ::-1].copy())
        panel = ''.join(row[1] for row in rows or []).lower().replace(' ', '')
        for marker, reason in [
            ('连接tailscale', 'Login button still visible'),
            ('复制登录链接', 'Link ready but no browser in front'),
            ('授权链接', 'Waiting for the login server'),
            ('服务不可用', 'Service unavailable'),
            ('权限', 'Service denied access'),
            ('失败', 'Sign-in command failed'),
        ]:
            if marker in panel:
                raise RuntimeError(reason)
        raise RuntimeError('WuDesk stayed in front without a recognizable login prompt')
    raise RuntimeError('Browser destination not confirmed in ' +
                       win32gui.GetClassName(win32gui.GetForegroundWindow()))


if __name__ == '__main__':
    main()
