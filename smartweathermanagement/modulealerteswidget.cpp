#include "modulealerteswidget.h"
#include "ui_modulealerteswidget.h"
#include "logindialog.h"
#include "uicommun.h"
#include <QSqlQuery>
#include <QSignalBlocker>
#include "predictiongel.h"
#include <QMessageBox>
#include <QFileDialog>
#include <QDateTime>
#include <QRandomGenerator>
#include <QDesktopServices>
#include <QUrl>
#include <QHeaderView>
#include <QRegularExpression>
#include <QFile>
#include <QApplication>

ModuleAlertesWidget::ModuleAlertesWidget(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::ModuleAlertesWidget)
    , currentUsername("vigilance_admin")
    , currentRole("Responsable de la vigilance")
    , statsViewWidget(nullptr)
    , clockTimer(nullptr)
    , watchdogTimer(nullptr)
    , bannerOpacityEffect(nullptr)
    , bannerAnimation(nullptr)
{
    ui->setupUi(this);

    // 1. Application de la feuille de style QSS (Inspiré du guide ESPRIT)
    QFile qssFile(":/style.qss");
    if (qssFile.open(QFile::ReadOnly | QFile::Text)) {
        setStyleSheet(qssFile.readAll());
        qssFile.close();
    }

    // 2. Contrainte de dimensionnement fenêtre (Section 5 du guide ESPRIT)
    // Crees en premier : les changements de texte des filtres ci-dessous relancent deja la recherche
    m_alertes = new QSqlQueryModel(this);
    m_dernieres = new QSqlQueryModel(this);
    setMinimumSize(0, 0);

    // Integration dans la fenetre principale : son menu et son en-tete donnent deja le logo, l'heure et la session.
    // Le menu du module devient une barre d'onglets au-dessus de la page (la largeur va aux tableaux).
    ui->mainHorizontalLayout->setDirection(QBoxLayout::TopToBottom);
    ui->sidebarVLayout->setDirection(QBoxLayout::LeftToRight);
    ui->sidebarVLayout->setContentsMargins(6, 6, 6, 6);
    ui->sidebarFrame->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    for (QWidget *w : QList<QWidget *>{ui->lblAppTitle, ui->lblModule, ui->userCardFrame, ui->lblDigitalClock,
                                       ui->btnSwitchRole, ui->lblSearchIcon, ui->lblFiltreType, ui->lblFiltreSev,
                                       ui->lblFiltreStatut})
        w->hide();
    ui->cmbFiltreType->setItemText(0, "Tous les types");
    ui->cmbFiltreSeverite->setItemText(0, "Toutes sévérités");
    ui->cmbFiltreStatut->setItemText(0, "Tous statuts");
    for (QComboBox *c : {ui->cmbTypeAlerte, ui->cmbFiltreType})
        c->addItems({"Sécheresse", "Fortes pluies"});      // aussi produites par la station Arduino
    ui->cmbAnneeStats->clear();
    for (int a = QDate::currentDate().year(), i = 0; i < 3; ++i) ui->cmbAnneeStats->addItem(QString::number(a - i));
    for (QDateTimeEdit *d : {ui->dtEmission, ui->dtFin}) {
        d->setDisplayFormat("dd/MM/yyyy HH:mm");
        reglerCalendrier(d);
    }

    // Les stations viennent de la table STATION ; le gouvernorat en decoule
    ui->cmbGouvernorat->setEnabled(false);
    connect(ui->cmbStation, &QComboBox::currentIndexChanged, this, [this] {
        ui->cmbGouvernorat->setCurrentText(ui->cmbStation->currentData(Qt::UserRole + 1).toString());
    });

    // 3. Initialisation de l'animation de bannière (Section 12 du guide ESPRIT)
    bannerOpacityEffect = new QGraphicsOpacityEffect(ui->lblBannerInfo);
    ui->lblBannerInfo->setGraphicsEffect(bannerOpacityEffect);
    bannerAnimation = new QPropertyAnimation(bannerOpacityEffect, "opacity", this);
    bannerAnimation->setDuration(400);

    // 4. Initialisation des Timers (Section 6 du guide ESPRIT)
    clockTimer = new QTimer(this);
    connect(clockTimer, &QTimer::timeout, this, &ModuleAlertesWidget::updateClock);
    clockTimer->start(1000);
    updateClock();

    watchdogTimer = new QTimer(this);
    connect(watchdogTimer, &QTimer::timeout, this, &ModuleAlertesWidget::watchdogSensorCheck);
    watchdogTimer->start(30000); // Exécution de routine toutes les 30s

    // 5. Initialisation du Widget graphique comparatif personnalisé
    statsViewWidget = new StatsView(this);
    ui->layoutCustomStats->addWidget(statsViewWidget);

    // 6. Dates initiales du formulaire
    QDateTime now = QDateTime::currentDateTime();
    ui->dtEmission->setDateTime(now);
    ui->dtFin->setDateTime(now.addDays(1));

    // 7. Stations, puis ID de départ
    chargerStations();
    on_btnGenererId_clicked();

    // 8. Tableaux : memes modeles pendant toute la vie de la page (colonnes et tri conserves au rechargement)
    habillerTable(ui->tableAlertes, m_alertes, 8, {2, 7}, {4, 6});
    habillerTable(ui->tableDashAlertes, m_dernieres, 8, {2, 7}, {6});

    // 9. Chargement initial des données & permissions
    rafraichirTableau();
    rafraichirIndicateurs();
    appliquerPermissionsRole();
    updateNavButtons(0);

    // 10. Calcul initial de la prédiction de gel avec sliders
    on_btnCalculerPrediction_clicked();
}

