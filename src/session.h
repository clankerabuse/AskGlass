#pragma once

#include <QString>

enum class Desktop { Hyprland, Kde, Unknown };

Desktop detectDesktop();
