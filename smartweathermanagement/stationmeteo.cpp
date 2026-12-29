// ============================================================================
// PROJET SMART WEATHER MANAGEMENT - MODULE 1 : GESTION DES EMPLOYÉS
// SEMAINE 10 : IMPLÉMENTATION StationMeteo
// ÉTUDIANTE : SALMA RIDENE
// ============================================================================

#include "stationmeteo.h"
#include "connection.h"
#include "alerte.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QSqlQueryModel>
#include <QDateTime>
#include <QDebug>
#include <QStringList>

// ── Constructeur ─────────────────────────────────────────────────────────────
StationMeteo::StationMeteo(const QString &stationId)
    : m_stationId(stationId)
{}

// ── Crée la table RELEVE_METEO si absente (les alertes vont dans ALERTES) ─────────────────
bool StationMeteo::initialiserTables()
{
    QSqlQuery q;
    bool ok = true;

    // ── Détection du driver (Oracle vs SQLite) ────────────────────────────
    bool isOracle = QSqlDatabase::database().driverName().contains("ODBC", Qt::CaseInsensitive)
                 || QSqlDatabase::database().driverName().contains("OCI",  Qt::CaseInsensitive);

    // ── Table RELEVE_METEO ─────────────────────────────────────────────────
    if (!tableExiste("RELEVE_METEO")) {
        QString sql;
        if (isOracle) {
            sql = R"(
                CREATE TABLE RELEVE_METEO (
                    id_releve    NUMBER PRIMARY KEY,
                    date_releve  VARCHAR2(30)  NOT NULL,
                    temperature  NUMBER(6,2)   NOT NULL,
                    humidite     NUMBER(5,2)   NOT NULL,
                    pluie_adc    NUMBER(5)     NOT NULL,
                    gel_detecte  VARCHAR2(3)   DEFAULT 'Non',
                    station_id   VARCHAR2(50)  NOT NULL,
                    CONSTRAINT chk_gel CHECK (gel_detecte IN ('Oui','Non'))
                )
            )";
        } else {
            sql = R"(
                CREATE TABLE IF NOT EXISTS RELEVE_METEO (
                    id_releve    INTEGER PRIMARY KEY AUTOINCREMENT,
                    date_releve  TEXT    NOT NULL,
                    temperature  REAL    NOT NULL,
                    humidite     REAL    NOT NULL,
                    pluie_adc    INTEGER NOT NULL,
                    gel_detecte  TEXT    DEFAULT 'Non',
                    station_id   TEXT    NOT NULL
                )
            )";
        }
        if (!q.exec(sql)) {
            qWarning() << "StationMeteo: création RELEVE_METEO échouée:" << texteErreur(q.lastError());
            ok = false;
        } else {
            qDebug() << "StationMeteo: table RELEVE_METEO créée.";
        }
    }

    return ok;
}

// ── Vérifie l'existence d'une table ──────────────────────────────────────────
bool StationMeteo::tableExiste(const QString &nom)
{
    return QSqlDatabase::database().tables(QSql::Tables)
               .contains(nom, Qt::CaseInsensitive);
}