ModuleAlertesWidget::~ModuleAlertesWidget()
{
    if (clockTimer && clockTimer->isActive()) clockTimer->stop();
    if (watchdogTimer && watchdogTimer->isActive()) watchdogTimer->stop();
    delete ui;
}

// -------------------------------------------------------------
// GESTION DU TIMER HORLOGE TEMPS REEL (Section 6 Guide ESPRIT)
// -------------------------------------------------------------
void ModuleAlertesWidget::updateClock()
{
    QDateTime current = QDateTime::currentDateTime();
    ui->lblDigitalClock->setText(current.toString("yyyy-MM-dd  HH:mm:ss"));
}

void ModuleAlertesWidget::watchdogSensorCheck()
{
    if (!ui->chkWatchdog->isChecked()) return;

    // Vérifie le nombre d'alertes en cours
    int alertesCritiques = Alerte::compterAlertesCritiques();
    if (alertesCritiques > 0) {
        animateBanner(QString("⚠️ VEILLE ACTIVE : %1 alerte(s) critique(s) de niveau ROUGE en cours sur le territoire !").arg(alertesCritiques), "#ef4444");
    }
}

// -------------------------------------------------------------
// ANIMATION BANNIERE D'ALERTE (Section 12 Guide ESPRIT)
// -------------------------------------------------------------
void ModuleAlertesWidget::animateBanner(const QString &message, const QString &styleColor)
{
    ui->lblBannerInfo->setText(message);
    // Thème Daylight : Carte blanche avec bordure et texte dans la couleur thématique
    ui->lblBannerInfo->setStyleSheet(QString(
        "background-color: #ffffff; color: %1; border: 2px solid %1; "
        "border-radius: 8px; padding: 10px 16px; font-size: 13px; font-weight: bold;").arg(styleColor));

    bannerAnimation->stop();
    bannerAnimation->setStartValue(0.2);
    bannerAnimation->setEndValue(1.0);
    bannerAnimation->start();
}

void ModuleAlertesWidget::playAlertSound()
{
    // Avertissement sonore (Section 3 Guide ESPRIT)
    QApplication::beep();
}

// -------------------------------------------------------------
// NAVIGATION SIDEBAR & QStackedWidget (Section 10 Guide ESPRIT)
// -------------------------------------------------------------
void ModuleAlertesWidget::updateNavButtons(int activeIndex)
{
    ui->btnNavDashboard->setChecked(activeIndex == 0);
    ui->btnNavAlertes->setChecked(activeIndex == 1);
    ui->btnNavStats->setChecked(activeIndex == 2);
    ui->btnNavPrediction->setChecked(activeIndex == 3);

    auto setBtnStyle = [](QPushButton *btn, bool active) {
        if (active) {
            btn->setStyleSheet("background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #0284c7, stop:1 #0369a1); "
                               "color: #ffffff; font-weight: bold; border: none; padding: 10px 18px; border-radius: 8px; font-size: 13px;");
        } else {
            btn->setStyleSheet("background-color: transparent; color: #0f172a; border: none; padding: 10px 18px; border-radius: 8px; font-weight: bold; font-size: 13px;");
        }
    };

    setBtnStyle(ui->btnNavDashboard, activeIndex == 0);
    setBtnStyle(ui->btnNavAlertes, activeIndex == 1);
    setBtnStyle(ui->btnNavStats, activeIndex == 2);
    setBtnStyle(ui->btnNavPrediction, activeIndex == 3);
}

