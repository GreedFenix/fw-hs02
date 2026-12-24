# TODO

## HS-02 Modern UI — next
- [ ] Preset chips (300 · 330 · 360) on the main screen
- [ ] Brief highlight of the target when it changes
- [ ] 12 px footer text, alternating standby hints, menu scroll bar
- [ ] Colour versions of the remaining classic screens (legacy menu, diagnostics)
- [ ] Verify on hardware: fast start (first frame clean, no white flash), menu firmware-update flag on HS-02B, PD renegotiation on CFG change

---

# TODO — HS-02B IronOS follow-up work

> Status: `model=HS02B` builds (`HS02B_EN_firmware.bin` / `HS02B_UK_firmware.bin`).
> PID defaults for the C210 micro-tip are KP=40, KI=700, KD=4500
> (`TIP_PID_INTEGRAL_LIMIT_SCALE 30`). The notes below were validated on HS-02A;
> re-validate on HS-02B with C210 tips (holds set point within ~1°C under load expected).
> Without a valid tip calibration the temperature model uses a piecewise-linear curve
> measured on one HS-02A (`fallbackTipTempCx10` in `ThermoModel.cpp`), also on HS-02B.
> Further accuracy gains need real measurement hardware.

## 1. Buy/build a tip thermometer (prerequisite)

Two options:
- **Off the shelf**: an FG-100-style tip thermometer (clone, ~$5-12, K-type
  thermocouple + sensing strip consumable).
- **DIY**: MAX31855 module (built-in cold-junction compensation, ±2°C) + a
  0.1-0.2mm fine-wire K-type thermocouple + ESP32/Pico, total ~$3-5. Fine wire
  matters: small thermal mass means fast response and it won't sink heat away
  from the tip. Touch the tip to the bead and add a dab of solder as a thermal
  bridge.

## 2. Once you have a thermometer: real three-point calibration

Goal: bring the tip temperature to within ±3°C on each iron. Either path works:

- **Path A (no code changes)**: reflash stock firmware, use its 150/250/350°C
  offset calibration screen to calibrate against the thermometer. The
  calibration values get written to flash at `0x0801F800`; reflashing IronOS
  afterward auto-detects and adopts them (`ThermoModel.cpp`) — the debug menu's
  "Tip Cal" page flips from "Custom Curve" to "In Use" once it takes effect.
- **Path B (better UX)**: ✅ done — *Settings → Tip → Calibration* writes the
  same stock page format (see DEVELOPMENT.md, "HS-02 Modern UI layer").

Verify by redoing the solder-melting-point test: after calibration, Sn45/Pb55
should cut around a displayed ~183°C and fully melt around ~227°C.

## 3. Hardware mystery: T_SENSE amplifier gain

Measure the feedback resistor on the AD8552 temperature channel with a
multimeter: 48K (gain 49) or 56K (gain 57)? The KiCad-redrawn schematic shows
both values and they may have been mixed up between the two amp channels.
Update the DEVELOPMENT.md hardware section once measured. (Doesn't affect
measurement accuracy — the gain constant cancels out in both temperature-model
code paths; this is purely archaeological.)

## 4. Persistent load-bias memory for the PID integral (design idea, not yet built)

Problem: the integral term has no memory across load transitions. Re-touching a
joint after the tip idled resets the effective starting point near zero, so
every heavy-load event pays the same ~10s (at KI=700) climb before the
integral catches up, even for back-to-back identical joints (e.g. soldering
several XT60 connectors in a row).

Proposed approach: **persistent bias with a slow forgetting factor** (a form of
integral preload / bumpless warm-start). Add a second state variable — a
low-pass filter of the fast integral's converged value, with a time constant
of minutes rather than seconds, so it doesn't chase moment-to-moment error but
does track "what steady-state power did recent heavy loads actually need."
When a load-onset event is detected (e.g. a fast temperature drop beyond some
threshold), preload the fast integral's running sum from this slow memory
instead of starting from wherever it happened to be — subsequent joints start
already near the right power level instead of climbing from scratch. The
"forget when it doesn't fit" behavior falls out for free: it's just a
continuously-updating low-pass filter, so if the real load differs from the
remembered one, the fast integral corrects it and drags the slow memory along.

Trade-off to accept: if you solder a big joint and then immediately touch a
small one, it'll transiently overshoot (primed with the big joint's memory)
until the fast integral corrects it back down — trading rare "wrong load
guessed" overshoot for faster convergence on the common "same load repeated"
case.

Scope: new state variable + a load-onset detector heuristic + tuning the slow
time constant. More invasive than a gain tweak — build and test as its own
change, likely bundled with the feedforward compensation work in section 2
once the thermometer is in hand.

## 5. Upstream PR

- The conditional anti-windup + configurable integral clamp in `PIDThread.cpp`
  (the original commit is not in this repository's history) is worth submitting to Ralim/IronOS on its own — every board using
  the shared PID controller (Pinecilv2, etc.) benefits from eliminating the
  slow limit-cycle around the set point after heatup/overshoot.

## 6. Misc

- [ ] (Optional) Runtime ADRC/PID switch menu — the original idea, superseded
      by just switching to PID; only worth doing for A/B comparison.
- [ ] (Optional) Once calibration accuracy improves, revisit whether the KD values
      (6000 on HS-02A, 4500 on HS-02B) are still the optimal damping.
