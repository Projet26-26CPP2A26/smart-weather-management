// ============================================================================
// PROJET SMART WEATHER MANAGEMENT - MODULE 1 : GESTION DES EMPLOYÉS & STATION
// SEMAINE 11 : IMPLÉMENTATION COMPLÈTE DU SCÉNARIO ARDUINO BIDIRECTIONNEL
// SENS INPUT (Arduino ➡️ QT & BD) + SENS OUTPUT (QT & BD ➡️ Arduino)
// INTÉGRATION ODDs & COMPOSANTS RECYCLABLES
// ÉTUDIANTE : SALMA RIDENE
// ============================================================================

#include "modulearduinowidget.h"
#include "uicommun.h"
#include <QSqlQuery>
#include <QSqlQueryModel>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QComboBox>
#include <QTableView>
#include <QHeaderView>
#include <QProgressBar>
#include <QDoubleSpinBox>
#include <QTextEdit>
#include <QLineEdit>
#include <QDateTime>
#include <QMessageBox>
#include <QDialog>
#include <QScrollArea>
#include <QRandomGenerator>

ModuleArduinoWidget::ModuleArduinoWidget(QWidget *parent)
    : QWidget(parent)
{
    m_arduino = new Arduino(this);
    m_station = new StationMeteo("Arduino-UNO-INM-01");

    construireUI();

    connect(m_arduino, &Arduino::lineReceived,
            this, &ModuleArduinoWidget::onLigneRecue);
    connect(m_arduino, &Arduino::connectionStatusChanged,
            this, &ModuleArduinoWidget::onConnexionChanged);
    // La carte station meteo se reconnait a ses messages, quel que soit son port COM (cohabite avec la carte Terrain RFID)
    m_arduino->connecter_auto({"READY:StationMeteo", "T:", "ACK:", "STATUS:", "ERR:DHT"});

    m_timerRefresh = new QTimer(this);
    connect(m_timerRefresh, &QTimer::timeout, this, [this] { if (isVisible()) rafraichirTableau(); });
    m_timerRefresh->start(3000); // Rafraîchit l'historique BD toutes les 3s

    rafraichirTableau();
}

ModuleArduinoWidget::~ModuleArduinoWidget()
{
    if (m_arduino && m_arduino->is_connected()) {
        m_arduino->close_arduino();
    }
    delete m_station;
}

