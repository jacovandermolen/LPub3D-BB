#pragma once

/*** LPub3D Mod - highlight outline ***/

// Finds the outer contour of every highlighted piece in an image of piece ids and draws it as
// a line of the given width. Only the contour around the visible part of a piece is used:
// edges and openings inside the piece are ignored.

struct lcOutlineMask
{
	int Left = 0;
	int Top = 0;
	int Width = 0;
	int Height = 0;
	std::vector<quint8> Coverage; // Width * Height, 0 = no line, 255 = line

	bool IsEmpty() const
	{
		return Coverage.empty();
	}
};

// Ids is an image of (Width * Scale) x (Height * Scale) pixels, 0 = not highlighted.
// LineWidth is in pixels of the Width x Height image.
lcOutlineMask lcCreateOutlineMask(const std::vector<quint16>& Ids, int Width, int Height, int Scale, float LineWidth);

// Draw the outline on an image with straight (not premultiplied) alpha.
void lcDrawOutline(QImage& Image, const lcOutlineMask& Mask, quint32 Color);

/*** LPub3D Mod end ***/
