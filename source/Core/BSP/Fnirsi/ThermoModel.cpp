/*
 * ThermoModel.cpp
 *
 *  Created on: 1 May 2021
 *      Author: Ralim, MrTick
 */
#include "BSP.h"
#include "Settings.h"
#include "Setup.h"
#include "TipThermoModel.h"
#include "Types.h"
#include "Utils.hpp"
#include "configuration.h"

extern uint16_t tipSenseResistancex10Ohms;

/*
 * HS-02 factory temperature calibration (from stock firmware reverse engineering).
 *
 * The stock firmware stores three per-unit calibration words in its settings page
 * at flash 0x0801F800 (word offsets 0x16/0x17/0x18 = byte offsets 0x58/0x5C/0x60).
 * Each word minus a fixed bias yields the raw 12-bit ADC count measured at a
 * reference tip temperature during factory calibration:
 *
 *   count(140C) = word[0x16] - 0x7F21
 *   count(240C) = word[0x17] - 0x7E77
 *   count(340C) = word[0x18] - 0x7DC4
 *
 * Stock converts ADC counts to degC with a piecewise-linear curve through these
 * points (the thermocouple's uV/C slope rises with temperature, so a single
 * constant slope reads increasingly high in the soldering range). IronOS keeps
 * its own settings at 0x0801E000-0x0801F000, so the stock page survives flashing
 * IronOS and we can reuse the factory calibration directly.
 */
namespace {
constexpr uint32_t stockSettingsPageAddr = 0x0801F800;
#ifdef MODEL_HS02B
// HS-02B (C210) has a much smaller thermocouple ADC signal than HS-02A.
constexpr uint32_t stockCalBias140 = 0x7FBC;
constexpr uint32_t stockCalBias240 = 0x7F8B;
constexpr uint32_t stockCalBias340 = 0x7F42;
constexpr int32_t minSaneCount140 = 20;
#else
constexpr uint32_t stockCalBias140 = 0x7F21;
constexpr uint32_t stockCalBias240 = 0x7E77;
constexpr uint32_t stockCalBias340 = 0x7DC4;
constexpr int32_t minSaneCount140 = 50;
#endif

uint32_t interpolateFallbackTempCx10(uint32_t tipuV, uint32_t loweruV, uint32_t lowerTempCx10, uint32_t upperuV, uint32_t upperTempCx10) {
  return lowerTempCx10 + ((tipuV - loweruV) * (upperTempCx10 - lowerTempCx10)) / (upperuV - loweruV);
}

uint32_t fallbackTipTempCx10(uint32_t tipuV) {
  // Absolute tip temperatures measured on one HS-02A without usable factory
  // calibration. The 0uV point is the midpoint of a 28-33C cold-tip reading.
  if (tipuV <= 5400) {
    return interpolateFallbackTempCx10(tipuV, 0, 305, 5400, 2230);
  }
  if (tipuV <= 6680) {
    return interpolateFallbackTempCx10(tipuV, 5400, 2230, 6680, 2730);
  }
  if (tipuV <= 8370) {
    return interpolateFallbackTempCx10(tipuV, 6680, 2730, 8370, 3500);
  }
  if (tipuV <= 10540) {
    return interpolateFallbackTempCx10(tipuV, 8370, 3500, 10540, 4000);
  }
  if (tipuV <= 12090) {
    return interpolateFallbackTempCx10(tipuV, 10540, 4000, 12090, 4500);
  }
  return interpolateFallbackTempCx10(tipuV, 12090, 4500, 13640, 5000);
}

bool     factoryCalChecked = false;
bool     factoryCalValid   = false;
uint32_t adcCount140       = 0; // Raw 12-bit ADC counts at the three factory reference points
uint32_t adcCount240       = 0;
uint32_t adcCount340       = 0;

// The stock curve expects the raw thermocouple signal. The generic IronOS
// conversion removes CalibrationOffset (CJC calibration) before calling this
// model, so restore it. If the corrected value was clamped to zero, recover the
// raw value directly from the ADC using the same integer conversion as IronOS.
uint32_t stockRawTipuV(uint32_t tipuVDelta) {
  const uint32_t offsetuV = getSettingValue(SettingsOptions::CalibrationOffset);
  if (tipuVDelta > 0) {
    return tipuVDelta + offsetuV;
  }
  const uint32_t rawuV = (((uint32_t)getTipRawTemp(0) * ADC_VDD_MV * 10) / ADC_MAX_READING) * 100 / OP_AMP_GAIN_STAGE;
  return (rawuV < offsetuV) ? rawuV : offsetuV;
}

#ifdef MODEL_HS02B
// Unlike HS-02A, HS-02B uses its stock nominal curve when no per-unit factory
// calibration is present. The HS-02A measured fallback curve is not valid for B.
void useNominalCal() {
  adcCount140 = 0x8000 - stockCalBias140;
  adcCount240 = 0x8000 - stockCalBias240;
  adcCount340 = 0x8000 - stockCalBias340;
  factoryCalValid = true;
}
#endif

void loadFactoryCal() {
  factoryCalChecked = true;
#ifdef MODEL_HS02B
  useNominalCal();
#endif
  const uint32_t *page = (const uint32_t *)stockSettingsPageAddr;
  if (page[0] == 0xFFFFFFFF) {
    return; // Erased page; HS-02B keeps its nominal curve
  }
  const int32_t a140 = (int32_t)(page[0x16] & 0xFFFF) - (int32_t)stockCalBias140;
  const int32_t a240 = (int32_t)(page[0x17] & 0xFFFF) - (int32_t)stockCalBias240;
  const int32_t a340 = (int32_t)(page[0x18] & 0xFFFF) - (int32_t)stockCalBias340;
  // Always expose the decoded counts for the debug menu, even when rejected below.
  adcCount140 = (a140 > 0) ? (uint32_t)a140 : 0;
  adcCount240 = (a240 > 0) ? (uint32_t)a240 : 0;
  adcCount340 = (a340 > 0) ? (uint32_t)a340 : 0;
  // Units that never received a calibration carry the 0x8000 neutral placeholder
  // in all three words (decoding to 223/393/572). Verified on real hardware that
  // the resulting nominal curve over-reads such units by 25-30%, so placeholders
  // must be rejected in favour of the measured fallback slope.
  if ((page[0x16] & 0xFFFF) == 0x8000 && (page[0x17] & 0xFFFF) == 0x8000 && (page[0x18] & 0xFFFF) == 0x8000) {
    return; // HS-02B retains nominal counts; HS-02A uses its measured fallback
  }
  // Sanity: counts must be positive, strictly increasing and within the 12-bit range.
  if (a140 < minSaneCount140 || a240 <= a140 || a340 <= a240 || a340 > 1500) {
#ifdef MODEL_HS02B
    useNominalCal();
#endif
    return;
  }
  factoryCalValid = true;
}
} // namespace

