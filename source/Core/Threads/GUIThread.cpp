/*
 * GUIThread.cpp
 *
 *  Created on: 19 Aug 2019
 *      Author: ralim
 */
extern "C" {
#include "FreeRTOSConfig.h"
}
#include "BootLogo.h"
#include "Buttons.hpp"
#include "Display.hpp"
#include "I2CBB2.hpp"
#include "LIS2DH12.hpp"
#include "MMA8652FC.hpp"
#include "OperatingModeUtilities.h"
#include "Beeper.h"
#include "Hs02Controls.h"
#include "OperatingModes.h"
#include "Settings.h"
#include "TipThermoModel.h"
#include "Translation.h"
#include "cmsis_os.h"
#include "configuration.h"
#include "history.hpp"
#include "main.hpp"
#include "power.hpp"
#include "settingsGUI.hpp"
#include "stdlib.h"
#include "string.h"
#include "ui_drawing.hpp"
#ifdef POW_PD
#include "USBPD.h"
#include "pd.h"
#endif

// File local variables
#define MOVEMENT_INACTIVITY_TIME (60 * configTICK_RATE_HZ)
#define BUTTON_INACTIVITY_TIME   (60 * configTICK_RATE_HZ)

// Temperature thresholds for display/LED power management
constexpr uint16_t   DISPLAY_SLEEP_TEMP_THRESHOLD_C = 50;                   // Below this, display may sleep after inactivity
constexpr uint16_t   LED_COOLING_TEMP_THRESHOLD_C   = 55;                   // Above this, LED shows "still hot" indicator
constexpr TickType_t GUI_FRAME_INTERVAL             = TICKS_100MS * 4 / 10; // ~40ms ≈ 25fps target

ButtonState   buttonsAtDeviceBoot;                                      // We record button state at startup, incase of jumping to debug modes
OperatingMode currentOperatingMode = OperatingMode::InitialisationDone; // Current mode we are rendering
guiContext    context;                                                  // Context passed to functions to aid in state during render passes

OperatingMode handle_post_init_state();

#if defined(LCD_160x80)
// The HS-02 colour home/soldering/sleep screens share one physical LCD buffer with the mono menu
// system (see LCD.hpp) rather than paying for two buffers -- pick the right interpretation for
// whichever mode is about to draw this frame, once, in this single dispatch point.
static bool isColorScreenMode(OperatingMode mode) {
  switch (mode) {
  case OperatingMode::HomeScreen:
  case OperatingMode::Soldering:
  case OperatingMode::Sleeping:
  case OperatingMode::Hibernating:
  case OperatingMode::ModernMenu:
  case OperatingMode::TipCalibration:
    return true;
  default:
    return false;
  }
}

// Start-up steps that normally draw nothing. When one does put a frame up (a warning, the
// settling screen) it sets scratch_state.state7.
static bool isBootMode(OperatingMode mode) {
  return mode == OperatingMode::InitialisationDone || mode == OperatingMode::StartupWarnings || mode == OperatingMode::StartupLogo;
}

// Buttons already held at power-up (or bouncing from it) must not act on the first screen, which
// appears within a fraction of a second: ignore them until all have been released once.
static ButtonState maskBootButtons(ButtonState (*readButtons)()) {
  static bool released = false;
  if (released) {
    return readButtons();
  }
  const bool       allUp          = !getButtonA() && !getButtonB() && !getButtonOK();
  const TickType_t savedPressTime = lastButtonTime;
  readButtons(); // keep the button state machine in sync; this also eats the release event
  lastButtonTime = savedPressTime;
  released       = allUp;
  return BUTTON_NONE;
}
#endif

