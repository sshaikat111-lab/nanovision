"""
NANO ARCADE - PC controller
  * sends your keyboard keys to the Arduino Nano (to play the games)
  * streams your webcam to the OLED when you pick "Live Camera" in the menu

Install once:   pip install pyserial opencv-python numpy
Run:            python pc_controller.py            (auto-detects the port)
                python pc_controller.py --port COM7
Close the Arduino Serial Monitor first (it blocks the port).

Keys (click the preview window so it has focus):
  W/A/S/D or arrow keys  = move / menu up-down
  SPACE / E / ENTER      = OK / select / jump / flap / restart
  B or BACKSPACE         = back to menu
  M = camera mode (dither / threshold / edges)     I = invert camera
  ESC = quit
"""
import argparse
import sys
import time

import cv2
import numpy as np
import serial
import serial.tools.list_ports

# ---------------------------------------------------------------- keys
KEYMAP = {}
for codes, out in (
    ((ord('w'), ord('W'), 2490368, 65362, 63232), b'U'),   # up
    ((ord('s'), ord('S'), 2621440, 65364, 63233), b'D'),   # down
    ((ord('a'), ord('A'), 2424832, 65361, 63234), b'L'),   # left
    ((ord('d'), ord('D'), 2555904, 65363, 63235), b'R'),   # right
    ((32, 13, ord('e'), ord('E')), b'O'),                  # ok
    ((ord('b'), ord('B'), 8), b'B'),                       # back
):
    for c in codes:
        KEYMAP[c] = out