// Debug-menu accessor: returns true when the stock factory calibration was found
// and passed validation; outputs the three raw ADC counts (140C/240C/340C points).
bool hs02GetFactoryTipCal(uint32_t &a140, uint32_t &a240, uint32_t &a340) {
  if (!factoryCalChecked) {
    loadFactoryCal();
  }
  a140 = adcCount140;
  a240 = adcCount240;
  a340 = adcCount340;
  return factoryCalValid;
}

// ---- User calibration (Settings > Tip > Calibration) -----------------------------------------
// Raw stock ADC count x10 for a given IronOS tip uV value (same conversion as below).
uint32_t hs02TipCountX10FromuV(uint32_t tipuV) { return (tipuV * ((OP_AMP_GAIN_STAGE * 4096) / 33)) / 10000; }

namespace {
constexpr uint8_t  kCalWord[3]   = {0x16, 0x17, 0x18};
constexpr uint32_t kCalBias[3]   = {stockCalBias140, stockCalBias240, stockCalBias340};
constexpr uint8_t  kBackupWord   = 100; // words 100..102: one-time backup of the factory words
constexpr uint32_t kPlaceholder  = 0x8000;

void writeCalWords(uint32_t *block, const uint32_t low16[3]) {
  for (uint8_t i = 0; i < 3; i++) {
    block[kCalWord[i]] = (block[kCalWord[i]] & 0xFFFF0000) | (low16[i] & 0xFFFF);
  }
  if (block[0] == 0xFFFFFFFF) {
    block[0] = 20; // stock settings-version marker, so the page is treated as written
  }
}
} // namespace

