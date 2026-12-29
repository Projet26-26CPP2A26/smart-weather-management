// SmartWeather : INPUT = badge RC522 + 2 boutons | OUTPUT = servo 360 du coffret, PILOTE PAR QT
// Arduino -> Qt : BADGE;UID  ARRIVE;UID  FIN;UID      Qt -> Arduino : O (ouvrir)  F (fermer)  V (= bouton ARRIVEE)  R (= bouton FIN)
// L'Arduino ne decide rien : Qt verifie le badge dans Oracle puis ordonne au moteur de tourner.
#include <SPI.h>
#include <MFRC522.h>
#include <Servo.h>

MFRC522 rfid(10, 9);                       // SDA=10, RST=9
Servo coffret;
const byte BTN_ARRIVE = 7, BTN_FIN = 8, PIN_SERVO = 6;   // boutons : broche -> bouton -> GND
const int ARRET = 90;                      // 360 : 90 = stop (ajuster 88..93 s'il derive)
const int DUREE = 300;                     // temps de rotation en ms (a regler sur le coffret)
const unsigned long VALIDITE = 120000;     // un badge autorise UN appui dans les 2 min (le temps de choisir l'intervention dans Qt)
String uid = "";                           // dernier badge lu ("" = aucun)
unsigned long lu = 0;                      // instant de la lecture

void tourner(int sens) {                   // tourne un court instant puis s'arrete
  coffret.write(sens);
  delay(DUREE);
  coffret.write(ARRET);
}

bool appuye(byte pin) {                    // un seul signal par appui
  if (digitalRead(pin) != LOW) return false;
  delay(30);                               // anti-rebond
  if (digitalRead(pin) != LOW) return false;
  while (digitalRead(pin) == LOW) {}
  delay(30);
  return true;
}

void setup() {
  Serial.begin(9600);
  pinMode(BTN_ARRIVE, INPUT_PULLUP);
  pinMode(BTN_FIN, INPUT_PULLUP);
  SPI.begin();
  rfid.PCD_Init();
  coffret.attach(PIN_SERVO);
  coffret.write(ARRET);                    // moteur a l'arret
  byte v = rfid.PCD_ReadRegister(rfid.VersionReg);   // 0x91/0x92 = RC522 OK ; 0x00/0xFF = mal cable
  Serial.println(v == 0x00 || v == 0xFF ? "RC522 ABSENT : verifier le cablage" : "RC522 OK v" + String(v, HEX));
  Serial.println("PRET");
}

void loop() {
  // ---- OUTPUT : ordres de Qt (ou tapes dans le moniteur serie pour tester) ----
  char c = Serial.read();
  if (c == 'O') tourner(180);              // ouvrir le coffret
  if (c == 'F') tourner(0);                // fermer le coffret

  // ---- INPUT : badge ----
  if (rfid.PICC_IsNewCardPresent() && rfid.PICC_ReadCardSerial()) {
    uid = "";
    for (byte i = 0; i < rfid.uid.size; i++) {
      if (rfid.uid.uidByte[i] < 0x10) uid += "0";
      uid += String(rfid.uid.uidByte[i], HEX);
    }
    uid.toUpperCase();
    lu = millis();
    Serial.println("BADGE;" + uid);
    rfid.PICC_HaltA();
  }
  if (uid != "" && millis() - lu > VALIDITE) uid = "";   // badge expire

  // ponytail: le RC522 se fige parfois (chute de tension du servo) -> on le reinitialise toutes les 30 s (~50 ms)
  static unsigned long reinit = 0;
  if (millis() - reinit > 30000) { rfid.PCD_Init(); reinit = millis(); }

  // ---- INPUT : boutons (un appui par badge ; sans badge on envoie "ARRIVE;" et Qt affiche le refus) ----
  // Touches V / R du clavier (envoyees par Qt, ou tapees dans le moniteur serie) = memes boutons, en secours
  if (appuye(BTN_ARRIVE) || c == 'V') { Serial.println("ARRIVE;" + uid); uid = ""; }
  if (appuye(BTN_FIN)    || c == 'R') { Serial.println("FIN;" + uid);    uid = ""; }
}
