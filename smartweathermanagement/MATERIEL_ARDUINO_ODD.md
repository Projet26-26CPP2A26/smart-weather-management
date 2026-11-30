# 📋 Cahier des Charges Matériel Arduino & Conformité ODDs (Semaine 11)
**Projet :** SmartWeather Management — Module 1 : Gestion des Employés & Station Météo Connectée  
**Étudiante :** Salma Ridene  
**Institution :** ESPRIT / Institut National de la Météorologie (INM)  
**Année universitaire :** 2026/2027  

---

## 1. Description du Scénario Bidirectionnel (Note A)

Le module implémente une communication série UART bidirectionnelle complète à 9600 bauds entre la station météo embarquée (Arduino Uno) et l'application Qt, **avec passage systématique et persistance en base de données** (Oracle avec réplication locale SQLite).

### ➡️ Sens Input : Arduino ➡️ Qt ➡️ Base de Données
1. **Mesure des capteurs :** L'Arduino mesure en continu la température (°C), l'humidité relative (%) via le capteur numérique DHT22, et le niveau de précipitations via le capteur analogique A0 (0 à 1023).
2. **Détection locale de gel :** L'algorithme embarqué calcule le risque de gel ($T < 3.0^\circ\text{C}$ et $H > 80\%$).
3. **Format de trame série :**
   ```text
   T:28.50,H:65.30,R:120,GEL:0\n
   ```
4. **Passage par la Base de Données :** L'application Qt parse la trame reçue et l'insère immédiatement dans la table `RELEVE_METEO` avec horodatage précis et identifiant de station (`ID_STATION`).
5. **Mise à jour IHM :** Les jauges, thermomètres dynamiques et compteurs météo sont rafraîchis en temps réel.

### ⬅️ Sens Output : Qt ➡️ Base de Données ➡️ Arduino (Actionneurs)
1. **Évaluation métier dans la Base de Données :** L'application Qt interroge les seuils de vigilance enregistrés (`SEUIL_TEMP_MAX`, `SEUIL_HUM_MIN`, `SEUIL_PLUIE_MAX`). Dès qu'un seuil est franchi :
   - Un enregistrement d'incident est créé dans la table `ALERTE_METEO`.
   - L'application déclenche automatiquement les actionneurs physiques appropriés sur l'Arduino.
2. **Commandes envoyées aux actionneurs :**
   - `ALERT_ON` : Déclenche le buzzer piézoélectrique (bips sonores) et allume la LED rouge de vigilance critique (extinction de la LED verte).
   - `ALERT_OFF` : Coupe l'alarme sonore, éteint la LED rouge et rallume la LED verte (état nominal).
   - `VENTIL_ON` : Active le module relais sur la broche numérique D11 (mise en marche du ventilateur de refroidissement du boîtier lors de fortes chaleurs).
   - `VENTIL_OFF` : Coupe le module relais de ventilation.
   - `LCD_MSG:<texte>` : Écrit un message de consigne prioritaire ou de vigilance (ex: *"INM VIGILANCE 24H"*) directement sur les 2 lignes de l'afficheur LCD 1602 I2C.
   - `STATUS` : Interroge la carte pour recevoir l'état instantané des actionneurs (`STATUS:alert=X,ventil=Y,gel=Z`).

---

## 2. Bon de Commande du Matériel Requis (Hors Arduino & Breadboard)

Conformément à la consigne de la Semaine 11, tous les composants ont été sélectionnés pour être **modulaires, pérennes et hautement recyclables** :

