#include "lc_global.h"
#include "lc_outline.h"
#include "lc_math.h"
#include "lc_colors.h"

/*** LPub3D Mod - highlight outline ***/

namespace
{

struct lcOutlineStamp
{
	int x, y;
	quint8 Coverage;
};

// Round brush centered on the border between a pixel and its right (or lower) neighbor.
std::vector<lcOutlineStamp> lcCreateOutlineStamp(float Radius, float OffsetX, float OffsetY)
{
	std::vector<lcOutlineStamp> Stamp;
	const int Size = static_cast<int>(ceilf(Radius)) + 1;

	for (int y = -Size; y <= Size; y++)
	{
		for (int x = -Size; x <= Size; x++)
		{
			const float Distance = hypotf(x - OffsetX, y - OffsetY);
			const float Coverage = qBound(0.0f, Radius + 0.5f - Distance, 1.0f);

			if (Coverage > 0.0f)
				Stamp.push_back({ x, y, static_cast<quint8>(Coverage * 255.0f + 0.5f) });
		}
	}

	return Stamp;
}

}

lcOutlineMask lcCreateOutlineMask(const std::vector<quint16>& Ids, int Width, int Height, int Scale, float LineWidth)
{
	lcOutlineMask Mask;
	const int IdWidth = Width * Scale;
	const int IdHeight = Height * Scale;

	if (LineWidth <= 0.0f || Ids.size() < static_cast<size_t>(IdWidth) * IdHeight)
		return Mask;

	int MinX = IdWidth, MinY = IdHeight, MaxX = -1, MaxY = -1;

	for (int y = 0; y < IdHeight; y++)
	{
		const quint16* Row = &Ids[static_cast<size_t>(y) * IdWidth];

		for (int x = 0; x < IdWidth; x++)
		{
			if (Row[x])
			{
				MinX = qMin(MinX, x);
				MaxX = qMax(MaxX, x);
				MinY = qMin(MinY, y);
				MaxY = qMax(MaxY, y);
			}
		}
	}

	if (MaxX < 0)
		return Mask;

	const float Radius = LineWidth * Scale / 2.0f;
	const int Margin = static_cast<int>(ceilf(Radius)) + 2;

	Mask.Left = qMax(0, (MinX - Margin) / Scale);
	Mask.Top = qMax(0, (MinY - Margin) / Scale);
	Mask.Width = qMin(Width, (MaxX + Margin) / Scale + 1) - Mask.Left;
	Mask.Height = qMin(Height, (MaxY + Margin) / Scale + 1) - Mask.Top;

	// Work area, in id pixels
	const int AreaLeft = Mask.Left * Scale;
	const int AreaTop = Mask.Top * Scale;
	const int AreaWidth = Mask.Width * Scale;
	const int AreaHeight = Mask.Height * Scale;

	const std::vector<lcOutlineStamp> StampX = lcCreateOutlineStamp(Radius, 0.5f, 0.0f);
	const std::vector<lcOutlineStamp> StampY = lcCreateOutlineStamp(Radius, 0.0f, 0.5f);
	std::vector<quint8> Line(static_cast<size_t>(AreaWidth) * AreaHeight, 0);
	std::vector<quint8> Visited(Line.size(), 0);

	const auto GetId = [&](int x, int y)
	{
		return Ids[static_cast<size_t>(y + AreaTop) * IdWidth + x + AreaLeft];
	};

	const auto DrawStamp = [&](const std::vector<lcOutlineStamp>& Stamp, int CenterX, int CenterY)
	{
		for (const lcOutlineStamp& Pixel : Stamp)
		{
			const int x = CenterX + Pixel.x;
			const int y = CenterY + Pixel.y;

			if (x < 0 || y < 0 || x >= AreaWidth || y >= AreaHeight)
				continue;

			quint8& Coverage = Line[static_cast<size_t>(y) * AreaWidth + x];
			Coverage = qMax(Coverage, Pixel.Coverage);
		}
	};

	// Patches smaller than the line itself are slivers seen through a gap, they would become a blob.
	const size_t MinPixels = static_cast<size_t>(4.0f * Radius * Radius);

	std::vector<QPoint> Pixels, Stack;
	std::vector<quint8> Region;

	for (int StartY = 0; StartY < AreaHeight; StartY++)
	{
		for (int StartX = 0; StartX < AreaWidth; StartX++)
		{
			const quint16 Id = GetId(StartX, StartY);

			if (!Id || Visited[static_cast<size_t>(StartY) * AreaWidth + StartX])
				continue;

			// Collect the connected pixels of this piece
			int Left = StartX, Right = StartX, Top = StartY, Bottom = StartY;

			Pixels.clear();
			Pixels.push_back(QPoint(StartX, StartY));
			Visited[static_cast<size_t>(StartY) * AreaWidth + StartX] = 1;

			for (size_t PixelIndex = 0; PixelIndex < Pixels.size(); PixelIndex++)
			{
				const QPoint Pixel = Pixels[PixelIndex];

				Left = qMin(Left, Pixel.x());
				Right = qMax(Right, Pixel.x());
				Top = qMin(Top, Pixel.y());
				Bottom = qMax(Bottom, Pixel.y());

				for (int y = qMax(0, Pixel.y() - 1); y <= qMin(AreaHeight - 1, Pixel.y() + 1); y++)
				{
					for (int x = qMax(0, Pixel.x() - 1); x <= qMin(AreaWidth - 1, Pixel.x() + 1); x++)
					{
						quint8& PixelVisited = Visited[static_cast<size_t>(y) * AreaWidth + x];

						if (!PixelVisited && GetId(x, y) == Id)
						{
							PixelVisited = 1;
							Pixels.push_back(QPoint(x, y));
						}
					}
				}
			}

			if (Pixels.size() < MinPixels)
				continue;

			// Fill the outside of the patch, starting from a border of one pixel around it.
			// Openings inside the patch are not reached.
			enum : quint8 { Inside, Patch, Outside };

			const int RegionWidth = Right - Left + 3;
			const int RegionHeight = Bottom - Top + 3;

			Region.assign(static_cast<size_t>(RegionWidth) * RegionHeight, Inside);

			for (const QPoint& Pixel : Pixels)
				Region[static_cast<size_t>(Pixel.y() - Top + 1) * RegionWidth + Pixel.x() - Left + 1] = Patch;

			const auto AddOutside = [&](int x, int y)
			{
				if (x < 0 || y < 0 || x >= RegionWidth || y >= RegionHeight)
					return;

				quint8& State = Region[static_cast<size_t>(y) * RegionWidth + x];

				if (State == Inside)
				{
					State = Outside;
					Stack.push_back(QPoint(x, y));
				}
			};

			Stack.clear();
			AddOutside(0, 0);

			while (!Stack.empty())
			{
				const QPoint Pixel = Stack.back();
				Stack.pop_back();

				AddOutside(Pixel.x() - 1, Pixel.y());
				AddOutside(Pixel.x() + 1, Pixel.y());
				AddOutside(Pixel.x(), Pixel.y() - 1);
				AddOutside(Pixel.x(), Pixel.y() + 1);
			}

			// Draw the border between the patch and the outside, but not where the image cuts off the piece
			for (const QPoint& Pixel : Pixels)
			{
				const int x = Pixel.x(), y = Pixel.y();
				const quint8* State = &Region[static_cast<size_t>(y - Top + 1) * RegionWidth + x - Left + 1];

				if (State[1] == Outside && x + AreaLeft + 1 < IdWidth)
					DrawStamp(StampX, x, y);

				if (State[-1] == Outside && x + AreaLeft > 0)
					DrawStamp(StampX, x - 1, y);

				if (State[RegionWidth] == Outside && y + AreaTop + 1 < IdHeight)
					DrawStamp(StampY, x, y);

				if (State[-RegionWidth] == Outside && y + AreaTop > 0)
					DrawStamp(StampY, x, y - 1);
			}
		}
	}

	Mask.Coverage.resize(static_cast<size_t>(Mask.Width) * Mask.Height);

	for (int y = 0; y < Mask.Height; y++)
	{
		for (int x = 0; x < Mask.Width; x++)
		{
			int Sum = 0;

			for (int SubY = 0; SubY < Scale; SubY++)
				for (int SubX = 0; SubX < Scale; SubX++)
					Sum += Line[static_cast<size_t>(y * Scale + SubY) * AreaWidth + x * Scale + SubX];

			Mask.Coverage[static_cast<size_t>(y) * Mask.Width + x] = static_cast<quint8>(Sum / (Scale * Scale));
		}
	}

	return Mask;
}