// ── Enregistre un relevé dans RELEVE_METEO ────────────────────────────────────
bool StationMeteo::enregistrerReleve(double temp, double hum, int pluie, bool gel, const QString &mode)
{
    m_lastError.clear();
    const QString nowStr = QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss");

    // Détecter si la table RELEVE_METEO utilise le schéma partagé Oracle (HORODATAGE)
    // Chaque QSqlQuery est fermé explicitement avant d'en ouvrir un autre (requis par QODBC Oracle)
    bool schemaPartage = false;
    {
        QSqlQuery qSchema("SELECT horodatage FROM RELEVE_METEO WHERE 1=0");
        schemaPartage = qSchema.isActive();
        qSchema.finish();
    }

    if (schemaPartage) {
        int nextId = 1;
        {
            QSqlQuery qMax("SELECT NVL(MAX(id_releve), 0) + 1 FROM RELEVE_METEO");
            if (qMax.next()) nextId = qMax.value(0).toInt();
            qMax.finish();
        }

        QSqlQuery qAlt;
        qAlt.prepare("INSERT INTO RELEVE_METEO "
                     "(id_releve, id_station, horodatage, temperature, humidite, precipitation, mode_collecte) "
                     "VALUES (?, ?, ?, ?, ?, ?, ?)");   // pression et vent : non mesures par la carte -> NULL
        qAlt.addBindValue(nextId);
        qAlt.addBindValue(idStation);
        qAlt.addBindValue(QDateTime::currentDateTime());   // HORODATAGE est un DATE : texte -> ORA-01861
        qAlt.addBindValue(temp);
        qAlt.addBindValue(hum);
        qAlt.addBindValue(pluie);
        qAlt.addBindValue(mode);
        if (qAlt.exec()) {
            return true;
        }
        m_lastError = texteErreur(qAlt.lastError());
        qWarning() << "StationMeteo::enregistrerReleve (Oracle partagé) échec:" << m_lastError;
        return false;
    }

    QSqlQuery q;
    q.prepare("INSERT INTO RELEVE_METEO "
              "(date_releve, temperature, humidite, pluie_adc, gel_detecte, station_id) "
              "VALUES (?, ?, ?, ?, ?, ?)");
    q.addBindValue(nowStr);
    q.addBindValue(temp);
    q.addBindValue(hum);
    q.addBindValue(pluie);
    q.addBindValue(gel ? "Oui" : "Non");
    q.addBindValue(m_stationId);

    if (q.exec()) {
        return true;
    }

    m_lastError = texteErreur(q.lastError());
    qWarning() << "StationMeteo::enregistrerReleve échec:" << m_lastError;
    return false;
}

// ── Derniers relevés (pour QTableView), toutes stations ou une seule ─────────
void StationMeteo::afficherReleves(QSqlQueryModel *model, int limite, int station)
{
    model->setQuery(QString(
        "SELECT * FROM (SELECT r.ID_RELEVE, TO_CHAR(r.HORODATAGE, 'DD/MM/YYYY HH24:MI:SS'), s.NOM_STATION, "
        "r.TEMPERATURE, r.HUMIDITE, r.PRECIPITATION, r.PRESSION, r.VITESSE_VENT, r.MODE_COLLECTE "
        "FROM RELEVE_METEO r JOIN STATION s ON s.ID_STATION = r.ID_STATION %1 "
        "ORDER BY r.HORODATAGE DESC, r.ID_RELEVE DESC) WHERE ROWNUM <= %2")
        .arg(station ? QString("WHERE r.ID_STATION = %1").arg(station) : QString()).arg(limite));
    if (model->lastError().isValid())           // base locale SQLite (Oracle absent)
        model->setQuery(QString("SELECT id_releve, date_releve, station_id, temperature, humidite, pluie_adc, NULL, NULL, "
                                "'Automatique' FROM RELEVE_METEO ORDER BY id_releve DESC LIMIT %1").arg(limite));
    while (model->canFetchMore()) model->fetchMore();
    const QStringList titres = {"N°", "Date et heure", "Station", "Temp. (°C)", "Humidité (%)", "Pluie", "Pression (hPa)",
                                "Vent (km/h)", "Collecte"};
    for (int c = 0; c < titres.size(); ++c) model->setHeaderData(c, Qt::Horizontal, titres[c]);
}

// ── Évalue si un relevé dépasse les seuils d'alerte ──────────────────────────
bool StationMeteo::detecterAlerte(const ReleverMeteo &r) const
{
    if (r.temperature > seuilTempMax)  return true;   // chaleur excessive
    if (r.humidite    < seuilHumMin)   return true;   // sécheresse
    if (r.pluie       > seuilPluieMax) return true;   // pluie forte
    if (r.gelDetecte)                  return true;   // risque de gel
    return false;
}

