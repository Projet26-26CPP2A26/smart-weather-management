#include "equipementwindow.h"
#include "equipement.h"
#include "terrain.h"
#include "uicommun.h"
#include <QSqlQueryModel>
#include <QLineEdit>
#include <QComboBox>
#include <QPushButton>
#include <QButtonGroup>
#include <QListWidget>
#include <QProgressBar>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QFormLayout>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDateEdit>
#include <QDateTimeEdit>
#include <QMessageBox>
#include <QFileDialog>
#include <QTableWidget>
#include <QLocale>
#include <QSignalBlocker>
#include <QtCharts/QChart>
#include <QtCharts/QChartView>
#include <QtCharts/QPieSeries>
#include <QtCharts/QPieSlice>

namespace {

const QStringList STATUTS = {"", "Opérationnel", "En panne", "En maintenance"};   // une tuile par statut

// Tuile cliquable : grand nombre + libelle ; cochee = filtre actif
QPushButton *tuile(const QString &titre, const QString &couleur, const QString &teinte, QLabel *&valeur)
{
    auto *b = new QPushButton;
    b->setCheckable(true);
    b->setCursor(Qt::PointingHandCursor);
    b->setStyleSheet(QString(
        "QPushButton { background:white; border:1px solid #E3EAF2; border-radius:12px; min-height:66px; padding:0; }"
        "QPushButton:hover { border-color:%1; }"
        "QPushButton:checked { background:%2; border:2px solid %1; }").arg(couleur, teinte));
    auto *l = new QVBoxLayout(b);
    l->setContentsMargins(18, 8, 18, 8);
    l->setSpacing(0);
    valeur = new QLabel("–");
    valeur->setStyleSheet(QString("font-size:21pt; font-weight:bold; color:%1;").arg(couleur));
    auto *t = new QLabel(titre);
    t->setStyleSheet("color:#607D8B; font-size:10pt; font-weight:bold;");
    for (QLabel *x : {valeur, t}) {
        x->setAttribute(Qt::WA_TransparentForMouseEvents);
        l->addWidget(x);
    }
    return b;
}

QLabel *valeurFiche()
{
    auto *l = new QLabel;
    l->setWordWrap(true);
    l->setStyleSheet("color:#263238;");
    return l;
}

QPushButton *bouton(const QString &texte, const QString &role = QString())
{
    auto *b = new QPushButton(texte);
    if (!role.isEmpty()) b->setObjectName(role);
    b->setCursor(Qt::PointingHandCursor);
    return b;
}

} // namespace

