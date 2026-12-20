// =============================================================
//  controller.ino  -  조종기 (원래 갖고 있던 키트의 우노)
//  핸들/엑셀/브레이크 값을 읽어 USB로 노트북에 보냄
//  출력 형식(한 줄):  조향,엑셀,브레이크,기어,경적
//     예) -35,60,0,F,0
//     조향 -100(왼쪽)~100(오른쪽), 엑셀/브레이크 0~100, 기어 F/R, 경적 0/1
// =============================================================
//  배선
//   핸들 가변저항 모듈 : OUT->A0, VCC->5V, GND->GND
//   엑셀 가변저항 모듈 : OUT->A1, VCC->5V, GND->GND
//   브레이크(키트 가변저항): 가운데 다리->A2, 양쪽 다리->5V / GND
//   기어 버튼(택트 스위치): 한쪽->D2, 다른 쪽->GND
//   경적 버튼(택트 스위치): 한쪽->D3, 다른 쪽->GND   (선택)
// =============================================================

const int PIN_STEER    = A0;
const int PIN_THROTTLE = A1;
const int PIN_BRAKE    = A2;
const int PIN_GEAR     = 2;
const int PIN_HORN     = 3;

// ---------- 보정값 ----------
// 1) CALIBRATE를 true로 바꿔 업로드하고 시리얼 모니터(115200)를 연다.
// 2) 핸들을 왼쪽 끝/가운데/오른쪽 끝, 페달을 뗐을 때/끝까지 밟았을 때
//    나오는 숫자를 아래에 적는다.
// 3) CALIBRATE를 false로 바꿔 다시 업로드.
const bool CALIBRATE = false;

int STEER_LEFT   = 200;   // 핸들 왼쪽 끝
int STEER_CENTER = 512;   // 핸들 가운데
int STEER_RIGHT  = 824;   // 핸들 오른쪽 끝
int THR_UP   = 100;       // 엑셀 안 밟았을 때
int THR_DOWN = 900;       // 엑셀 끝까지 밟았을 때
int BRK_UP   = 100;       // 브레이크 안 밟았을 때
int BRK_DOWN = 900;       // 브레이크 끝까지 밟았을 때

const int STEER_DEADZONE = 5;   // 가운데 근처 흔들림 무시 (%)
const int PEDAL_DEADZONE = 5;   // 살짝 닿은 페달 무시 (%)
const unsigned long SEND_MS = 30; // 전송 주기 (약 33번/초)

char gear = 'F';
bool lastGearBtn = HIGH;
unsigned long lastGearChange = 0;

int readAvg(int pin) {
  long sum = 0;
  for (int i = 0; i < 4; i++) sum += analogRead(pin);
  return sum / 4;
}

int toPedal(int raw, int up, int down) {
  long v = map(raw, up, down, 0, 100);   // up > down 이어도 동작
  v = constrain(v, 0, 100);
  if (v < PEDAL_DEADZONE) v = 0;
  return (int)v;
}

int toSteer(int raw) {
  bool leftIsLow = STEER_LEFT < STEER_CENTER;
  bool onLeft = leftIsLow ? (raw < STEER_CENTER) : (raw > STEER_CENTER);
  long v;
  if (onLeft) v = map(raw, STEER_LEFT, STEER_CENTER, -100, 0);
  else        v = map(raw, STEER_CENTER, STEER_RIGHT, 0, 100);
  v = constrain(v, -100, 100);
  if (abs(v) < STEER_DEADZONE) v = 0;
  return (int)v;
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_GEAR, INPUT_PULLUP);
  pinMode(PIN_HORN, INPUT_PULLUP);
}

void loop() {
  static unsigned long lastSend = 0;
  if (millis() - lastSend < SEND_MS) return;
  lastSend = millis();

  int rawS = readAvg(PIN_STEER);
  int rawT = readAvg(PIN_THROTTLE);
  int rawB = readAvg(PIN_BRAKE);

  if (CALIBRATE) {
    Serial.print("핸들 raw="); Serial.print(rawS);
    Serial.print("  엑셀 raw="); Serial.print(rawT);
    Serial.print("  브레이크 raw="); Serial.println(rawB);
    return;
  }

  // 기어 버튼: 누를 때마다 F <-> R (정지 상태에서만 바꾸는 걸 추천)
  bool g = digitalRead(PIN_GEAR);
  if (lastGearBtn == HIGH && g == LOW && millis() - lastGearChange > 300) {
    gear = (gear == 'F') ? 'R' : 'F';
    lastGearChange = millis();
  }
  lastGearBtn = g;

  int horn = (digitalRead(PIN_HORN) == LOW) ? 1 : 0;

  Serial.print(toSteer(rawS)); Serial.print(',');
  Serial.print(toPedal(rawT, THR_UP, THR_DOWN)); Serial.print(',');
  Serial.print(toPedal(rawB, BRK_UP, BRK_DOWN)); Serial.print(',');
  Serial.print(gear); Serial.print(',');
  Serial.println(horn);
}
