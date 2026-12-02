#pragma once
namespace kd { namespace layout {
struct LedCentre { const char* id; int x, y; };
constexpr LedCentre ledCentres[] = {
  {"song", 697, 800},
  {"pattern", 697, 983},
  {"store", 344, 1034},
  {"load", 344, 1161},
  {"bpm", 1868, 1204},
  {"perc", 1683, 1502},
  {"play", 1870, 1581},
  {"swing0", 942, 1094},
  {"swing1", 1080, 1096},
  {"swing2", 1217, 1094},
  {"swing3", 1355, 1095},
  {"swing4", 1492, 1093},
  {"swing5", 1630, 1093},
  {"quant0", 803, 1159},
  {"quant1", 942, 1157},
  {"quant2", 1079, 1158},
  {"quant3", 1216, 1154},
  {"quant4", 1355, 1155},
  {"quant5", 1492, 1156},
  {"quant6", 1633, 1156},
  {"midi", 319, 216},
  {"sync", 480, 216},
  {"y1980", 3199, 216},
  {"y1982", 3360, 216},
  {"y1984", 3521, 216},
};
}}
