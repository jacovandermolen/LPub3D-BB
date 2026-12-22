# Sticker icon test model

`0 !LPUB INSERT STICKER_ICON [STYLE SHEET|SQUARE|ROUND] [NUMBER "n"] [SCALE s] [POINT x y] [OFFSET x y]`
draws an icon that shows which sticker goes where. A line runs from the icon (OFFSET)
to a dot on the place of the sticker (POINT). Both are fractions of the assembly image
of the step that holds the line.

`sticker_icon.mpd`:

| Page | Expected |
|------|----------|
| 2 | Sticker 1 on a grey sheet above the bricks, dot on the red brick. |
| 3 | Callout: sticker 2 at step 2, click icon at step 3. |
| 4 | Sticker 12 (square) at step 4, a larger round one without number at step 5, and the same callout. |
| 6 and 7 | Sticker 3, on the page of the submodel and in the assembled callout. |

In the app: right click an assembly image, *Insert Sticker Icon*. The dot appears where
you clicked and the number is one more than the highest in the model. Drag the icon or
the dot, drag a corner to resize, and right click the icon to change the number or style.
