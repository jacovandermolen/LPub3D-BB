# Highlight Step test model

`hl_outline.mpd`: new parts get one outline around their outer contour in the
highlight colour. Edges and studs inside the contour keep their own colour.

| Step | What it checks |
|------|----------------|
| 2 | Two separate plates: two outlines, following the studs that stick out. |
| 3 | Brick and plate that touch each other: one shared outline. |
| 4 | From below: the floating plate (build mod) and the new plate have an outline, the arrow has none. |
| 5 | A submodel gets one outline. The final model page has none. |