# ---------------------------------------------------------------- image -> OLED bytes
def _bayer(n):
    if n == 1:
        return np.array([[0]])
    m = _bayer(n // 2)
    return np.block([[4 * m, 4 * m + 2], [4 * m + 3, 4 * m + 1]])

BAYER = np.tile((_bayer(8) + 0.5) / 64.0 * 255.0, (8, 16))      # 64 x 128 thresholds
WEIGHTS = (1 << np.arange(8, dtype=np.uint8)).reshape(1, 8, 1)
CLAHE = cv2.createCLAHE(clipLimit=2.0, tileGridSize=(4, 4))
MODES = ("dither", "threshold", "edges")


def frame_to_bits(frame, mode, invert):
    """BGR camera frame -> 64x128 boolean image (True = lit pixel)."""
    gray = cv2.cvtColor(frame, cv2.COLOR_BGR2GRAY)
    gray = cv2.flip(gray, 1)                                     # mirror like a selfie
    h, w = gray.shape
    if w / h > 2:                                                # centre-crop to 2:1
        nw = h * 2
        x0 = (w - nw) // 2
        gray = gray[:, x0:x0 + nw]
    else:
        nh = w // 2
        y0 = (h - nh) // 2
        gray = gray[y0:y0 + nh, :]
    small = cv2.resize(gray, (128, 64), interpolation=cv2.INTER_AREA)

    if mode == 0:
        small = CLAHE.apply(small)
        bits = small > BAYER
    elif mode == 1:
        small = cv2.GaussianBlur(small, (3, 3), 0)
        bits = cv2.adaptiveThreshold(small, 255, cv2.ADAPTIVE_THRESH_GAUSSIAN_C,
                                     cv2.THRESH_BINARY, 15, 4) > 0
    else:
        edges = cv2.Canny(cv2.GaussianBlur(small, (3, 3), 0), 40, 110)
        bits = edges > 0
    return ~bits if invert else bits


def bits_to_payload(bits):
    """64x128 bool -> 1024 bytes in the OLED page format (8 pages x 128 columns, LSB = top)."""
    b = bits.reshape(8, 8, 128).astype(np.uint8)                 # [page, row-in-page, x]
    return (b * WEIGHTS).sum(axis=1, dtype=np.uint8).tobytes()


# ---------------------------------------------------------------- helpers
def pick_port(wanted):
    if wanted:
        return wanted
    ports = list(serial.tools.list_ports.comports())
    for p in ports:
        text = f"{p.description} {p.manufacturer}".lower()
        if any(k in text for k in ("ch340", "arduino", "usb serial", "usb-serial")):
            return p.device
    if len(ports) == 1:
        return ports[0].device
    print("Could not pick a port automatically. Available:")
    for p in ports:
        print("  ", p.device, "-", p.description)
    return input("Type the port (for example COM7): ").strip()


def draw_text(img, lines, y=22):
    for line in lines:
        cv2.putText(img, line, (10, y), cv2.FONT_HERSHEY_SIMPLEX, 0.5, (0, 0, 0), 3, cv2.LINE_AA)
        cv2.putText(img, line, (10, y), cv2.FONT_HERSHEY_SIMPLEX, 0.5, (255, 255, 255), 1, cv2.LINE_AA)
        y += 20


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", help="serial port, e.g. COM7")
    ap.add_argument("--baud", type=int, default=250000, help="must match BAUD_RATE in the sketch")
    ap.add_argument("--cam", type=int, default=0, help="camera index")
    args = ap.parse_args()

    port = pick_port(args.port)
    print(f"Opening {port} at {args.baud} baud ...")
    try:
        ser = serial.Serial(port, args.baud, timeout=0)
    except serial.SerialException as e:
        print("Cannot open the port:", e)
        print("Close the Arduino Serial Monitor / IDE upload and try again.")
        sys.exit(1)
    time.sleep(2.0)                                              # the Nano resets when the port opens
    ser.reset_input_buffer()

    backend = cv2.CAP_DSHOW if sys.platform.startswith("win") else cv2.CAP_ANY
    cap = cv2.VideoCapture(args.cam, backend)
    cap.set(cv2.CAP_PROP_FRAME_WIDTH, 640)
    cap.set(cv2.CAP_PROP_FRAME_HEIGHT, 480)
    if not cap.isOpened():
        print("Warning: camera not found. Games still work, but Live Camera will be blank.")

    mode, invert = 0, False
    ready = False
    last_r = 0.0
    last_preview = np.zeros((64, 128), np.uint8)
    win = "Nano Arcade controller (click here, then play)"
    cv2.namedWindow(win)

    try:
        while True:
            # ---- messages from the Nano ('R' = ready for a camera frame)
            data = ser.read(ser.in_waiting) if ser.in_waiting else b""
            if b"R" in data:
                ready = True
                last_r = time.time()
            cam_active = (time.time() - last_r) < 2.0

            # ---- send one camera frame when the Nano asks for it
            if ready and cam_active and cap.isOpened():
                ok, frame = cap.read()
                if ok:
                    bits = frame_to_bits(frame, mode, invert)
                    ser.write(b"F" + bits_to_payload(bits))
                    last_preview = bits.astype(np.uint8) * 255
                    ready = False

            # ---- preview window
            if cam_active:
                canvas = cv2.resize(last_preview, (640, 320), interpolation=cv2.INTER_NEAREST)
                canvas = cv2.cvtColor(canvas, cv2.COLOR_GRAY2BGR)
                draw_text(canvas, [f"CAMERA  mode: {MODES[mode]}  invert: {'on' if invert else 'off'}",
                                   "M = change mode   I = invert   B = back"], 22)
            else:
                canvas = np.zeros((320, 640, 3), np.uint8)
                draw_text(canvas, [
                    "NANO ARCADE",
                    "",
                    "W/A/S/D or arrows : move / menu",
                    "SPACE / E / ENTER : OK, jump, flap, restart",
                    "B / BACKSPACE     : back to menu",
                    "",
                    "Pick 'Live Camera' in the menu to stream your webcam",
                    "ESC = quit",
                ], 30)
            cv2.imshow(win, canvas)

            # ---- keyboard
            k = cv2.waitKeyEx(1)
            if k == 27:
                break
            if k in KEYMAP:
                ser.write(KEYMAP[k])
            elif k in (ord('m'), ord('M')):
                mode = (mode + 1) % len(MODES)
            elif k in (ord('i'), ord('I')):
                invert = not invert
            if cv2.getWindowProperty(win, cv2.WND_PROP_VISIBLE) < 1:
                break
    except serial.SerialException as e:
        print("Serial error (is the USB cable still connected?):", e)
    finally:
        cap.release()
        cv2.destroyAllWindows()
        ser.close()


if __name__ == "__main__":
    main()
