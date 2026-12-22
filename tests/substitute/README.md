# Treat As Part test model

`treat_as_part.mpd`: open the page of each hinge submodel and choose
*Treat As Part*. The colour in the new `PLI BEGIN SUB` line must be:

| Submodel | Colour | Why |
|----------|--------|-----|
| `green.ldr` | 2 | Both parts are green, the red plate is not in the parts list. |
| `mixed.ldr` | 16 | Two colours, so the colour of the submodel line stays. |
| `inherit.ldr` | 4 | Parts have the main colour, the submodel is placed in red. |
| `nested.ldr` | 14 | The parts are in a submodel of the submodel. |

*Change Substitute Part* on an entry that still has colour 16 proposes the
colour of the parts. A colour you choose in the dialog always wins.
