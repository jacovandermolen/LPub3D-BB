# Star burst test model

`burst.mpd`: `0 !LPUB ASSEM BURST` draws a star burst behind the assembly image.

| Page | What it checks |
|------|----------------|
| 1, 3 | No burst: `LOCAL` only counts for the step it is in. |
| 2 | Default burst, in the color of the parts list background, with a white edge around the model. |
| 4 | Step group: only the middle step has a (yellow) burst, without an edge. |
| 5 | Callout: only the second step in the callout has a burst, and it stays inside the callout. |
| 6 | A burst that is larger than the page stops at the page edge and stays behind the parts list and the step number. |
