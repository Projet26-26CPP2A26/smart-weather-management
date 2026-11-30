// ============================================================================
// PROJET SMART WEATHER MANAGEMENT - MODULE 1 : GESTION DES EMPLOYÉS & STATION
// SEMAINE 11 : SCÉNARIO ARDUINO BIDIRECTIONNEL (INPUT ➡️ QT/BD & OUTPUT QT/BD ➡️ ARDUINO)
// ÉTUDIANTE : SALMA RIDENE
//
// SENS INPUT (Arduino -> QT & BD) :
//   - Télémétrie périodique (toutes les 3s) : Température, Humidité (DHT22),
//     Pluie (simulée par potentiomètre A0), Détection Gel.
//   - Format série : "T:28.50,H:65.30,R:120,GEL:0\n"
//   - Les données sont insérées dans RELEVE_METEO côté Qt.
//
// SENS OUTPUT (QT & BD -> Arduino) :
//   - "ALERT_ON"    : Active la sirène (buzzer pin 10) et LED rouge alerte (pin 9).
//   - "ALERT_OFF"   : Rétablit la LED verte nominale (pin 8) et coupe le buzzer.
//   - "VENTIL_ON"   : Active le relais/moteur de ventilation (pin 11) pour canicule.
//   - "VENTIL_OFF"  : Coupe le relais/moteur de ventilation (pin 11).
//   - "LCD_MSG:<txt>": Affiche le message de consigne envoyé par Qt sur l'écran LCD 1602.
//   - "STATUS"      : Retourne l'état matériel actuel ("STATUS:alert=X,ventil=Y,gel=Z").
//
// CONFORMITÉ ODDs (Composants recyclables, durables & basse consommation) :
//   - ODD 13 (Lutte changements climatiques) : Surveillance continue et alertes canicule/gel.
//   - ODD 12 (Consommation responsable) : Microcontrôleur réutilisable, capteurs basse conso,
//     composants RoHS reconditionnables.
//   - ODD 9 (Industrie, innovation et infrastructure) : Télémétrie ouverte bidirectionnelle UART.
// ============================================================================

#include <DHT.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

// ── Broches du matériel ──────────────────────────────────────────────────────
#define DHTPIN       2       // DHT22 → pin 2
#define DHTTYPE      DHT22
#define PIN_PLUIE    A0      // Potentiomètre / Capteur de pluie → A0
#define PIN_LED_V    8       // LED verte (État nominal)
#define PIN_LED_R    9       // LED rouge (Alerte critique)
#define PIN_BUZZER   10      // Buzzer actif (Alarme sonore)
#define PIN_VENTIL   11      // Relais / LED bleue (Ventilation / Refroidissement)

// ── Objets périphériques ─────────────────────────────────────────────────────
DHT dht(DHTPIN, DHTTYPE);
LiquidCrystal_I2C lcd(0x27, 16, 2);   // Adresse I2C 0x27, 16 colonnes, 2 lignes

// ── Variables d'état ─────────────────────────────────────────────────────────
bool alerteActive   = false;
bool ventilActive   = false;
bool gelDetecte     = false;
String dernierMsgLcd = "";
unsigned long dernierEnvoi = 0;
const unsigned long INTERVALLE_MS = 3000;   // Envoi télémétrie toutes les 3s

String serialBuffer = "";   // Tampon de réception série

// Caractère personnalisé : Goutte d'eau pour la pluie
byte charPluie[8] = {
  B00100, B00100, B01110, B11111,
  B11111, B01110, B00100, B00000
};

