// TEST DU CABLAGE DES BOUTONS (a televerser seul, puis remettre sketch.ino)
// Moniteur serie a 9600 : affiche l'etat des broches toutes les 0,2 s. 1 = relache, 0 = appuye.
// Attendu : ARRIVEE fait passer D7 a 0, FIN fait passer D8 a 0. (D6 = servo, non teste.)
const byte BROCHES[] = {2, 3, 4, 5, 7, 8};

void setup() {
  Serial.begin(9600);
  for (byte p : BROCHES) pinMode(p, INPUT_PULLUP);
}

void loop() {
  for (byte p : BROCHES) {
    Serial.print("D"); Serial.print(p); Serial.print("="); Serial.print(digitalRead(p)); Serial.print("   ");
  }
  Serial.println();
  delay(200);
}
