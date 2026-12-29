#include "terrainwidget.h"
#include "arduino.h"
#include "uicommun.h"
#include <QComboBox>
#include <QLineEdit>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QListWidget>
#include <QStackedWidget>
#include <QSqlQueryModel>
#include <QTabWidget>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QMessageBox>
#include <QFontDatabase>
#include <QTimer>
#include <QShortcut>
#include <QTime>

namespace {

QString styleDecision(const QString &fond, const QString &bord, const QString &texte)
{
    return QString("background:%1; border:1px solid %2; color:%3; border-radius:10px; padding:12px 14px; font-size:10.5pt;")
        .arg(fond, bord, texte);
}

QString initiales(const QString &nom)
{
    QString i;
    for (const QString &mot : nom.split(' ', Qt::SkipEmptyParts)) i += mot.left(1).toUpper();
    return i.left(2);
}

QLabel *grisClair(const QString &texte = QString())
{
    auto *l = new QLabel(texte);
    l->setStyleSheet("color:#78909C; font-size:10pt;");
    l->setWordWrap(true);
    return l;
}

} // namespace

TerrainWidget::TerrainWidget(QWidget *parent)
    : QWidget(parent),
      m_arduino(new Arduino(this)),
      m_interventions(new QSqlQueryModel(this)),
      m_journal(new QSqlQueryModel(this)),
      m_badges(new QSqlQueryModel(this)),
      m_employes(new QSqlQueryModel(this)),
      m_minuteur(new QTimer(this))
{
    setStyleSheet(STYLE_PAGES);

    // ---------------- Barre du haut : liaison Arduino, coffret, bilan du jour
    m_port = new QComboBox;
    m_port->addItems(Arduino::available_ports());
    m_port->setMinimumWidth(90);
    auto *btnPorts = new QPushButton("↻");
    btnPorts->setObjectName("icone");
    btnPorts->setToolTip("Rechercher les ports série");
    m_btnLiaison = new QPushButton("Connecter");
    m_btnLiaison->setCursor(Qt::PointingHandCursor);
    m_etatLiaison = new QLabel;
    m_coffret = new QLabel;
    m_bilan = grisClair();
    m_bilan->setWordWrap(false);

    auto *barre = nouvelleCarte();
    auto *bl = new QHBoxLayout(barre);
    bl->setContentsMargins(18, 10, 18, 10);
    bl->setSpacing(10);
    auto *lblArduino = new QLabel("Arduino");
    lblArduino->setStyleSheet("font-weight:bold;");
    bl->addWidget(lblArduino);
    bl->addWidget(m_port);
    bl->addWidget(btnPorts);
    bl->addWidget(m_btnLiaison);
    bl->addWidget(m_etatLiaison);
    bl->addStretch();
    bl->addWidget(m_bilan);
    bl->addSpacing(8);
    bl->addWidget(m_coffret);

    // ---------------- Carte de gauche : le technicien present
    // Page 0 : en attente d'un badge
    auto *attente = new QWidget;
    attente->setObjectName("blanc");
    auto *al = new QVBoxLayout(attente);
    al->addStretch();
    auto *icone = new QLabel("📡");
    icone->setStyleSheet("font-size:44pt;");
    icone->setAlignment(Qt::AlignCenter);
    auto *invite = new QLabel("Passez votre badge sur le lecteur");
    invite->setStyleSheet("font-size:13pt; font-weight:bold; color:#37474F;");
    invite->setAlignment(Qt::AlignCenter);
    auto *explication = grisClair("Qt vérifie le badge dans Oracle, vous choisissez votre intervention, "
                                  "puis ARRIVÉE ouvre le coffret et FIN le referme.");
    explication->setAlignment(Qt::AlignCenter);
    al->addWidget(icone);
    al->addWidget(invite);
    al->addWidget(explication);
    al->addStretch();

    // Page 1 : technicien identifie + choix de l'intervention
    m_avatar = new QLabel;
    m_avatar->setFixedSize(52, 52);
    m_avatar->setAlignment(Qt::AlignCenter);
    m_avatar->setStyleSheet("background:#1E88E5; color:white; border-radius:26px; font-size:15pt; font-weight:bold;");
    m_nom = new QLabel;
    m_nom->setStyleSheet("font-size:14pt; font-weight:bold; color:#263238;");
    m_fiche = grisClair();
    m_uid = grisClair();
    auto *identite = new QVBoxLayout;
    identite->setSpacing(1);
    identite->addWidget(m_nom);
    identite->addWidget(m_fiche);
    identite->addWidget(m_uid);
    auto *entete = new QHBoxLayout;
    entete->setSpacing(12);
    entete->addWidget(m_avatar, 0, Qt::AlignTop);
    entete->addLayout(identite, 1);

    auto *etapes = new QHBoxLayout;
    etapes->setSpacing(6);
    const QStringList nomsEtapes = {"1  Badge", "2  Arrivée", "3  Fin"};
    for (int i = 0; i < 3; ++i) {
        m_etapes[i] = new QLabel(nomsEtapes[i]);
        m_etapes[i]->setAlignment(Qt::AlignCenter);
        etapes->addWidget(m_etapes[i], 1);
    }

    m_liste = new QListWidget;
    m_liste->setSpacing(1);
    m_liste->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_chrono = new QLabel;
    m_chrono->setStyleSheet("color:#E65100; font-weight:bold; font-size:11pt;");

    auto *technicien = new QWidget;
    technicien->setObjectName("blanc");
    auto *tl = new QVBoxLayout(technicien);
    tl->setContentsMargins(0, 0, 0, 0);
    tl->setSpacing(12);
    tl->addLayout(entete);
    tl->addLayout(etapes);
    tl->addWidget(titreSection("Choisissez votre intervention"));
    tl->addWidget(m_liste, 1);
    tl->addWidget(m_chrono);

    // Page 2 : badge inconnu -> attribution immediate
    m_uidInconnu = new QLabel;
    m_uidInconnu->setStyleSheet("font-family:Consolas; font-size:16pt; font-weight:bold; color:#C62828;");
    m_employeInconnu = new QComboBox;
    m_employeInconnu->setModel(m_employes);
    m_employeInconnu->setModelColumn(1);
    m_employeInconnu->setPlaceholderText("Choisir l'employé…");
    auto *btnAttribuerInconnu = new QPushButton("Attribuer ce badge");
    btnAttribuerInconnu->setCursor(Qt::PointingHandCursor);
    auto *inconnu = new QWidget;
    inconnu->setObjectName("blanc");
    auto *il = new QVBoxLayout(inconnu);
    il->setContentsMargins(0, 0, 0, 0);
    il->setSpacing(10);
    auto *titreInconnu = new QLabel("Badge inconnu");
    titreInconnu->setStyleSheet("font-size:14pt; font-weight:bold; color:#263238;");
    il->addWidget(titreInconnu);
    il->addWidget(m_uidInconnu);
    il->addWidget(grisClair("Ce badge n'appartient à personne. Attribuez-le à un employé, puis repassez-le."));
    il->addSpacing(6);
    il->addWidget(titreSection("Employé"));
    il->addWidget(m_employeInconnu);
    il->addWidget(btnAttribuerInconnu);
    il->addStretch();

    m_carte = new QStackedWidget;
    m_carte->addWidget(attente);
    m_carte->addWidget(technicien);
    m_carte->addWidget(inconnu);

    m_decision = new QLabel;
    m_decision->setWordWrap(true);
    m_decision->setTextFormat(Qt::RichText);
    m_decision->hide();

    auto *gauche = nouvelleCarte();
    gauche->setFixedWidth(390);
    auto *gl = new QVBoxLayout(gauche);
    gl->setContentsMargins(20, 18, 20, 18);
    gl->setSpacing(12);
    gl->addWidget(titreSection("Sur le terrain"));
    gl->addWidget(m_carte, 1);
    gl->addWidget(m_decision);

    // ---------------- Carte de droite : onglets
    // Interventions : les colonnes essentielles, le reste au clic (detail) ou via "Colonnes"
    m_vue = new QComboBox;
    m_vue->addItems({"En cours et à venir", "Aujourd'hui", "Historique complet"});
    auto *btnColonnes = new QPushButton("Colonnes");
    btnColonnes->setObjectName("secondary");
    m_tblInterventions = nouvelleTable(m_interventions, 6, {8, 9, 11}, {7, 9, 10, 11, 12});   // 12 = rapport
    m_detail = new QLabel;
    m_detail->setWordWrap(true);
    m_detail->setTextFormat(Qt::RichText);
    m_detail->setStyleSheet("background:#F5F7FA; border-radius:10px; padding:10px 12px; color:#37474F;");
    m_detail->hide();
    auto *pageInterventions = new QWidget;
    pageInterventions->setObjectName("blanc");
    auto *pil = new QVBoxLayout(pageInterventions);
    pil->setContentsMargins(0, 10, 0, 0);
    auto *outils = new QHBoxLayout;
    outils->addWidget(m_vue);
    outils->addStretch();
    outils->addWidget(btnColonnes);
    pil->addLayout(outils);
    pil->addWidget(m_tblInterventions, 1);
    pil->addWidget(m_detail);

    // Journal : chaque message de l'Arduino et la decision de Qt
    auto *tblJournal = nouvelleTable(m_journal, 6, {1, 4}, {7});

    // Badges : liste + attribution / modification / activation / suppression
    m_tblBadges = nouvelleTable(m_badges, 1, {3}, {5});
    m_uidBadge = new QLineEdit;
    m_uidBadge->setPlaceholderText("UID du badge (ex. 1D232307)");
    m_employe = new QComboBox;
    m_employe->setModel(m_employes);
    m_employe->setModelColumn(1);
    m_employe->setPlaceholderText("Choisir l'employé…");   // jamais d'employe choisi par defaut
    m_btnAttribuer = new QPushButton("Attribuer");
    m_btnEtat = new QPushButton("Désactiver");
    m_btnEtat->setObjectName("secondary");
    m_btnSupprimer = new QPushButton("Supprimer");
    m_btnSupprimer->setObjectName("danger");
    auto *aideBadge = new QLabel("Cliquez un badge pour le modifier, ou passez un nouveau badge sur le lecteur : son UID s'inscrit ici.");
    aideBadge->setWordWrap(true);
    aideBadge->setStyleSheet("color:#78909C;");
    auto *pageBadges = new QWidget;
    pageBadges->setObjectName("blanc");
    auto *pbl = new QVBoxLayout(pageBadges);
    pbl->setContentsMargins(0, 10, 0, 0);
    pbl->addWidget(m_tblBadges, 1);
    pbl->addWidget(aideBadge);
    auto *form = new QHBoxLayout;
    form->addWidget(m_uidBadge, 1);
    form->addWidget(m_employe, 1);
    form->addWidget(m_btnAttribuer);
    form->addWidget(m_btnEtat);
    form->addWidget(m_btnSupprimer);
    pbl->addLayout(form);

    // Moniteur serie : lignes recues (<-) et ordres envoyes (->)
    m_moniteur = new QPlainTextEdit;
    m_moniteur->setReadOnly(true);
    m_moniteur->setMaximumBlockCount(500);
    m_moniteur->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_moniteur->setStyleSheet("background:#263238; color:#CFD8DC; border:none; border-radius:10px; padding:8px;");

    auto *onglets = new QTabWidget;
    onglets->addTab(pageInterventions, "Interventions");
    onglets->addTab(tblJournal, "Journal");
    onglets->addTab(pageBadges, "Badges");
    onglets->addTab(m_moniteur, "Moniteur série");

    auto *droite = nouvelleCarte();
    auto *dl = new QVBoxLayout(droite);
    dl->setContentsMargins(18, 12, 18, 16);
    dl->addWidget(onglets);

    auto *corps = new QHBoxLayout;
    corps->setSpacing(18);
    corps->addWidget(gauche);
    corps->addWidget(droite, 1);

    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 8, 8);
    lay->setSpacing(16);
    lay->addWidget(barre);
    lay->addLayout(corps, 1);

    // ---------------- Connexions
    connect(btnPorts, &QPushButton::clicked, this, [this] {
        m_port->clear();
        m_port->addItems(Arduino::available_ports());
    });
    connect(m_btnLiaison, &QPushButton::clicked, this, [this] {
        if (m_arduino->is_connected()) m_arduino->close_arduino();
        else m_arduino->connect_arduino(m_port->currentText());
    });
    connect(m_arduino, &Arduino::connectionStatusChanged, this, [this](bool ok, const QString &message) {
        m_etatLiaison->setText(ok ? "● Connecté" : "● Déconnecté");
        m_etatLiaison->setToolTip(message);
        m_etatLiaison->setStyleSheet(ok ? "color:#2E7D32; font-weight:bold;" : "color:#C62828; font-weight:bold;");
        m_btnLiaison->setText(ok ? "Déconnecter" : "Connecter");
        if (ok) {                                   // afficher le port trouve
            m_port->clear();
            m_port->addItems(Arduino::available_ports());
            m_port->setCurrentText(m_arduino->getarduino_port_name());
        }
        journaliser(message);
    });
    connect(m_arduino, &Arduino::lineReceived, this, &TerrainWidget::traiterLigne);
    // Notre carte (badge + boutons + coffret) se reconnait a ses messages, quel que soit son port COM
    m_arduino->connecter_auto({"PRET", "RC522", "BADGE;", "ARRIVE;", "FIN;"});

    // Clavier en secours des boutons : V = ARRIVEE, R = FIN. La lettre part a la carte, qui agit comme
    // pour un vrai appui (meme badge, meme delai) ; les vrais boutons marchent toujours en meme temps.
    // Actif quand la page Terrain est affichee ; la saisie dans un champ texte n'est pas interceptee.
    for (auto [touche, bouton] : {std::pair{'V', "ARRIVÉE"}, std::pair{'R', "FIN"}})
        connect(new QShortcut(QKeySequence(QString(touche)), this), &QShortcut::activated, this, [this, touche, bouton] {
            if (m_arduino->write_to_arduino(QByteArray(1, touche)) != 0)
                journaliser(QString("Touche %1 (%2) : carte Arduino non connectée.").arg(touche).arg(bouton));
        });

    connect(m_liste, &QListWidget::currentRowChanged, this, [this] { majEtapes(); majChrono(); });
    connect(m_minuteur, &QTimer::timeout, this, &TerrainWidget::majChrono);
    m_minuteur->start(1000);

    connect(m_vue, &QComboBox::currentIndexChanged, this, [this] { majTables(); m_detail->hide(); });
    connect(btnColonnes, &QPushButton::clicked, this, [this, btnColonnes] {
        menuColonnes(m_tblInterventions, btnColonnes->mapToGlobal(QPoint(0, btnColonnes->height())));
    });
    connect(m_tblInterventions, &QTableView::clicked, this, [this](const QModelIndex &i) { detailIntervention(i.row()); });

    connect(btnAttribuerInconnu, &QPushButton::clicked, this, [this] { attribuer(m_uidCourant, m_employeInconnu); });
    connect(m_btnAttribuer, &QPushButton::clicked, this, [this] { attribuer(m_uidBadge->text(), m_employe); });
    connect(m_btnEtat, &QPushButton::clicked, this, [this] {
        const int r = m_tblBadges->currentIndex().row();
        if (r < 0) return;
        const bool actif = m_badges->data(m_badges->index(r, 3)).toString() == "Actif";
        if (Terrain::changerEtatBadge(m_badges->data(m_badges->index(r, 0)).toString(), !actif)) refreshData();
    });
    connect(m_btnSupprimer, &QPushButton::clicked, this, [this] {
        const int r = m_tblBadges->currentIndex().row();
        if (r < 0) return;
        const QString uid = m_badges->data(m_badges->index(r, 0)).toString();
        if (QMessageBox::question(this, "Supprimer le badge",
                                  QString("Supprimer le badge %1 de %2 ?\nIl ne pourra plus ouvrir le coffret. "
                                          "Son historique reste dans le journal.")
                                      .arg(uid, m_badges->data(m_badges->index(r, 1)).toString())) != QMessageBox::Yes)
            return;
        if (Terrain::supprimerBadge(uid)) { m_uidBadge->clear(); refreshData(); }
    });
    // Clic sur un badge : on charge son UID et son proprietaire dans le formulaire
    connect(m_tblBadges, &QTableView::clicked, this, [this](const QModelIndex &i) {
        m_uidBadge->setText(m_badges->data(m_badges->index(i.row(), 0)).toString());
        const int idEmp = m_badges->data(m_badges->index(i.row(), 5)).toInt();
        m_employe->setCurrentIndex(-1);
        for (int k = 0; k < m_employes->rowCount(); ++k)
            if (m_employes->data(m_employes->index(k, 0)).toInt() == idEmp) m_employe->setCurrentIndex(k);
        majBoutonsBadge();
    });
    connect(m_uidBadge, &QLineEdit::textChanged, this, [this] { majBoutonsBadge(); });

    // Etat initial (sans requete : la page est construite avant la connexion Oracle)
    m_etatLiaison->setText("● Déconnecté");
    m_etatLiaison->setStyleSheet("color:#C62828; font-weight:bold;");
}