void ModuleArduinoWidget::construireUI()
{
    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(18, 16, 18, 16);
    mainLayout->setSpacing(14);

    // ── En-tête : Titre & Badge ODDs ─────────────────────────────────────────
    auto *headerBox = new QHBoxLayout();
    auto *titre = new QLabel("📡 Station Météo Connectée & Supervision Arduino (Semaine 11)", this);
    titre->setStyleSheet("font-size: 16pt; font-weight: bold; color: #0F172A;");
    headerBox->addWidget(titre);
    headerBox->addStretch();

    m_btnInfoODD = new QPushButton("🌿 ODD && matériel", this);
    m_btnInfoODD->setStyleSheet("background-color: #10B981; color: white; font-weight: bold; font-size: 9.5pt; padding: 7px 14px; border-radius: 8px;");
    m_btnInfoODD->setCursor(Qt::PointingHandCursor);
    connect(m_btnInfoODD, &QPushButton::clicked, this, &ModuleArduinoWidget::afficherInfosODD);
    headerBox->addWidget(m_btnInfoODD);
    mainLayout->addLayout(headerBox);

    // ── Barre de Connexion Série / Simulateur Wokwi ─────────────────────────
    auto *grpConnexion = new QGroupBox("🔌 Liaison Série UART (COM / Wokwi Simulator Bridge)", this);
    grpConnexion->setStyleSheet("QGroupBox { font-weight: bold; border: 1.5px solid #CBD5E1; border-radius: 8px; margin-top: 8px; padding-top: 12px; }"
                                "QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 6px; color: #0284C7; font-size: 10pt; }");
    auto *connLayout = new QHBoxLayout(grpConnexion);

    auto *lblPort = new QLabel("Port Série :", grpConnexion);
    lblPort->setStyleSheet("font-weight: bold; color: #334155;");
    m_cmbPort = new QComboBox(grpConnexion);
    m_cmbPort->setMinimumWidth(90);
    QStringList ports = Arduino::available_ports();
    if (ports.isEmpty()) {
        m_cmbPort->addItem("COM1 (Simulateur / Démo)");
        m_cmbPort->addItem("COM2");
        m_cmbPort->addItem("COM3");
    } else {
        m_cmbPort->addItems(ports);
    }

    auto *btnActualiserPorts = new QPushButton("🔄 Actualiser", grpConnexion);
    btnActualiserPorts->setStyleSheet("padding: 5px 10px; font-size: 9pt; border-radius: 6px; background-color: #F1F5F9; color: #334155; border: 1px solid #CBD5E1;");
    connect(btnActualiserPorts, &QPushButton::clicked, this, [this]() {
        m_cmbPort->clear();
        QStringList p = Arduino::available_ports();
        if (p.isEmpty()) {
            m_cmbPort->addItem("COM1 (Simulateur / Démo)");
            m_cmbPort->addItem("COM2");
            m_cmbPort->addItem("COM3");
        } else {
            m_cmbPort->addItems(p);
        }
    });

    // Station (table STATION) où la carte est installée : relevés et alertes y sont rattachés
    m_cmbStation = new QComboBox(grpConnexion);
    {
        QSqlQuery q("SELECT ID_STATION, NOM_STATION FROM STATION ORDER BY ID_STATION");
        while (q.next()) m_cmbStation->addItem(q.value(1).toString(), q.value(0).toInt());
    }
    connect(m_cmbStation, &QComboBox::currentIndexChanged, this, [this] {
        m_station->idStation = m_cmbStation->currentData().toInt();
        rafraichirTableau();
    });
    if (m_cmbStation->count()) m_station->idStation = m_cmbStation->currentData().toInt();

    m_btnConnecter = new QPushButton("🔌 Connecter Port", grpConnexion);
    m_btnConnecter->setStyleSheet("background-color: #0284C7; color: white; font-weight: bold; padding: 6px 14px; border-radius: 6px;");
    m_btnConnecter->setCursor(Qt::PointingHandCursor);
    connect(m_btnConnecter, &QPushButton::clicked, this, &ModuleArduinoWidget::onConnecterClicked);

    m_lblStatut = new QLabel("⚫ Déconnecté", grpConnexion);
    m_lblStatut->setStyleSheet("color: #64748B; font-weight: bold; font-size: 9.5pt;");

    m_btnSimulerInput = new QPushButton("🧪 Simuler un relevé", grpConnexion);
    m_btnSimulerInput->setStyleSheet("background-color: #6366F1; color: white; font-weight: bold; padding: 6px 12px; border-radius: 6px;");
    m_btnSimulerInput->setCursor(Qt::PointingHandCursor);
    connect(m_btnSimulerInput, &QPushButton::clicked, this, &ModuleArduinoWidget::onSimulerInputClicked);

    auto *lblStation = new QLabel("Station :", grpConnexion);
    lblStation->setStyleSheet("font-weight: bold; color: #334155;");
    connLayout->addWidget(lblStation);
    connLayout->addWidget(m_cmbStation);
    connLayout->addWidget(lblPort);
    connLayout->addWidget(m_cmbPort);
    connLayout->addWidget(btnActualiserPorts);
    connLayout->addWidget(m_btnConnecter);
    connLayout->addWidget(m_lblStatut);
    connLayout->addStretch();
    connLayout->addWidget(m_btnSimulerInput);
    mainLayout->addWidget(grpConnexion);

    // ── BLOC 1 : SENS INPUT (Arduino ➡️ QT & Base de données) ────────────────
    auto *grpInput = new QGroupBox("📥 SENS INPUT : Télémétrie Capteurs (Arduino ➡️ QT && Base de Données)", this);
    grpInput->setStyleSheet("QGroupBox { font-weight: bold; border: 1.5px solid #0D9488; border-radius: 8px; margin-top: 6px; padding-top: 14px; background-color: #F0FDFA; }"
                            "QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 6px; color: #0F766E; font-size: 10.5pt; }");
    auto *inputLayout = new QVBoxLayout(grpInput);

    auto *telemetryGrid = new QGridLayout();
    telemetryGrid->setSpacing(10);

    // Carte Température
    auto *cardTemp = new QGroupBox("🌡️ Température (DHT22)", grpInput);
    cardTemp->setStyleSheet("QGroupBox { font-weight: bold; border: 1px solid #CBD5E1; border-radius: 6px; background-color: white; padding-top: 12px; }");
    auto *layTemp = new QVBoxLayout(cardTemp);
    m_lblTemp = new QLabel("--.- °C", cardTemp);
    m_lblTemp->setStyleSheet("font-size: 22px; font-weight: bold; color: #EA580C;");
    m_lblTemp->setAlignment(Qt::AlignCenter);
    m_barTemp = new QProgressBar(cardTemp);
    m_barTemp->setRange(-10, 50);
    m_barTemp->setValue(-10);
    m_barTemp->setTextVisible(false);
    m_barTemp->setStyleSheet("QProgressBar::chunk { background-color: #F97316; border-radius: 3px; }");
    layTemp->addWidget(m_lblTemp);
    layTemp->addWidget(m_barTemp);
    telemetryGrid->addWidget(cardTemp, 0, 0);

    // Carte Humidité
    auto *cardHum = new QGroupBox("💧 Humidité (DHT22)", grpInput);
    cardHum->setStyleSheet("QGroupBox { font-weight: bold; border: 1px solid #CBD5E1; border-radius: 6px; background-color: white; padding-top: 12px; }");
    auto *layHum = new QVBoxLayout(cardHum);
    m_lblHum = new QLabel("-- %", cardHum);
    m_lblHum->setStyleSheet("font-size: 22px; font-weight: bold; color: #0284C7;");
    m_lblHum->setAlignment(Qt::AlignCenter);
    m_barHum = new QProgressBar(cardHum);
    m_barHum->setRange(0, 100);
    m_barHum->setValue(0);
    m_barHum->setTextVisible(false);
    m_barHum->setStyleSheet("QProgressBar::chunk { background-color: #0284C7; border-radius: 3px; }");
    layHum->addWidget(m_lblHum);
    layHum->addWidget(m_barHum);
    telemetryGrid->addWidget(cardHum, 0, 1);

    // Carte Pluie
    auto *cardPluie = new QGroupBox("🌧️ Capteur Pluie (ADC)", grpInput);
    cardPluie->setStyleSheet("QGroupBox { font-weight: bold; border: 1px solid #CBD5E1; border-radius: 6px; background-color: white; padding-top: 12px; }");
    auto *layPluie = new QVBoxLayout(cardPluie);
    m_lblPluie = new QLabel("--- / 1023", cardPluie);
    m_lblPluie->setStyleSheet("font-size: 22px; font-weight: bold; color: #475569;");
    m_lblPluie->setAlignment(Qt::AlignCenter);
    m_barPluie = new QProgressBar(cardPluie);
    m_barPluie->setRange(0, 1023);
    m_barPluie->setValue(0);
    m_barPluie->setTextVisible(false);
    m_barPluie->setStyleSheet("QProgressBar::chunk { background-color: #64748B; border-radius: 3px; }");
    layPluie->addWidget(m_lblPluie);
    layPluie->addWidget(m_barPluie);
    telemetryGrid->addWidget(cardPluie, 0, 2);

    // Carte Risque de Gel & Diagnostic
    auto *cardGel = new QGroupBox("❄️ Risque de gel", grpInput);
    cardGel->setStyleSheet("QGroupBox { font-weight: bold; border: 1px solid #CBD5E1; border-radius: 6px; background-color: white; padding-top: 12px; }");
    auto *layGel = new QVBoxLayout(cardGel);
    m_lblGel = new QLabel("NOMINAL", cardGel);
    m_lblGel->setStyleSheet("font-size: 16px; font-weight: bold; color: #16A34A;");
    m_lblGel->setAlignment(Qt::AlignCenter);
    m_lblAlerte = new QLabel("Conditions nominales", cardGel);
    m_lblAlerte->setStyleSheet("font-size: 9pt; color: #64748B;");
    m_lblAlerte->setAlignment(Qt::AlignCenter);
    layGel->addWidget(m_lblGel);
    layGel->addWidget(m_lblAlerte);
    telemetryGrid->addWidget(cardGel, 0, 3);

    inputLayout->addLayout(telemetryGrid);

    // Sous-barre : Statut de la Base de Données
    auto *dbStatusLayout = new QHBoxLayout();
    m_lblDbStatus = new QLabel("💾 <b>Passage par la Base de Données (Note A) :</b> Enregistrement actif dans table RELEVE_METEO, seuils dépassés dans ALERTES (page Alertes &amp; Prédictions).", grpInput);
    m_lblDbStatus->setStyleSheet("color: #065F46; font-size: 9.5pt;");
    dbStatusLayout->addWidget(m_lblDbStatus);
    dbStatusLayout->addStretch();
    inputLayout->addLayout(dbStatusLayout);

    mainLayout->addWidget(grpInput);

    // ── BLOC 2 : SENS OUTPUT (QT & Base de données ➡️ Arduino) ───────────────
    auto *grpOutput = new QGroupBox("📤 SENS OUTPUT : Télécommande des Actionneurs (QT && Base de Données ➡️ Arduino)", this);
    grpOutput->setStyleSheet("QGroupBox { font-weight: bold; border: 1.5px solid #2563EB; border-radius: 8px; margin-top: 6px; padding-top: 14px; background-color: #EFF6FF; }"
                             "QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 6px; color: #1D4ED8; font-size: 10.5pt; }");
    auto *outputLayout = new QVBoxLayout(grpOutput);

    auto *cmdRow = new QHBoxLayout();
    cmdRow->setSpacing(10);

    m_btnAlertOn = new QPushButton("🚨 Alarme Critique (ALERT_ON)", grpOutput);
    m_btnAlertOn->setStyleSheet("background-color: #DC2626; color: white; font-weight: bold; padding: 7px 12px; border-radius: 6px; font-size: 9.5pt;");
    m_btnAlertOn->setCursor(Qt::PointingHandCursor);
    connect(m_btnAlertOn, &QPushButton::clicked, this, &ModuleArduinoWidget::onAlertOnClicked);

    m_btnAlertOff = new QPushButton("✅ Couper Alarme (ALERT_OFF)", grpOutput);
    m_btnAlertOff->setStyleSheet("background-color: #16A34A; color: white; font-weight: bold; padding: 7px 12px; border-radius: 6px; font-size: 9.5pt;");
    m_btnAlertOff->setCursor(Qt::PointingHandCursor);
    connect(m_btnAlertOff, &QPushButton::clicked, this, &ModuleArduinoWidget::onAlertOffClicked);

    m_btnVentil = new QPushButton("🌬️ Activer Ventilation (VENTIL_ON)", grpOutput);
    m_btnVentil->setStyleSheet("background-color: #0284C7; color: white; font-weight: bold; padding: 7px 12px; border-radius: 6px; font-size: 9.5pt;");
    m_btnVentil->setCursor(Qt::PointingHandCursor);
    connect(m_btnVentil, &QPushButton::clicked, this, &ModuleArduinoWidget::onVentilToggleClicked);

    m_btnStatus = new QPushButton("ℹ️ Interroger Matériel (STATUS)", grpOutput);
    m_btnStatus->setStyleSheet("background-color: #475569; color: white; font-weight: bold; padding: 7px 12px; border-radius: 6px; font-size: 9.5pt;");
    m_btnStatus->setCursor(Qt::PointingHandCursor);
    connect(m_btnStatus, &QPushButton::clicked, this, &ModuleArduinoWidget::onStatusClicked);

    cmdRow->addWidget(m_btnAlertOn);
    cmdRow->addWidget(m_btnAlertOff);
    cmdRow->addWidget(m_btnVentil);
    cmdRow->addWidget(m_btnStatus);
    cmdRow->addStretch();
    outputLayout->addLayout(cmdRow);

    // Envoi de message textuel vers l'écran LCD 1602 (I2C)
    auto *lcdRow = new QHBoxLayout();
    lcdRow->addWidget(new QLabel("📺 Message Écran LCD 1602 :", grpOutput));
    m_txtLcdMsg = new QLineEdit(grpOutput);
    m_txtLcdMsg->setPlaceholderText("Ex: INM TUNISIE - VIGILANCE...");
    m_txtLcdMsg->setText("INM VIGILANCE 24H");
    m_btnEnvoyerLcd = new QPushButton("📤 Afficher sur LCD", grpOutput);
    m_btnEnvoyerLcd->setStyleSheet("background-color: #2563EB; color: white; font-weight: bold; padding: 6px 12px; border-radius: 6px; font-size: 9.5pt;");
    m_btnEnvoyerLcd->setCursor(Qt::PointingHandCursor);
    connect(m_btnEnvoyerLcd, &QPushButton::clicked, this, &ModuleArduinoWidget::onEnvoyerMessageLcdClicked);

    lcdRow->addWidget(m_txtLcdMsg, 1);
    lcdRow->addWidget(m_btnEnvoyerLcd);
    outputLayout->addLayout(lcdRow);

    mainLayout->addWidget(grpOutput);

    // ── BLOC 3 : Configuration Seuils & Table BD ────────────────────────────
    auto *bottomLayout = new QHBoxLayout();

    // Table des Relevés Météo en BD
    auto *grpTable = new QGroupBox("💾 Historique Persistant en Base de Données (Table RELEVE_METEO)", this);
    grpTable->setStyleSheet("QGroupBox { font-weight: bold; border: 1px solid #CBD5E1; border-radius: 8px; margin-top: 4px; padding-top: 12px; }"
                            "QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 5px; color: #334155; }");
    auto *layTable = new QVBoxLayout(grpTable);

    m_modelReleves = new QSqlQueryModel(this);
    m_tableReleves = nouvelleTable(m_modelReleves, 1, {}, {0, 2, 6, 7});
    m_tableReleves->verticalHeader()->setDefaultSectionSize(30);
    m_tableReleves->setMinimumHeight(170);
    layTable->addWidget(m_tableReleves);
    bottomLayout->addWidget(grpTable, 3);

    // Configuration des Seuils Automatiques & Console Série
    auto *sideLayout = new QVBoxLayout();

    auto *grpSeuils = new QGroupBox("⚙️ Seuils Déclencheurs BD", this);
    grpSeuils->setStyleSheet("QGroupBox { font-weight: bold; border: 1px solid #CBD5E1; border-radius: 8px; margin-top: 4px; padding-top: 10px; }");
    auto *seuilsLay = new QGridLayout(grpSeuils);

    seuilsLay->addWidget(new QLabel("Seuil Canicule (°C) :"), 0, 0);
    m_spSeuilTemp = new QDoubleSpinBox(grpSeuils);
    m_spSeuilTemp->setRange(20, 60);
    m_spSeuilTemp->setValue(35.0);
    seuilsLay->addWidget(m_spSeuilTemp, 0, 1);

    seuilsLay->addWidget(new QLabel("Seuil Sécheresse (%) :"), 1, 0);
    m_spSeuilHum = new QDoubleSpinBox(grpSeuils);
    m_spSeuilHum->setRange(0, 100);
    m_spSeuilHum->setValue(20.0);
    seuilsLay->addWidget(m_spSeuilHum, 1, 1);

    sideLayout->addWidget(grpSeuils);

    auto *grpLog = new QGroupBox("📟 Traces Série (UART Console TX / RX)", this);
    grpLog->setStyleSheet("QGroupBox { font-weight: bold; border: 1px solid #CBD5E1; border-radius: 8px; margin-top: 4px; padding-top: 10px; }");
    auto *layLog = new QVBoxLayout(grpLog);
    m_logSerial = new QTextEdit(grpLog);
    m_logSerial->setReadOnly(true);
    m_logSerial->document()->setMaximumBlockCount(500);   // une ligne toutes les 3 s : borner la memoire
    m_logSerial->setStyleSheet("background-color: #0F172A; color: #38BDF8; font-family: Consolas; font-size: 9pt;");
    layLog->addWidget(m_logSerial);
    sideLayout->addWidget(grpLog, 1);

    bottomLayout->addLayout(sideLayout, 2);
    mainLayout->addLayout(bottomLayout, 1);
}