void ModuleAlertesWidget::on_btnNavDashboard_clicked()
{
    ui->stackedWidget->setCurrentIndex(0);
}

void ModuleAlertesWidget::on_btnNavAlertes_clicked()
{
    ui->stackedWidget->setCurrentIndex(1);
}

void ModuleAlertesWidget::on_btnNavStats_clicked()
{
    ui->stackedWidget->setCurrentIndex(2);
}

void ModuleAlertesWidget::on_btnNavPrediction_clicked()
{
    ui->stackedWidget->setCurrentIndex(3);
}

void ModuleAlertesWidget::on_stackedWidget_currentChanged(int index)
{
    updateNavButtons(index);
    if (index == 2) {
        rafraichirIndicateurs();
    }
}

// -------------------------------------------------------------
// ACTIONS DU TABLEAU DE BORD (SUPERVISION)
// -------------------------------------------------------------
void ModuleAlertesWidget::on_btnDashNewAlert_clicked()
{
    ui->stackedWidget->setCurrentIndex(1);
    viderFormulaire();
}

void ModuleAlertesWidget::on_btnDashSimulSensor_clicked()
{
    ui->stackedWidget->setCurrentIndex(1);
    on_btnTriggerAuto_clicked();
}

void ModuleAlertesWidget::on_btnDashTestFrost_clicked()
{
    ui->stackedWidget->setCurrentIndex(3);
}

void ModuleAlertesWidget::on_btnDashExportPDF_clicked()
{
    on_btnExportPDF_clicked();
}

// -------------------------------------------------------------
// GESTION DES ROLES ET UTILISATEURS (Section 7 Guide ESPRIT)
// -------------------------------------------------------------
void ModuleAlertesWidget::setUtilisateur(const QString &username, const QString &role)
{
    currentUsername = username;
    currentRole = role;
    appliquerPermissionsRole();
}

void ModuleAlertesWidget::appliquerPermissionsRole()
{
    ui->lblUserBadge->setText(QString("👤 %1").arg(currentUsername));
    ui->lblRoleBadge->setText(currentRole);

    const bool lecture = currentRole == "Protection civile";
    for (QPushButton *b : {ui->btnAjouter, ui->btnModifier, ui->btnSupprimer, ui->btnArchiver, ui->btnMettreAJourSeverite,
                           ui->btnTriggerAuto, ui->btnDeclencherAlerteGel, ui->btnDashSimulSensor, ui->btnDashNewAlert}) {
        b->setEnabled(!lecture);
        b->setToolTip(lecture ? "Accès en consultation uniquement (rôle Protection civile)" : QString());
    }
    ui->stackedWidget->setCurrentIndex(currentRole == "Décideur institutionnel" ? 2 : 0);
    if (lecture)
        animateBanner("🛡️ " + currentRole + " : consultation uniquement.", "#ea580c");
    else
        animateBanner("👤 " + currentUsername + " · " + currentRole + " : création, modification et déclenchement autorisés.", "#10b981");
}

void ModuleAlertesWidget::on_btnSwitchRole_clicked()
{
    LoginDialog dlg(this);
    if (dlg.exec() == QDialog::Accepted) {
        setUtilisateur(dlg.getUsername(), dlg.getSelectedRole());
        QMessageBox::information(this, "Session Modifiée", 
            QString("Vous êtes maintenant connecté avec le profil : %1").arg(currentRole));
    }
}

// -------------------------------------------------------------
// GESTION DU TABLEAU ET INDICATEURS
// -------------------------------------------------------------
void ModuleAlertesWidget::rafraichirTableau()
{
    Alerte::expirer();
    auto filtre = [](QComboBox *c) { return c->currentIndex() > 0 ? c->currentText() : QString(); };   // 0 = tous
    Alerte::rechercher(m_alertes, ui->txtRecherche->text(), filtre(ui->cmbFiltreType), filtre(ui->cmbFiltreSeverite),
                       filtre(ui->cmbFiltreStatut), m_triSeverite);
    Alerte::rechercher(m_dernieres);
    rafraichirIndicateurs();
}