void TerrainWidget::refreshData()
{
    Terrain::chargerBadges(m_badges);
    Terrain::chargerEmployes(m_employes);
    m_employe->setCurrentIndex(-1);
    m_employeInconnu->setCurrentIndex(-1);
    majBoutonsBadge();
    if (m_employeCourant) majListe(selection() ? selection()->id : 0);
    majTables();
}

void TerrainWidget::majTables()
{
    Terrain::chargerInterventions(m_interventions, Terrain::Vue(m_vue->currentIndex()));
    Terrain::chargerJournal(m_journal);

    const QList<int> ouverts = Terrain::coffretsOuverts();
    QStringList n;
    for (int id : ouverts) n << "n°" + QString::number(id);
    m_coffret->setText(ouverts.isEmpty() ? "🔒  Coffrets fermés" : "🔓  Coffret ouvert · " + n.join(", "));
    m_coffret->setStyleSheet(stylePastille(ouverts.isEmpty() ? "" : "Ouvert"));

    const Terrain::Bilan b = Terrain::bilanDuJour();
    m_bilan->setText(QString("Aujourd'hui : <b>%1</b> terminée(s) · <b>%2</b> en cours · <b>%3</b> refus")
                         .arg(b.terminees).arg(b.enCours).arg(b.refus));
}