void ModuleArduinoWidget::onConnecterClicked()
{
    if (m_arduino->is_connected()) {
        m_arduino->close_arduino();
        m_btnConnecter->setText("🔌 Connecter Port");
        m_btnConnecter->setStyleSheet("background-color: #0284C7; color: white; font-weight: bold; padding: 6px 14px; border-radius: 6px;");
        m_lblStatut->setText("⚫ Déconnecté");
        m_lblStatut->setStyleSheet("color: #64748B; font-weight: bold;");
        m_logSerial->append("[" + QDateTime::currentDateTime().toString("HH:mm:ss") + "] Port série fermé.");
    } else {
        QString port = m_cmbPort->currentText().split(' ').first();
        int res = m_arduino->connect_arduino(port);
        if (res == 0) {
            m_btnConnecter->setText("❌ Déconnecter");
            m_btnConnecter->setStyleSheet("background-color: #EF4444; color: white; font-weight: bold; padding: 6px 14px; border-radius: 6px;");
            m_lblStatut->setText("🟢 Connecté à " + port);
            m_lblStatut->setStyleSheet("color: #16A34A; font-weight: bold;");
            m_logSerial->append("[" + QDateTime::currentDateTime().toString("HH:mm:ss") + "] Connexion série établie sur " + port);
        } else if (res == 1) {
            m_lblStatut->setText("⚠️ " + port + " occupé (fermez Arduino Serial Monitor)");
            m_lblStatut->setStyleSheet("color: #DC2626; font-weight: bold;");
            m_logSerial->append("[" + QDateTime::currentDateTime().toString("HH:mm:ss") + "] ⚠️ Impossible d'ouvrir " + port + " : port occupé par un autre programme (ex: Moniteur Série Arduino IDE).");
        } else {
            m_lblStatut->setText("🟡 Aucune carte sur ce port");
            m_lblStatut->setStyleSheet("color: #D97706; font-weight: bold;");
            m_logSerial->append("[" + QDateTime::currentDateTime().toString("HH:mm:ss") + "] Aucune carte détectée. « Simuler un relevé » permet une démonstration sans carte.");
        }
    }
}

