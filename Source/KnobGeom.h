#pragma once
// rotating knob geometry (4K panel px): every knob is the master knob drawn at its own size
namespace kd { namespace layout {
constexpr int knobMasterSize = 182, knobFrames = 96;
constexpr float knobMasterCx = 91.46f, knobMasterCy = 91.43f, knobMasterR = 56.50f;
struct KnobGeom { const char* id; float cx, cy, R; };
constexpr KnobGeom knobGeom[9] = {
  {"tempo", 1865.57f, 891.56f, 64.54f},
  {"tuneSnare", 2119.58f, 887.43f, 56.04f},
  {"tuneTomHi", 2307.44f, 889.49f, 56.50f},
  {"tuneTomMid", 2496.46f, 887.43f, 56.50f},
  {"tuneTomLo", 2683.41f, 887.43f, 56.04f},
  {"tuneCongaHi", 2873.57f, 890.41f, 59.02f},
  {"tuneCongaLo", 3060.52f, 890.41f, 58.11f},
  {"hhDecay", 3248.61f, 884.44f, 58.56f},
  {"volume", 3511.58f, 892.48f, 67.98f},
};
}}