void TerrainWidget::journaliser(const QString &texte)
{
    m_moniteur->appendPlainText(QTime::currentTime().toString("HH:mm:ss  ") + texte);
}

const InterventionTerrain *TerrainWidget::selection() const
{
    const int r = m_liste->currentRow();
    return r >= 0 && r < m_ouvertes.size() ? &m_ouvertes[r] : nullptr;
}

void TerrainWidget::traiterLigne(const QString &ligne)
{
    journaliser("<- " + ligne);

    // L'intervention choisie a l'ecran ne vaut que pour le badge affiche (BADGE : Qt propose la recommandee)
    const QStringList p = ligne.trimmed().split(';');
    const bool memeBadge = p.size() == 2 && !m_uidCourant.isEmpty() && Terrain::normaliserUid(p[1]) == m_uidCourant;
    const int choisi = (p.value(0) != "BADGE" && memeBadge && selection()) ? selection()->id : 0;

    const ResultatTerrain r = Terrain::traiter(ligne, choisi);
    if (r.evenement.isEmpty()) return;                       // ex. "PRET" au demarrage : moniteur seulement

    // OUTPUT : Qt ordonne au moteur de tourner, seulement apres le COMMIT de la decision
    QString avertissement;
    if (!r.ordre.isNull()) {
        const QString action = r.ordre == 'O' ? "ouverture" : "fermeture";
        if (m_arduino->is_connected() && m_arduino->write_to_arduino(QByteArray(1, r.ordre.toLatin1()) + '\n') == 0) {
            journaliser(QString("-> %1 (moteur : %2 du coffret)").arg(r.ordre).arg(action));
        } else {
            journaliser(QString("-> %1 non transmis : Arduino non connecté").arg(r.ordre));
            avertissement = "Arduino non connecté : le moteur n'a pas reçu l'ordre d'" + action + ".";
        }
    }
    afficherResultat(r, avertissement);
    majTables();
}