OperatingMode guiHandleDraw(void) {
#if defined(LCD_160x80)
  const bool colorScreen = isColorScreenMode(currentOperatingMode);
  Display::setColorMode(colorScreen);
  if (colorScreen) {
    Display::clearScreenColor();
  } else {
    Display::clearScreen();
  }
#else
  Display::clearScreen(); // Clear ready for render pass
#endif
  // Read button state
#if defined(LCD_160x80)
  ButtonState buttons = maskBootButtons(getButtonState);
#else
  ButtonState buttons = getButtonState();
#endif
  // Enforce screen on if buttons pressed, movement, hot tip etc
  if (buttons != BUTTON_NONE) {
    Display::setDisplayState(Display::DisplayState::ON);
  } else {
    // Buttons are none; check if we can sleep display
    uint32_t tipTemp = TipThermoModel::getTipInC();
    if ((tipTemp < DISPLAY_SLEEP_TEMP_THRESHOLD_C) && getSettingValue(SettingsOptions::Sensitivity) &&
        (((xTaskGetTickCount() - lastMovementTime) > MOVEMENT_INACTIVITY_TIME) && ((xTaskGetTickCount() - lastButtonTime) > BUTTON_INACTIVITY_TIME))) {
      Display::setDisplayState(Display::DisplayState::OFF);
      setStatusLED(LED_OFF);
    } else {
      Display::setDisplayState(Display::DisplayState::ON);
    }
    if (currentOperatingMode != OperatingMode::Soldering && currentOperatingMode != OperatingMode::SolderingProfile) {
      // Not in soldering mode, so set this based on temp
      if (tipTemp > LED_COOLING_TEMP_THRESHOLD_C) {
        setStatusLED(LED_COOLING_STILL_HOT);
      } else {
        setStatusLED(LED_STANDBY);
      }
    }
  }
  // Dispatch button state to gui mode
  OperatingMode newMode = currentOperatingMode;
  switch (currentOperatingMode) {
  case OperatingMode::StartupWarnings:
    newMode = showWarnings(buttons, &context);
    break;
  case OperatingMode::UsbPDDebug:
#ifdef HAS_POWER_DEBUG_MENU
    newMode = showPDDebug(buttons, &context);
    break;
#else
    newMode = OperatingMode::InitialisationDone;
#endif
  case OperatingMode::StartupLogo:
#if defined(LCD_160x80)
    // No splash on the HS-02: go straight to the first screen. Auto-start needs the real supply
    // voltage and a valid tip reading, otherwise it would drop back to standby right away.
    if (getSettingValue(SettingsOptions::AutoStartMode) && supplySettling()) {
      Display::setColorMode(true);
      Display::clearScreenColor();
      ui_draw_home_gauge_settling();
      context.scratch_state.state7 = 1; // a frame was drawn
      break;
    }
#else
    showBootLogo();
#endif

    if (getSettingValue(SettingsOptions::AutoStartMode) == autoStartMode_t::SLEEP) {
      lastMovementTime = lastButtonTime = 0; // We mask the values so that sleep goes until user moves again or presses a button
      newMode                           = OperatingMode::Sleeping;
    } else if (getSettingValue(SettingsOptions::AutoStartMode) == autoStartMode_t::SOLDER) {
      lastMovementTime = lastButtonTime = xTaskGetTickCount(); // Move forward so we dont go to sleep
      newMode                           = OperatingMode::Soldering;
    } else if (getSettingValue(SettingsOptions::AutoStartMode) == autoStartMode_t::ZERO) {
      lastMovementTime = lastButtonTime = 0; // We mask the values so that sleep goes until user moves again or presses a button
      newMode                           = OperatingMode::Hibernating;
    } else {
      newMode = OperatingMode::HomeScreen;
    }

    break;
  default:
    /* Fallthrough */
  case OperatingMode::HomeScreen:
    newMode = drawHomeScreen(buttons, &context);
    break;
  case OperatingMode::Soldering:
    context.scratch_state.state4 = 0;
    newMode                      = gui_solderingMode(buttons, &context);
    break;
  case OperatingMode::SolderingProfile:
    newMode = gui_solderingProfileMode(buttons, &context);
    break;
  case OperatingMode::Sleeping:
    newMode = gui_SolderingSleepingMode(buttons, &context);
    break;
  case OperatingMode::TemperatureAdjust:
    newMode = gui_solderingTempAdjust(buttons, &context);
    break;
  case OperatingMode::DebugMenuReadout:
    newMode = showDebugMenu(buttons, &context);
    break;
  case OperatingMode::CJCCalibration:
    newMode = performCJCC(buttons, &context);
    break;
  case OperatingMode::SettingsMenu:
    newMode = gui_SettingsMenu(buttons, &context);
    break;
  case OperatingMode::ModernMenu:
    newMode = gui_modernMenu(buttons, &context);
    break;
  case OperatingMode::TipCalibration:
    newMode = gui_tipCalibration(buttons, &context);
    break;
  case OperatingMode::InitialisationDone:
    newMode = handle_post_init_state();
    break;
  case OperatingMode::Hibernating:
    context.scratch_state.state4 = 1;
    gui_SolderingSleepingMode(buttons, &context);
    if (lastButtonTime > 0 || lastMovementTime > 0) {
      newMode = OperatingMode::Soldering;
    }
    break;
  case OperatingMode::ThermalRunaway:
    // Safety: force heater off every frame
    currentTempTargetDegC = 0;
    setTipX10Watts(0);
    // Show warning — but never dismiss it. User must power-cycle.
    warnUser(translatedString(Tr->WarningThermalRunaway), BUTTON_NONE);
    // Stay locked in ThermalRunaway mode
    break;
  };
  return newMode;
}

