"""
keyboard_drive.py - 노트북 키보드 방향키로 RC카를 블루투스(HC-06)로 조종

설치:      pip install pyserial
포트 확인:  python keyboard_drive.py --list
실행:      python keyboard_drive.py --car COM5
          (맥) python3 keyboard_drive.py --car /dev/cu.HC-06

조작:  ↑ 전진   ↓ 후진   ← → 앞바퀴 꺾기   스페이스 브레이크
       창 아래 슬라이더로 속도 조절
안전:  창을 닫거나 키에서 손을 떼면 정지. 차는 신호가 0.3초 끊기면 스스로 멈춤.
"""
import argparse
import sys
import tkinter as tk

import serial
import serial.tools.list_ports

SEND_MS = 50                 # 50ms마다 전송 (20번/초)
STOP = "0,0,100,F,0"


def list_ports():
    print("연결된 포트:")
    for p in serial.tools.list_ports.comports():
        print(f"  {p.device:25s} {p.description}")
    print("\n윈도우에서 HC-06은 COM 포트가 2개 생깁니다. '나가는(Outgoing)' 쪽을 쓰세요.")
    print("  (설정 > 블루투스 > 기타 블루투스 설정 > COM 포트 탭에서 확인)")


class App:
    def __init__(self, root, port):
        self.root = root
        self.port = port
        self.ser = None
        self.keys = set()

        root.title("RC카 키보드 조종")
        root.geometry("460x300")
        self.status = tk.Label(root, text="연결 중...", font=("Arial", 14))
        self.status.pack(pady=12)
        self.view = tk.Label(root, text="", font=("Arial", 20, "bold"))
        self.view.pack(pady=8)
        tk.Label(root, text="↑ 전진   ↓ 후진   ← → 꺾기   스페이스 브레이크",
                 font=("Arial", 12)).pack(pady=6)
        tk.Label(root, text="속도 (%)", font=("Arial", 11)).pack()
        self.speed = tk.Scale(root, from_=30, to=100, orient="horizontal", length=300)
        self.speed.set(70)
        self.speed.pack()

        root.bind("<KeyPress>", lambda e: self.keys.add(e.keysym))
        root.bind("<KeyRelease>", lambda e: self.keys.discard(e.keysym))
        root.bind("<FocusOut>", lambda e: self.keys.clear())   # 창을 벗어나면 정지
        root.protocol("WM_DELETE_WINDOW", self.close)

        self.connect()
        self.tick()

    def connect(self):
        try:
            self.ser = serial.Serial(self.port, 9600, timeout=0, write_timeout=0.3)
            self.status.config(text=f"연결됨: {self.port}", fg="green")
        except serial.SerialException as e:
            self.ser = None
            self.status.config(text=f"연결 실패, 재시도 중... ({e.__class__.__name__})", fg="red")

    def command(self):
        steer = 0
        if "Left" in self.keys:
            steer -= 100
        if "Right" in self.keys:
            steer += 100
        thr, brk, gear = 0, 0, "F"
        if "space" in self.keys:
            brk = 100
        elif "Up" in self.keys:
            thr = self.speed.get()
        elif "Down" in self.keys:
            thr, gear = self.speed.get(), "R"
        return steer, thr, brk, gear

    def tick(self):
        steer, thr, brk, gear = self.command()
        msg = f"{steer},{thr},{brk},{gear},0"

        side = "왼쪽" if steer < 0 else ("오른쪽" if steer > 0 else "정면")
        move = "브레이크" if brk else (("후진" if gear == "R" else "전진") + f" {thr}%" if thr else "정지")
        self.view.config(text=f"{side}  |  {move}")

        if self.ser is None:
            self.connect()
        else:
            try:
                self.ser.write((msg + "\n").encode())
            except serial.SerialException:
                self.status.config(text="연결 끊김, 다시 연결 중...", fg="red")
                try:
                    self.ser.close()
                except Exception:
                    pass
                self.ser = None
        self.root.after(SEND_MS, self.tick)

    def close(self):
        if self.ser:
            try:
                for _ in range(3):
                    self.ser.write((STOP + "\n").encode())
                self.ser.close()
            except Exception:
                pass
        self.root.destroy()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--car", help="HC-06 블루투스 포트 (예: COM5)")
    ap.add_argument("--list", action="store_true", help="포트 목록 보기")
    args = ap.parse_args()
    if args.list or not args.car:
        list_ports()
        if not args.list:
            print("\n사용법: python keyboard_drive.py --car COM5")
        return
    root = tk.Tk()
    App(root, args.car)
    root.mainloop()


if __name__ == "__main__":
    sys.exit(main())