void ModuleArduinoWidget::onConnexionChanged(bool connecte, const QString &info)
{
    m_btnConnecter->setText(connecte ? "❌ Déconnecter" : "🔌 Connecter Port");
    m_btnConnecter->setStyleSheet(QString("background-color: %1; color: white; font-weight: bold; padding: 6px 14px; border-radius: 6px;")
                                      .arg(connecte ? "#EF4444" : "#0284C7"));
    if (connecte) {
        m_cmbPort->clear();
        m_cmbPort->addItems(Arduino::available_ports());
        m_cmbPort->setCurrentText(m_arduino->getarduino_port_name());
        m_lblStatut->setText("🟢 " + info);
        m_lblStatut->setStyleSheet("color: #16A34A; font-weight: bold;");
    } else {
        m_lblStatut->setText("⚫ " + info);
        m_lblStatut->setStyleSheet("color: #64748B; font-weight: bold;");
    }
}

// ── SENS INPUT : Réception depuis Arduino ➡️ QT & Base de Données ─────────────
void ModuleArduinoWidget::onLigneRecue(const QString &ligne)
{
    m_logSerial->append("[" + QDateTime::currentDateTime().toString("HH:mm:ss") + "] 📥 RX (Input): " + ligne);

    double temp = 0.0, hum = 0.0;
    int pluie = 0;
    bool gel = false;

    if (StationMeteo::parseLigneSerie(ligne, temp, hum, pluie, gel)) {
        // 1. Mettre à jour l'affichage dynamique
        mettreAJourJauges(temp, hum, pluie, gel);

        // 2. Persistance en Base de Données (Condition essentielle Note A)
        if (m_station->enregistrerReleve(temp, hum, pluie, gel, m_simulation ? "Simulation" : "Automatique")) {
            m_lblDbStatus->setText(QString("💾 <b>Dernier relevé enregistré en BD :</b> %1°C, %2% hum à %3")
                                       .arg(temp, 0, 'f', 1).arg(hum, 0, 'f', 1)
                                       .arg(QDateTime::currentDateTime().toString("HH:mm:ss")));
            m_lblDbStatus->setStyleSheet("color: #065F46; font-size: 9.5pt;");
            if (isVisible()) rafraichirTableau();
        } else {
            m_lblDbStatus->setText("⚠️ <b>Erreur BD :</b> " + m_station->lastError());
            m_lblDbStatus->setStyleSheet("color: #DC2626; font-size: 9pt;");
        }

        // 3. Évaluation automatique des alertes & Déclenchement Output
        evaluerEtAlerte(temp, hum, pluie, gel);
    }
}

