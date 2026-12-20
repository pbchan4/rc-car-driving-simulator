"""
relay.py - 노트북에서 실행: 조종기(USB) 값을 받아 자동차(HC-06 블루투스)로 전달

설치:   pip install pyserial
포트 확인: python relay.py --list
실행:   python relay.py --ctrl COM3 --car COM5
        (맥) python3 relay.py --ctrl /dev/cu.usbserial-1410 --car /dev/cu.HC-06

안전장치: 조종기 신호가 0.2초 넘게 끊기면 자동차에 정지 명령을 보냄.
종료: Ctrl+C (자동차에 정지 명령을 보내고 끝남)
"""
import argparse
import sys
import time

import serial
import serial.tools.list_ports

STOP = "0,0,100,F,0"
SEND_INTERVAL = 0.05      # 자동차로 보내는 주기 (초) = 20번/초
CTRL_TIMEOUT = 0.2        # 조종기 신호가 이 시간보다 오래 없으면 정지


def list_ports():
    print("연결된 포트:")
    for p in serial.tools.list_ports.comports():
        print(f"  {p.device:25s} {p.description}")
    print("\n윈도우에서 HC-06은 COM 포트가 2개 생깁니다. '나가는(Outgoing)' 쪽을 쓰세요.")
    print("  (설정 > 블루투스 > 기타 블루투스 설정 > COM 포트 탭에서 확인)")


def open_car(port):
    while True:
        try:
            car = serial.Serial(port, 9600, timeout=0, write_timeout=0.3)
            print(f"\n[연결됨] 자동차 {port}")
            return car
        except serial.SerialException as e:
            print(f"\r[대기] 자동차 연결 실패, 1초 후 재시도... ({e})", end="")
            time.sleep(1)


def parse(line):
    parts = line.split(",")
    if len(parts) != 5:
        return None
    try:
        steer, thr, brk = int(parts[0]), int(parts[1]), int(parts[2])
        gear, horn = parts[3], int(parts[4])
    except ValueError:
        return None
    if gear not in ("F", "R"):
        return None
    return steer, thr, brk, gear, horn


def bar(v, width=10):
    n = round(abs(v) / 100 * width)
    return "#" * n + "." * (width - n)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--ctrl", help="조종기 우노 포트 (예: COM3)")
    ap.add_argument("--car", help="HC-06 블루투스 포트 (예: COM5)")
    ap.add_argument("--list", action="store_true", help="포트 목록 보기")
    args = ap.parse_args()

    if args.list or not (args.ctrl and args.car):
        list_ports()
        if not args.list:
            print("\n사용법: python relay.py --ctrl COM3 --car COM5")
        return

    ctrl = serial.Serial(args.ctrl, 115200, timeout=0.02)
    print(f"[연결됨] 조종기 {args.ctrl}  (우노 재시작 대기 2초)")
    time.sleep(2)
    ctrl.reset_input_buffer()

    car = open_car(args.car)

    latest, latest_t, last_send = None, 0.0, 0.0
    try:
        while True:
            raw = ctrl.readline().decode(errors="ignore").strip()
            if raw:
                v = parse(raw)
                if v:
                    latest, latest_t = v, time.time()

            now = time.time()
            if now - last_send < SEND_INTERVAL:
                continue
            last_send = now

            fresh = latest is not None and now - latest_t < CTRL_TIMEOUT
            msg = ",".join(map(str, latest)) if fresh else STOP

            try:
                car.write((msg + "\n").encode())
            except serial.SerialException:
                print("\n[끊김] 자동차 연결이 끊어졌습니다. 다시 연결합니다...")
                car.close()
                car = open_car(args.car)
                continue

            if fresh:
                s, t, b, g, h = latest
                side = "왼" if s < 0 else ("오" if s > 0 else "중")
                print(f"\r핸들 {side}{abs(s):3d} [{bar(s)}]  엑셀 {t:3d}% [{bar(t)}]  "
                      f"브레이크 {b:3d}% [{bar(b)}]  기어 {g}  {'빵!' if h else '   '}",
                      end="", flush=True)
            else:
                print("\r[정지] 조종기 신호 없음 - USB 연결을 확인하세요" + " " * 40,
                      end="", flush=True)
    except KeyboardInterrupt:
        pass
    finally:
        try:
            for _ in range(3):
                car.write((STOP + "\n").encode())
                time.sleep(0.05)
        except Exception:
            pass
        print("\n종료: 자동차에 정지 명령을 보냈습니다.")


if __name__ == "__main__":
    sys.exit(main())
