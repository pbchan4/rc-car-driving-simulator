// =============================================================
//  car_bluetooth.ino  -  자동차 (블루투스로 조종받는 버전)
//  HC-06으로 "조향,엑셀,브레이크,기어,경적" 한 줄씩 받아 차를 움직임
//  0.3초 동안 신호가 없으면 자동 정지 + 바퀴 정면
// =============================================================
//  배선
//   [선 적게 쓰는 버전]
//   L298N : ENA/ENB 점퍼 캡은 그대로 꽂아 둠
//           IN1->D5, IN2->D6, IN3->D11, IN4->D3   (속도는 IN 핀 PWM으로 조절)
//           12V 단자 <- 배터리 +,  GND 단자 <- 배터리 - 그리고 아두이노 GND
//   서보   : 신호->D9, 빨강->5V, 갈색/검정->GND
//   HC-06 : VCC->5V, GND->GND, TXD->D2   (RXD는 연결 안 함: 차는 받기만 함)
//   부저   : +->D4, -->GND   (선택, 능동 부저)
// =============================================================
#include <Servo.h>
#include <SoftwareSerial.h>

SoftwareSerial bt(2, A5);  // RX=D2, TX=A5(사용 안 함)
Servo steerServo;

const int PIN_SERVO = 9;
const int IN1 = 5, IN2 = 6;    // 왼쪽 뒷바퀴 (PWM 핀)
const int IN3 = 11, IN4 = 3;   // 오른쪽 뒷바퀴 (PWM 핀)
const int PIN_BUZZER = 4;

// ---------- 차에 맞춰 조정하는 값 ----------
const int  SERVO_CENTER = 100;  // 이 차의 정면 각도 (직접 맞춤)
const int  SERVO_RANGE  = 30;   // 좌우 최대 꺾임 (도). 링키지가 걸리면 줄이기
const bool STEER_INVERT = false; // 핸들과 반대로 꺾이면 true
const bool LEFT_INVERT  = false; // 왼쪽 바퀴가 거꾸로 돌면 true
const bool RIGHT_INVERT = false; // 오른쪽 바퀴가 거꾸로 돌면 true
const int  MIN_PWM = 90;        // 모터가 막 움직이기 시작하는 값 (70~120)
const int  MAX_PWM = 255;
const unsigned long TIMEOUT_MS = 300;

// 블루투스와 USB 두 곳에서 모두 명령을 받음
// (USB: 시리얼 모니터 9600, "줄 바꿈(Newline)"으로 0,50,0,F,0 입력해 테스트
//  또는 블루투스 대신 USB 선으로 relay.py --car COMx 에 연결 = 비상 유선 모드)
char btBuf[32];  int btLen = 0;
char usbBuf[32]; int usbLen = 0;
unsigned long lastPacket = 0;
int lastServo = -1;

void setMotor(int a, int b, int pwm, bool invert) {
  // pwm: -255~255 (음수 = 후진). EN은 캡으로 항상 켜짐, IN 핀으로 속도 조절
  if (invert) pwm = -pwm;
  if (pwm > 0)      { analogWrite(a, pwm);  analogWrite(b, 0); }
  else if (pwm < 0) { analogWrite(a, 0);    analogWrite(b, -pwm); }
  else              { analogWrite(a, 0);    analogWrite(b, 0); }
}

void hardBrake() {
  // 양쪽 입력을 같게 + EN HIGH = 모터 단락 제동
  analogWrite(IN1, 255); analogWrite(IN2, 255);
  analogWrite(IN3, 255); analogWrite(IN4, 255);
}

void setSteer(int steer) {               // -100 ~ 100
  if (STEER_INVERT) steer = -steer;
  int angle = SERVO_CENTER + (long)steer * SERVO_RANGE / 100;
  if (angle != lastServo) { steerServo.write(angle); lastServo = angle; }
}

void stopAll() {
  setMotor(IN1, IN2, 0, false);
  setMotor(IN3, IN4, 0, false);
  setSteer(0);
  digitalWrite(PIN_BUZZER, LOW);
}

void apply(int steer, int thr, int brk, char gear, int horn) {
  setSteer(constrain(steer, -100, 100));

  if (brk >= 60) {                 // 세게 밟으면 즉시 제동
    hardBrake();
  } else {
    int pwm = 0;
    if (thr > 0) {
      pwm = map(thr, 1, 100, MIN_PWM, MAX_PWM);
      pwm = (long)pwm * (100 - brk) / 100;   // 살짝 밟은 브레이크 = 감속
      if (pwm < MIN_PWM) pwm = 0;
    }
    if (gear == 'R') pwm = -pwm;
    setMotor(IN1, IN2, pwm, LEFT_INVERT);
    setMotor(IN3, IN4, pwm, RIGHT_INVERT);
  }

  digitalWrite(PIN_BUZZER, horn ? HIGH : LOW);   // 능동 부저 (tone은 3·11번 PWM과 충돌)
}

void handleLine(char *line) {
  int steer, thr, brk, horn;
  char gear;
  if (sscanf(line, "%d,%d,%d,%c,%d", &steer, &thr, &brk, &gear, &horn) == 5) {
    lastPacket = millis();
    apply(steer, thr, brk, gear, horn);
  }
}

void readFrom(Stream &s, char *buf, int &len) {
  while (s.available()) {
    char c = s.read();
    if (c == '\n') {
      buf[len] = '\0';
      handleLine(buf);
      len = 0;
    } else if (c == '\r') {
      // 무시
    } else if (len < 31) {
      buf[len++] = c;
    } else {
      len = 0;                // 깨진 줄 버림
    }
  }
}

void setup() {
  Serial.begin(9600);         // USB (테스트 / 비상 유선 모드)
  bt.begin(9600);             // HC-06 기본 속도
  pinMode(IN1, OUTPUT); pinMode(IN2, OUTPUT);
  pinMode(IN3, OUTPUT); pinMode(IN4, OUTPUT);
  pinMode(PIN_BUZZER, OUTPUT);
  steerServo.attach(PIN_SERVO);
  stopAll();
  Serial.println("car ready");
}

void loop() {
  readFrom(bt, btBuf, btLen);
  readFrom(Serial, usbBuf, usbLen);

  // 안전장치: 신호가 끊기면 정지
  if (millis() - lastPacket > TIMEOUT_MS) stopAll();
}
