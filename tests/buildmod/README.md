# Build modification test models

Small models that use only parts from LeoCAD's built-in library
(`lclib/resources/library.zip`), so they render without the full LDraw library.

| File | What it checks |
|------|----------------|
| `bm_basic.ldr` | Blue brick floats in step 2 and drops into place in step 3 (`BUILD_MOD REMOVE`). No `BUILD_MOD_ENABLED` header: build mods must switch on by themselves. |
| `bm_late.ldr` | Brick floats from step 2 to step 4 and only drops into place in step 5. Uses `BUILD_MOD_ENABLED TRUE`. |
| `bm_multistep.ldr` | Build mod inside a `MULTI_STEP` group, removed after the group. |
| `bm_submodel.mpd` | Build mod inside a submodel. |
| `bm_arrow.ldr` | Build mod with two 3D arrows (`!LPUB ARROW`): a red one shows the blue brick sliding into a tunnel, a black one passes straight through the tunnel. The arrows are hidden where bricks are in front of them, show only in step 2 and are gone after `BUILD_MOD REMOVE`. They are not listed in the parts list. |
| `bm_arrow_late.ldr` | Like `bm_late.ldr` with an arrow: the arrow shows only in step 2, where the build mod starts; in steps 3 and 4 the brick still floats without arrow. |
| `bm_arrow_push.ldr` | Brick put halfway into a tunnel in step 2 (with arrow), still halfway in step 3 (no arrow), pushed in place in step 4 with a push arrow placed right after `BUILD_MOD REMOVE`. |
| `bm_arrow_flat.ldr` | Flat arrows (`STYLE FLAT`, placed along the movement): behind the brick that is put in halfway (step 2) and as push arrow after `BUILD_MOD REMOVE` (step 3). No edge lines. |
| `bm_bufexchg.ldr` | Classic MLCad `BUFEXCHG` + `GHOST`; the ghost copy is drawn but not counted in the parts list. |
| `bm_many_pages.ldr` | 14 pages, build mod "modA" (steps 3-5) and "modB" (steps 9-11). Go to page 10 and change something on that page (e.g. via the Build Mod Arrows dialog): only page 10 is redrawn, not pages 1 to 10 again. A change on an earlier page (e.g. deleting build mod "modB" while on page 11) rebuilds page 1 and then jumps to page 11 without building the pages in between. |
| `bm_submodel_jump.mpd` | Build mod inside submodel `sub2.ldr`, used as callout in step 2 of the main model: the green plate floats in the submodel's step 1 and is put in place in its step 2 (`BUILD_MOD REMOVE` in the submodel). In steps 3 to 8 of the main model the green plate must sit on the blue brick, also after jumping straight to the last page (Last Page, typed page number) without visiting step 2 first. |
| `bm_submodel_onestep.mpd` | Build mod in a submodel that shows only one step: the `BUILD_MOD REMOVE` is in a second step hidden with `NOSTEP`. The callout in step 2 shows one image with the green plate floating (no second image), and so does the page of `sub2.ldr`. In the main model the green plates sit on the bricks from the same step on. The app adds these lines itself when a build modification is created or updated in a submodel with one step, and removes them when it is deleted. |
| `bm_submodel_laststep.mpd` | Build mod in the last step of a submodel, without any `BUILD_MOD REMOVE`: in a callout (`sub1.ldr`) and on its own pages (`sub3.ldr`). The green plates float only in the last step of those submodels; in every main model step they are in place, also after going back or jumping to a page. |
| `bm_assembled_callout.mpd` | Assembled callout (step 2) and rotated callout (step 3) of a submodel with build mods, as made by "Add Assembled Image to Parent Page". Both images show the finished submodel, including its own called out submodel, without arrow: the yellow and white bricks are in place, and the blue brick too (its build mod is never removed, so it is in place outside the submodel's own steps). No errors and all 7 pages can be browsed. |
| `bm_submodel_after_arrow.mpd` | Submodels after a step with a push arrow. Every main model page shows the whole model (not only the last submodel). Go to step 5, move `sub2.ldr` in the Visual Editor and create a build modification: the `BUILD_MOD` lines come around `sub2.ldr` in step 5, not around `sub1.ldr` in step 4, and the submodel moves in the direction it was dragged although the step is turned. |

Expected result: in each floating step the parts list shows the part once
(1x); in the later step the part sits in its final place and is not listed
again.

Run from the command line (Linux example):

    lpub3d -ncr -x -pe -o png -od /tmp/out bm_late.ldr