void TerrainWidget::afficherResultat(const ResultatTerrain &r, const QString &avertissement)
{
    if (r.message.startsWith("Erreur Oracle") || r.uid.isEmpty()) {
        // erreur (rien d'enregistre) ou bouton sans badge : on garde la fiche affichee, seul le bandeau change
    } else {
        m_uidCourant = r.uid;
        m_employeCourant = r.idEmploye;
        m_termine = r.evenement == "FIN" && r.accepte;
    }

    if (r.message.startsWith("Erreur Oracle") || r.uid.isEmpty()) {
    } else if (!r.idEmploye) {                                // badge inconnu
        m_uidInconnu->setText(r.uid);
        m_uidBadge->setText(r.uid);
        m_carte->setCurrentIndex(2);
    } else {
        m_avatar->setText(initiales(r.employe));
        m_nom->setText(r.employe);
        m_fiche->setText(r.fiche);
        m_uid->setText("Badge " + r.uid);
        m_carte->setCurrentIndex(1);
        majListe(m_termine ? 0 : r.idIntervention);
    }

    // Bandeau de decision : vert = le moteur a recu un ordre, bleu = accepte sans ordre, rouge = refuse
    static const QHash<QString, QString> noms = {{"BADGE", "Badge"}, {"ARRIVE", "Arrivée"}, {"FIN", "Fin"}};
    QString html = QString("<b>%1 %2</b><br>%3").arg(r.accepte ? "✔" : "✖", noms.value(r.evenement),
                                                     r.message.toHtmlEscaped());
    if (r.baseModifiee) html += "<br><span style='color:#2E7D32;'>✔ Enregistré dans Oracle (intervention, équipement, journal)</span>";
    else if (!r.message.startsWith("Erreur Oracle")) html += "<br><span style='color:#78909C;'>Journalisé dans Oracle</span>";
    if (!avertissement.isEmpty()) html += "<br><span style='color:#E65100;'>⚠ " + avertissement.toHtmlEscaped() + "</span>";
    m_decision->setText(html);
    m_decision->setStyleSheet(!r.accepte ? styleDecision("#FDECEA", "#F5C6C6", "#B71C1C")
                              : r.ordre.isNull() ? styleDecision("#E3F2FD", "#BBDEFB", "#0D47A1")
                                                 : styleDecision("#E8F5E9", "#C8E6C9", "#1B5E20"));
    m_decision->show();
}

