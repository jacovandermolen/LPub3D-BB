# Part callout test models

Test models for "single brick callouts": in the visual editor select one or
more parts of the current step and choose **Piece > Create Callout From
Selected Parts...** (also in the visual editor's right-click menu under Piece).

| File | What it checks |
|------|----------------|
| `pc_basic.ldr` | Input. Go to step 2, select the green 1x2 brick in the visual editor and create the callout. |
| `pc_arrow.ldr` | Step 2 has a build mod with arrows (loose type 2-5 lines) before the yellow 2x2. Selecting the yellow brick must find its own line (the arrow lines used to shift the selection), and after the conversion page 2 must show again without a build mod error. |
| `pc_buildmod.ldr` | Build mods with `REMOVE` on pages 1 and 3. Go to page 3, make a callout of the green 1x2: afterwards the red brick of build mod "m2" must sit in place on page 3 (not float), and paging back and forth must work without 'not registered' errors. |
| `pc_expected.mpd` | What `pc_basic.ldr` looks like after the conversion with a pointer: the brick moved into the generated submodel `3004-callout.ldr`, which is referenced at the same place inside `CALLOUT BEGIN/END`, with `CALLOUT PLI PER_STEP FALSE` so the brick is listed in the step's parts list. The model has 3 pages (no extra page for the callout submodel). |

Expected result on page 2: the step shows the green 1x2 and the yellow 2x2 in the parts list and
a callout box with the green brick and a pointer to where it goes.

Run from the command line (Linux example):

    lpub3d -ncr -x -pe -o png -od /tmp/out pc_expected.mpd
