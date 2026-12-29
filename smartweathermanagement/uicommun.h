#ifndef UICOMMUN_H
#define UICOMMUN_H

// Petits elements d'interface partages par les pages Equipements et Terrain RFID :
// pastilles de statut, tableaux epures, choix des colonnes visibles, cartes blanches.
#include <QStyledItemDelegate>
#include <QPainter>
#include <QTableView>
#include <QHeaderView>
#include <QMenu>
#include <QFrame>
#include <QLabel>
#include <QListWidget>
#include <QHBoxLayout>
#include <QGraphicsDropShadowEffect>
#include <QHash>
#include <QPair>
#include <QSet>
#include <QVariant>
#include <QCalendarWidget>
#include <QDateTimeEdit>
#include <QTextCharFormat>
#include <QToolButton>

// Couleurs (fond, texte) d'une valeur de statut ; gris si inconnue
inline QPair<QColor, QColor> couleursStatut(const QString &v)
{
    static const QHash<QString, QPair<QColor, QColor>> c = {
        {"Opérationnel", {"#E8F5E9", "#2E7D32"}}, {"Terminée", {"#E8F5E9", "#2E7D32"}},
        {"ACCEPTE", {"#E8F5E9", "#2E7D32"}},      {"Actif", {"#E8F5E9", "#2E7D32"}},
        {"En panne", {"#FDECEA", "#C62828"}},     {"REFUSE", {"#FDECEA", "#C62828"}},
        {"Désactivé", {"#FDECEA", "#C62828"}},    {"Urgente", {"#FDECEA", "#C62828"}},
        {"Critique", {"#FDECEA", "#C62828"}},
        {"En maintenance", {"#FFF3E0", "#E65100"}}, {"En cours", {"#FFF3E0", "#E65100"}},
        {"Ouvert", {"#FFF3E0", "#E65100"}},        {"Haute", {"#FFF3E0", "#E65100"}},
        {"À surveiller", {"#FFF3E0", "#E65100"}},
        {"Planifiée", {"#E3F2FD", "#1565C0"}},     {"Moyenne", {"#E3F2FD", "#1565C0"}},
        {"BADGE", {"#E3F2FD", "#1565C0"}},         {"ARRIVE", {"#FFF3E0", "#E65100"}},
        {"FIN", {"#E8F5E9", "#2E7D32"}},           {"Bon", {"#E8F5E9", "#2E7D32"}},
        {"Rouge", {"#FDECEA", "#C62828"}}, {"Orange", {"#FFF3E0", "#E65100"}}, {"Jaune", {"#FFF8E1", "#8D6E00"}},
        {"Active", {"#E8F5E9", "#2E7D32"}},        {"En congé", {"#FFF3E0", "#E65100"}},
        {"Stagiaire", {"#E3F2FD", "#1565C0"}},
        {"Recommandé", {"#E0F2F1", "#00796B"}}};
    return c.value(v, {QColor("#ECEFF1"), QColor("#546E7A")});
}

// Style CSS d'une etiquette en forme de pastille (meme couleurs que dans les tableaux)
inline QString stylePastille(const QString &v)
{
    const auto c = couleursStatut(v);
    return QString("background:%1; color:%2; border-radius:9px; padding:2px 10px; font-weight:bold; font-size:9pt;")
        .arg(c.first.name(), c.second.name());
}

// Valeur d'une cellule a l'ecran et dans les exports (CSV, PDF) : une date Oracle donne sinon « 2021-01-18T00:00:00.000 »
inline QString texteCellule(const QVariant &v)
{
    if (v.typeId() == QMetaType::QDate) return v.toDate().toString("dd/MM/yyyy");
    if (v.typeId() != QMetaType::QDateTime) return v.toString();
    const QDateTime d = v.toDateTime();
    return d.toString(d.time() == QTime(0, 0) ? "dd/MM/yyyy" : "dd/MM/yyyy HH:mm");
}

class Cellule : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QString displayText(const QVariant &v, const QLocale &l) const override
    {
        const bool date = v.typeId() == QMetaType::QDate || v.typeId() == QMetaType::QDateTime;
        return date ? texteCellule(v) : QStyledItemDelegate::displayText(v, l);
    }
};