void TerrainWidget::majListe(int idASelectionner)
{
    m_ouvertes = Terrain::interventionsDe(m_employeCourant);
    m_liste->clear();
    int aSelectionner = 0;
    for (int i = 0; i < m_ouvertes.size(); ++i) {
        const InterventionTerrain &t = m_ouvertes[i];
        if (t.id == idASelectionner) aSelectionner = i;

        const QString details = t.statut == "En cours"
            ? "sur place depuis " + t.debut.toString("HH:mm") + (t.coffretOuvert ? " · coffret ouvert" : "")
            : t.priorite + " · " + t.prevue.toString("dd/MM à HH:mm");
        // ★ = recommandee (en cours d'abord, puis la plus prioritaire)
        ajouterCarte(m_liste, QString("n°%1 · %2%3").arg(t.id).arg(t.objet, i == 0 ? "  ★" : ""),
                     t.type + " · " + details, t.statut, 190);
    }
    if (m_ouvertes.isEmpty()) {
        auto *vide = new QListWidgetItem("Aucune intervention ouverte pour vous.", m_liste);
        vide->setFlags(Qt::NoItemFlags);
    } else {
        m_liste->setCurrentRow(aSelectionner);
    }
    majEtapes();
    majChrono();
}

void TerrainWidget::majEtapes()
{
    const InterventionTerrain *t = selection();
    // Etape courante : 2 = appuyer sur ARRIVEE, 3 = appuyer sur FIN, 4 = tout est fait
    const int courante = m_termine ? 4 : (t && t->statut == "En cours" && t->coffretOuvert) ? 3 : 2;
    for (int i = 0; i < 3; ++i) {
        const int n = i + 1;
        // etape courante = teinte claire, pas un aplat bleu : sinon on la prend pour un bouton cliquable
        const char *style = n < courante  ? "background:#E8F5E9; color:#2E7D32;"
                          : n == courante ? "background:#FFF3E0; color:#E65100;"
                                          : "background:#ECEFF1; color:#90A4AE;";
        static const QStringList noms = {"Badge", "Arrivée", "Fin"};
        m_etapes[i]->setStyleSheet(QString("%1 border-radius:8px; padding:6px; font-weight:bold;").arg(style));
        m_etapes[i]->setText((n < courante ? QString("✓") : QString::number(n)) + "  " + noms[i]);
        m_etapes[i]->setToolTip(n == courante && n > 1 ? "À faire sur la maquette : appuyez sur le bouton " + noms[i].toUpper()
                                                      : QString());
    }
}