| N° | Composant | Rôle & Fonction | Spécification Technique | Justification Recyclable & Durabilité | Quantité |
|:--:|:---|:---|:---|:---|:---:|
| 1 | **Capteur DHT22 (AM2302)** | Mesure précise de température & humidité | Numérique 1-Wire, -40 à +80°C (±0.5°C), 0-100% RH | Boîtier plastique ABS recyclable, composant RoHS sans plomb, détachable sans soudure | 1 |
| 2 | **Capteur de Pluie / Potentiomètre 10kΩ** | Détection du niveau d'eau / pluviométrie | Sortie analogique 0–5V (résolution 10 bits sur A0) | Piste cermet durable, broches standards réutilisables | 1 |
| 3 | **Écran LCD 1602 avec module I2C (PCF8574)** | Affichage télémétrie locale & consignes Qt | 16 colonnes × 2 lignes, rétroéclairage LED faible conso, 4 fils (VCC, GND, SDA, SCL) | Module I2C réutilisable à vie pour d'autres projets, connecteur débrochable | 1 |
| 4 | **Module Relais 5V 1 canal (Optocouplé)** | Commande de puissance pour ventilateur / refroidissement | Entrée 5V TTL (Pin D11), contact sec 10A / 250VAC | Composant électromécanique entièrement recyclable et démontable | 1 |
| 5 | **Buzzer Actif 5V** | Alerte sonore en cas de dépassement de seuil | 5V DC, 85 dB à 10 cm, commande tout-ou-rien | Boîtier PBT recyclable, réutilisable pour tous modules d'alerte | 1 |
| 6 | **LEDs 5mm (Verte, Rouge, Bleue)** | Indication visuelle de l'état du système | 20 mA, haute luminosité, 2.2V - 3.2V | Longue durée de vie (>50 000 heures), basse consommation | 3 |
| 7 | **Résistances 220 Ω (1/4 W)** | Protection et limitation de courant des LEDs | Couche métallique, tolérance 1% | Standard électronique réutilisable indéfiniment | 3 |
| 8 | **Jeu de câbles Dupont (M-M / M-F)** | Raccordement sans soudure de la maquette | Cuivre étamé, gaine PVC souple, 20 cm | Zéro déchet de soudure, 100% réutilisables d'un atelier à l'autre | 1 lot (20) |

---

## 3. Conformité aux Objectifs de Développement Durable (ODD)

L'intégration de la station météo dans l'infrastructure de l'INM s'inscrit directement dans 3 Objectifs de Développement Durable des Nations Unies :

### 🌍 ODD 13 : Mesures relatives à la lutte contre les changements climatiques
- **Surveillance environnementale en temps réel :** Collecte continue des indicateurs micro-climatiques locaux (sécheresse, risque d'inondation par fortes pluies, canicule, gel).
- **Prévention précoce des catastrophes :** Déclenchement automatique des alertes en base de données et sur le terrain pour protéger les récoltes agricoles et les infrastructures de transport.

### ♻️ ODD 12 : Consommation et production responsables
- **Conception sans soudure (Zero-Waste Prototyping) :** Utilisation exclusive de connecteurs Dupont débrochables permettant de démonter et réaffecter 100% des capteurs et actionneurs après expérimentation.
- **Conformité stricte RoHS :** Tous les composants sélectionnés sont certifiés exempts de métaux lourds toxiques (plomb, cadmium, mercure).
- **Sobriété énergétique :** La station fonctionne à très basse tension (5V DC) et consomme moins de 1.5 Watts en régime nominal.

### 💡 ODD 9 : Industrie, innovation et infrastructure
- **Interopérabilité ouverte :** Protocole série documenté et interfaçage avec un système d'information météorologique moderne développé en C++/Qt et SQL.
- **Infrastructure résiliente :** Fonctionnement décentralisé capable d'assurer la sécurité locale même en cas de coupure réseau temporaire grâce au traitement autonome de la carte Arduino.

---

## 4. Guide de Démonstration pour la Validation Tuteur

Pour démontrer la conformité et l'obtention de la **Note A** :

1. **Lancement de l'application :**
   - Ouvrir l'application SmartWeather Management.
   - Aller sur l'onglet **"Station Météo & Arduino"**.
   - Cliquer sur le bouton vert **"🌿 Conformité ODDs & Matériel Requis"** pour faire apparaître le rapport officiel.

2. **Démonstration du Sens Input (Arduino ➡️ Qt & BD) :**
   - Cliquer sur **"Connecter"** (ou sur **"⚡ Simuler Trame Reçue"** si démonstration sans câble USB branché).
   - Constater la mise à jour immédiate des jauges de température, d'humidité et de pluie.
   - Constater l'insertion immédiate de la ligne dans la table `RELEVE_METEO` visible dans le tableau d'historique en bas d'écran.

3. **Démonstration du Sens Output (Qt & BD ➡️ Arduino) :**
   - **Mode Automatique :** Abaisser le seuil de température à 25°C : la base de données et Qt détectent l'anomalie, insèrent l'alerte dans `ALERTE_METEO`, et envoient immédiatement `ALERT_ON` et `VENTIL_ON`.
   - **Mode Manuel :** Cliquer sur **"🚨 Alarme Critique (ALERT_ON)"** : la LED rouge s'allume et le buzzer s'active. Cliquer sur **"✅ Couper Alarme"** pour revenir au vert.
   - **Consigne LCD :** Saisir un texte dans le champ *"Message Écran LCD 1602"* et cliquer sur **"📤 Afficher sur LCD"** : le message s'affiche instantanément sur la ligne supérieure de l'afficheur.