// Dessine la cellule comme une pastille arrondie coloree
class Pastille : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter *p, const QStyleOptionViewItem &opt, const QModelIndex &i) const override
    {
        QStyleOptionViewItem o(opt);
        initStyleOption(&o, i);
        const QString texte = o.text;
        o.text.clear();
        o.widget->style()->drawControl(QStyle::CE_ItemViewItem, &o, p, o.widget);   // fond / selection
        if (texte.isEmpty()) return;
        const auto c = couleursStatut(texte);
        QFont f = o.font;
        f.setBold(true);
        if (f.pixelSize() > 0) f.setPixelSize(qRound(f.pixelSize() * 0.85));   // police fixee en px par une feuille de style
        else f.setPointSizeF(f.pointSizeF() * 0.85);
        const int l = QFontMetrics(f).horizontalAdvance(texte) + 20;
        const QRect r(o.rect.left() + 6, o.rect.center().y() - 11, qMin(l, o.rect.width() - 8), 22);
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->setPen(Qt::NoPen);
        p->setBrush(c.first);
        p->drawRoundedRect(r, 11, 11);
        p->setFont(f);
        p->setPen(c.second);
        p->drawText(r, Qt::AlignCenter, texte);
        p->restore();
    }
    QSize sizeHint(const QStyleOptionViewItem &o, const QModelIndex &i) const override
    {
        QSize s = QStyledItemDelegate::sizeHint(o, i);
        s.rwidth() += 26;
        return s;
    }
};

// Colonnes masquees d'un tableau : memorisees sur la vue et reappliquees a chaque rechargement du modele
inline void appliquerColonnes(QTableView *t)
{
    const QSet<int> cachees = t->property("cachees").value<QSet<int>>();
    for (int c = 0; c < t->model()->columnCount(); ++c)
        t->setColumnHidden(c, cachees.contains(c));
}

// Menu a cocher "colonnes visibles" (clic droit sur l'en-tete ou bouton "Colonnes")
inline void menuColonnes(QTableView *t, const QPoint &positionGlobale)
{
    QMenu menu(t);
    menu.addSection("Colonnes affichées");
    for (int c = 0; c < t->model()->columnCount(); ++c) {
        QAction *a = menu.addAction(t->model()->headerData(c, Qt::Horizontal).toString());
        a->setCheckable(true);
        a->setChecked(!t->isColumnHidden(c));
        QObject::connect(a, &QAction::toggled, t, [t, c](bool visible) {
            QSet<int> cachees = t->property("cachees").value<QSet<int>>();
            if (visible) cachees.remove(c); else cachees.insert(c);
            t->setProperty("cachees", QVariant::fromValue(cachees));
            appliquerColonnes(t);
        });
    }
    menu.exec(positionGlobale);
}