EquipementWindow::EquipementWindow(QWidget *parent)
    : QWidget(parent), m_modele(new QSqlQueryModel(this))
{
    setStyleSheet(STYLE_PAGES);

    // ---------------- Tuiles : compteurs qui servent aussi de filtre
    m_filtres = new QButtonGroup(this);
    auto *tuiles = new QHBoxLayout;
    tuiles->setSpacing(14);
    const QStringList titres = {"Tous les équipements", "Opérationnels", "En panne", "En maintenance"};
    const QStringList couleurs = {"#1E88E5", "#2E7D32", "#C62828", "#E65100"};
    const QStringList teintes = {"#E3F2FD", "#E8F5E9", "#FDECEA", "#FFF3E0"};
    for (int i = 0; i < 4; ++i) {
        QPushButton *b = tuile(titres[i], couleurs[i], teintes[i], m_compteurs[i]);
        m_filtres->addButton(b, i);
        tuiles->addWidget(b, 1);
    }
    m_filtres->button(0)->setChecked(true);

    // ---------------- Carte liste : outils + tableau epure
    auto *titre = new QLabel("Parc d'équipements");
    titre->setStyleSheet("font-size:13pt; font-weight:bold; color:#263238;");
    m_nbResultats = new QLabel;
    m_nbResultats->setStyleSheet("background:#E3F2FD; color:#1565C0; font-weight:bold; font-size:9pt;"
                                 "padding:3px 10px; border-radius:10px;");
    auto *btnStats = bouton("📊  Statistiques", "secondary");
    auto *btnPdf = bouton("📄  PDF", "secondary");
    btnPdf->setToolTip("Exporter la liste affichée en PDF");
    auto *btnSante = bouton("🩺  Santé du parc", "innovant");
    btnSante->setToolTip("Équipements à remplacer : score selon l'âge, le statut et l'état de la station");
    auto *btnNouveau = bouton("＋  Nouvel équipement");
    auto *ligne1 = new QHBoxLayout;
    ligne1->setSpacing(8);
    ligne1->addWidget(titre);
    ligne1->addWidget(m_nbResultats);
    ligne1->addStretch();
    for (QPushButton *b : {btnStats, btnPdf, btnSante, btnNouveau}) ligne1->addWidget(b);

    m_recherche = new QLineEdit;
    m_recherche->setPlaceholderText("🔍  Rechercher un nom, un type, une marque, un n° de série, une station…");
    m_recherche->setClearButtonEnabled(true);
    m_tri = new QComboBox;
    const QStringList tris = {"Nom", "Type", "Statut", "Date d'installation", "Station"};
    m_tri->addItem("Tri : par défaut", "");
    for (const QString &t : tris) m_tri->addItem("Tri : " + t.toLower(), t);
    auto *btnColonnes = bouton("Colonnes", "secondary");
    btnColonnes->setToolTip("Choisir les colonnes affichées (aussi : clic droit sur l'en-tête)");
    auto *ligne2 = new QHBoxLayout;
    ligne2->setSpacing(8);
    ligne2->addWidget(m_recherche, 1);
    ligne2->addWidget(m_tri);
    ligne2->addWidget(btnColonnes);

    // Colonnes du modele : 0 ID, 1 Nom, 2 Type, 3 Marque, 4 N° serie, 5 Installation, 6 Statut, 7 Station,
    // 8 N° station, 9 Gouvernorat, 10 Etat station. Visibles par defaut : Nom, Type, Installation, Statut, Station.
    m_table = nouvelleTable(m_modele, 1, {6}, {0, 3, 4, 8, 9, 10});
    m_table->horizontalHeader()->setToolTip("Clic : trier · clic droit : choisir les colonnes");

    auto *liste = nouvelleCarte();
    auto *ll = new QVBoxLayout(liste);
    ll->setContentsMargins(20, 16, 20, 12);
    ll->setSpacing(12);
    ll->addLayout(ligne1);
    ll->addLayout(ligne2);
    ll->addWidget(m_table, 1);

    // ---------------- Fiche detaillee (s'ouvre au clic sur une ligne)
    m_fiche = nouvelleCarte();
    m_fiche->setFixedWidth(350);
    m_fiche->hide();
    auto *btnFermer = bouton("✕", "icone");
    btnFermer->setToolTip("Fermer la fiche");
    m_fNom = new QLabel;
    m_fNom->setWordWrap(true);
    m_fNom->setStyleSheet("font-size:14pt; font-weight:bold; color:#263238;");
    m_fSous = new QLabel;
    m_fSous->setStyleSheet("color:#78909C;");
    m_fStatut = new QLabel;
    auto *entete = new QHBoxLayout;
    entete->addWidget(m_fNom, 1);
    entete->addWidget(btnFermer, 0, Qt::AlignTop);
    auto *statutLigne = new QHBoxLayout;
    statutLigne->addWidget(m_fStatut);
    statutLigne->addStretch();

    m_fSerie = valeurFiche();
    m_fInstallation = valeurFiche();
    m_fStation = valeurFiche();
    auto *infos = new QFormLayout;
    infos->setHorizontalSpacing(14);
    infos->setVerticalSpacing(8);
    const QList<QPair<QString, QLabel *>> champs = {
        {"N° série", m_fSerie}, {"Installé le", m_fInstallation}, {"Station", m_fStation}};
    for (const auto &champ : champs) {
        auto *l = new QLabel(champ.first);
        l->setStyleSheet("color:#90A4AE;");
        infos->addRow(l, champ.second);
    }

    m_fBarre = new QProgressBar;
    m_fBarre->setRange(0, 100);
    m_fBarre->setTextVisible(false);
    m_fSante = valeurFiche();

    m_fHistorique = new QListWidget;
    m_fHistorique->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_fHistorique->setSelectionMode(QAbstractItemView::NoSelection);

    auto *btnModifier = bouton("✏  Modifier", "secondary");
    auto *btnSupprimer = bouton("🗑  Supprimer", "danger");
    auto *actions = new QHBoxLayout;
    actions->addWidget(btnModifier, 1);
    actions->addWidget(btnSupprimer, 1);
    m_fIntervention = bouton("🛠  Créer une intervention", "innovant");

    auto *fl = new QVBoxLayout(m_fiche);
    fl->setContentsMargins(20, 16, 16, 16);
    fl->setSpacing(10);
    fl->addLayout(entete);
    fl->addWidget(m_fSous);
    fl->addLayout(statutLigne);
    fl->addSpacing(4);
    fl->addLayout(infos);
    fl->addSpacing(4);
    fl->addWidget(titreSection("Santé"));
    fl->addWidget(m_fBarre);
    fl->addWidget(m_fSante);
    fl->addSpacing(4);
    fl->addWidget(titreSection("Interventions"));
    fl->addWidget(m_fHistorique, 1);
    fl->addWidget(m_fIntervention);
    fl->addLayout(actions);

    auto *corps = new QHBoxLayout;
    corps->setSpacing(18);
    corps->addWidget(liste, 1);
    corps->addWidget(m_fiche);

    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 8, 8);
    lay->setSpacing(16);
    lay->addLayout(tuiles);
    lay->addLayout(corps, 1);

    // ---------------- Connexions
    connect(m_filtres, &QButtonGroup::idClicked, this, &EquipementWindow::actualiser);
    connect(m_recherche, &QLineEdit::textChanged, this, &EquipementWindow::actualiser);
    connect(m_tri, &QComboBox::currentIndexChanged, this, &EquipementWindow::actualiser);
    connect(btnColonnes, &QPushButton::clicked, this, [this, btnColonnes] {
        menuColonnes(m_table, btnColonnes->mapToGlobal(QPoint(0, btnColonnes->height())));
    });
    // Clic sur un en-tete : tri par cette colonne (dans Oracle, liste blanche de Equipement::remplir)
    connect(m_table->horizontalHeader(), &QHeaderView::sectionClicked, this, [this](int colonne) {
        static const QHash<int, QString> triParColonne = {
            {1, "Nom"}, {2, "Type"}, {5, "Date d'installation"}, {6, "Statut"}, {7, "Station"}};
        const int i = m_tri->findData(triParColonne.value(colonne, ""));
        if (i >= 0) m_tri->setCurrentIndex(i);
    });
    connect(m_table, &QTableView::clicked, this, [this](const QModelIndex &i) { afficherFiche(i.row()); });
    connect(m_table, &QTableView::doubleClicked, this, [this] { ouvrirFormulaire(true); });
    connect(btnFermer, &QPushButton::clicked, this, [this] {
        m_fiche->hide();
        m_id = 0;
        m_table->clearSelection();
    });
    connect(btnNouveau, &QPushButton::clicked, this, [this] { ouvrirFormulaire(false); });
    connect(btnModifier, &QPushButton::clicked, this, [this] { ouvrirFormulaire(true); });
    connect(btnSupprimer, &QPushButton::clicked, this, &EquipementWindow::supprimer);
    connect(btnStats, &QPushButton::clicked, this, &EquipementWindow::statistiques);
    connect(btnPdf, &QPushButton::clicked, this, &EquipementWindow::exporterPdf);
    connect(btnSante, &QPushButton::clicked, this, &EquipementWindow::santeDuParc);
    connect(m_fIntervention, &QPushButton::clicked, this, &EquipementWindow::creerIntervention);
    // Pas de requete ici : la page est construite avant la connexion Oracle -> refreshData() a l'affichage
}