// ── Tient la table ALERTES a jour d'apres le relevé ──────────────────────────
// Un releve arrive toutes les 3 s : une seule alerte ouverte par type et par station,
// cloturee (« Expirée ») quand la mesure est revenue nettement sous le seuil.
bool StationMeteo::synchroniserAlertes(const ReleverMeteo &r, bool simulation)
{
    const QString source = simulation ? "Station Arduino (simulation)" : "Station Arduino";
    const struct { const char *type; bool depasse, normal; const char *severite; QString detail; } risques[] = {
        {"Sirocco/Canicule", r.temperature > seuilTempMax, r.temperature < seuilTempMax - 1,
         r.temperature > seuilTempMax + 5 ? "Rouge" : "Orange",
         QString("température %1 °C (seuil %2 °C)").arg(r.temperature, 0, 'f', 1).arg(seuilTempMax, 0, 'f', 1)},
        {"Sécheresse", r.humidite < seuilHumMin, r.humidite > seuilHumMin + 2, "Orange",
         QString("humidité %1 % (seuil %2 %)").arg(r.humidite, 0, 'f', 1).arg(seuilHumMin, 0, 'f', 1)},
        {"Fortes pluies", r.pluie > seuilPluieMax, r.pluie < seuilPluieMax - 50, "Orange",
         QString("capteur de pluie %1 / 1023 (seuil %2)").arg(r.pluie).arg(seuilPluieMax)},
        {"Gel", r.gelDetecte, !r.gelDetecte, "Orange", QString("gel détecté, température %1 °C").arg(r.temperature, 0, 'f', 1)}};

    bool ok = true;
    for (const auto &x : risques)
        ok = tenirAlerte("Station Arduino", simulation, x.type, x.depasse, x.normal, x.severite, x.detail) && ok;
    return ok;
}

// ── Une alerte par type et par station, pour toutes les cartes ───────────────
bool StationMeteo::tenirAlerte(const QString &carte, bool simulation, const QString &type, bool depasse, bool normal,
                               const QString &severite, const QString &detail)
{
    const QString source = simulation ? carte + " (simulation)" : carte;
    auto lancer = [this](QSqlQuery &q) {
        if (q.exec()) return true;
        m_lastError = texteErreur(q.lastError());
        return false;
    };
    if (depasse) {
        QSqlQuery q;                            // le danger augmente : relever la severite de sa propre alerte
        q.prepare("UPDATE ALERTES SET NIVEAU_SEVERITE = ?, DESCRIPTION = ? WHERE ID_STATION = ? AND TYPE_ALERTE = ? "
                  "AND STATUT = 'En cours' AND DATE_FIN >= SYSDATE AND DESCRIPTION LIKE ? "
                  "AND INSTR('Jaune Orange Rouge', NIVEAU_SEVERITE) < INSTR('Jaune Orange Rouge', ?)");
        q.addBindValue(severite);
        q.addBindValue(source + " : " + detail);
        q.addBindValue(idStation);
        q.addBindValue(type);
        q.addBindValue(source + " : %");
        q.addBindValue(severite);
        if (!lancer(q)) return false;

        q.prepare("SELECT COUNT(*) FROM ALERTES WHERE ID_STATION = ? AND TYPE_ALERTE = ? AND STATUT = 'En cours' "
                  "AND DATE_FIN >= SYSDATE AND (DESCRIPTION IS NULL OR DESCRIPTION NOT LIKE ?)");
        q.addBindValue(idStation);
        q.addBindValue(type);
        q.addBindValue(simulation ? QString("-") : QString("Station % (simulation)%"));   // une simulation ne masque pas un vrai danger
        if (!lancer(q) || !q.next()) return false;
        if (q.value(0).toInt() > 0) return true;
        q.finish();
        QSqlQuery g;
        g.prepare("SELECT GOUVERNORAT FROM STATION WHERE ID_STATION = ?");
        g.addBindValue(idStation);
        const QString gouvernorat = g.exec() && g.next() ? g.value(0).toString() : QString();
        const QDateTime maintenant = QDateTime::currentDateTime();
        Alerte a(Alerte::prochainId(), type, severite, maintenant, maintenant.addDays(1), QString::number(idStation),
                 gouvernorat, "En cours", source + " : " + detail);
        if (a.ajouter()) return true;
        m_lastError = Alerte::derniereErreur();
        return false;
    }
    if (!normal) return true;
    QSqlQuery q;                                // ne ferme que ses propres alertes, jamais celles d'une autre carte ou saisies a la main
    q.prepare("UPDATE ALERTES SET STATUT = 'Expirée', DATE_FIN = SYSDATE WHERE ID_STATION = ? AND TYPE_ALERTE = ? "
              "AND STATUT = 'En cours' AND DESCRIPTION LIKE ?");
    q.addBindValue(idStation);
    q.addBindValue(type);
    q.addBindValue(source + "%");               // une vraie mesure normale ferme aussi les simulations
    return lancer(q);
}