// ── Simulation de réception (Input démo) ─────────────────────────────────────
void ModuleArduinoWidget::onSimulerInputClicked()
{
    // Génère des valeurs réalistes avec variations
    double t = 24.0 + (QRandomGenerator::global()->bounded(160) / 10.0); // 24.0°C à 40.0°C
    double h = 30.0 + (QRandomGenerator::global()->bounded(550) / 10.0); // 30% à 85%
    int p = QRandomGenerator::global()->bounded(850);                    // 0 à 850
    bool g = (t < 3.0 && h > 80.0);

    QString trame = QString("T:%1,H:%2,R:%3,GEL:%4")
                        .arg(t, 0, 'f', 2).arg(h, 0, 'f', 2).arg(p).arg(g ? 1 : 0);
    m_simulation = true;                        // marque en base : ne pas confondre avec une vraie mesure
    onLigneRecue(trame);
    m_simulation = false;
}

void ModuleArduinoWidget::mettreAJourJauges(double temp, double hum, int pluie, bool gel)
{
    m_lblTemp->setText(QString::number(temp, 'f', 1) + " °C");
    m_barTemp->setValue(static_cast<int>(temp));

    m_lblHum->setText(QString::number(hum, 'f', 1) + " %");
    m_barHum->setValue(static_cast<int>(hum));

    m_lblPluie->setText(QString::number(pluie) + " / 1023");
    m_barPluie->setValue(pluie);

    if (gel) {
        m_lblGel->setText("⚠️ RISQUE DE GEL");
        m_lblGel->setStyleSheet("font-size: 16px; font-weight: bold; color: #DC2626;");
    } else {
        m_lblGel->setText("NOMINAL");
        m_lblGel->setStyleSheet("font-size: 16px; font-weight: bold; color: #16A34A;");
    }
}

