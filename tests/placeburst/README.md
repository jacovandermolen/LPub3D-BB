# Place burst test model

`placeburst.mpd`: `0 !LPUB ASSEM PLACE_BURST` draws a burst behind the model where a submodel is placed.
The first line switches it on for all steps.

| Page | What it checks |
|------|----------------|
| 1 | No burst: there is no model yet to place something on. |
| 2 | Submodel from a callout: grey burst at the left edge, next to the submodel. None in the callout. |
| 3 | A loose part gets no burst from the setting for all steps. |
| 4 | `LOCAL TRUE` in the step: a loose part does get one, larger and yellow. |
| 7 | `LOCAL FALSE` in the step: no burst for this submodel. |
| 8 | The build modification shows the submodel in the air: the burst is where it ends up (right behind the red tower), also with a `ROTSTEP`. |
| 10 | A submodel of one part does not count as a submodel. |