void ModuleAlertesWidget::chargerStations()
{
    for (QComboBox *c : {ui->cmbStation, ui->cmbStationCible}) {
        const QVariant choisie = c->currentData();
        const QSignalBlocker silence(c);
        c->clear();
        QSqlQuery q("SELECT ID_STATION, NOM_STATION, GOUVERNORAT FROM STATION ORDER BY NOM_STATION");
        while (q.next()) {
            const QString nom = q.value(1).toString(), gouv = q.value(2).toString();
            c->addItem(nom.contains(gouv) ? nom : QString("%1 (%2)").arg(nom, gouv), q.value(0).toInt());
            c->setItemData(c->count() - 1, gouv, Qt::UserRole + 1);
        }
        c->setCurrentIndex(qMax(0, c->findData(choisie)));
    }
    ui->cmbGouvernorat->setCurrentText(ui->cmbStation->currentData(Qt::UserRole + 1).toString());
}

void ModuleAlertesWidget::rafraichirIndicateurs()
{
    int total = 0;
    int enCours = Alerte::compterAlertesEnCours();
    int rouge = Alerte::compterAlertesCritiques();
    int gel = 0;

    auto typeStats = Alerte::statistiquesParType();
    gel = typeStats.value("Gel", 0);

    auto sevStats = Alerte::statistiquesParSeverite();
    for (int count : sevStats) total += count;

    ui->lblKpiTotalVal->setText(QString::number(total));
    ui->lblKpiEnCoursVal->setText(QString::number(enCours));
    ui->lblKpiCritiqueVal->setText(QString::number(rouge));
    ui->lblKpiGelVal->setText(QString::number(gel));

    if (statsViewWidget) {
        statsViewWidget->refreshData(ui->cmbAnneeStats->currentText().toInt());
    }
}

void ModuleAlertesWidget::viderFormulaire()
{
    on_btnGenererId_clicked();
    ui->cmbTypeAlerte->setCurrentIndex(0);
    ui->cmbSeverite->setCurrentIndex(0);
    ui->cmbStation->setCurrentIndex(0);
    ui->dtEmission->setDateTime(QDateTime::currentDateTime());
    ui->dtFin->setDateTime(QDateTime::currentDateTime().addDays(1));
    ui->cmbStatut->setCurrentIndex(0);
    ui->txtDescription->clear();
}

void ModuleAlertesWidget::chargerFormulaire(const QString &id)
{
    const Alerte a = Alerte::charger(id);       // relue en base : ne depend ni du filtre ni du format d'affichage
    if (a.getIdAlerte().isEmpty()) return;
    auto choisir = [](QComboBox *c, const QString &v) {
        if (c->findText(v) < 0) c->addItem(v);  // valeur hors liste : la garder au lieu de la remplacer en silence
        c->setCurrentText(v);
    };
    ui->txtIdAlerte->setText(a.getIdAlerte());
    choisir(ui->cmbTypeAlerte, a.getTypeAlerte());
    choisir(ui->cmbSeverite, a.getNiveauSeverite());
    choisir(ui->cmbStatut, a.getStatut());
    ui->cmbStation->setCurrentIndex(ui->cmbStation->findData(a.getIdStation().toInt()));
    ui->dtEmission->setDateTime(a.getDateEmission());
    ui->dtFin->setDateTime(a.getDateFin());
    ui->txtDescription->setPlainText(a.getDescription());
}

void ModuleAlertesWidget::on_tableAlertes_clicked(const QModelIndex &index)
{
    chargerFormulaire(index.siblingAtColumn(0).data().toString());
}

void ModuleAlertesWidget::on_tableDashAlertes_clicked(const QModelIndex &index)
{
    ui->stackedWidget->setCurrentIndex(1); // Bascule vers le journal
    chargerFormulaire(index.siblingAtColumn(0).data().toString());
}

void ModuleAlertesWidget::on_btnGenererId_clicked()
{
    ui->txtIdAlerte->setText(Alerte::prochainId());
}

void ModuleAlertesWidget::on_btnViderChamps_clicked()
{
    viderFormulaire();
}

// -------------------------------------------------------------
// OPERATIONS CRUD
// -------------------------------------------------------------
bool ModuleAlertesWidget::lireFormulaire(Alerte &a)
{
    static const QRegularExpression formatId("^[A-Za-z0-9_-]{3,20}$");
    const QString id = ui->txtIdAlerte->text().trimmed();
    QString probleme;
    if (!formatId.match(id).hasMatch())
        probleme = "L'ID doit contenir 3 à 20 lettres, chiffres ou tirets (ex. ALT-2026-001).";
    else if (ui->cmbStation->currentIndex() < 0)
        probleme = "Choisissez une station.";
    else if (ui->dtFin->dateTime() <= ui->dtEmission->dateTime())
        probleme = "La date de fin doit être postérieure à la date d'émission.";
    else if (ui->cmbStatut->currentText() == "En cours" && ui->dtFin->dateTime() < QDateTime::currentDateTime())
        probleme = "Une alerte « En cours » doit finir dans le futur.";
    if (!probleme.isEmpty()) {
        QMessageBox::warning(this, "Validation", probleme);
        return false;
    }
    a = Alerte(id, ui->cmbTypeAlerte->currentText(), ui->cmbSeverite->currentText(), ui->dtEmission->dateTime(),
               ui->dtFin->dateTime(), ui->cmbStation->currentData().toString(), ui->cmbGouvernorat->currentText(),
               ui->cmbStatut->currentText(), ui->txtDescription->toPlainText().trimmed());
    return true;
}

