// ============================================================================
// PROJET SMART WEATHER MANAGEMENT - MODULE 1 : GESTION DES EMPLOYÉS & STATION
// SEMAINE 11 : SCÉNARIO ARDUINO BIDIRECTIONNEL (SANS AFFICHEUR LCD)
// ÉTUDIANTE : SALMA RIDENE
//
// SENS INPUT (Arduino -> QT & BD) :
//   - Télémétrie périodique (toutes les 3s) : Température, Humidité (DHT22),
//     Pluie (potentiomètre A0), Détection Gel.
//   - Format série : "T:28.50,H:65.30,R:120,GEL:0\n"
//
// SENS OUTPUT (QT & BD -> Arduino) :
//   - "ALERT_ON"   : Active le buzzer (pin 10) et la LED rouge (pin 9).
//   - "ALERT_OFF"  : Rétablit la LED verte (pin 8) et coupe le buzzer.
//   - "VENTIL_ON"  : Active la ventilation (pin 11).
//   - "VENTIL_OFF" : Coupe la ventilation (pin 11).
//   - "STATUS"     : Retourne l'état matériel ("STATUS:alert=X,ventil=Y,gel=Z").
// ============================================================================

#include <DHT.h>

// ── Broches du matériel ──────────────────────────────────────────────────────
#define DHTPIN       2       // DHT22 → pin 2
#define DHTTYPE      DHT22
#define PIN_PLUIE    A0      // Potentiomètre / Capteur de pluie → A0
#define PIN_LED_V    8       // LED verte (État nominal)
#define PIN_LED_R    9       // LED rouge (Alerte critique)
#define PIN_BUZZER   10      // Buzzer actif (Alarme sonore)
#define PIN_VENTIL   11      // Relais / LED bleue (Ventilation)

DHT dht(DHTPIN, DHTTYPE);

// ── Variables d'état ─────────────────────────────────────────────────────────
bool alerteActive = false;
bool ventilActive = false;
bool gelDetecte   = false;
unsigned long dernierEnvoi = 0;
const unsigned long INTERVALLE_MS = 3000;   // Envoi télémétrie toutes les 3s

String serialBuffer = "";

// ===========================================================================
void setup() {
  Serial.begin(9600);
  dht.begin();

  pinMode(PIN_LED_V,   OUTPUT);
  pinMode(PIN_LED_R,   OUTPUT);
  pinMode(PIN_BUZZER,  OUTPUT);
  pinMode(PIN_VENTIL,  OUTPUT);

  // Initialisation à l'état nominal
  digitalWrite(PIN_LED_V,  HIGH);
  digitalWrite(PIN_LED_R,  LOW);
  digitalWrite(PIN_BUZZER, LOW);
  digitalWrite(PIN_VENTIL, LOW);

  Serial.println("READY:StationMeteoINM_v2.0_SansLCD");
}

// ===========================================================================
void loop() {
  // ── 1. SENS OUTPUT : Lecture des commandes entrantes depuis Qt ────────────
  while (Serial.available() > 0) {
    char c = (char)Serial.read();
    if (c == '\n' || c == '\r') {
      if (serialBuffer.length() > 0) {
        serialBuffer.trim();
        traiterCommande(serialBuffer);
        serialBuffer = "";
      }
    } else {
      serialBuffer += c;
    }
  }

  // ── 2. SENS INPUT : Émission périodique de la télémétrie vers Qt & BD ─────
  unsigned long maintenant = millis();
  if (maintenant - dernierEnvoi >= INTERVALLE_MS) {
    dernierEnvoi = maintenant;
    envoyerReleve();
  }
}

// ===========================================================================
// SENS INPUT : Mesure des capteurs et transmission UART vers l'application Qt
// ===========================================================================
void envoyerReleve() {
  float temp  = dht.readTemperature();
  float hum   = dht.readHumidity();
  int   pluie = analogRead(PIN_PLUIE);   // 0–1023

  if (isnan(temp)) temp = 25.0;
  if (isnan(hum))  hum  = 50.0;

  // Détection gel : Température < 3.0°C ET humidité > 80%
  gelDetecte = (temp < 3.0 && hum > 80.0);

  // Transmission du relevé (Sens Input: Arduino ➡️ QT ➡️ Table RELEVE_METEO)
  Serial.print("T:");    Serial.print(temp,  2);
  Serial.print(",H:");   Serial.print(hum,   2);
  Serial.print(",R:");   Serial.print(pluie);
  Serial.print(",GEL:"); Serial.println(gelDetecte ? 1 : 0);
}

// ===========================================================================
// SENS OUTPUT : Exécution des commandes reçues de l'application Qt / BD
// ===========================================================================
void traiterCommande(const String &cmd) {
  if (cmd == "ALERT_ON") {
    alerteActive = true;
    digitalWrite(PIN_LED_V, LOW);
    digitalWrite(PIN_LED_R, HIGH);

    for (int i = 0; i < 3; i++) {
      digitalWrite(PIN_BUZZER, HIGH);
      delay(120);
      digitalWrite(PIN_BUZZER, LOW);
      delay(80);
    }
    Serial.println("ACK:ALERT_ON");

  } else if (cmd == "ALERT_OFF") {
    alerteActive = false;
    digitalWrite(PIN_LED_R,  LOW);
    digitalWrite(PIN_LED_V,  HIGH);
    digitalWrite(PIN_BUZZER, LOW);
    Serial.println("ACK:ALERT_OFF");

  } else if (cmd == "VENTIL_ON") {
    ventilActive = true;
    digitalWrite(PIN_VENTIL, HIGH);
    Serial.println("ACK:VENTIL_ON");

  } else if (cmd == "VENTIL_OFF") {
    ventilActive = false;
    digitalWrite(PIN_VENTIL, LOW);
    Serial.println("ACK:VENTIL_OFF");

  } else if (cmd == "STATUS") {
    Serial.print("STATUS:alert=");
    Serial.print(alerteActive ? "1" : "0");
    Serial.print(",ventil=");
    Serial.print(ventilActive ? "1" : "0");
    Serial.print(",gel=");
    Serial.println(gelDetecte ? "1" : "0");

  } else if (cmd.startsWith("SEUIL_T:")) {
    float v = cmd.substring(8).toFloat();
    Serial.print("ACK:SEUIL_T=");
    Serial.println(v);

  } else {
    Serial.print("ERR:UNKNOWN_CMD=");
    Serial.println(cmd);
  }
}
