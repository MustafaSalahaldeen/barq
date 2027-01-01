# The design system "Dusk"

Source: `dusk/crates/ui/src/theme.rs`, `widgets.rs`, `dusk/crates/core/src/anim.rs`. The pictures in `design-references/Dusk`
are targets only; none of them is part of the program.

## Colors (dark)

| Token | Value | | Token | Value |
|---|---|---|---|---|
| Background | `#080F1E` | | Text | `#F5F8FF` |
| Primary surface | `#101B30` | | Secondary text | `#B8C6DA` |
| Secondary surface | `#182741` | | Success | `#65E2B8` |
| Glass tint | `#233858` | | Warning | `#FFC478` |
| Accent | `#409CFF` | | Error | `#FF6577` |
| Light accent | `#8BCEFF` | | Purple | `#AC91FF` |

Light mode derives its own surfaces and darker signal colors. High contrast raises text and edges.

## Glass

A quarter-size copy of the wallpaper of each display is blurred once (three box blurs, default 18, 0–48) and its
saturation raised. Every pane paints its part of it, a tint on top, and a rim that is lighter above. Opacity of the tint:

| Level | Used for | Range |
|---|---|---|
| Desk | cards on the desktop | 35–60 % |
| Shell, Side | bar, dock, sidebars | 50–75 % |
| Content | windows | 70–90 % |
| Float | menus, panels, dialogs | 80–95 % |

Like Mica in Windows 11, this shows the wallpaper and **not** the windows behind. Blurring what really lies behind a window of
any shape needs undocumented calls, so it is not done. "Reduce transparency" paints solid surfaces.

## Shape, type, motion

- Radii: controls 9, buttons 11, cards 15, menus 16, bar 18, panels 20, widgets 22, windows and dock 24. Spacing in steps of 4.
- Segoe UI Variable (Text and Display), falling back to Segoe UI. Numbers that change have tabular figures.
- Icons: Lucide outlines, drawn as vectors (ISC licence, `dusk/assets/LUCIDE-LICENSE`). Colored tiles for Dusk's own parts.
- Everything moves with springs that can be turned around at any moment. "Reduce motion", in Dusk or in Windows, shows the
  end at once.
- Size follows the display: the shorter side divided by 900, at most 1.6, and never below the scale set in Windows. A factor
  for everything and one for each display come on top.

## Arabic

The whole interface is mirrored in one place. Chevrons and arrows turn, numbers and paths stay left to right, Hijri month
names and the forms of "minute" and "hour" are written out.