void ModuleAlertesWidget::echec(const QString &action)
{
    QMessageBox::critical(this, "Erreur", action + " impossible.\n\n" + Alerte::derniereErreur());
}

void ModuleAlertesWidget::on_btnAjouter_clicked()
{
    Alerte a;
    if (!lireFormulaire(a)) return;
    if (Alerte::existe(a.getIdAlerte())) {
        QMessageBox::warning(this, "Conflit", QString("L'alerte %1 existe déjà : utilisez « Modifier » ou « Générer » un nouvel ID.")
                                                  .arg(a.getIdAlerte()));
        return;
    }
    if (!a.ajouter()) return echec("Enregistrement");
    animateBanner(QString("Alerte %1 enregistrée.").arg(a.getIdAlerte()), "#22c55e");
    rafraichirTableau();
    viderFormulaire();
}

void ModuleAlertesWidget::on_btnModifier_clicked()
{
    Alerte a;
    if (!lireFormulaire(a)) return;
    if (!Alerte::existe(a.getIdAlerte())) {
        QMessageBox::warning(this, "Erreur", QString("Aucune alerte %1 : cliquez d'abord sur une ligne du tableau.").arg(a.getIdAlerte()));
        return;
    }
    if (!a.modifier()) return echec("Modification");
    animateBanner(QString("Alerte %1 mise à jour.").arg(a.getIdAlerte()), "#38bdf8");
    rafraichirTableau();
}

void ModuleAlertesWidget::on_btnSupprimer_clicked()
{
    QString id = ui->txtIdAlerte->text().trimmed();
    if (id.isEmpty() || !Alerte::existe(id)) {
        QMessageBox::warning(this, "Sélection", "Veuillez sélectionner une alerte valide à supprimer.");
        return;
    }

    QMessageBox::StandardButton reply = QMessageBox::question(this, "Confirmation", 
        QString("Êtes-vous sûr de vouloir supprimer définitivement l'alerte %1 ?").arg(id),
        QMessageBox::Yes | QMessageBox::No);

    if (reply == QMessageBox::Yes) {
        if (Alerte::supprimer(id)) {
            animateBanner(QString("Alerte %1 supprimée du registre.").arg(id), "#ef4444");
            rafraichirTableau();
            viderFormulaire();
        } else {
            echec("Suppression");
        }
    }
}

void ModuleAlertesWidget::on_btnArchiver_clicked()
{
    QString id = ui->txtIdAlerte->text().trimmed();
    if (id.isEmpty() || !Alerte::existe(id)) {
        QMessageBox::warning(this, "Sélection", "Veuillez sélectionner une alerte expirée ou active à archiver.");
        return;
    }

    if (Alerte::archiver(id)) {
        animateBanner(QString("Alerte %1 archivée.").arg(id), "#64748b");
        rafraichirTableau();
    } else {
        echec("Archivage");
    }
}

void ModuleAlertesWidget::on_btnMettreAJourSeverite_clicked()
{
    QString id = ui->txtIdAlerte->text().trimmed();
    if (id.isEmpty() || !Alerte::existe(id)) {
        QMessageBox::warning(this, "Sélection", "Veuillez sélectionner une alerte dans le tableau pour modifier sa sévérité.");
        return;
    }

    const QString currentSev = Alerte::charger(id).getNiveauSeverite();   // valeur en base, pas celle du formulaire
    QString nextSev = "Rouge";
    if (currentSev == "Jaune") nextSev = "Orange";
    else if (currentSev == "Orange") nextSev = "Rouge";
    else if (currentSev == "Rouge") {
        QMessageBox::information(this, "Sévérité", "Cette alerte est déjà au niveau maximal (Rouge).");
        return;
    }

    if (Alerte::mettreAJourSeverite(id, nextSev)) {
        ui->cmbSeverite->setCurrentText(nextSev);
        animateBanner(QString("Escalade de sévérité sur l'alerte %1 ➔ %2").arg(id, nextSev), "#f97316");
        rafraichirTableau();
    } else {
        echec("Changement de sévérité");
    }
}

