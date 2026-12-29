// ===== Station vent et pluie avec cadran d'alerte (Wokwi) =====
// INPUT  : KY-003 (bouton dans Wokwi) + HC-SR04 -> Arduino -> Serial -> Qt -> BASE
// OUTPUT : BASE -> Qt -> Serial "N:x" -> Arduino -> Servo SG90 (aiguille)

#include <Servo.h>

const byte PIN_HALL  = 2;   // KY-003 (sortie active LOW quand l'aimant passe)
const byte PIN_TRIG  = 9;   // HC-SR04 TRIG
const byte PIN_ECHO  = 10;  // HC-SR04 ECHO
const byte PIN_SERVO = 12;  // Servo SG90

const float FACTEUR_VENT = 2.4;      // km/h pour 1 impulsion/seconde (anémomètre)
const float H_VIDE_CM    = 20.0;     // distance capteur -> fond du pluviomètre vide
const unsigned long PERIODE = 2000;  // envoi des mesures toutes les 2 s

volatile unsigned long impulsions = 0;
volatile unsigned long dernierFront = 0;

Servo aiguille;
unsigned long tPrec = 0;
String buffer = "";
int niveau = 0;

// Interruption : 1 passage de l'aimant = 1 impulsion (anti-rebond 15 ms)
void compterImpulsion() {
  unsigned long t = millis();
  if (t - dernierFront > 15) {
    impulsions++;
    dernierFront = t;
  }
}

float lireDistanceCm() {
  digitalWrite(PIN_TRIG, LOW);
  delayMicroseconds(2);
  digitalWrite(PIN_TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(PIN_TRIG, LOW);
  unsigned long duree = pulseIn(PIN_ECHO, HIGH, 30000UL);
  if (duree == 0) return -1;        // pas d'écho
  return duree / 58.0;              // conversion en cm
}

// Niveau d'alerte 0..3 -> angle 0..180°
void setNiveau(int n) {
  niveau = constrain(n, 0, 3);
  aiguille.write(map(niveau, 0, 3, 0, 180));
  Serial.print("OK:");
  Serial.println(niveau);
}

void traiterCommande(String cmd) {
  cmd.trim();
  if (cmd.startsWith("N:")) {
    setNiveau(cmd.substring(2).toInt());
  }
}

void setup() {
  Serial.begin(9600);
  pinMode(PIN_HALL, INPUT_PULLUP);
  pinMode(PIN_TRIG, OUTPUT);
  pinMode(PIN_ECHO, INPUT);
  attachInterrupt(digitalPinToInterrupt(PIN_HALL), compterImpulsion, FALLING);

  aiguille.attach(PIN_SERVO);
  aiguille.write(0);
  Serial.println("READY");
}

void loop() {
  // ---- 1) Envoi des mesures vers Qt ----
  if (millis() - tPrec >= PERIODE) {
    tPrec = millis();

    noInterrupts();
    unsigned long n = impulsions;
    impulsions = 0;
    interrupts();

    float vent = (n / (PERIODE / 1000.0)) * FACTEUR_VENT;   // km/h

    float d = lireDistanceCm();
    float pluie = 0;                                        // mm
    if (d > 0) pluie = max(0.0, (H_VIDE_CM - d) * 10.0);

    Serial.print("V:");
    Serial.print(vent, 1);
    Serial.print(";P:");
    Serial.println(pluie, 1);     // ex : V:12.0;P:35.0
  }

  // ---- 2) Réception du niveau d'alerte depuis Qt ----
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n') {
      traiterCommande(buffer);
      buffer = "";
    } else if (c != '\r') {
      buffer += c;
    }
  }
}
