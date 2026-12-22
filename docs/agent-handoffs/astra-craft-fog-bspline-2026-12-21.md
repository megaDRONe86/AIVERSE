# Astra Craft: smooth fog-of-war edges (2026-12-21)

Branch `claude/project-thread-cojrti` of the fork.

## Problem

`VisibilityField` keeps one texel per map cell and the fog shader read it with a single bilinear look-up. With a soft
edge (`fogOfWar.softness` 4 to 5) the gradient runs over several cells, and a bilinear ramp of a cell grid shows the
cells as squares: the product owner saw "a grid in the middle of the map" on the light grass of the deck variant.

## Change

`engine/view/VisibilityField.cpp`: the smooth (0) and pattern (3) styles sample the field with a cubic B-spline made of
four bilinear taps (`bsplineW`, `smoothField`; the same body in the GLSL and the MSL source). The hard-cell styles
(1, 2) keep their single look-up. No CPU change, no new uniform, the field texture is unchanged.

`engine/view/game/GameTerrainShaders.h`: heightfield maps draw the fog in the terrain shader (`tex15`, the same
field); its smooth path now uses the same B-spline (`terrainVision`, GLSL and MSL), the hard-cell path is unchanged.

Note for low-end settings: with shadows Off or Low the overlay takes its low tier, which draws the smooth style as hard
cells (`lowTier` in `VisibilityField::draw`); a game that wants soft fog there sets medium shadows (the Astra Craft
web page sets `AIVERSE_SHADOWS=medium`).

GPU-TWIN: not applicable: a sampling change of a drawn effect, no computation the simulation reads.

## Evidence

Built `AiverseGame aiverse_headless` (Linux, Release) and compared native screenshots of the Astra Craft deck variant
before and after: the square pattern in the soft fog edges is gone. The terrain shader change compiles and links
(GLSL compiled at run time by the Linux client without errors). Metal (MSL) not compiled here; the web build is
checked in the game's thread. `./run-tests.sh` and the Mac quick gate were not run.