void ModuleAlertesWidget::on_btnTriggerAuto_clicked()
{
    // Demonstration : un evenement type sur une vraie station ; les vraies mesures passent par la page Station Arduino
    static const struct { const char *type, *sev, *desc; } evenements[] = {
        {"Vent fort", "Rouge", "Vent mesuré à 108 km/h (seuil critique : 90 km/h)."},
        {"Sirocco/Canicule", "Rouge", "Température mesurée à 48,2 °C (seuil de canicule dépassé)."},
        {"Tempête", "Orange", "Pression en chute brutale (-6 hPa en 3 h) et orage."},
        {"Gel", "Orange", "Température au sol mesurée à -1,5 °C."}};
    if (ui->cmbStation->count() == 0) {
        QMessageBox::warning(this, "Simulation", "Aucune station dans la base : impossible de déclencher une alerte.");
        return;
    }
    const auto &ev = evenements[QRandomGenerator::global()->bounded(4)];
    const int i = QRandomGenerator::global()->bounded(ui->cmbStation->count());
    const QDateTime maintenant = QDateTime::currentDateTime();
    Alerte a(Alerte::prochainId(), ev.type, ev.sev, maintenant, maintenant.addDays(1),
             ui->cmbStation->itemData(i).toString(), ui->cmbStation->itemData(i, Qt::UserRole + 1).toString(),
             "En cours", QString("Simulation : ") + ev.desc);
    if (!a.ajouter()) return echec("Déclenchement");
    playAlertSound();
    animateBanner(QString("🚨 %1 : %2 (%3), station %4").arg(a.getIdAlerte(), ev.type, ev.sev, ui->cmbStation->itemText(i)), "#ef4444");
    rafraichirTableau();
}

// -------------------------------------------------------------
// RECHERCHE, FILTRAGE ET TRIS
// -------------------------------------------------------------
void ModuleAlertesWidget::on_txtRecherche_textChanged(const QString &)
{
    rafraichirTableau();
}

void ModuleAlertesWidget::on_cmbFiltreType_currentTextChanged(const QString &)
{
    rafraichirTableau();
}

void ModuleAlertesWidget::on_cmbFiltreSeverite_currentTextChanged(const QString &)
{
    rafraichirTableau();
}

void ModuleAlertesWidget::on_cmbFiltreStatut_currentTextChanged(const QString &)
{
    rafraichirTableau();
}

void ModuleAlertesWidget::on_btnTriSeverite_clicked()
{
    m_triSeverite = true;                       // conserve avec les filtres et les rechargements
    rafraichirTableau();
}

void ModuleAlertesWidget::on_btnTriDate_clicked()
{
    m_triSeverite = false;
    rafraichirTableau();
}

// -------------------------------------------------------------
// EXPORTATIONS
// -------------------------------------------------------------
void ModuleAlertesWidget::on_btnExportPDF_clicked()
{
    QString filePath = QFileDialog::getSaveFileName(this, "Exporter le journal des alertes en PDF", 
                                                    QString("Journal_Alertes_SWM_%1.pdf").arg(QDate::currentDate().year()), 
                                                    "Documents PDF (*.pdf)");
    if (filePath.isEmpty()) return;

    if (Alerte::exporterPDF(filePath, QString("%1 (%2)").arg(currentUsername, currentRole))) {
        animateBanner(QString("Document PDF officiel exporté avec succès : %1").arg(filePath), "#10b981");
        QMessageBox::StandardButton reply = QMessageBox::information(this, "Export PDF Réussi", 
            QString("Le journal officiel des alertes a été exporté au format PDF avec succès :\n%1\n\nSouhaitez-vous ouvrir le fichier ?").arg(filePath),
            QMessageBox::Yes | QMessageBox::No);
        if (reply == QMessageBox::Yes) {
            QDesktopServices::openUrl(QUrl::fromLocalFile(filePath));
        }
    } else {
        QMessageBox::critical(this, "Erreur", "Échec de l'exportation PDF.");
    }
}