void lcDrawOutline(QImage& Image, const lcOutlineMask& Mask, quint32 Color)
{
	const float Red = LC_RGBA_RED(Color), Green = LC_RGBA_GREEN(Color), Blue = LC_RGBA_BLUE(Color);
	const float ColorAlpha = LC_RGBA_ALPHA(Color) / 255.0f;

	for (int y = 0; y < Mask.Height; y++)
	{
		QRgb* Row = reinterpret_cast<QRgb*>(Image.scanLine(y + Mask.Top)) + Mask.Left;

		for (int x = 0; x < Mask.Width; x++)
		{
			const float SrcAlpha = Mask.Coverage[static_cast<size_t>(y) * Mask.Width + x] / 255.0f * ColorAlpha;

			if (SrcAlpha <= 0.0f)
				continue;

			const QRgb Dst = Row[x];
			const float DstAlpha = qAlpha(Dst) / 255.0f * (1.0f - SrcAlpha);
			const float Alpha = SrcAlpha + DstAlpha;

			const auto Blend = [&](float SrcValue, int DstValue)
			{
				return qBound(0, qRound((SrcValue * SrcAlpha + DstValue * DstAlpha) / Alpha), 255);
			};

			Row[x] = qRgba(Blend(Red, qRed(Dst)), Blend(Green, qGreen(Dst)), Blend(Blue, qBlue(Dst)), qBound(0, qRound(Alpha * 255.0f), 255));
		}
	}
}

/*** LPub3D Mod end ***/
