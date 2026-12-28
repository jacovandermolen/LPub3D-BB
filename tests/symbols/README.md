# Symbols test model

* `0 !LPUB INSERT CIRCLE [COLOR "#RRGGBB"] [THICKNESS t] [SIZE w h] [ROTATION degrees] [OFFSET x y]`
* `0 !LPUB INSERT WARNING_ICON [SCALE s] [OFFSET x y]`
* `0 !LPUB INSERT INFO_ICON [SCALE s] [OFFSET x y]`

THICKNESS and SIZE are in inches. OFFSET is the centre as a fraction of the assembly
image of the step that holds the line.

`symbols.mpd`:

| Page | Expected |
|------|----------|
| 2 | A red circle (all defaults) in the middle, a warning triangle on the left, a larger information icon on the right. |
| 3 | A thick blue oval, turned 30 degrees. In the callout a thin green circle and a small warning triangle. |

In the app: right click an assembly image, *Insert Circle*, *Insert Warning Icon* or
*Insert Information Icon*. Click the line of the circle to show its handles: corners keep
the proportions, sides make an oval, the round handle turns it (Shift: steps of 15
degrees). Right click the line for the colour, thickness, size and rotation.
