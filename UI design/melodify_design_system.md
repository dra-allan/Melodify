---
name: "Melodify — AUDYO MACHINE"
description: "Dark charcoal hardware-inspired design system with lavender accents for real-time voice-to-MIDI live performance."
---

## Overview

Melodify by AUDYO MACHINE is a real-time voice-to-MIDI performance plugin styled as a machined anodized-titanium analog hardware processor. Warm graphite-black aluminum panels, recessed OLED wells, and glowing lavender LED indicators deliver instant stage-level legibility with tactile hardware depth.

## Colors

The system uses a warm anodized titanium and obsidian-black hardware palette (`#0E0F12` studio rack background, `#24262B` brushed titanium chassis, `#1D1E23` recessed panels, `#2D3037` machined controls) paired with crisp silkscreen-silver text (`#EAECEF`) and vivid lavender LED accents (`#A78BFA` / `#CEBDFF`). Semantic green (`#22C55E`) and red (`#EF4444`) are reserved strictly for live listening, clip, and calibration target states.

```yaml
colors:
  listening: "#22C55E"
  muted: "#EF4444"
  warning: "#F59E0B"
  piano-white: "#EAECEF"
  piano-black: "#131418"
  dark:
    primary: "#CEBDFF"
    on-primary: "#381385"
    primary-container: "#A78BFA"
    on-primary-container: "#240C58"
    secondary: "#CDBFF0"
    on-secondary: "#342A51"
    secondary-container: "#4B4069"
    on-secondary-container: "#BBAEDE"
    tertiary: "#E5B84B"
    on-tertiary: "#3A2B00"
    error: "#FFB4AB"
    on-error: "#690005"
    error-container: "#93000A"
    on-error-container: "#FFDAD6"
    background: "#0E0F12"
    on-background: "#EAECEF"
    surface: "#15161A"
    surface-dim: "#0E0F12"
    surface-bright: "#383B42"
    surface-container-lowest: "#111216"
    surface-container-low: "#1D1E23"
    surface-container: "#24262B"
    surface-container-high: "#2E3138"
    surface-container-highest: "#383B43"
    on-surface: "#EAECEF"
    surface-variant: "#454852"
    on-surface-variant: "#B9BFC9"
    outline: "#8A8F99"
    outline-variant: "#464952"
    inverse-surface: "#EAECEF"
    inverse-on-surface: "#1D1E23"
    inverse-primary: "#674BB5"
```

## Typography

**Afacad Flux** drives display note readouts and section headers with crisp geometric precision. **Instrument Sans** handles control labels and selectors for fast scanning, while **Spline Sans Mono** renders frequencies, cents deviation, dB thresholds, and MIDI channel numbers with `tabular-nums`.

```yaml
typography:
  display-xl:
    fontFamily: "Afacad Flux"
    fontSize: 64px
    fontWeight: 700
    lineHeight: 68px
    letterSpacing: -1.5px
  display-xl-mobile:
    fontFamily: "Afacad Flux"
    fontSize: 32px
    fontWeight: 700
    lineHeight: 36px
    letterSpacing: -0.5px
  display-lg:
    fontFamily: "Afacad Flux"
    fontSize: 40px
    fontWeight: 700
    lineHeight: 44px
    letterSpacing: -0.75px
  display-lg-mobile:
    fontFamily: "Afacad Flux"
    fontSize: 28px
    fontWeight: 700
    lineHeight: 32px
    letterSpacing: -0.5px
  headline-lg:
    fontFamily: "Afacad Flux"
    fontSize: 24px
    fontWeight: 600
    lineHeight: 28px
    letterSpacing: -0.25px
  headline-md:
    fontFamily: "Afacad Flux"
    fontSize: 18px
    fontWeight: 600
    lineHeight: 24px
    letterSpacing: 0px
  title-sm:
    fontFamily: "Instrument Sans"
    fontSize: 14px
    fontWeight: 600
    lineHeight: 20px
    letterSpacing: 0.1px
  body-md:
    fontFamily: "Instrument Sans"
    fontSize: 13px
    fontWeight: 400
    lineHeight: 18px
    letterSpacing: 0px
  label-lg:
    fontFamily: "Instrument Sans"
    fontSize: 13px
    fontWeight: 600
    lineHeight: 16px
    letterSpacing: 0.2px
  label-sm:
    fontFamily: "Instrument Sans"
    fontSize: 11px
    fontWeight: 600
    lineHeight: 14px
    letterSpacing: 0.4px
  mono-md:
    fontFamily: "Spline Sans Mono"
    fontSize: 14px
    fontWeight: 500
    lineHeight: 18px
    letterSpacing: 0px
  mono-sm:
    fontFamily: "Spline Sans Mono"
    fontSize: 11px
    fontWeight: 500
    lineHeight: 14px
    letterSpacing: 0px
```

## Layout & Spacing

The plugin uses a compact, single-window **Fixed-Ratio Studio Grid** built on a strict 4px/8px base step. The main performance window is organized into a slim header bar, a 3-column central deck (Voice Controls left, dominant Hero Pitch Display center, Output Controls right), and a docked MIDI & Triggers bottom bay.

```yaml
spacing:
  gutter-xs: 4px
  gutter-sm: 8px
  gutter-md: 12px
  gutter-lg: 16px
  gutter-xl: 24px
  section: 32px
  page-margin: 20px
```

## Elevation & Depth

Hierarchy is established through tonal surface stepping (`surface` → `surface-container-low` → `surface-container` → `surface-container-high`) paired with crisp `1px` `outline-variant` hairlines. No heavy drop shadows or frosted glass blurs are used; active states rely on high-contrast lavender fills and clean borders.

## Shapes

Hardware-inspired, slightly squared corners (`6px`–`12px`) give buttons, sliders, and trigger pads a tactile rack-unit feel. Full pills (`9999px`) are reserved for status dots and slider thumbs.

```yaml
rounded:
  sm: 4px
  DEFAULT: 6px
  md: 8px
  lg: 12px
  xl: 16px
  full: 9999px
```

## Motion & Micro-interaction

Live meters, pitch blocks, and MIDI blinkers respond instantaneously (`50ms`–`100ms`) so visual feedback stays locked to vocal input. Overlays such as the Calibration Wizard enter with a crisp `200ms` deceleration.

```yaml
motion:
  meter-tick:
    duration: 60ms
    delay: 0ms
    timingFunction: linear
  state-change:
    duration: 100ms
    delay: 0ms
    timingFunction: ease-out
  surface-enter:
    duration: 200ms
    delay: 0ms
    timingFunction: cubic-bezier(0.2, 0, 0, 1)
```

## Voice & Content Strategy

Copy is terse, hardware-concise, and action-oriented. Use sentence case for panel headers and controls, uppercase only for compact hardware badges (`MIDI`, `CC1`–`CC4`, `CH 1`). Pair every numeric readout with its unit (`Hz`, `ct`, `dB`, `st`) using `tabular-nums`.

## Components

Component implementations live as individual HTML sticker sheet files in
`components/`. Each file contains the canonical, styled HTML components with
`<!-- COMPONENT: name -->` comment markers. Read each file before use.

- **Button** → `@components/button.html` — `button-primary`, `button-icon`, `button-with-icon`
- **Card** → `@components/card.html` — `card-elevated`, `card-action`, `card-interactive`, `card-interactive-2`
- **Select** → `@components/select.html` — `select-native`, `select-custom`
- **Slider** → `@components/slider.html` — `slider-continuous`, `slider-discrete`, `slider-range`
- **Toggle** → `@components/toggle.html` — `toggle-standard`, `toggle-label`, `toggle-description`