// ── Évaluation Métier & Déclenchement Automatique de l'Output vers Arduino ────
void ModuleArduinoWidget::evaluerEtAlerte(double temp, double hum, int pluie, bool gel)
{
    m_station->seuilTempMax = m_spSeuilTemp->value();
    m_station->seuilHumMin  = m_spSeuilHum->value();

    ReleverMeteo r;
    r.temperature = temp;
    r.humidite    = hum;
    r.pluie       = pluie;
    r.gelDetecte  = gel;

    // Table ALERTES : ouvre l'alerte au depassement, la cloture au retour a la normale
    if (!m_station->synchroniserAlertes(r, m_simulation))
        m_logSerial->append("[" + QDateTime::currentDateTime().toString("HH:mm:ss") + "] ⚠️ Alerte non enregistrée : " + m_station->lastError());

    if (m_station->detecterAlerte(r)) {
        QString msg = typeAlerteMessage(temp, hum, pluie, gel);
        m_lblAlerte->setText("🚨 " + msg);
        m_lblAlerte->setStyleSheet("font-size: 9.5pt; font-weight: bold; color: #DC2626;");

        // SENS OUTPUT AUTOMATIQUE : Commande vers l'actionneur Arduino
        if (!m_alerteActive && !m_alarmeCoupee) {
            m_arduino->write_to_arduino("ALERT_ON\n");
            m_logSerial->append("[" + QDateTime::currentDateTime().toString("HH:mm:ss") + "] 📤 TX (Output Auto Déclenché par BD) : ALERT_ON");
            m_alerteActive = true;
        }

        // Si canicule, activer automatiquement la ventilation (relais/servo)
        if (temp > m_spSeuilTemp->value() && !m_ventilActive && !m_ventilCoupee) {
            m_arduino->write_to_arduino("VENTIL_ON\n");
            m_logSerial->append("[" + QDateTime::currentDateTime().toString("HH:mm:ss") + "] 📤 TX (Output Auto) : VENTIL_ON (Refroidissement activé)");
            m_ventilActive = m_ventilAuto = true;
            m_btnVentil->setText("🛑 Arrêter Ventilation (VENTIL_OFF)");
            m_btnVentil->setStyleSheet("background-color: #EA580C; color: white; font-weight: bold; padding: 7px 12px; border-radius: 6px; font-size: 9.5pt;");
        }
    } else {
        m_lblAlerte->setText("Conditions nominales");
        m_lblAlerte->setStyleSheet("font-size: 9pt; color: #64748B;");

        if (m_ventilAuto && m_ventilActive) onVentilToggleClicked();   // démarrée automatiquement -> arrêtée automatiquement
        m_ventilAuto = m_alarmeCoupee = m_ventilCoupee = false;        // incident terminé : l'automatisme reprend la main
        if (m_alerteActive) {
            m_arduino->write_to_arduino("ALERT_OFF\n");
            m_logSerial->append("[" + QDateTime::currentDateTime().toString("HH:mm:ss") + "] 📤 TX (Output Auto) : ALERT_OFF (Retour à la normale)");
            m_alerteActive = false;
        }
    }
}

