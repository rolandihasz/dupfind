#pragma once

#include <QString>

namespace dupfind {

// The two looks the app can render.  Dark is the default (modern desktop
// apps ship dark-first); the user can flip to Light from the header bar.
enum class Theme {
    Dark,
    Light
};

// Returns a Qt Style Sheet implementing the chosen look & feel: rounded
// corners, accent-coloured primary actions, hover/focus states and modern
// pill tabs.  Base colours come from the widget palette (see MainWindow),
// so this sheet focuses on borders, radii, accents and interaction states.
QString themeStyleSheet(Theme theme);

} // namespace dupfind