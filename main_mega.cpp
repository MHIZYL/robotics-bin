#include <Arduino.h>

// --- Motor Pins (3-Pin Control) ---
// MOVED Left Motor Direction Pins to 22/24 to avoid Interrupt/Timer conflicts
// Left Motor
#define LM_IN1 22 
#define LM_IN2 24 
#define LM_ENA 6  // PWM Speed

// Right Motor
#define RM_IN3 4  
#define RM_IN4 5  
#define RM_ENB 7  // PWM Speed

#define CENTER_X 160    
#define BASE_SPEED 150  // LOWERED SPEED TO SAVE BATTERY (Was 200)
#define TURN_GAIN 0.8   
#define STOP_DIST 15    

// 3-Pin Control Helper
void setMotor(int in1, int in2, int en, int speed) {
  if (speed > 255) speed = 255;
  if (speed < -255) speed = -255;

  if (speed > 0) {
    digitalWrite(in1, HIGH);
    digitalWrite(in2, LOW);
    analogWrite(en, speed);
  } else if (speed < 0) {
    digitalWrite(in1, LOW);
    digitalWrite(in2, HIGH);
    analogWrite(en, abs(speed));
  } else {
    digitalWrite(in1, LOW);
    digitalWrite(in2, LOW);
    analogWrite(en, 0);
  }
}

void testMotors() {
    Serial.println("--- DIAGNOSTIC TEST (9V SAFE MODE) ---");
    // Shorter blips to save power
    setMotor(LM_IN1, LM_IN2, LM_ENA, 150);
    delay(500);
    setMotor(LM_IN1, LM_IN2, LM_ENA, 0);
    
    setMotor(RM_IN3, RM_IN4, RM_ENB, 150);
    delay(500);
    setMotor(RM_IN3, RM_IN4, RM_ENB, 0);
    Serial.println("--- END TEST ---");
}

void setup() {
  Serial.begin(115200);   
  Serial1.begin(115200);  

  pinMode(LM_IN1, OUTPUT);
  pinMode(LM_IN2, OUTPUT);
  pinMode(LM_ENA, OUTPUT);
  
  pinMode(RM_IN3, OUTPUT);
  pinMode(RM_IN4, OUTPUT);
  pinMode(RM_ENB, OUTPUT);

  Serial.println("Mega Robot Body Started");
  testMotors(); 
}

String inputString = "";
bool stringComplete = false;
unsigned long lastPacketTime = 0;

void loop() {
  while (Serial1.available()) {
    char inChar = (char)Serial1.read();
    if (inChar == '<') {
      inputString = "";
    } else if (inChar == '>') {
      stringComplete = true;
    } else {
      inputString += inChar;
    }
  }

  if (stringComplete) {
    lastPacketTime = millis();
    Serial.print("RX: "); Serial.println(inputString); 

    int c1 = inputString.indexOf(',');
    int c2 = inputString.indexOf(',', c1 + 1);
    int c3 = inputString.indexOf(',', c2 + 1);

    if (c1 > 0 && c2 > 0 && c3 > 0) {
       int detected = inputString.substring(0, c1).toInt();
       int x = inputString.substring(c1 + 1, c2).toInt();
       int dist = inputString.substring(c3 + 1).toInt();
       
       if (detected) {
          if (dist < STOP_DIST) {
             setMotor(LM_IN1, LM_IN2, LM_ENA, 0);
             setMotor(RM_IN3, RM_IN4, RM_ENB, 0);
             Serial.println("STATUS: STOP (Target Reached)");
          } else {
             int error = CENTER_X - x; 
             int turnCmd = error * TURN_GAIN;
             
             int leftSpeed = BASE_SPEED - turnCmd;
             int rightSpeed = BASE_SPEED + turnCmd;
             
             setMotor(LM_IN1, LM_IN2, LM_ENA, leftSpeed);
             setMotor(RM_IN3, RM_IN4, RM_ENB, rightSpeed);
             
             Serial.print("STATUS: CHASE | L: "); Serial.print(leftSpeed);
             Serial.print(" R: "); Serial.println(rightSpeed);
          }
       } else {
          setMotor(LM_IN1, LM_IN2, LM_ENA, 0);
          setMotor(RM_IN3, RM_IN4, RM_ENB, 0);
          Serial.println("STATUS: STOP (Searching...)");
       }
    }
    inputString = "";
    stringComplete = false;
  }
  
  if (millis() - lastPacketTime > 2000) {
       static unsigned long lastPrint = 0;
       if (millis() - lastPrint > 2000) { 
           Serial.println("TIMEOUT: No Data from ESP32");
           lastPrint = millis();
       }
       setMotor(LM_IN1, LM_IN2, LM_ENA, 0);
       setMotor(RM_IN3, RM_IN4, RM_ENB, 0);
  }
}
