#pragma once

#include <QFont>
#include <QFontDatabase>

namespace magsense::visualization {

inline QFont instrumentMonoFont(double pointSize, int weight = QFont::Normal) {
    QFont f = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    f.setStyleHint(QFont::Monospace, QFont::PreferDefault);
    f.setPointSizeF(pointSize);
    f.setWeight(static_cast<QFont::Weight>(weight));
    return f;
}

inline QFont instrumentUiFont(double pointSize, int weight = QFont::Normal) {
    QFont f = QFontDatabase::systemFont(QFontDatabase::GeneralFont);
    f.setStyleHint(QFont::SansSerif, QFont::PreferDefault);
    f.setPointSizeF(pointSize);
    f.setWeight(static_cast<QFont::Weight>(weight));
    return f;
}

} // namespace magsense::visualization
