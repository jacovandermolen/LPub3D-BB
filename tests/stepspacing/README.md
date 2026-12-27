# Space between the steps of a step group

`0 !LPUB MULTI_STEP STEP_SPACING LOCAL <x> <y>` in a step adds space (inches, may be negative)
before that step: `<x>` to the left of it, `<y>` above it. Between two columns (or rows) it is read
from the first step after the `MULTI_STEP DIVIDER`.

`stepspacing.mpd` has a page with two steps, a page with two columns and a page with steps in rows.

- Hover over the boundary between two steps or columns: the pointer changes and a dashed line shows.
- Drag it: the steps after it in the same column move by the same distance, the other columns keep
  their spacing, and one `STEP_SPACING` line is added to (or changed in) the step after the boundary.
- Double-click it: back to the default space, the line is gone. Undo and redo work as for other edits.
- Right-click it: the menu of the step or divider below it.
- Exported pages use the space but never show the dashed line.