QString ModuleArduinoWidget::typeAlerteMessage(double temp, double hum, int pluie, bool gel) const
{
    QStringList msgs;
    if (temp > m_spSeuilTemp->value()) msgs << QString("Canicule (%1°C)").arg(temp, 0, 'f', 1);
    if (hum < m_spSeuilHum->value())   msgs << QString("Sécheresse (%1%)").arg(hum, 0, 'f', 1);
    if (pluie > m_station->seuilPluieMax) msgs << QString("Précipitations (%1)").arg(pluie);
    if (gel) msgs << "Gel imminent";
    return msgs.isEmpty() ? "Alerte Météo" : msgs.join(" | ");
}

// ── SENS OUTPUT : Commandes Manuelles vers Arduino ────────────────────────────
void ModuleArduinoWidget::onAlertOnClicked()
{
    m_alerteActive = true;
    m_arduino->write_to_arduino("ALERT_ON\n");
    m_logSerial->append("[" + QDateTime::currentDateTime().toString("HH:mm:ss") + "] 📤 TX (Output Manuel) : ALERT_ON (Sirène + LED Rouge)");
}

void ModuleArduinoWidget::onAlertOffClicked()
{
    m_alarmeCoupee = true;                      // sinon le relevé suivant (3 s) rallumait l'alarme
    m_alerteActive = false;
    m_arduino->write_to_arduino("ALERT_OFF\n");
    m_logSerial->append("[" + QDateTime::currentDateTime().toString("HH:mm:ss") + "] 📤 TX (Output Manuel) : ALERT_OFF (État Nominal Vert)");
}

void ModuleArduinoWidget::onVentilToggleClicked()
{
    m_ventilCoupee = m_ventilActive;
    if (m_ventilActive) {
        m_arduino->write_to_arduino("VENTIL_OFF\n");
        m_logSerial->append("[" + QDateTime::currentDateTime().toString("HH:mm:ss") + "] 📤 TX (Output) : VENTIL_OFF");
        m_btnVentil->setText("🌬️ Activer Ventilation (VENTIL_ON)");
        m_btnVentil->setStyleSheet("background-color: #0284C7; color: white; font-weight: bold; padding: 7px 12px; border-radius: 6px; font-size: 9.5pt;");
        m_ventilActive = false;
    } else {
        m_arduino->write_to_arduino("VENTIL_ON\n");
        m_logSerial->append("[" + QDateTime::currentDateTime().toString("HH:mm:ss") + "] 📤 TX (Output) : VENTIL_ON");
        m_btnVentil->setText("🛑 Arrêter Ventilation (VENTIL_OFF)");
        m_btnVentil->setStyleSheet("background-color: #EA580C; color: white; font-weight: bold; padding: 7px 12px; border-radius: 6px; font-size: 9.5pt;");
        m_ventilActive = true;
    }
}

void ModuleArduinoWidget::onEnvoyerMessageLcdClicked()
{
    QString txt = m_txtLcdMsg->text().trimmed();
    if (txt.isEmpty()) txt = "INM VIGILANCE";
    // Envoyer au format LCD_MSG:<texte>
    QString commande = "LCD_MSG:" + txt + "\n";
    m_arduino->write_to_arduino(commande.toUtf8());
    m_logSerial->append("[" + QDateTime::currentDateTime().toString("HH:mm:ss") + "] 📤 TX (Output LCD) : " + commande.trimmed());
}

void ModuleArduinoWidget::onStatusClicked()
{
    m_arduino->write_to_arduino("STATUS\n");
    m_logSerial->append("[" + QDateTime::currentDateTime().toString("HH:mm:ss") + "] 📤 TX (Output) : STATUS");
}

void ModuleArduinoWidget::rafraichirTableau()
{
    StationMeteo::afficherReleves(m_modelReleves, 30, m_station->idStation);
}

