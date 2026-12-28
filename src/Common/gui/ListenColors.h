#pragma once
#include <QMap>
#include <QString>

struct ListenColors { QString panel, field, ink, edge, accent; };

inline ListenColors listenColors(const QString& name)
{
    static const QMap<QString, ListenColors> colors = {
        {"Navy_nm",    {"#303859", "#1d2543", "#f2f5ff", "#8595bf", "#48649c"}},
        {"Black_nm",   {"#303030", "#1e1e1e", "#f2f2f2", "#888888", "#455b76"}},
        {"Game_nm",    {"#20374a", "#112437", "#ecfaff", "#82b3c7", "#20617a"}},
        {"Volcano_nm", {"#812a12", "#501b0e", "#fff6ec", "#f2a476", "#a83c13"}},
        {"Ice",        {"#c9f3f4", "#f4ffff", "#13394a", "#518994", "#216577"}},
        {"Rounded",    {"#e5e5e5", "#fafafa", "#252525", "#747474", "#485e78"}},
        {"Flat",       {"#f2f2f2", "#ffffff", "#202020", "#777777", "#395b7d"}}
    };
    return colors.value(name, colors.value("Flat"));
}