// ── Station vent et pluie (Yassine et Aws) ───────────────────────────────────
bool StationMeteo::enregistrerVentPluie(double vent, double pluie)
{
    QSqlQuery q;                                // meme numerotation (MAX + 1) que enregistrerReleve
    q.prepare("INSERT INTO RELEVE_METEO (ID_RELEVE, ID_STATION, HORODATAGE, VITESSE_VENT, PRECIPITATION, MODE_COLLECTE) "
              "VALUES ((SELECT NVL(MAX(ID_RELEVE), 0) + 1 FROM RELEVE_METEO), ?, ?, ?, ?, 'Automatique')");
    q.addBindValue(idStation);
    q.addBindValue(QDateTime::currentDateTime());
    q.addBindValue(vent);
    q.addBindValue(pluie);
    if (q.exec()) return true;
    m_lastError = texteErreur(q.lastError());
    return false;
}

void StationMeteo::afficherVentPluie(QSqlQueryModel *model, int station)
{
    model->setQuery(QString("SELECT * FROM (SELECT TO_CHAR(HORODATAGE, 'DD/MM/YYYY HH24:MI:SS'), VITESSE_VENT, PRECIPITATION "
                            "FROM RELEVE_METEO WHERE ID_STATION = %1 AND TEMPERATURE IS NULL AND VITESSE_VENT IS NOT NULL "
                            "ORDER BY HORODATAGE DESC, ID_RELEVE DESC) WHERE ROWNUM <= 30").arg(station));
    const QStringList titres = {"Date et heure", "Vent (km/h)", "Pluie (mm)"};
    for (int c = 0; c < titres.size(); ++c) model->setHeaderData(c, Qt::Horizontal, titres[c]);
}

// ── Parsing d'une ligne série ─────────────────────────────────────────────────
// Format attendu : "T:28.50,H:65.30,R:120,GEL:0"
bool StationMeteo::parseLigneSerie(const QString &ligne,
                                   double &temp, double &hum,
                                   int    &pluie, bool &gel)
{
    // Réinitialisation
    temp = hum = 0.0;
    pluie = 0;
    gel = false;

    if (!ligne.startsWith("T:")) return false;

    // Découper sur ','
    QStringList parts = ligne.split(',', Qt::SkipEmptyParts);
    if (parts.size() < 4) return false;

    bool ok1, ok2, ok3, ok4;
    // T:28.50
    temp  = parts[0].mid(2).toDouble(&ok1);
    // H:65.30
    hum   = parts[1].mid(2).toDouble(&ok2);
    // R:120
    pluie = parts[2].mid(2).toInt(&ok3);
    // GEL:0 ou GEL:1
    int gelInt = parts[3].mid(4).toInt(&ok4);
    gel = (gelInt == 1);

    return ok1 && ok2 && ok3 && ok4;
}

