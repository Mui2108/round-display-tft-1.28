#pragma once

#include <stdint.h>

enum class GaugeKind : uint8_t
{
  SpeedArc,
  SpeedDigital,
  Rpm,
  Coolant,
  Fuel,
  Throttle,
  Engine,
  SpeedNeedle,
  SpeedZones,
  SpeedRpm,
  SpeedRoad,
  DriveOverview,
  Power,
  Cooling,
};

enum class GaugeMetric : uint8_t { Speed, Rpm, Coolant, Fuel, Throttle, None };
enum class GaugeStyle : uint8_t { Arc, Digital, Race, Stack, Needle, Zones, Hero, Grid };
enum class GaugeGroup : uint8_t { Speed, Multi, Single };

constexpr unsigned GAUGE_METRIC_SLOTS = 4;

struct GaugeOption
{
  const char *id;
  const char *label;
  GaugeGroup group;
  GaugeStyle style;
  GaugeMetric metrics[GAUGE_METRIC_SLOTS];
};

// Keep the order and numeric IDs of existing presets for layouts already stored in NVS.
using GM = GaugeMetric;
using GS = GaugeStyle;
using GG = GaugeGroup;
constexpr GaugeOption GAUGE_OPTIONS[] = {
    {"speed-arc", "ความเร็วแบบวงแหวน", GG::Speed, GS::Arc, {GM::Speed, GM::None, GM::None, GM::None}},
    {"speed-digital", "ความเร็วแบบดิจิทัล", GG::Speed, GS::Digital, {GM::Speed, GM::None, GM::None, GM::None}},
    {"rpm", "รอบเครื่องแบบเรซซิ่ง", GG::Single, GS::Race, {GM::Rpm, GM::None, GM::None, GM::None}},
    {"coolant", "อุณหภูมิน้ำหล่อเย็น", GG::Single, GS::Arc, {GM::Coolant, GM::None, GM::None, GM::None}},
    {"fuel", "ระดับเชื้อเพลิง", GG::Single, GS::Arc, {GM::Fuel, GM::None, GM::None, GM::None}},
    {"throttle", "ตำแหน่งคันเร่ง", GG::Single, GS::Arc, {GM::Throttle, GM::None, GM::None, GM::None}},
    {"engine", "ข้อมูลเครื่องยนต์", GG::Multi, GS::Stack, {GM::Coolant, GM::Fuel, GM::Throttle, GM::None}},
    {"speed-needle", "ความเร็วแบบเข็ม", GG::Speed, GS::Needle, {GM::Speed, GM::None, GM::None, GM::None}},
    {"speed-zones", "ความเร็วแบบแถบแบ่งช่วง", GG::Speed, GS::Zones, {GM::Speed, GM::None, GM::None, GM::None}},
    {"speed-rpm", "ความเร็ว + รอบเครื่อง", GG::Multi, GS::Hero, {GM::Speed, GM::Rpm, GM::None, GM::None}},
    {"speed-road", "ความเร็ว + น้ำมัน + อุณหภูมิ", GG::Multi, GS::Hero, {GM::Speed, GM::Fuel, GM::Coolant, GM::None}},
    {"drive-overview", "ภาพรวมการขับขี่ 4 ค่า", GG::Multi, GS::Grid, {GM::Speed, GM::Rpm, GM::Coolant, GM::Fuel}},
    {"power", "รอบเครื่อง + คันเร่ง", GG::Multi, GS::Hero, {GM::Rpm, GM::Throttle, GM::None, GM::None}},
    {"cooling", "อุณหภูมิ + รอบเครื่อง", GG::Multi, GS::Hero, {GM::Coolant, GM::Rpm, GM::None, GM::None}},
};
constexpr unsigned GAUGE_OPTION_COUNT = sizeof(GAUGE_OPTIONS) / sizeof(GAUGE_OPTIONS[0]);
static_assert(GAUGE_OPTION_COUNT == unsigned(GaugeKind::Cooling) + 1, "Every gauge needs a web option");

constexpr unsigned PANEL_COUNT = 3;
constexpr GaugeKind DEFAULT_GAUGES[PANEL_COUNT] = {GaugeKind::Rpm, GaugeKind::SpeedArc, GaugeKind::Engine};
constexpr uint32_t GAUGE_LAYOUT_VERSION = 0x4D000000;

// Pack the left, center, and right choices into one NVS entry.
inline uint32_t packGaugeLayout(const GaugeKind *layout)
{
  uint32_t packed = GAUGE_LAYOUT_VERSION;
  for (unsigned i = 0; i < PANEL_COUNT; ++i)
    packed |= uint32_t(layout[i]) << (8 * i);
  return packed;
}

inline bool unpackGaugeLayout(uint32_t packed, GaugeKind *layout)
{
  if ((packed & 0xFF000000) != GAUGE_LAYOUT_VERSION)
    return false;
  for (unsigned i = 0; i < PANEL_COUNT; ++i)
    if (((packed >> (8 * i)) & 0xFF) >= GAUGE_OPTION_COUNT)
      return false;
  for (unsigned i = 0; i < PANEL_COUNT; ++i)
    layout[i] = GaugeKind((packed >> (8 * i)) & 0xFF);
  return true;
}