void TerrainWidget::majChrono()
{
    const InterventionTerrain *t = selection();
    if (!t || t->statut != "En cours" || !t->debut.isValid() || m_termine) {
        m_chrono->hide();
        return;
    }
    const qint64 s = t->debut.secsTo(QDateTime::currentDateTime());
    m_chrono->setText(QString("⏱  Sur place depuis %1").arg(QTime(0, 0).addSecs(int(qMax<qint64>(s, 0) % 86400)).toString("HH:mm:ss")));
    m_chrono->show();
}

// Detail de la ligne cliquee : toutes les colonnes, y compris celles masquees
void TerrainWidget::detailIntervention(int ligne)
{
    QStringList morceaux;
    for (int c = 0; c < m_interventions->columnCount(); ++c) {
        const QString v = m_interventions->data(m_interventions->index(ligne, c)).toString();
        if (!v.isEmpty())
            morceaux << QString("<span style='color:#90A4AE;'>%1</span> %2")
                            .arg(m_interventions->headerData(c, Qt::Horizontal).toString().toHtmlEscaped(), v.toHtmlEscaped());
    }
    m_detail->setText(morceaux.join(" &nbsp;·&nbsp; "));
    m_detail->show();
}

void TerrainWidget::majBoutonsBadge()
{
    // Le bouton dit ce qu'il va faire : badge deja connu -> on le modifie, sinon on l'attribue
    const int r = m_tblBadges->currentIndex().row();
    const bool selectionne = r >= 0 && Terrain::normaliserUid(m_uidBadge->text())
                                           == m_badges->data(m_badges->index(r, 0)).toString();
    m_btnAttribuer->setText(selectionne ? "Enregistrer" : "Attribuer");
    m_btnEtat->setEnabled(selectionne);
    m_btnSupprimer->setEnabled(selectionne);
    m_btnEtat->setText(selectionne && m_badges->data(m_badges->index(r, 3)).toString() != "Actif" ? "Activer" : "Désactiver");
}

