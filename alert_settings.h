#pragma once

#include "gauge_settings.h"

enum class AlertLevel : uint8_t { Normal, Warning, Danger };
enum class StatusBarMode : uint8_t { Automatic, Hidden, Speed, Rpm, Coolant, Fuel, Throttle };

struct AlertThreshold
{
  int16_t warning;
  int16_t danger;
  uint8_t descending;
};

struct AlertMetric
{
  const char *key;
  const char *label;
  const char *unit;
  int16_t minimum;
  int16_t maximum;
  AlertThreshold defaults;
  const char *warningLabel;
  const char *dangerLabel;
  const char *reverseWarningLabel;
  const char *reverseDangerLabel;
};

constexpr AlertMetric ALERT_METRICS[] = {
    {"speed", "ความเร็ว", "km/h", 0, 255, {80, 120, 0}, "MID SPEED", "HIGH SPEED", "LOW SPEED", "VERY LOW SPEED"},
    {"rpm", "รอบเครื่อง", "RPM", 0, 16383, {6200, 7400, 0}, "NEAR SHIFT", "SHIFT NOW", "LOW RPM", "VERY LOW RPM"},
    {"coolant", "อุณหภูมิน้ำหล่อเย็น", "°C", -40, 215, {100, 110, 0}, "COOLANT WARM", "HIGH COOLANT", "COOLANT COOL", "LOW COOLANT TEMP"},
    {"fuel", "ระดับน้ำมัน", "%", 0, 100, {20, 10, 1}, "LOW FUEL", "REFUEL NOW", "FUEL HIGH", "FUEL VERY HIGH"},
    {"throttle", "ตำแหน่งคันเร่ง", "%", 0, 100, {80, 95, 0}, "THROTTLE WARN", "HIGH THROTTLE", "LOW THROTTLE", "VERY LOW THROTTLE"},
};
constexpr unsigned ALERT_METRIC_COUNT = sizeof(ALERT_METRICS) / sizeof(ALERT_METRICS[0]);
static_assert(ALERT_METRIC_COUNT == unsigned(GaugeMetric::None), "Every metric needs alert defaults");

struct PanelAlertSettings
{
  StatusBarMode bar;
  AlertLevel minimum;
};

constexpr uint16_t ALERT_SETTINGS_VERSION = 1;

struct AlertSettings
{
  uint16_t version = ALERT_SETTINGS_VERSION;
  AlertThreshold thresholds[ALERT_METRIC_COUNT];
  PanelAlertSettings panels[PANEL_COUNT];
};

constexpr AlertSettings defaultAlertSettings()
{
  AlertSettings settings{};
  for (unsigned i = 0; i < ALERT_METRIC_COUNT; ++i)
    settings.thresholds[i] = ALERT_METRICS[i].defaults;
  return settings;
}

constexpr bool validThreshold(const AlertMetric &metric, const AlertThreshold &threshold)
{
  if (threshold.descending > 1 || threshold.warning < metric.minimum || threshold.warning > metric.maximum ||
      threshold.danger < metric.minimum || threshold.danger > metric.maximum)
    return false;
  return threshold.descending ? threshold.danger < threshold.warning && threshold.warning < metric.maximum
                              : threshold.warning < threshold.danger && threshold.warning > metric.minimum;
}

constexpr bool validAlertSettings(const AlertSettings &settings)
{
  if (settings.version != ALERT_SETTINGS_VERSION)
    return false;
  for (unsigned i = 0; i < ALERT_METRIC_COUNT; ++i)
    if (!validThreshold(ALERT_METRICS[i], settings.thresholds[i]))
      return false;
  for (const PanelAlertSettings &panel : settings.panels)
    if (panel.bar > StatusBarMode::Throttle || panel.minimum > AlertLevel::Danger)
      return false;
  return true;
}

constexpr AlertLevel alertLevel(const AlertThreshold &threshold, int value)
{
  if (threshold.descending ? value <= threshold.danger : value >= threshold.danger)
    return AlertLevel::Danger;
  if (threshold.descending ? value <= threshold.warning : value >= threshold.warning)
    return AlertLevel::Warning;
  return AlertLevel::Normal;
}

constexpr const char *alertLabel(const AlertMetric &metric, const AlertThreshold &threshold, AlertLevel level)
{
  const bool reverse = threshold.descending != metric.defaults.descending;
  if (level == AlertLevel::Danger)
    return reverse ? metric.reverseDangerLabel : metric.dangerLabel;
  if (level == AlertLevel::Warning)
    return reverse ? metric.reverseWarningLabel : metric.warningLabel;
  return "LIVE";
}

constexpr GaugeMetric statusBarMetric(StatusBarMode mode)
{
  return mode >= StatusBarMode::Speed ? GaugeMetric(unsigned(mode) - unsigned(StatusBarMode::Speed)) : GaugeMetric::None;
}