void ModuleAlertesWidget::on_btnExportTXT_clicked()
{
    QString filePath = QFileDialog::getSaveFileName(this, "Exporter le registre des alertes en TXT", 
                                                    "Registre_Alertes_SWM.txt", 
                                                    "Fichiers Texte (*.txt)");
    if (filePath.isEmpty()) return;

    if (Alerte::exporterTXT(filePath)) {
        animateBanner("Registre d'archivage TXT exporté avec succès.", "#0f766e");
        QMessageBox::information(this, "Export TXT Réussi", 
            QString("Le registre a été exporté au format TXT réglementaire avec succès :\n%1").arg(filePath));
    } else {
        QMessageBox::critical(this, "Erreur", "Échec de l'exportation du fichier TXT.");
    }
}

// -------------------------------------------------------------
// ANALYSES & STATISTIQUES
// -------------------------------------------------------------
void ModuleAlertesWidget::on_cmbAnneeStats_currentIndexChanged(int)
{
    int annee = ui->cmbAnneeStats->currentText().toInt();
    if (statsViewWidget) {
        statsViewWidget->refreshData(annee);
    }
    rafraichirIndicateurs();
}

void ModuleAlertesWidget::on_btnRefreshStats_clicked()
{
    int annee = ui->cmbAnneeStats->currentText().toInt();
    if (statsViewWidget) {
        statsViewWidget->refreshData(annee);
    }
    rafraichirIndicateurs();
}

// -------------------------------------------------------------
// INNOVATION METIER : PREDICTION GEL & SLIDERS SYNCHRONISES
// (Section 23 du guide ESPRIT : QSlider stylesheet)
// -------------------------------------------------------------
void ModuleAlertesWidget::on_sliderTemp_valueChanged(int value)
{
    double valDouble = value / 10.0;
    if (std::abs(ui->spnTemp->value() - valDouble) > 0.05) {
        ui->spnTemp->setValue(valDouble);
    }
    on_btnCalculerPrediction_clicked();
}

void ModuleAlertesWidget::on_spnTemp_valueChanged(double val)
{
    int valInt = static_cast<int>(std::round(val * 10.0));
    if (ui->sliderTemp->value() != valInt) {
        ui->sliderTemp->setValue(valInt);
    }
    on_btnCalculerPrediction_clicked();
}

void ModuleAlertesWidget::on_sliderHum_valueChanged(int value)
{
    if (static_cast<int>(ui->spnHum->value()) != value) {
        ui->spnHum->setValue(value);
    }
    on_btnCalculerPrediction_clicked();
}

void ModuleAlertesWidget::on_spnHum_valueChanged(double val)
{
    int valInt = static_cast<int>(val);
    if (ui->sliderHum->value() != valInt) {
        ui->sliderHum->setValue(valInt);
    }
    on_btnCalculerPrediction_clicked();
}

void ModuleAlertesWidget::on_sliderVent_valueChanged(int value)
{
    double valDouble = value / 10.0;
    if (std::abs(ui->spnVent->value() - valDouble) > 0.05) {
        ui->spnVent->setValue(valDouble);
    }
    on_btnCalculerPrediction_clicked();
}

void ModuleAlertesWidget::on_spnVent_valueChanged(double val)
{
    int valInt = static_cast<int>(std::round(val * 10.0));
    if (ui->sliderVent->value() != valInt) {
        ui->sliderVent->setValue(valInt);
    }
    on_btnCalculerPrediction_clicked();
}

void ModuleAlertesWidget::on_sliderNeb_valueChanged(int value)
{
    if (ui->spnNeb->value() != value) {
        ui->spnNeb->setValue(value);
    }
    on_btnCalculerPrediction_clicked();
}

void ModuleAlertesWidget::on_spnNeb_valueChanged(int val)
{
    if (ui->sliderNeb->value() != val) {
        ui->sliderNeb->setValue(val);
    }
    on_btnCalculerPrediction_clicked();
}

void ModuleAlertesWidget::on_chkSolHumide_toggled(bool)
{
    on_btnCalculerPrediction_clicked();
}