// Stores a new 3-point calibration in the stock format (also used by the stock firmware).
// counts = raw 12-bit ADC counts at 140/240/340 C. Returns false if they look implausible.
bool hs02WriteTipCal(uint32_t c140, uint32_t c240, uint32_t c340) {
#ifdef MODEL_HS02B
  constexpr uint32_t minCalibrationCount140 = 20;
#else
  constexpr uint32_t minCalibrationCount140 = 50;
#endif
  if (c140 < minCalibrationCount140 || c240 <= c140 || c340 <= c240 || c340 > 1500) {
    return false;
  }
  uint32_t *block = hs02StockPageBegin();
  if (block[kBackupWord] == 0xFFFFFFFF && block[0] != 0xFFFFFFFF) {
    for (uint8_t i = 0; i < 3; i++) {
      block[kBackupWord + i] = block[kCalWord[i]]; // keep the factory words once
    }
  }
  const uint32_t words[3] = {c140 + kCalBias[0], c240 + kCalBias[1], c340 + kCalBias[2]};
  writeCalWords(block, words);
  hs02StockPageCommit();
  factoryCalChecked = false; // reload on next conversion
  factoryCalValid   = false;
  return true;
}

// Restores the factory calibration backed up by the first hs02WriteTipCal(); without a backup
// it writes the "never calibrated" placeholders, i.e. the built-in measured curve is used.
void hs02ResetTipCal() {
  uint32_t *block = hs02StockPageBegin();
  uint32_t  words[3];
  for (uint8_t i = 0; i < 3; i++) {
    words[i] = (block[kBackupWord + i] != 0xFFFFFFFF) ? block[kBackupWord + i] : kPlaceholder;
  }
  writeCalWords(block, words);
  hs02StockPageCommit();
  factoryCalChecked = false;
  factoryCalValid   = false;
}

TemperatureType_t TipThermoModel::convertuVToDegCx10(uint32_t tipuVDelta) {
  if (!factoryCalChecked) {
    loadFactoryCal();
  }

  if (factoryCalValid) {
    // Convert IronOS uV back to stock 12-bit ADC counts (x10 for precision) by
    // inverting the exact forward conversion used in convertTipRawADCTouV:
    //   uV = raw * (ADC_VDD_MV * 1000 / ADC_MAX_READING) / OP_AMP_GAIN_STAGE
    // with stockCount = raw / 8 (the x8 oversampling). The gain assumption
    // cancels out since the same constants were used to produce tipuVDelta.
    //   countX10 = uV * OP_AMP_GAIN_STAGE * 4096 * 10 / (ADC_VDD_MV * 1000)
    //            = uV * (233472/33) / 10000 = uV * 0.70749 for the 57x gain stage
    const uint32_t countX10 = (stockRawTipuV(tipuVDelta) * ((OP_AMP_GAIN_STAGE * 4096) / 33)) / 10000;

    // Stock piecewise-linear curve; last segment also extrapolates above 340C.
    uint32_t tempX10;
    if (countX10 <= adcCount140 * 10) {
      tempX10 = (countX10 * 140) / adcCount140;
    } else if (countX10 <= adcCount240 * 10) {
      tempX10 = 1400 + ((countX10 - adcCount140 * 10) * 100) / (adcCount240 - adcCount140);
    } else {
      tempX10 = 2400 + ((countX10 - adcCount240 * 10) * 100) / (adcCount340 - adcCount240);
    }
    // The stock curve outputs absolute tip temperature; the generic caller adds
    // the current handle sensor value back on top. Cancel that actual value rather
    // than assuming a fixed 25C ambient offset.
    const TemperatureType_t handleTempCx10 = getHandleTemperature(0);
    const int32_t           tipDeltaCx10   = (int32_t)tempX10 - (int32_t)handleTempCx10;
    return (tipDeltaCx10 > 0) ? (TemperatureType_t)tipDeltaCx10 : 0;
  }

  // The MCU die sensor remains around 41-43C and is not the connector's cold
  // junction temperature. Use the measured absolute-temperature curve, then
  // cancel the handle value which the generic caller adds back.
  // Signed maths: the handle can be below 0C, which makes the delta larger than
  // the absolute tip temperature.
  const TemperatureType_t handleTempCx10 = getHandleTemperature(0);
  const TemperatureType_t tipTempCx10    = fallbackTipTempCx10(tipuVDelta);
  return (tipTempCx10 > handleTempCx10) ? tipTempCx10 - handleTempCx10 : 0;
}