// Returns false if this pass was only a start-up step that drew nothing, so the next one can
// follow without waiting for the frame interval.
bool guiRenderLoop(void) {
#if defined(LCD_160x80)
  const OperatingMode drawnMode  = currentOperatingMode;
  context.scratch_state.state7   = isBootMode(drawnMode) ? 0 : context.scratch_state.state7;
  OperatingMode       newMode    = guiHandleDraw(); // This does the screen drawing
  const bool          frameDrawn = !isBootMode(drawnMode) || context.scratch_state.state7;
  const bool          stayed     = newMode == drawnMode;
#else
  const bool    frameDrawn = currentOperatingMode != OperatingMode::StartupLogo; // the native logo bypasses the framebuffer
  OperatingMode newMode    = guiHandleDraw();                                     // This does the screen drawing
#endif

  // Post draw we handle any state transitions

  if (newMode != currentOperatingMode) {
    context.viewEnterTime = xTaskGetTickCount();
    context.previousMode  = currentOperatingMode;
    // If the previous mode is the startup logo; we dont want to return to it, but instead dispatch out to either home or soldering
    if (currentOperatingMode == OperatingMode::StartupLogo) {
      if (getSettingValue(SettingsOptions::AutoStartMode)) {
        context.previousMode = OperatingMode::Soldering;
      } else {
        newMode = OperatingMode::HomeScreen;
      }
    }
#if defined(LCD_160x80)
    // Menus use the legacy 1bpp buffer while home/soldering/sleep use the
    // 2bpp colour interpretation. The transition routines only understand
    // two 1bpp framebuffers, so never animate across that representation
    // boundary (for example SettingsMenu -> HomeScreen).
    if (isColorScreenMode(currentOperatingMode) != isColorScreenMode(newMode)) {
      context.transitionMode = TransitionAnimation::None;
    }
#endif
    memset(&context.scratch_state, 0, sizeof(context.scratch_state));
#if defined(LCD_160x80)
    hs02ControlsFlush(); // don't lose a just-changed target when the screen changes (e.g. sleep)
#endif
    currentOperatingMode = newMode;
  }

  // If the transition marker is set, we need to make the next draw occur to the secondary buffer so we have something to transition to
  if (context.transitionMode != TransitionAnimation::None) {
    Display::useSecondaryFramebuffer(true);
    // Now we need to fill the secondary buffer with the _next_ frame to transistion to
    guiHandleDraw();
    Display::useSecondaryFramebuffer(false);
    // Now dispatch the transition
    switch (context.transitionMode) {
    case TransitionAnimation::Down:
      Display::transitionScrollDown(context.viewEnterTime);
      break;
    case TransitionAnimation::Left:
      Display::transitionSecondaryFramebuffer(false, context.viewEnterTime);
      break;
    case TransitionAnimation::Right:
      Display::transitionSecondaryFramebuffer(true, context.viewEnterTime);
      break;
    case TransitionAnimation::Up:
      Display::transitionScrollUp(context.viewEnterTime);

    case TransitionAnimation::None:
    default:
      break; // Do nothing on unknown
    }

    context.transitionMode = TransitionAnimation::None; // Clear transition flag
  }
  // Do not overwrite the native boot logo (or, on the HS-02, a warning that is still on screen)
  // with a cleared framebuffer before the following render.
  if (frameDrawn) {
    Display::refresh();
  }

#if defined(LCD_160x80)
  // Light the panel only once the first complete frame is on it, never while it still holds
  // random or blank GRAM contents.
  static bool panelLit = false;
  if (!panelLit && frameDrawn && stayed) {
    vTaskDelay(TICKS_SECOND / 60); // let the panel scan the frame out
    LCD::waitUntilReady();
    Display::setBrightness(getSettingValue(SettingsOptions::DisplayBrightness));
    panelLit = true;
  }
  return frameDrawn;
#else
  return true;
#endif
}

