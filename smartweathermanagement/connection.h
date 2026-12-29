#ifndef MY_CONNECTION_H
#define MY_CONNECTION_H

#include <QRegularExpression>
#include <QSqlError>
#include <QString>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QDebug>

class Connection
{
private:
    QSqlDatabase db;

    // Constructeur et destructeur privés (Pattern Singleton)
    Connection();
    ~Connection();

    // Suppression de la copie
    Connection(const Connection&) = delete;
    Connection& operator=(const Connection&) = delete;

public:
    // Instance unique (Meyer's Singleton)
    static Connection& createInstance();

    // Méthode de connexion
    bool createConnection();
};

// Texte d'erreur affichable : le pilote ODBC ajoute parfois des caracteres parasites apres le message
inline QString texteErreur(const QSqlError &e)
{
    return e.text().section(QRegularExpression("[\\x{0000}\\x{FEFE}]"), 0, 0).trimmed();
}

#endif // MY_CONNECTION_H