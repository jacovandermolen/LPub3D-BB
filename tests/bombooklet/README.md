# Bill of materials in the booklet style

`0 !LPUB BOM BOOKLET DISPLAY GLOBAL TRUE` shows the bill of materials like the
last pages of a LEGO booklet: picture, count, LEGO element number and LDraw
number, sorted by color and then size, from top to bottom.

| Command | Default |
|---------|---------|
| `BOM BOOKLET DISPLAY` | `FALSE` |
| `BOM BOOKLET SCALE` | `0.6` |
| `BOM BOOKLET COUNT_FONT` / `ELEMENT_FONT` / `DESIGN_FONT` | Arial 12 bold / 10 / 8 |

Switch it with a right-click on the bill of materials, or in Configuration >
Bill of Materials Setup.

`bombooklet.ldr`, page 2:

1. Tyre 18977 in Rubber Black (256) has the number of the black tyre: 6102596.
2. Wheel cover 24308a and brick 3001 in color 87 have only an LDraw number: there
   is no certain element number.
3. Plate 3023b has 302321 (`Rebrickable 3023` in the LDraw keywords).
4. Hinge 19954 has 6102767: LDraw lists it as an alias of 73983.
5. Change the scale to 3: pages are added after this page until all parts fit.
   Undo removes them again, and then the parts are made smaller to fit one page.
   A list that is only slightly too long (up to 15%) is also made smaller.
6. "Use Standard Style" gives the old bill of materials back.

The numbers come from the free lists of Rebrickable (https://rebrickable.com/downloads/).
A copy is supplied in `mainApp/extras`. The app downloads newer lists at most once
a week to `rebrickable` in the user data folder.