void EquipementWindow::refreshData() { actualiser(); }

void EquipementWindow::actualiser()
{
    const int idAffiche = m_id;
    Equipement::remplir(m_modele, m_recherche->text(), m_tri->currentData().toString(),
                        STATUTS.value(m_filtres->checkedId()));

    const QMap<QString, int> parStatut = Equipement::repartition("Statut");
    int total = 0;
    for (int n : parStatut) total += n;
    m_compteurs[0]->setText(QString::number(total));
    for (int i = 1; i < 4; ++i) m_compteurs[i]->setText(QString::number(parStatut.value(STATUTS[i])));
    m_nbResultats->setText(QString("%1 affiché(s)").arg(m_modele->rowCount()));

    // La fiche reste ouverte sur le meme equipement s'il est encore dans la liste
    m_fiche->hide();
    m_id = 0;
    for (int r = 0; r < m_modele->rowCount(); ++r)
        if (idAffiche && m_modele->data(m_modele->index(r, 0)).toInt() == idAffiche) {
            m_table->selectRow(r);
            afficherFiche(r);
            break;
        }
}

void EquipementWindow::afficherFiche(int ligne)
{
    m_ligne.clear();
    for (int c = 0; c < m_modele->columnCount(); ++c)
        m_ligne << m_modele->data(m_modele->index(ligne, c)).toString();
    m_id = m_ligne[0].toInt();
    const QString statut = m_ligne[6];

    m_fNom->setText(m_ligne[1]);
    m_fSous->setText(m_ligne[3].isEmpty() ? m_ligne[2] : m_ligne[2] + " · " + m_ligne[3]);
    m_fStatut->setText(statut);
    m_fStatut->setStyleSheet(stylePastille(statut));
    m_fSerie->setText(m_ligne[4]);

    // Metier 1 : score de sante (age / duree de vie du type, statut, etat de la station)
    const QDate installation = QDate::fromString(m_ligne[5], "dd/MM/yyyy");
    double age = 0;
    const int score = Equipement::calculerScore(m_ligne[2], installation, statut, m_ligne[10], &age);
    const QString niveau = Equipement::niveauSante(score);
    m_fInstallation->setText(QString("%1 · %2 an(s)").arg(m_ligne[5], QLocale(QLocale::French).toString(age, 'f', 1)));
    m_fStation->setText(m_ligne[7] + " · " + m_ligne[9] + (m_ligne[10] == "Active" ? "" : " (" + m_ligne[10] + ")"));
    m_fBarre->setValue(score);
    m_fBarre->setStyleSheet(QString("QProgressBar::chunk { background:%1; border-radius:4px; }")
                                .arg(couleursStatut(niveau).second.name()));
    m_fSante->setText(QString("<b>%1 / 100</b> · %2").arg(score).arg(niveau));

    // Historique des interventions (table INTERVENTION, reliee par INTERVENTION_EQUIPEMENT)
    m_fHistorique->clear();
    m_ouverte = {};
    const QList<HistoriqueIntervention> historique = Equipement::historique(m_id);
    for (const HistoriqueIntervention &h : historique) {
        if (h.ouverte() && !m_ouverte.id) m_ouverte = h;
        QString sous = h.quand + " · " + h.technicien;
        if (h.minutes >= 0) sous += " · " + Terrain::formaterDuree(h.minutes);
        ajouterCarte(m_fHistorique, QString("n°%1 · %2").arg(h.id).arg(h.type), sous, h.statut, 190)
            ->setToolTip(h.rapport);
    }
    if (historique.isEmpty())
        (new QListWidgetItem("Aucune intervention pour le moment.", m_fHistorique))->setFlags(Qt::NoItemFlags);

    // Metier 2 : un equipement en panne declenche une intervention ; si elle est deja ouverte, on la modifie
    m_fIntervention->setEnabled(m_ouverte.id || statut != "Opérationnel");
    m_fIntervention->setText(m_ouverte.id ? QString("✎  Modifier l'intervention n°%1").arg(m_ouverte.id)
                                          : "🛠  Créer une intervention");
    m_fIntervention->setToolTip(m_ouverte.id ? "Changer le technicien, la priorité ou la date prévue"
                              : statut != "Opérationnel" ? "Choisir le technicien et planifier l'intervention"
                                                         : "Modifier → statut « En maintenance » pour planifier une intervention");
    m_fiche->show();
}

