// ============================================================================
// PROJET SMART WEATHER MANAGEMENT - ARDUINO IDE (MONTAGE RÉEL -> QT & BD)
// ÉTUDIANTE : SALMA RIDENE
//   - 1 INPUT  : Capteur DHT11 (Pin D2) -> envoie vers Qt & BD (sans bibliothèque)
//   - 1 OUTPUT : Buzzer Piézo (Pin D10) -> piloté par Qt & BD
//
// Aucune bibliothèque externe requise ! Téléversez directement sur Arduino Uno.
// ============================================================================

#define DHTPIN      2       // INPUT  : Broche DATA (S) du DHT11 -> D2
#define PIN_BUZZER  10      // OUTPUT : Borne (+) du Buzzer Piézo -> D10

bool alerteActive = false;
bool gelDetecte   = false;
unsigned long dernierEnvoi = 0;
const unsigned long INTERVALLE_MS = 3000;   // Envoi vers Qt toutes les 3 secondes

String serialBuffer = "";

// ── Lecture directe du DHT11 (sans bibliothèque externe) ─────────────────────
bool lireDHT11(float &temp, float &hum) {
  uint8_t data[5] = {0, 0, 0, 0, 0};

  pinMode(DHTPIN, OUTPUT);
  digitalWrite(DHTPIN, LOW);
  delay(20);
  digitalWrite(DHTPIN, HIGH);
  delayMicroseconds(40);
  pinMode(DHTPIN, INPUT_PULLUP);

  auto attendre = [](int etat) -> bool {
    unsigned long t = micros();
    while (digitalRead(DHTPIN) == etat) {
      if (micros() - t > 100) return false;
    }
    return true;
  };

  if (!attendre(HIGH)) return false;
  if (!attendre(LOW))  return false;
  if (!attendre(HIGH)) return false;

  for (int i = 0; i < 40; i++) {
    if (!attendre(LOW)) return false;
    unsigned long debut = micros();
    if (!attendre(HIGH)) return false;
    if ((micros() - debut) > 40) {
      data[i / 8] |= (1 << (7 - (i % 8)));
    }
  }

  if (data[4] != ((data[0] + data[1] + data[2] + data[3]) & 0xFF)) return false;
  hum  = data[0] + data[1] * 0.1f;
  temp = data[2] + data[3] * 0.1f;
  return true;
}

// ============================================================================
void setup() {
  Serial.begin(9600);

  pinMode(PIN_BUZZER, OUTPUT);
  noTone(PIN_BUZZER);
  digitalWrite(PIN_BUZZER, LOW);

  // Bip court au démarrage pour confirmer que la carte est prête
  tone(PIN_BUZZER, 2000, 100);
  delay(150);
  noTone(PIN_BUZZER);
  digitalWrite(PIN_BUZZER, LOW);

  Serial.println("READY:StationMeteoINM_Reel");
}

// ============================================================================
void loop() {
  // 1. SENS OUTPUT : Lire les commandes venant de Qt / Base de Données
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

  // 2. SENS INPUT : Lire le DHT11 et envoyer vers Qt & BD toutes les 3s
  unsigned long maintenant = millis();
  if (maintenant - dernierEnvoi >= INTERVALLE_MS) {
    dernierEnvoi = maintenant;
    envoyerReleve();
  }
}

// ============================================================================
void envoyerReleve() {
  float temp = 0.0f;
  float hum  = 0.0f;

  if (!lireDHT11(temp, hum)) {
    Serial.println("ERR:DHT_READ_FAILED");
    return;
  }

  gelDetecte = (temp < 3.0f && hum > 80.0f);

  // Format exact lu par Qt (StationMeteo::parseLigneSerie)
  Serial.print("T:");    Serial.print(temp, 2);
  Serial.print(",H:");   Serial.print(hum, 2);
  Serial.print(",R:0");
  Serial.print(",GEL:"); Serial.println(gelDetecte ? 1 : 0);
}

// ============================================================================
void traiterCommande(const String &cmd) {
  if (cmd == "ALERT_ON" || cmd == "VENTIL_ON") {
    alerteActive = true;
    for (int i = 0; i < 3; i++) {
      tone(PIN_BUZZER, 2200);
      delay(180);
      noTone(PIN_BUZZER);
      digitalWrite(PIN_BUZZER, LOW);
      delay(100);
    }
    Serial.println("ACK:ALERT_ON");

  } else if (cmd == "ALERT_OFF" || cmd == "VENTIL_OFF") {
    alerteActive = false;
    noTone(PIN_BUZZER);
    digitalWrite(PIN_BUZZER, LOW);
    Serial.println("ACK:ALERT_OFF");

  } else if (cmd == "STATUS") {
    Serial.print("STATUS:alert=");
    Serial.print(alerteActive ? "1" : "0");
    Serial.print(",gel=");
    Serial.println(gelDetecte ? "1" : "0");
  }
}
