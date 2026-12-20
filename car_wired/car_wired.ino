// =============================================================
//  car_wired.ino  -  핸들 + 엑셀 페달 + 후진 버튼을 차 우노에 바로 연결 (유선)
//  노트북·블루투스·조종기 우노 필요 없음
//   - 핸들(가변저항): 돌리면 서보가 앞바퀴를 좌우로 꺾음
//   - 엑셀 페달(가변저항): 밟은 만큼 뒷바퀴 속도. 발을 떼면 정지
//   - 후진 버튼(택트 스위치): 누를 때마다 전진 <-> 후진 (내장 LED 켜짐 = 후진)
// =============================================================
//  배선 (브레드보드 필요 없음)
//   L298N : ENA/ENB 점퍼 캡은 그대로 꽂아 둠
//           IN1->D5, IN2->D6, IN3->D11, IN4->D3
//           12V 단자 <- 건전지 +,  GND 단자 <- 건전지 - 그리고 우노 GND
//           OUT1/OUT2 <- 왼쪽 모터,  OUT3/OUT4 <- 오른쪽 모터
//   서보   : 주황(신호)->D9, 빨강->5V, 갈색->GND
//   핸들 가변저항 모듈 : OUT->A0, VCC->D7, GND->GND
//   엑셀 가변저항 모듈 : OUT->A1, VCC->D8, GND->D12
//   후진 버튼 : 한쪽 다리->D2, 반대쪽 다리->D4
//     (D7, D8은 5V, D12와 D4는 GND 역할을 하도록 코드에서 설정함)
//   우노 전원 : USB (노트북 또는 보조배터리)
// =============================================================
//  처음 한 번: 보정
//   1) CALIBRATE = true 로 업로드 → 시리얼 모니터(9600) 열기
//   2) 핸들 왼쪽 끝 / 가운데 / 오른쪽 끝, 페달 뗐을 때 / 끝까지 밟았을 때
//      나오는 숫자를 아래 STEER_..., PEDAL_... 에 적기
//   3) CALIBRATE = false 로 다시 업로드
// =============================================================
#include <Servo.h>

const bool CALIBRATE = false;   // 보정할 때만 true
const bool AUTO_DEMO = true;    // 노브 없이 혼자 움직이게 하려면 true (노브 조종할 땐 false)

int STEER_LEFT   = 200;   // 핸들 왼쪽 끝 값
int STEER_CENTER = 512;   // 핸들 가운데 값
int STEER_RIGHT  = 824;   // 핸들 오른쪽 끝 값
int PEDAL_UP     = 300;   // 페달 안 밟았을 때 값
int PEDAL_DOWN   = 700;   // 페달 끝까지 밟았을 때 값

const int PIN_STEER = A0, PIN_PEDAL = A1;
const int POT1_VCC = 7, POT2_VCC = 8, POT2_GND = 12;
const int PIN_BTN = 2, BTN_GND = 4;
const int PIN_SERVO = 9;
const int IN1 = 5, IN2 = 6;    // 왼쪽 뒷바퀴
const int IN3 = 11, IN4 = 3;   // 오른쪽 뒷바퀴
const int PIN_LED = 13;        // 우노 내장 LED: 후진일 때 켜짐

// ---------- 차에 맞춰 조정하는 값 ----------
const int  SERVO_CENTER = 100;   // 이 차의 정면 각도 (직접 맞춤)
const int  SERVO_RANGE  = 30;     // 좌우 최대 꺾임(도)
const bool STEER_INVERT = false;  // 핸들과 반대로 꺾이면 true
const bool LEFT_INVERT  = false;  // 왼쪽 바퀴가 거꾸로 돌면 true
const bool RIGHT_INVERT = false;  // 오른쪽 바퀴가 거꾸로 돌면 true
const int  MIN_PWM = 100;         // 모터가 막 움직이는 값
const int  MAX_PWM = 255;
const int  PEDAL_DEADZONE = 8;    // 살짝 닿은 페달 무시(%)
const int  STEER_DEADZONE = 5;    // 핸들 가운데 흔들림 무시(%)

Servo steerServo;
int lastAngle = -1;
bool reverseGear = false;
bool lastBtn = HIGH;
unsigned long lastBtnTime = 0;