OperatingMode handle_post_init_state() {
#ifdef HAS_POWER_DEBUG_MENU
#ifdef DEBUG_POWER_MENU_BUTTON_B
  if (buttonsAtDeviceBoot == BUTTON_B_LONG || buttonsAtDeviceBoot == BUTTON_B_SHORT) {
#else
  if (buttonsAtDeviceBoot == BUTTON_F_LONG || buttonsAtDeviceBoot == BUTTON_F_SHORT) {
#endif
    buttonsAtDeviceBoot = BUTTON_NONE;
    return OperatingMode::UsbPDDebug;
  }
#endif

  if (getSettingValue(SettingsOptions::CalibrateCJC) > 0) {
    return OperatingMode::CJCCalibration;
  }

  return OperatingMode::StartupWarnings;
}

/* StartGUITask function */
void startGUITask(void const *argument) {
  (void)argument;
  prepareTranslations();

#if defined(LCD_160x80)
  Display::setBrightness(0);
#endif
  Display::initialize(); // start up the LCD
  Display::setInverseDisplay(getSettingValue(SettingsOptions::DisplayInversion));

  bool buttonLockout = false;
  ui_pre_render_assets();
  getTipRawTemp(1); // reset filter
  memset(&context, 0, sizeof(context));

  Display::setRotation(getSettingValue(SettingsOptions::OrientationMode) & 1, false);

  // Read boot button state
  if (getButtonA()) {
    buttonsAtDeviceBoot = BUTTON_F_LONG;
  }
  if (getButtonB()) {
    buttonsAtDeviceBoot = BUTTON_B_LONG;
  }

#if defined(LCD_160x80)
  // Draw the first frame as late as possible without delaying it, so that it already has settled
  // sensor readings: the start-up steps, drawing and one panel scan fit in the last 50 ms.
  LCD::waitUntilReady(TICKS_10MS * 5);
#endif

  TickType_t startRender = xTaskGetTickCount();
  for (;;) {
    const bool frameDrawn = guiRenderLoop();
    beeperService();
#if defined(LCD_160x80)
    hs02ControlsService(); // deferred save of +/- target changes, whatever screen is shown
#endif
    resetWatchdog();
    if (!frameDrawn) {
      vTaskDelay(1);
      startRender = xTaskGetTickCount();
      continue;
    }
    vTaskDelayUntil(&startRender, GUI_FRAME_INTERVAL);
  }
}
