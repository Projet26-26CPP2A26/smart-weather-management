#include "ventpluiewidget.h"
#include "arduino.h"
#include "connection.h"
#include "stationmeteo.h"
#include "uicommun.h"

#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QSqlQuery>
#include <QSqlQueryModel>
#include <QTableView>
#include <QVBoxLayout>
#include <QtMath>

int VentPluieWidget::niveauVent(double v)  { return v >= 70 ? 3 : v >= 50 ? 2 : v >= 30 ? 1 : 0; }
int VentPluieWidget::niveauPluie(double p) { return p >= 30 ? 3 : p >= 15 ? 2 : p >= 5 ? 1 : 0; }

static const char *NOMS[] = {"Vert : normal", "Jaune : vigilance", "Orange : danger", "Rouge : alerte maximale"};
static const char *COULEURS[] = {"#2e9b6f", "#e0c21e", "#e08a1e", "#d64545"};

// ------------------------------------------------------------------ Cadran
CadranAlerte::CadranAlerte(QWidget *parent) : QWidget(parent) { setMinimumSize(220, 130); }

void CadranAlerte::setNiveau(int n) { m_niveau = qBound(0, n, 3); update(); }

void CadranAlerte::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const int r = qMin(width() / 2, height()) - 12;
    const QPointF c(width() / 2.0, height() - 9);
    const QRectF cadre(c.x() - r, c.y() - r, 2 * r, 2 * r);
    for (int i = 0; i < 4; ++i) {                         // 4 secteurs de 45°, du vert au rouge
        QPainterPath secteur(c);
        secteur.arcTo(cadre, 180 - i * 45, -45);
        secteur.closeSubpath();
        p.fillPath(secteur, QColor(COULEURS[i]));
    }
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::white);
    p.drawEllipse(c, r * 0.55, r * 0.55);
    const double angle = qDegreesToRadians(180.0 - m_niveau * 60.0);   // comme map(n, 0, 3, 0, 180) sur la carte
    p.setPen(QPen(QColor("#263238"), 4, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(c, QPointF(c.x() + r * 0.92 * qCos(angle), c.y() - r * 0.92 * qSin(angle)));
    p.setBrush(QColor("#263238"));
    p.drawEllipse(c, 6, 6);
}

// ------------------------------------------------------------------- Page
VentPluieWidget::VentPluieWidget(QWidget *parent) : QWidget(parent), m_arduino(new Arduino(this))
{
    auto carte = [](const QString &titre) {
        auto *f = nouvelleCarte();
        auto *l = new QVBoxLayout(f);
        l->setContentsMargins(18, 14, 18, 16);
        if (!titre.isEmpty()) l->addWidget(titreSection(titre));
        return QPair<QFrame *, QVBoxLayout *>(f, l);
    };
    auto *racine = new QVBoxLayout(this);
    racine->setContentsMargins(0, 0, 8, 8);
    racine->setSpacing(16);

    // Connexion
    m_port = new QComboBox;
    m_port->addItems(Arduino::available_ports());
    m_port->setMinimumWidth(90);
    m_connecter = new QPushButton("Connecter");
    m_etat = new QLabel;
    m_station = new QComboBox;
    m_periode = new QSpinBox;
    m_periode->setRange(2, 3600);
    m_periode->setValue(10);
    m_periode->setSuffix(" s");
    auto barre = carte(QString());
    auto *ligne = new QHBoxLayout;
    ligne->addWidget(new QLabel("Arduino"));
    ligne->addWidget(m_port);
    ligne->addWidget(m_connecter);
    ligne->addWidget(m_etat, 1);
    ligne->addWidget(new QLabel("Station"));
    ligne->addWidget(m_station);
    ligne->addWidget(new QLabel("Enregistrer toutes les"));
    ligne->addWidget(m_periode);
    barre.second->addLayout(ligne);
    racine->addWidget(barre.first);

    // Mesures et cadran
    auto grand = [] { auto *l = new QLabel("--"); l->setStyleSheet("font-size:17pt; font-weight:bold; color:#1E88E5;"); return l; };
    m_vent = grand(); m_eau = grand(); m_pluie1h = grand();
    auto mesures = carte("Mesures en direct");
    auto *form = new QFormLayout;
    form->setVerticalSpacing(12);
    form->addRow("Vent (KY-003)", m_vent);
    form->addRow("Pluviomètre (HC-SR04)", m_eau);
    form->addRow("Pluie cumulée sur 1 h", m_pluie1h);
    mesures.second->addLayout(form);
    auto *seuils = new QLabel("Seuils : vent 30 / 50 / 70 km/h (rafale sur 10 min), pluie 5 / 15 / 30 mm (sur 1 h)");
    seuils->setWordWrap(true);
    seuils->setStyleSheet("color:#78909C; font-size:9pt;");
    mesures.second->addStretch();
    mesures.second->addWidget(seuils);

    auto cadran = carte("Cadran d'alerte (servo SG90)");
    m_cadran = new CadranAlerte;
    m_niveauTexte = new QLabel;
    m_niveauTexte->setAlignment(Qt::AlignCenter);
    m_test = new QComboBox;
    for (int i = 0; i < 4; ++i) m_test->addItem(NOMS[i]);
    auto *tester = new QPushButton("Tester l'aiguille");
    tester->setObjectName("secondary");
    auto *essai = new QHBoxLayout;
    essai->addWidget(m_test, 1);
    essai->addWidget(tester);
    cadran.second->addWidget(m_cadran, 1);
    cadran.second->addWidget(m_niveauTexte);
    cadran.second->addLayout(essai);
    auto *haut = new QHBoxLayout;
    haut->setSpacing(16);
    haut->addWidget(mesures.first, 1);
    haut->addWidget(cadran.first, 1);
    racine->addLayout(haut);

    // Historique et journal
    m_historique = new QSqlQueryModel(this);
    auto histo = carte("Derniers relevés de vent et de pluie");
    histo.second->addWidget(nouvelleTable(m_historique, 0));
    m_journal = new QPlainTextEdit;
    m_journal->setReadOnly(true);
    m_journal->setMaximumBlockCount(300);
    auto log = carte("Journal série");
    log.second->addWidget(m_journal);
    auto *bas = new QHBoxLayout;
    bas->setSpacing(16);
    bas->addWidget(histo.first, 3);
    bas->addWidget(log.first, 2);
    racine->addLayout(bas, 1);

    connect(m_connecter, &QPushButton::clicked, this, [this] {
        if (m_arduino->is_connected()) m_arduino->close_arduino();
        else m_arduino->connect_arduino(m_port->currentText());
    });
    connect(tester, &QPushButton::clicked, this, [this] {
        if (!m_arduino->is_connected()) return journal("Connectez d'abord la carte pour tester l'aiguille.");
        m_cadran->setNiveau(m_test->currentIndex());
        envoyerNiveau(m_test->currentIndex());
        m_niveauEnvoye = -1;                  // le prochain calcul depuis la base reprend la main
    });
    connect(m_station, &QComboBox::currentIndexChanged, this, [this] {
        m_derniereEau = -1;
        m_rafale = 0;
        m_dernierEnregistrement = QDateTime();
        rafraichirDonnees();
    });
    connect(m_arduino, &Arduino::connectionStatusChanged, this, &VentPluieWidget::onConnexion);
    connect(m_arduino, &Arduino::lineReceived, this, &VentPluieWidget::onLigne);

    chargerStations();
    onConnexion(false, "Recherche de la carte vent et pluie…");
    // « READY » n'est pas une signature : la station de Salma et Farouk commence par « READY:StationMeteo »
    m_arduino->connecter_auto({"V:"});
}

int VentPluieWidget::idStation() const { return m_station->currentData().toInt(); }

void VentPluieWidget::journal(const QString &m)
{
    m_journal->appendPlainText(QTime::currentTime().toString("HH:mm:ss  ") + m);
}

void VentPluieWidget::chargerStations()
{
    const QVariant choisie = m_station->currentData();
    const QSignalBlocker silence(m_station);
    m_station->clear();
    QSqlQuery q("SELECT ID_STATION, NOM_STATION FROM STATION ORDER BY ID_STATION");
    while (q.next()) m_station->addItem(q.value(1).toString(), q.value(0).toInt());
    m_station->setCurrentIndex(qMax(0, m_station->findData(choisie)));
}

void VentPluieWidget::rafraichirDonnees()
{
    chargerStations();
    StationMeteo::afficherVentPluie(m_historique, idStation());
    evaluer(false);
}

void VentPluieWidget::onConnexion(bool ok, const QString &message)
{
    m_connecter->setText(ok ? "Déconnecter" : "Connecter");
    m_port->setEnabled(!ok);
    m_etat->setText(ok ? "● Connecté" : "● Déconnecté");
    m_etat->setStyleSheet(ok ? "color:#2E7D32; font-weight:bold;" : "color:#C62828; font-weight:bold;");
    m_etat->setToolTip(message);
    journal(message);
    if (!ok) return;
    m_port->setCurrentText(m_arduino->getarduino_port_name());
    m_niveauEnvoye = -1;
    m_dernierEnregistrement = QDateTime();
    evaluer(false);                           // place l'aiguille tout de suite
}

void VentPluieWidget::onLigne(const QString &ligne)
{
    if (ligne == "READY") {                   // la carte a redemarre : lui renvoyer le niveau
        m_niveauEnvoye = -1;
        evaluer(false);
        return;
    }
    if (ligne.startsWith("OK:")) return journal("Aiguille positionnée : niveau " + ligne.mid(3));

    double vent = -1, eau = -1;               // V:12.5;P:35.0
    for (const QString &part : ligne.split(';')) {
        bool ok = false;
        const double v = part.mid(2).toDouble(&ok);
        if (ok && part.startsWith("V:")) vent = v;
        if (ok && part.startsWith("P:")) eau = v;
    }
    if (vent < 0 || eau < 0) return journal("Ignoré : " + ligne);

    m_vent->setText(QString::number(vent, 'f', 1) + " km/h");
    m_eau->setText(QString::number(eau, 'f', 1) + " mm");
    m_rafale = qMax(m_rafale, vent);
    if (!m_dernierEnregistrement.isValid()
        || m_dernierEnregistrement.secsTo(QDateTime::currentDateTime()) >= m_periode->value())
        enregistrer(eau);
}

void VentPluieWidget::enregistrer(double eau)
{
    if (m_station->currentIndex() < 0) return journal("Aucune station : relevé non enregistré.");
    // Pluie tombee = hausse du niveau d'eau ; 0 si le pluviometre vient d'etre vide
    const double pluie = m_derniereEau >= 0 ? qMax(0.0, eau - m_derniereEau) : 0;
    StationMeteo s;
    s.idStation = idStation();
    if (!s.enregistrerVentPluie(m_rafale, pluie)) return journal("Erreur Oracle : " + s.lastError());
    journal(QString("Enregistré : vent %1 km/h, pluie +%2 mm").arg(m_rafale, 0, 'f', 1).arg(pluie, 0, 'f', 1));
    m_dernierEnregistrement = QDateTime::currentDateTime();
    m_derniereEau = eau;
    m_rafale = 0;
    if (isVisible()) StationMeteo::afficherVentPluie(m_historique, idStation());
    evaluer(true);
}

void VentPluieWidget::evaluer(bool alertes)
{
    if (m_station->currentIndex() < 0) return;
    const QDateTime maintenant = QDateTime::currentDateTime();
    QSqlQuery q;
    // TEMPERATURE IS NULL : releves de cette carte seulement (l'autre station met une valeur brute de capteur dans PRECIPITATION)
    q.prepare("SELECT NVL(MAX(CASE WHEN HORODATAGE >= ? THEN VITESSE_VENT END), 0), NVL(SUM(PRECIPITATION), 0) "
              "FROM RELEVE_METEO WHERE ID_STATION = ? AND HORODATAGE >= ? AND TEMPERATURE IS NULL");
    q.addBindValue(maintenant.addSecs(-600));
    q.addBindValue(idStation());
    q.addBindValue(maintenant.addSecs(-3600));
    if (!q.exec() || !q.next()) return journal("Erreur Oracle : " + texteErreur(q.lastError()));
    const double rafale = q.value(0).toDouble(), pluie = q.value(1).toDouble();
    const int nv = niveauVent(rafale), np = niveauPluie(pluie), niveau = qMax(nv, np);

    m_pluie1h->setText(QString::number(pluie, 'f', 1) + " mm");
    m_cadran->setNiveau(niveau);
    m_niveauTexte->setText(NOMS[niveau]);
    m_niveauTexte->setStyleSheet(QString("font-size:12pt; font-weight:bold; color:%1;").arg(COULEURS[niveau]));
    if (niveau != m_niveauEnvoye) envoyerNiveau(niveau);

    if (!alertes) return;
    static const QString severites[] = {"", "Jaune", "Orange", "Rouge"};
    StationMeteo s;
    s.idStation = idStation();
    const bool ok1 = s.tenirAlerte("Station vent et pluie", false, "Vent fort", nv > 0, nv == 0, severites[nv],
                                   QString("rafale de %1 km/h").arg(rafale, 0, 'f', 1));
    const bool ok2 = s.tenirAlerte("Station vent et pluie", false, "Fortes pluies", np > 0, np == 0, severites[np],
                                   QString("%1 mm en 1 h").arg(pluie, 0, 'f', 1));
    if (!ok1 || !ok2) journal("Alerte non enregistrée : " + s.lastError());
}

void VentPluieWidget::envoyerNiveau(int n)
{
    if (!m_arduino->is_connected() || m_arduino->write_to_arduino(QString("N:%1\n").arg(n).toUtf8()) != 0) return;
    m_niveauEnvoye = n;
    journal(QString("Envoyé N:%1 (%2)").arg(n).arg(NOMS[n]));
}