void TerrainWidget::attribuer(const QString &uid, QComboBox *choix)
{
    if (choix->currentIndex() < 0) {
        QMessageBox::warning(this, "Badge", "Choisissez d'abord l'employé qui reçoit ce badge.");
        return;
    }
    const int idEmploye = m_employes->data(m_employes->index(choix->currentIndex(), 0)).toInt();
    const QString nom = choix->currentText().section(" (", 0, 0);
    const QString ancien = Terrain::proprietaireBadge(uid);
    if (!ancien.isEmpty() && ancien != nom
        && QMessageBox::question(this, "Réattribuer le badge",
                                 QString("Ce badge appartient à %1.\nLe donner à %2 ?").arg(ancien, nom)) != QMessageBox::Yes)
        return;
    QString message;
    if (!Terrain::attribuerBadge(uid, idEmploye, message)) {
        QMessageBox::warning(this, "Badge", message);
        return;
    }
    m_uidBadge->clear();
    if (m_carte->currentIndex() == 2) m_carte->setCurrentIndex(0);
    m_decision->setText("<b>✔ Badge</b><br>" + message.toHtmlEscaped() + " Repassez-le sur le lecteur.");
    m_decision->setStyleSheet(styleDecision("#E3F2FD", "#BBDEFB", "#0D47A1"));
    m_decision->show();
    refreshData();
}