void ModuleAlertesWidget::on_btnCalculerPrediction_clicked()
{
    double temp = ui->spnTemp->value();
    double hum = ui->spnHum->value();
    double vent = ui->spnVent->value();
    int neb = ui->spnNeb->value();
    bool solHum = ui->chkSolHumide->isChecked();

    ResultatPredictionGel res = PredictionGel::calculer(temp, hum, vent, neb, solHum);

    ui->lblTMinValeur->setText(QString("%1 °C").arg(res.tMinEstimee, 0, 'f', 1));
    ui->lblDewValeur->setText(QString("%1 °C").arg(res.pointDeRosee, 0, 'f', 1));
    ui->lblNiveauRisqueText->setText(res.niveauRisque);
    ui->lblProbabiliteText->setText(QString("Probabilité estimée : %1% | Type : %2")
                                   .arg(res.probabiliteGel, 0, 'f', 0)
                                   .arg(res.typeGel));
    ui->txtDiagnostic->setText(res.diagnostic);

    QString recomStr;
    for (const QString &rec : res.recommandations) {
        recomStr += "• " + rec + "\n";
    }
    ui->txtRecommandations->setText(recomStr);

    // Ajustement visuel des badges en thème Daylight Clear
    if (res.niveauSeveriteAlerte == "Rouge") {
        ui->frameBadgeRisque->setStyleSheet("#frameBadgeRisque { background-color: #fef2f2; border: 2px solid #ef4444; border-radius: 8px; padding: 12px; }");
        ui->lblRisqueIcon->setText("🚨");
        ui->lblNiveauRisqueText->setStyleSheet("font-size: 16px; font-weight: bold; color: #b91c1c;");
        ui->lblProbabiliteText->setStyleSheet("font-size: 12px; color: #7f1d1d;");
    } else if (res.niveauSeveriteAlerte == "Orange") {
        ui->frameBadgeRisque->setStyleSheet("#frameBadgeRisque { background-color: #fff7ed; border: 2px solid #f97316; border-radius: 8px; padding: 12px; }");
        ui->lblRisqueIcon->setText("⚠️");
        ui->lblNiveauRisqueText->setStyleSheet("font-size: 16px; font-weight: bold; color: #c2410c;");
        ui->lblProbabiliteText->setStyleSheet("font-size: 12px; color: #9a3412;");
    } else if (res.niveauSeveriteAlerte == "Jaune") {
        ui->frameBadgeRisque->setStyleSheet("#frameBadgeRisque { background-color: #fefce8; border: 2px solid #eab308; border-radius: 8px; padding: 12px; }");
        ui->lblRisqueIcon->setText("⚡");
        ui->lblNiveauRisqueText->setStyleSheet("font-size: 16px; font-weight: bold; color: #a16207;");
        ui->lblProbabiliteText->setStyleSheet("font-size: 12px; color: #854d0e;");
    } else {
        ui->frameBadgeRisque->setStyleSheet("#frameBadgeRisque { background-color: #f0fdf4; border: 2px solid #10b981; border-radius: 8px; padding: 12px; }");
        ui->lblRisqueIcon->setText("✅");
        ui->lblNiveauRisqueText->setStyleSheet("font-size: 16px; font-weight: bold; color: #15803d;");
        ui->lblProbabiliteText->setStyleSheet("font-size: 12px; color: #166534;");
    }
}

void ModuleAlertesWidget::on_btnDeclencherAlerteGel_clicked()
{
    double temp = ui->spnTemp->value();
    double hum = ui->spnHum->value();
    double vent = ui->spnVent->value();
    int neb = ui->spnNeb->value();
    bool solHum = ui->chkSolHumide->isChecked();

    ResultatPredictionGel res = PredictionGel::calculer(temp, hum, vent, neb, solHum);

    if (res.niveauSeveriteAlerte == "Aucune") {
        QMessageBox::information(this, "Information", "Le risque calculé est nul ou faible. Aucun déclenchement d'alerte n'est nécessaire.");
        return;
    }

    if (ui->cmbStationCible->currentIndex() < 0) {
        QMessageBox::warning(this, "Alerte gel", "Choisissez une station.");
        return;
    }
    const QString station = ui->cmbStationCible->currentData().toString();
    const QString gouv = ui->cmbStationCible->currentData(Qt::UserRole + 1).toString();
    const QString newId = Alerte::prochainId();

    QDateTime dEmis = QDateTime::currentDateTime();
    QDateTime dFin = dEmis.addSecs(10 * 3600);

    Alerte a(newId, "Gel", res.niveauSeveriteAlerte, dEmis, dFin, station, gouv, "En cours", res.diagnostic);

    if (a.ajouter()) {
        playAlertSound();
        animateBanner(QString("🚨 Alerte Gel %1 déclenchée pour la région de %2 !").arg(newId, gouv), "#ef4444");


        rafraichirTableau();
        ui->stackedWidget->setCurrentIndex(1); // Retour au journal des alertes
    } else {
        echec("Déclenchement");
    }
}


void ModuleAlertesWidget::rafraichirDonnees()
{
    chargerStations();
    if (!Alerte::existe(ui->txtIdAlerte->text())) on_btnGenererId_clicked();
    rafraichirTableau();
}