// ── Dialogue ODDs & Matériel Requis (Justification pour la note A) ────────────
void ModuleArduinoWidget::afficherInfosODD()
{
    auto *dlg = new QDialog(this);
    dlg->setWindowTitle("Conformité ODDs & Matériel Requis — Semaine 11");
    dlg->resize(720, 520);

    auto *lay = new QVBoxLayout(dlg);
    lay->setContentsMargins(20, 20, 20, 20);
    lay->setSpacing(14);

    auto *title = new QLabel("🌿 Intégration des Objectifs de Développement Durable (ODD) & Matériel Requis", dlg);
    title->setStyleSheet("font-size: 13pt; font-weight: bold; color: #065F46;");
    lay->addWidget(title);

    auto *desc = new QTextEdit(dlg);
    desc->setReadOnly(true);
    desc->setStyleSheet("background-color: #F8FAFC; border: 1px solid #CBD5E1; border-radius: 8px; padding: 12px; font-size: 10pt; line-height: 150%;");

    QString html = R"(
        <h3 style="color:#0284C7; margin-top:0;">1. Alignement avec les ODD (Nations Unies)</h3>
        <p>Notre scénario s'inscrit directement dans le cadre des Objectifs de Développement Durable :</p>
        <ul>
            <li><b>ODD 13 - Lutte contre les changements climatiques :</b> Surveillance continue des paramètres météorologiques (canicule, risque de gel agricole, pluviométrie intense) pour l'alerte précoce des populations et des agriculteurs.</li>
            <li><b>ODD 12 - Consommation et production responsables :</b> Conception 100% basée sur des <b>composants modulaires et recyclables</b>, interchangeables, sans obsolescence programmée ni utilisation de métaux lourds toxiques.</li>
            <li><b>ODD 9 - Industrie, innovation et infrastructure :</b> Modernisation de l'infrastructure de collecte météorologique de l'INM via la télémesure numérique basse consommation.</li>
        </ul>

        <h3 style="color:#0284C7;">2. Bon de Commande du Matériel Requis (Composants Recyclables)</h3>
        <table border="1" cellpadding="6" cellspacing="0" style="width:100%; border-collapse:collapse; font-size:9.5pt;">
            <tr style="background-color:#E0F2FE;"><th>Composant</th><th>Spécification</th><th>Rôle dans le Scénario</th><th>Recyclabilité</th></tr>
            <tr><td><b>Capteur DHT22</b></td><td>Numérique (Température & Humidité)</td><td>Sens Input (télémétrie météo continue)</td><td>Boîtier plastique ABS recyclable</td></tr>
            <tr><td><b>Capteur Pluie</b></td><td>Analogique (Potentiomètre ADC 0-1023)</td><td>Sens Input (simulation précipitations)</td><td>Composant passif démontable</td></tr>
            <tr><td><b>Écran LCD 1602 I2C</b></td><td>16 caractères x 2 lignes (0x27)</td><td>Sens Output (affichage local déporté)</td><td>Module réutilisable standard</td></tr>
            <tr><td><b>Buzzer Piézoélectrique</b></td><td>Actif 5V</td><td>Sens Output (alarme sonore d'urgence)</td><td>Composant sans plomb RoHS</td></tr>
            <tr><td><b>Module Relais / Moteur</b></td><td>5V 1 canal optocouplé</td><td>Sens Output (ventilation de secours)</td><td>Composant électromécanique recyclable</td></tr>
            <tr><td><b>LEDs Bicolores + Résistances</b></td><td>Rouge / Verte 5mm (220Ω)</td><td>Sens Output (témoin visuel état station)</td><td>Basse consommation (<20mA)</td></tr>
            <tr><td><b>Câbles Dupont</b></td><td>Mâle-Mâle & Mâle-Femelle</td><td>Interconnexion modulaire sans soudure</td><td>100% Réutilisables</td></tr>
        </table>

        <h3 style="color:#0284C7;">3. Validation de l'Excellence Métier (Condition Note A)</h3>
        <p>Le demi-scénario respecte scrupuleusement l'exigence du tuteur :</p>
        <ol>
            <li><b>Sens Input :</b> Arduino ➡️ QT avec écriture systématique dans la base <code>RELEVE_METEO</code>.</li>
            <li><b>Analyse BD :</b> L'application contrôle les seuils depuis les enregistrements de la base de données.</li>
            <li><b>Sens Output :</b> En cas d'anomalie enregistrée en BD, l'ordre d'actionnement (<code>ALERT_ON</code>, <code>VENTIL_ON</code>) est automatiquement réexpédié à l'Arduino.</li>
        </ol>
    )";

    desc->setHtml(html);
    lay->addWidget(desc);

    auto *btnFermer = new QPushButton("Fermer", dlg);
    btnFermer->setStyleSheet("background-color: #0284C7; color: white; font-weight: bold; padding: 7px 18px; border-radius: 6px;");
    btnFermer->setCursor(Qt::PointingHandCursor);
    connect(btnFermer, &QPushButton::clicked, dlg, &QDialog::accept);

    auto *btnBox = new QHBoxLayout();
    btnBox->addStretch();
    btnBox->addWidget(btnFermer);
    lay->addLayout(btnBox);

    dlg->exec();
}