// Tableau epure : lignes hautes, pas de grille, colonnes ajustees au contenu, une colonne etiree.
// colonnesPastille : dessinees en pastilles ; cachees : masquees par defaut (reaffichables).
inline void habillerTable(QTableView *t, QAbstractItemModel *m, int colonneEtiree,
                          const QList<int> &colonnesPastille = {}, const QSet<int> &cachees = {})
{
    t->setModel(m);
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    t->setSelectionBehavior(QAbstractItemView::SelectRows);
    t->setSelectionMode(QAbstractItemView::SingleSelection);
    t->setAlternatingRowColors(true);
    t->setShowGrid(false);
    t->setFrameShape(QFrame::NoFrame);
    t->setWordWrap(false);
    t->setTextElideMode(Qt::ElideRight);
    t->verticalHeader()->hide();
    t->verticalHeader()->setDefaultSectionSize(40);
    t->horizontalHeader()->setHighlightSections(false);
    t->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    t->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    t->horizontalHeader()->setStretchLastSection(false);
    t->horizontalHeader()->setToolTip("Clic droit : choisir les colonnes affichées");
    t->setItemDelegate(new Cellule(t));
    auto *pastille = new Pastille(t);
    for (int c : colonnesPastille) t->setItemDelegateForColumn(c, pastille);
    t->setProperty("cachees", QVariant::fromValue(cachees));
    auto reglages = [t, colonneEtiree] {
        if (colonneEtiree < t->model()->columnCount())
            t->horizontalHeader()->setSectionResizeMode(colonneEtiree, QHeaderView::Stretch);
        appliquerColonnes(t);
    };
    QObject::connect(m, &QAbstractItemModel::modelReset, t, reglages);
    reglages();
    t->horizontalHeader()->setContextMenuPolicy(Qt::CustomContextMenu);
    QObject::connect(t->horizontalHeader(), &QHeaderView::customContextMenuRequested, t, [t](const QPoint &p) {
        menuColonnes(t, t->horizontalHeader()->mapToGlobal(p));
    });
}
inline QTableView *nouvelleTable(QAbstractItemModel *m, int colonneEtiree,
                                 const QList<int> &colonnesPastille = {}, const QSet<int> &cachees = {})
{
    auto *t = new QTableView;
    habillerTable(t, m, colonneEtiree, colonnesPastille, cachees);
    return t;
}

// Carte blanche arrondie avec ombre douce (meme rendu que les cartes du tableau de bord)
inline QFrame *nouvelleCarte()
{
    auto *carte = new QFrame;
    carte->setObjectName("card");
    auto *ombre = new QGraphicsDropShadowEffect(carte);
    ombre->setBlurRadius(28);
    ombre->setOffset(0, 4);
    ombre->setColor(QColor(38, 70, 110, 38));
    carte->setGraphicsEffect(ombre);
    return carte;
}

// Ligne de liste en "carte" : titre en gras, sous-titre gris, pastille de statut a droite.
// largeurTexte : largeur utile approximative, pour calculer la hauteur du texte renvoye a la ligne.
inline QListWidgetItem *ajouterCarte(QListWidget *liste, const QString &titre, const QString &sousTitre,
                                     const QString &statut = QString(), int largeurTexte = 240)
{
    auto *texte = new QLabel(QString("<b>%1</b><br><span style='color:#78909C;'>%2</span>")
                                 .arg(titre.toHtmlEscaped(), sousTitre.toHtmlEscaped()));
    texte->setWordWrap(true);
    auto *ligne = new QWidget;
    ligne->setStyleSheet("background:transparent;");
    auto *hl = new QHBoxLayout(ligne);
    hl->setContentsMargins(4, 2, 4, 2);
    hl->addWidget(texte, 1);
    texte->setAttribute(Qt::WA_TransparentForMouseEvents);
    ligne->setAttribute(Qt::WA_TransparentForMouseEvents);
    if (!statut.isEmpty()) {
        auto *pastille = new QLabel(statut);
        pastille->setStyleSheet(stylePastille(statut));
        pastille->setAttribute(Qt::WA_TransparentForMouseEvents);
        hl->addWidget(pastille, 0, Qt::AlignTop);
    }
    auto *item = new QListWidgetItem(liste);
    liste->setItemWidget(item, ligne);
    texte->ensurePolished();                    // police de la feuille de style, avant de mesurer
    item->setSizeHint(QSize(0, qMax(texte->heightForWidth(largeurTexte), texte->sizeHint().height()) + 26));
    return item;
}

inline QLabel *titreSection(const QString &texte)
{
    auto *l = new QLabel(texte.toUpper());
    l->setStyleSheet("color:#90A4AE; font-size:8.5pt; font-weight:bold; letter-spacing:1px;");
    return l;
}