// ===========================================================================
void setup() {
  Serial.begin(9600);
  dht.begin();

  lcd.init();
  lcd.backlight();
  lcd.createChar(0, charPluie);

  pinMode(PIN_LED_V,   OUTPUT);
  pinMode(PIN_LED_R,   OUTPUT);
  pinMode(PIN_BUZZER,  OUTPUT);
  pinMode(PIN_VENTIL,  OUTPUT);

  // Initialisation à l'état nominal
  digitalWrite(PIN_LED_V,  HIGH);
  digitalWrite(PIN_LED_R,  LOW);
  digitalWrite(PIN_BUZZER, LOW);
  digitalWrite(PIN_VENTIL, LOW);

  lcd.setCursor(0, 0);
  lcd.print("Station INM S11 ");
  lcd.setCursor(0, 1);
  lcd.print("Init Capteurs...");
  delay(1800);
  lcd.clear();

  Serial.println("READY:StationMeteoINM_v2.0_S11");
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
  float temp = dht.readTemperature();
  float hum  = dht.readHumidity();
  int   pluie = analogRead(PIN_PLUIE);   // 0–1023

  if (isnan(temp)) temp = 25.0;
  if (isnan(hum))  hum  = 50.0;

  // Détection gel : Température < 3.0°C ET humidité > 80%
  gelDetecte = (temp < 3.0 && hum > 80.0);

  // Mise à jour de l'écran LCD 1602
  afficherLCD(temp, hum, pluie);

  // Transmission du relevé (Sens Input: Arduino ➡️ QT ➡️ Table RELEVE_METEO)
  Serial.print("T:");   Serial.print(temp,  2);
  Serial.print(",H:");  Serial.print(hum,   2);
  Serial.print(",R:");  Serial.print(pluie);
  Serial.print(",GEL:"); Serial.println(gelDetecte ? 1 : 0);
}

// ===========================================================================
// Affichage LCD dynamique selon l'état des actionneurs (Output) et télémétrie
// ===========================================================================
void afficherLCD(float temp, float hum, int pluie) {
  if (dernierMsgLcd.length() > 0) {
    // Si un message spécifique de consigne a été envoyé par Qt
    lcd.setCursor(0, 0);
    lcd.print("QT: ");
    lcd.print(dernierMsgLcd.substring(0, 12));
    lcd.setCursor(0, 1);
    lcd.print("T:"); lcd.print(temp, 1); lcd.print("C V:"); lcd.print(ventilActive ? "ON " : "OFF");
    return;
  }

  lcd.clear();
  if (alerteActive) {
    lcd.setCursor(0, 0);
    lcd.print("! ALERTE INM ! ");
    lcd.setCursor(0, 1);
    lcd.print("T:");
    lcd.print(temp, 1);
    lcd.print("C V:");
    lcd.print(ventilActive ? "ON " : "OFF");
  } else {
    // Ligne 0 : Température + Humidité + Indicateur Ventil
    lcd.setCursor(0, 0);
    lcd.print("T:");
    lcd.print(temp, 1);
    lcd.print("C H:");
    lcd.print((int)hum);
    lcd.print("% ");
    lcd.print(ventilActive ? "[V]" : "   ");

    // Ligne 1 : Pluie + Gel
    lcd.setCursor(0, 1);
    lcd.write(0); // Icône goutte
    lcd.print(":");
    int barres = map(pluie, 0, 1023, 0, 6);
    for (int i = 0; i < barres; i++) lcd.print("=");
    for (int i = barres; i < 6; i++) lcd.print(".");

    if (gelDetecte) {
      lcd.setCursor(12, 1);
      lcd.print("GEL!");
    } else {
      lcd.setCursor(12, 1);
      lcd.print("OK  ");
    }
  }
}

// ===========================================================================
// SENS OUTPUT : Exécution des commandes reçues de l'application Qt / Base de données
// ===========================================================================
void traiterCommande(const String &cmd) {
  if (cmd == "ALERT_ON") {
    alerteActive = true;
    digitalWrite(PIN_LED_V,  LOW);
    digitalWrite(PIN_LED_R,  HIGH);

    // Bips d'alerte rapides
    for (int i = 0; i < 3; i++) {
      digitalWrite(PIN_BUZZER, HIGH);
      delay(120);
      digitalWrite(PIN_BUZZER, LOW);
      delay(80);
    }
    Serial.println("ACK:ALERT_ON");

  } else if (cmd == "ALERT_OFF") {
    alerteActive = false;
    dernierMsgLcd = "";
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

  } else if (cmd.startsWith("LCD_MSG:")) {
    dernierMsgLcd = cmd.substring(8);
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("INM CONSIGNES:");
    lcd.setCursor(0, 1);
    lcd.print(dernierMsgLcd.substring(0, 16));
    Serial.print("ACK:LCD_MSG=");
    Serial.println(dernierMsgLcd);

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