void setMotor(int a, int b, int pwm, bool invert) {
  if (invert) pwm = -pwm;
  if (pwm > 0)      { analogWrite(a, pwm); analogWrite(b, 0); }
  else if (pwm < 0) { analogWrite(a, 0);   analogWrite(b, -pwm); }
  else              { analogWrite(a, 0);   analogWrite(b, 0); }
}

void drive(int speed) {            // -100 ~ 100
  int pwm = 0;
  if (speed != 0) {
    pwm = map(abs(speed), 1, 100, MIN_PWM, MAX_PWM);
    if (speed < 0) pwm = -pwm;
  }
  setMotor(IN1, IN2, pwm, LEFT_INVERT);
  setMotor(IN3, IN4, pwm, RIGHT_INVERT);
}

void steer(int s) {                // -100 ~ 100
  if (STEER_INVERT) s = -s;
  int angle = SERVO_CENTER + (long)s * SERVO_RANGE / 100;
  if (angle != lastAngle) { steerServo.write(angle); lastAngle = angle; }
}

int readAvg(int pin) {
  long sum = 0;
  for (int i = 0; i < 4; i++) sum += analogRead(pin);
  return sum / 4;
}

int toSteer(int raw) {
  bool leftIsLow = STEER_LEFT < STEER_CENTER;
  bool onLeft = leftIsLow ? (raw < STEER_CENTER) : (raw > STEER_CENTER);
  long v = onLeft ? map(raw, STEER_LEFT, STEER_CENTER, -100, 0)
                  : map(raw, STEER_CENTER, STEER_RIGHT, 0, 100);
  v = constrain(v, -100, 100);
  if (abs(v) < STEER_DEADZONE) v = 0;
  return (int)v;
}

int toPedal(int raw) {
  long v = map(raw, PEDAL_UP, PEDAL_DOWN, 0, 100);
  v = constrain(v, 0, 100);
  if (v < PEDAL_DEADZONE) v = 0;
  return (int)v;
}

void autoDemo() {
  steer(-100); delay(800);
  steer(0);    delay(500);
  steer(100);  delay(800);
  steer(0);    delay(500);
  drive(60);   delay(1500);
  drive(0);    delay(700);
  drive(-60);  delay(1500);
  drive(0);    delay(1500);
}

void setup() {
  Serial.begin(9600);
  pinMode(POT1_VCC, OUTPUT); digitalWrite(POT1_VCC, HIGH);
  pinMode(POT2_VCC, OUTPUT); digitalWrite(POT2_VCC, HIGH);
  pinMode(POT2_GND, OUTPUT); digitalWrite(POT2_GND, LOW);
  pinMode(BTN_GND, OUTPUT);  digitalWrite(BTN_GND, LOW);
  pinMode(PIN_BTN, INPUT_PULLUP);
  pinMode(PIN_LED, OUTPUT);
  pinMode(IN1, OUTPUT); pinMode(IN2, OUTPUT);
  pinMode(IN3, OUTPUT); pinMode(IN4, OUTPUT);
  steerServo.attach(PIN_SERVO);
  steer(0);
  drive(0);
  Serial.println("car_wired ready");
}

void loop() {
  if (AUTO_DEMO) { autoDemo(); return; }

  int rawS = readAvg(PIN_STEER);
  int rawP = readAvg(PIN_PEDAL);

  if (CALIBRATE) {
    Serial.print("핸들 raw="); Serial.print(rawS);
    Serial.print("   페달 raw="); Serial.println(rawP);
    delay(200);
    return;
  }

  // 후진 버튼: 누를 때마다 전진 <-> 후진 (페달을 뗀 상태에서만 바뀜)
  bool b = digitalRead(PIN_BTN);
  if (lastBtn == HIGH && b == LOW && millis() - lastBtnTime > 300) {
    if (toPedal(rawP) == 0) reverseGear = !reverseGear;
    lastBtnTime = millis();
  }
  lastBtn = b;
  digitalWrite(PIN_LED, reverseGear ? HIGH : LOW);

  int s = toSteer(rawS);
  int p = toPedal(rawP);
  steer(s);
  drive(reverseGear ? -p : p);

  static unsigned long lastPrint = 0;
  if (millis() - lastPrint > 200) {
    lastPrint = millis();
    Serial.print("핸들 "); Serial.print(s);
    Serial.print("  엑셀 "); Serial.print(p);
    Serial.println(reverseGear ? "  [후진]" : "  [전진]");
  }
  delay(20);
}