// Calendrier lisible : L M M J V S D, lundi en premier, week-end en rouge, fleches de mois en texte
inline void reglerCalendrier(QCalendarWidget *c)
{
    c->setLocale(QLocale(QLocale::French));
    c->setFirstDayOfWeek(Qt::Monday);
    c->setGridVisible(false);
    c->setVerticalHeaderFormat(QCalendarWidget::NoVerticalHeader);
    c->setHorizontalHeaderFormat(QCalendarWidget::SingleLetterDayNames);
    c->setMinimumSize(310, 260);
    QTextCharFormat entete;
    entete.setForeground(QColor("#90A4AE"));
    entete.setFontWeight(QFont::Bold);
    c->setHeaderTextFormat(entete);
    QTextCharFormat weekend;
    weekend.setForeground(QColor("#E53935"));
    c->setWeekdayTextFormat(Qt::Saturday, weekend);
    c->setWeekdayTextFormat(Qt::Sunday, weekend);
    for (auto [nom, fleche] : {std::pair{"qt_calendar_prevmonth", "‹"}, std::pair{"qt_calendar_nextmonth", "›"}})
        if (auto *b = c->findChild<QToolButton *>(nom)) {
            b->setIcon(QIcon());
            b->setText(fleche);
            b->setToolButtonStyle(Qt::ToolButtonTextOnly);
        }
}

// Champ date (ou date + heure) avec le calendrier ci-dessus en popup
inline void reglerCalendrier(QDateTimeEdit *e)
{
    e->setCalendarPopup(true);
    reglerCalendrier(e->calendarWidget());
}

// Feuille de style commune aux deux pages (elle prime sur celle de la fenetre principale)
inline const char *STYLE_PAGES =
    "QFrame#card { background:white; border-radius:14px; }"
    "QWidget#blanc, QTabWidget, QTabBar, QStackedWidget { background:white; }"
    "QTableView { background:white; alternate-background-color:#FAFBFD; border:none;"
    "             selection-background-color:#E3F2FD; selection-color:#263238; font-size:10pt; }"
    "QTableView::item { padding:0 8px; border-bottom:1px solid #F0F3F7; }"
    "QHeaderView::section { background:white; color:#78909C; padding:8px; border:none;"
    "                       border-bottom:1px solid #E3EAF2; font-weight:bold; font-size:9pt; }"
    "QTabWidget::pane { border:none; background:white; }"
    "QTabBar::tab { background:transparent; color:#78909C; padding:8px 16px; margin-right:4px;"
    "               border:none; border-bottom:3px solid transparent; font-weight:bold; }"
    "QTabBar::tab:selected { color:#1E88E5; border-bottom:3px solid #1E88E5; }"
    "QTabBar::tab:hover { color:#37474F; }"
    "QListWidget { background:white; border:none; outline:0; }"
    "QListWidget::item { border:1px solid #E3EAF2; border-radius:10px; padding:10px; margin:3px 0; color:#37474F; }"
    "QListWidget::item:hover { border-color:#90CAF9; }"
    "QListWidget::item:selected { background:#E3F2FD; border:1.5px solid #1E88E5; color:#0D47A1; }"
    "QPushButton#secondary { background:white; color:#37474F; border:1px solid #D5DEE8; border-radius:8px;"
    "                        padding:7px 14px; font-weight:bold; font-size:10pt; }"
    "QPushButton#secondary:hover { background:#F5F7FA; border-color:#90A4AE; }"
    "QPushButton#secondary:disabled { color:#B0BEC5; border-color:#ECEFF1; }"
    "QPushButton#danger { background:white; color:#C62828; border:1px solid #F5C6C6; border-radius:8px;"
    "                     padding:7px 14px; font-weight:bold; font-size:10pt; }"
    "QPushButton#danger:hover { background:#FDECEA; }"
    "QPushButton#innovant { background:#0D9488; color:white; border:none; border-radius:8px;"
    "                       padding:8px 14px; font-weight:bold; font-size:10pt; }"
    "QPushButton#innovant:hover { background:#0F766E; }"
    "QPushButton#innovant:disabled { background:#E2E8F0; color:#94A3B8; }"
    "QPushButton#icone { background:transparent; color:#78909C; border:none; font-size:13pt; padding:2px 8px; min-height:0; }"
    "QPushButton#icone:hover { color:#37474F; background:#ECEFF1; border-radius:6px; }"
    "QProgressBar { background:#ECEFF1; border:none; border-radius:4px; max-height:8px; }";

#endif // UICOMMUN_H