void EquipementWindow::ouvrirFormulaire(bool modification)
{
    if (modification && !m_id) return;

    QDialog dlg(this);
    dlg.setWindowTitle(modification ? "Modifier l'équipement" : "Nouvel équipement");
    dlg.setMinimumWidth(440);
    auto *nom = new QLineEdit;
    auto *type = new QComboBox;
    type->addItems({"Capteur", "Anémomètre", "Baromètre", "Pluviomètre", "Thermomètre", "Autre"});
    auto *marque = new QLineEdit;
    auto *serie = new QLineEdit;
    serie->setPlaceholderText("ex. VA-1120");
    auto *installation = new QDateEdit(QDate::currentDate());
    reglerCalendrier(installation);
    installation->setDisplayFormat("dd/MM/yyyy");
    installation->setMaximumDate(QDate::currentDate());
    auto *statut = new QComboBox;
    statut->addItems({"Opérationnel", "En panne", "En maintenance"});
    if (!modification) statut->removeItem(2);   // "En maintenance" = une intervention, donc un equipement deja enregistre
    auto *station = new QComboBox;
    for (const auto &s : Equipement::stations()) station->addItem(s.second, s.first);

    if (modification) {
        nom->setText(m_ligne[1]);
        type->setCurrentText(m_ligne[2]);
        marque->setText(m_ligne[3]);
        serie->setText(m_ligne[4]);
        installation->setDate(QDate::fromString(m_ligne[5], "dd/MM/yyyy"));
        statut->setCurrentText(m_ligne[6]);
        station->setCurrentIndex(station->findData(m_ligne[8]));
    }

    auto *erreur = new QLabel;
    erreur->setWordWrap(true);
    erreur->setStyleSheet("color:#C62828; font-weight:bold;");
    erreur->hide();
    auto *form = new QFormLayout;
    form->setVerticalSpacing(10);
    form->addRow("Nom *", nom);
    form->addRow("Type", type);
    form->addRow("Marque", marque);
    form->addRow("N° série *", serie);
    form->addRow("Installé le", installation);
    form->addRow("Statut", statut);
    form->addRow("Station *", station);
    auto *boutons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    boutons->button(QDialogButtonBox::Save)->setText(modification ? "Enregistrer" : "Ajouter");
    boutons->button(QDialogButtonBox::Cancel)->setText("Annuler");
    boutons->button(QDialogButtonBox::Cancel)->setObjectName("secondary");
    auto *lay = new QVBoxLayout(&dlg);
    lay->setContentsMargins(22, 20, 22, 18);
    lay->setSpacing(14);
    lay->addLayout(form);
    lay->addWidget(erreur);
    lay->addWidget(boutons);

    // Passer "En maintenance" sans intervention ouverte = creer l'intervention : on enregistre le reste avec
    // l'ancien statut, puis la fenetre d'intervention s'ouvre ; c'est elle qui passe l'equipement en maintenance.
    bool versMaintenance = false;
    connect(boutons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    connect(boutons, &QDialogButtonBox::accepted, &dlg, [&] {
        versMaintenance = modification && statut->currentText() == "En maintenance" && !m_ouverte.id;
        Equipement e(modification ? m_id : 0, nom->text(), type->currentText(), marque->text(), serie->text(),
                     installation->date(), versMaintenance ? m_ligne[6] : statut->currentText(),
                     station->currentData().toString());
        QString message = e.verifier();
        if (message.isEmpty() && !(modification ? e.modifier() : e.ajouter()))
            message = "Oracle a refusé l'enregistrement : " + Equipement::derniereErreur();
        if (message.isEmpty()) dlg.accept();
        erreur->setText(message);
        erreur->setVisible(!message.isEmpty());
    });
    if (dlg.exec() != QDialog::Accepted) return;
    actualiser();
    if (!versMaintenance || !m_id) return;
    creerIntervention();
    if (m_ligne[6] != "En maintenance")
        QMessageBox::information(this, "Statut inchangé", "Aucune intervention créée : l'équipement reste « "
                                 + m_ligne[6] + " ».\nIl ne passe « En maintenance » qu'avec une intervention.");
}

void EquipementWindow::supprimer()
{
    if (!m_id) return;
    if (QMessageBox::question(this, "Suppression", "Supprimer définitivement l'équipement « " + m_ligne[1] + " » ?\n"
                              "Ses interventions restent dans l'historique.") != QMessageBox::Yes)
        return;
    if (!Equipement::supprimer(m_id)) {
        QMessageBox::critical(this, "Suppression", "Suppression impossible.\n" + Equipement::derniereErreur());
        return;
    }
    m_id = 0;
    actualiser();
}

void EquipementWindow::exporterPdf()
{
    const QString fichier = QFileDialog::getSaveFileName(this, "Exporter en PDF", "equipements.pdf", "PDF (*.pdf)");
    if (fichier.isEmpty()) return;
    if (Equipement::exporterPdf(fichier, m_recherche->text(), m_tri->currentData().toString()))
        QMessageBox::information(this, "Export PDF", "Fichier créé :\n" + fichier);
    else
        QMessageBox::critical(this, "Export PDF", "Impossible de créer le fichier.");
}

void EquipementWindow::statistiques()
{
    QDialog dlg(this);
    dlg.setWindowTitle("Statistiques des équipements");
    dlg.resize(600, 480);
    auto *choix = new QComboBox;
    choix->addItems({"Statut", "Type"});
    auto *vue = new QChartView;
    vue->setRenderHint(QPainter::Antialiasing);
    auto *lay = new QVBoxLayout(&dlg);
    lay->addWidget(choix);
    lay->addWidget(vue);

    // Redessine le camembert selon le critere choisi (donnees = Equipement::repartition)
    auto dessiner = [&]() {
        auto *serie = new QPieSeries;
        const auto donnees = Equipement::repartition(choix->currentText());
        for (auto it = donnees.cbegin(); it != donnees.cend(); ++it) {
            QPieSlice *part = serie->append(it.key() + " (" + QString::number(it.value()) + ")", it.value());
            if (choix->currentText() == "Statut") part->setColor(couleursStatut(it.key()).second);
        }
        serie->setLabelsVisible(true);
        serie->setHoleSize(0.35);
        auto *graphique = new QChart;
        graphique->addSeries(serie);
        graphique->setTitle("Équipements par " + choix->currentText().toLower());
        graphique->legend()->hide();
        delete vue->chart();
        vue->setChart(graphique);
    };
    connect(choix, &QComboBox::currentIndexChanged, &dlg, dessiner);
    dessiner();
    dlg.exec();
}

// Metier innovant 1 : classement des equipements par score de sante (double-clic = ouvrir sa fiche)
void EquipementWindow::santeDuParc()
{
    const auto liste = Equipement::classementSante();
    QDialog dlg(this);
    dlg.setWindowTitle("Santé du parc : équipements à remplacer");
    dlg.resize(860, 500);

    auto *tbl = new QTableWidget(liste.size(), 7);
    tbl->setHorizontalHeaderLabels({"Équipement", "Type", "Station", "Statut", "Âge (ans)", "Score", "Niveau"});
    tbl->setEditTriggers(QAbstractItemView::NoEditTriggers);
    tbl->setSelectionBehavior(QAbstractItemView::SelectRows);
    tbl->setShowGrid(false);
    tbl->setAlternatingRowColors(true);
    tbl->verticalHeader()->hide();
    tbl->verticalHeader()->setDefaultSectionSize(38);
    tbl->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    tbl->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    auto *pastille = new Pastille(tbl);
    tbl->setItemDelegateForColumn(3, pastille);
    tbl->setItemDelegateForColumn(6, pastille);
    for (int r = 0; r < liste.size(); ++r) {
        const auto &h = liste[r];
        const QStringList cellules = {h.nom, h.type, h.station, h.statut,
                                      QLocale(QLocale::French).toString(h.ageAns, 'f', 1), QString::number(h.score), h.niveau};
        for (int c = 0; c < cellules.size(); ++c) tbl->setItem(r, c, new QTableWidgetItem(cellules[c]));
    }

    auto *info = new QLabel("Score = 100 − usure (âge / durée de vie du type, jusqu'à 60) − statut "
                            "(panne 40, maintenance 20) − station en maintenance (10). Double-clic : ouvrir la fiche.");
    info->setWordWrap(true);
    info->setStyleSheet("color:#607D8B;");
    auto *btnPdf = bouton("📄  Exporter PDF", "secondary");
    auto *btnFermer = bouton("Fermer");
    auto *boutons = new QHBoxLayout;
    boutons->addStretch();
    boutons->addWidget(btnPdf);
    boutons->addWidget(btnFermer);
    auto *lay = new QVBoxLayout(&dlg);
    lay->addWidget(info);
    lay->addWidget(tbl);
    lay->addLayout(boutons);

    int idVoulu = 0;
    connect(tbl, &QTableWidget::cellDoubleClicked, &dlg, [&](int r) { idVoulu = liste[r].id; dlg.accept(); });
    connect(btnFermer, &QPushButton::clicked, &dlg, &QDialog::accept);
    connect(btnPdf, &QPushButton::clicked, &dlg, [&]() {
        const QString f = QFileDialog::getSaveFileName(&dlg, "Exporter en PDF", "equipements_a_remplacer.pdf", "PDF (*.pdf)");
        if (f.isEmpty()) return;
        if (Equipement::exporterSantePdf(f))
            QMessageBox::information(&dlg, "Export PDF", "Fichier créé :\n" + f);
        else
            QMessageBox::critical(&dlg, "Export PDF", "Impossible de créer le fichier.");
    });
    dlg.exec();

    if (idVoulu) {                          // afficher l'equipement choisi, sans filtre
        m_id = idVoulu;
        m_filtres->button(0)->setChecked(true);
        const QSignalBlocker bloque(m_recherche);
        m_recherche->clear();
        actualiser();
    }
}

// Metier innovant 2 : equipement en panne -> le responsable choisit le technicien et planifie l'intervention
void EquipementWindow::creerIntervention()
{
    if (!m_id) return;
    const QList<TechnicienPropose> techniciens = Equipement::techniciensPour(m_id);
    if (techniciens.isEmpty()) {
        QMessageBox::warning(this, "Intervention", "Aucun employé actif pour assurer l'intervention.");
        return;
    }

    const bool modif = m_ouverte.id != 0;
    QDialog dlg(this);
    dlg.setWindowTitle(modif ? "Modifier l'intervention" : "Créer une intervention");
    dlg.setMinimumWidth(540);
    auto *titre = new QLabel(modif ? QString("Intervention n°%1 · %2 (%3)").arg(m_ouverte.id).arg(m_ligne[1], m_ouverte.statut)
                                   : "Intervention pour « " + m_ligne[1] + " »");
    titre->setStyleSheet("font-size:13pt; font-weight:bold; color:#263238;");
    auto *aide = new QLabel("Station " + m_ligne[7] + " · " + m_ligne[9] + ". Les techniciens sont classés : "
                            "poste de technicien, même région que la station, puis le moins chargé.");
    aide->setWordWrap(true);
    aide->setStyleSheet("color:#78909C;");

    auto *choix = new QListWidget;
    choix->setMinimumHeight(250);
    for (int i = 0; i < techniciens.size(); ++i) {
        const TechnicienPropose &t = techniciens[i];
        const QString sous = QString("%1%2 · %3 intervention(s) ouverte(s) · %4")
                                 .arg(t.gouvernorat, t.memeRegion ? " (même région)" : "")
                                 .arg(t.charge)
                                 .arg(t.badgeActif ? "badge RFID actif" : "sans badge");
        const bool actuel = modif && t.id == m_ouverte.idTechnicien;
        ajouterCarte(choix, (i == 0 ? "★ " : "") + t.nom + " — " + t.poste, sous,
                     actuel ? "Actuel" : i == 0 ? "Recommandé" : "", 340);
    }
    choix->setCurrentRow(0);
    for (int i = 0; modif && i < techniciens.size(); ++i)
        if (techniciens[i].id == m_ouverte.idTechnicien) choix->setCurrentRow(i);
    auto *avertissement = new QLabel;
    avertissement->setWordWrap(true);
    avertissement->setStyleSheet("color:#E65100;");

    auto *priorite = new QComboBox;
    priorite->addItems({"Urgente", "Haute", "Moyenne", "Basse"});
    priorite->setCurrentText(modif && !m_ouverte.priorite.isEmpty() ? m_ouverte.priorite : "Haute");
    auto *prevue = new QDateTimeEdit(modif && m_ouverte.prevue.isValid() ? m_ouverte.prevue
                                                                        : QDateTime(QDate::currentDate().addDays(1), QTime(8, 0)));
    reglerCalendrier(prevue);
    prevue->setDisplayFormat("dd/MM/yyyy  HH:mm");
    // ponytail: en modification on garde la date d'origine meme passee ; Equipement refuse une NOUVELLE date passee
    prevue->setMinimumDateTime(qMin(prevue->dateTime(), QDateTime::currentDateTime()));
    auto *planif = new QFormLayout;
    planif->addRow("Priorité", priorite);
    planif->addRow("Prévue le", prevue);

    auto *boutons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    boutons->button(QDialogButtonBox::Ok)->setText(modif ? "Enregistrer" : "Créer l'intervention");
    boutons->button(QDialogButtonBox::Cancel)->setText("Annuler");
    boutons->button(QDialogButtonBox::Cancel)->setObjectName("secondary");
    connect(boutons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(boutons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    auto majAvertissement = [&] {
        const int r = choix->currentRow();
        avertissement->setText(r >= 0 && !techniciens[r].badgeActif
            ? "⚠ Pas de badge RFID actif : il ne pourra pas ouvrir le coffret sur le terrain." : "");
    };
    connect(choix, &QListWidget::currentRowChanged, &dlg, majAvertissement);
    majAvertissement();

    auto *lay = new QVBoxLayout(&dlg);
    lay->setContentsMargins(22, 20, 22, 18);
    lay->setSpacing(10);
    lay->addWidget(titre);
    lay->addWidget(aide);
    lay->addWidget(titreSection("Technicien"));
    lay->addWidget(choix, 1);
    lay->addWidget(avertissement);
    lay->addLayout(planif);
    lay->addWidget(boutons);
    if (dlg.exec() != QDialog::Accepted || choix->currentRow() < 0) return;

    QString message;
    const int idTech = techniciens[choix->currentRow()].id;
    const bool ok = modif ? Equipement::modifierIntervention(m_ouverte.id, idTech, prevue->dateTime(), priorite->currentText(), message)
                          : Equipement::creerInterventionPanne(m_id, idTech, prevue->dateTime(), priorite->currentText(), message);
    if (ok) QMessageBox::information(this, modif ? "Intervention modifiée" : "Intervention créée", message);
    else QMessageBox::warning(this, "Intervention", message);
    actualiser();
}
