//------------------------------------------------------------------------
// Minisonic - the panel's views (see MinisonicPanel.h)
//------------------------------------------------------------------------

#include "MinisonicPanel.h"
#include "MinisonicPresets.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <map>
#include <vector>

using namespace VSTGUI;

namespace Minisonic {
namespace Panel {

//------------------------------------------------------------------------
namespace {

namespace Palette {
const CColor kGround     (14, 14, 15, 255);
const CColor kPlate      (22, 22, 24, 255);
const CColor kInk        (236, 234, 228, 255);
const CColor kInkSoft    (150, 148, 142, 255);
const CColor kLine       (226, 224, 218, 255);
const CColor kChip       (236, 234, 228, 255);
const CColor kChipInk    (20, 20, 22, 255);
const CColor kWoodDark   (92, 46, 22, 255);
const CColor kWoodLight  (156, 86, 44, 255);
const CColor kScrew      (120, 120, 120, 255);
} // namespace Palette

namespace Text {
const Lettering::Style kTitle    { 9.5, Lettering::kBold };
const Lettering::Style kLabel    { 7.5, Lettering::kRegular };
const Lettering::Style kJack     { 5.8, Lettering::kRegular };
const Lettering::Style kLegend   { 6.0, Lettering::kRegular };
} // namespace Text

constexpr double kPi = 3.14159265358979323846;

CRect toCRect (const Layout::Rect& r) { return CRect (r.left, r.top, r.right, r.bottom); }

CLineStyle roundLine () { return CLineStyle (CLineStyle::kLineCapRound, CLineStyle::kLineJoinRound); }

CColor mix (const CColor& a, const CColor& b, double t)
{
	auto m = [t] (uint8_t x, uint8_t y) { return static_cast<uint8_t> (std::lround (x + (y - x) * t)); };
	return CColor (m (a.red, b.red), m (a.green, b.green), m (a.blue, b.blue), m (a.alpha, b.alpha));
}

CColor withAlpha (CColor c, uint8_t a)
{
	c.alpha = a;
	return c;
}

void fillCircle (CDrawContext* context, const CPoint& c, double r, const CColor& colour)
{
	context->setFillColor (colour);
	context->drawEllipse (CRect (c.x - r, c.y - r, c.x + r, c.y + r), kDrawFilled);
}

void strokeCircle (CDrawContext* context, const CPoint& c, double r, const CColor& colour, double width)
{
	context->setFrameColor (colour);
	context->setLineWidth (width);
	context->drawEllipse (CRect (c.x - r, c.y - r, c.x + r, c.y + r), kDrawStroked);
}

/** A disc shaded from a highlight at the upper left to the rim. */
void shadedDisc (CDrawContext* context, const CPoint& c, double r, const CColor& light, const CColor& dark)
{
	auto path = owned (context->createGraphicsPath ());
	auto gradient = owned (CGradient::create (0.0, 1.0, light, dark));
	if (!path || !gradient)
	{
		fillCircle (context, c, r, dark);
		return;
	}
	path->addEllipse (CRect (c.x - r, c.y - r, c.x + r, c.y + r));
	context->fillRadialGradient (path, *gradient, CPoint (c.x - r * 0.35, c.y - r * 0.4), r * 1.5);
}

/** The glyphs, parsed once each. */
const std::vector<Lettering::Command>& commandsOf (const Lettering::Glyph& glyph)
{
	static std::map<const char*, std::vector<Lettering::Command>> cache;
	auto it = cache.find (glyph.path);
	if (it == cache.end ())
		it = cache.emplace (glyph.path, Lettering::parse (glyph.path)).first;
	return it->second;
}

/** A pot's pointer angle, radians clockwise from straight up: -135 deg at
    0, +135 deg at 1 - the usual 270-degree pot. */
double knobAngle (double normalized) { return (-135.0 + 270.0 * normalized) * kPi / 180.0; }

CPoint polar (const CPoint& c, double r, double angle)
{
	return CPoint (c.x + r * std::sin (angle), c.y - r * std::cos (angle));
}

} // anonymous namespace

//------------------------------------------------------------------------
void drawLettering (CDrawContext* context, const std::string& text, const Lettering::Style& style,
                    const CColor& colour, CCoord x, CCoord centreY, Align align)
{
	double endUnits = 0.0;
	const auto placed = Lettering::layout (text, style, &endUnits);
	if (placed.empty ())
		return;

	const double s = style.scale ();
	const double width = Lettering::width (text, style);
	double left = x;
	if (align == Align::Centre)
		left = x - width / 2.0;
	else if (align == Align::Right)
		left = x - width;
	const double top = centreY - style.height () / 2.0;
	const double half = style.weight / 2.0;

	auto path = owned (context->createGraphicsPath ());
	if (!path)
		return;

	for (const auto& p : placed)
	{
		const double ox = left + (p.x + half) * s;
		const double oy = top + half * s;
		auto at = [&] (double gx, double gy) { return CPoint (ox + gx * s, oy + gy * s); };

		CPoint current, start;
		for (const auto& c : commandsOf (Lettering::glyphOrDot (p.code)))
		{
			switch (c.op)
			{
				case 'M':
					current = start = at (c.x, c.y);
					path->beginSubpath (current);
					break;
				case 'L':
					current = at (c.x, c.y);
					path->addLine (current);
					break;
				case 'Q':
				{
					// The quadratic as a cubic: c1 = p0 + 2/3 (q - p0),
					// c2 = p2 + 2/3 (q - p2).
					const CPoint q = at (c.x1, c.y1);
					const CPoint end = at (c.x, c.y);
					const CPoint c1 (current.x + 2.0 / 3.0 * (q.x - current.x), current.y + 2.0 / 3.0 * (q.y - current.y));
					const CPoint c2 (end.x + 2.0 / 3.0 * (q.x - end.x), end.y + 2.0 / 3.0 * (q.y - end.y));
					path->addBezierCurve (c1, c2, end);
					current = end;
					break;
				}
				case 'Z':
					path->closeSubpath ();
					current = start;
					break;
				default:
					break;
			}
		}
	}

	context->setFrameColor (colour);
	context->setLineWidth (style.weight * s);
	context->setLineStyle (roundLine ());
	context->drawGraphicsPath (path, CDrawContext::kPathStroked);
}

//------------------------------------------------------------------------
// Backdrop
//------------------------------------------------------------------------
Backdrop::Backdrop (const CRect& size)
: CView (size)
{
	setMouseEnabled (false);
}

namespace {

/** A box with its title cut into the top edge. */
void drawBox (CDrawContext* context, const Layout::Rect& r, const char* title, double titleX,
              const Lettering::Style& style, double lineWidth)
{
	const double w = Lettering::width (title, style);
	const double gapL = titleX - w / 2.0 - 7.0;
	const double gapR = titleX + w / 2.0 + 7.0;

	context->setFrameColor (Palette::kLine);
	context->setLineWidth (lineWidth);
	context->setLineStyle (CLineStyle (CLineStyle::kLineCapSquare, CLineStyle::kLineJoinMiter));
	auto path = owned (context->createGraphicsPath ());
	if (path)
	{
		path->beginSubpath (CPoint (gapL, r.top));
		path->addLine (CPoint (r.left, r.top));
		path->addLine (CPoint (r.left, r.bottom));
		path->addLine (CPoint (r.right, r.bottom));
		path->addLine (CPoint (r.right, r.top));
		path->addLine (CPoint (gapR, r.top));
		context->drawGraphicsPath (path, CDrawContext::kPathStroked);
	}
	drawLettering (context, title, style, Palette::kInk, titleX, r.top);
}

void drawScrew (CDrawContext* context, const CPoint& c)
{
	shadedDisc (context, c, 4.5, CColor (190, 190, 190, 255), CColor (70, 70, 70, 255));
	context->setFrameColor (CColor (40, 40, 40, 255));
	context->setLineWidth (1.2);
	context->drawLine (CPoint (c.x - 3, c.y), CPoint (c.x + 3, c.y));
}

} // anonymous namespace

void drawWordmark (CDrawContext* context, CCoord cx, CCoord cy, const CColor& cutColour)
{
	const std::string name = "MINISONIC";
	const auto& style = Layout::kTextWordmark;
	drawLettering (context, name, style, Palette::kInk, cx, cy);
	Lettering::Style cut = style;
	cut.weight = 0.32;
	// The cut is the same paths at a thin weight: the advance must use
	// the WORDMARK's weight, so it is drawn glyph by glyph centred on
	// the same layout.
	const double width = Lettering::width (name, style);
	const auto placed = Lettering::layout (name, style);
	for (const auto& p : placed)
	{
		std::string one (1, static_cast<char> (p.code));
		const double gx = cx - width / 2.0 + (p.x + style.weight / 2.0 - cut.weight / 2.0) * style.scale ();
		drawLettering (context, one, cut, cutColour, gx, cy, Align::Left);
	}
}

void Backdrop::draw (CDrawContext* context)
{
	context->setDrawMode (kAntiAliasing);
	const CRect all = getViewSize ();

	context->setFillColor (Palette::kGround);
	context->drawRect (all, kDrawFilled);

	// ---- the wordmark: heavy strokes, then a thin inline cut ------------
	drawWordmark (context, Layout::kWordmarkX, Layout::kWordmarkY, Palette::kGround);

	// ---- the wooden cheeks --------------------------------------------
	for (int side = 0; side < 2; ++side)
	{
		const double l = side ? all.right - Layout::kCheekWidth : all.left;
		const CRect cheek (l, 44, l + Layout::kCheekWidth, all.bottom - 8);
		auto path = owned (context->createRoundRectGraphicsPath (cheek, 6));
		auto gradient = owned (CGradient::create ({ { 0.0, Palette::kWoodDark }, { 0.5, Palette::kWoodLight }, { 1.0, Palette::kWoodDark } }));
		if (path && gradient)
			context->fillLinearGradient (path, *gradient, CPoint (cheek.left, cheek.top), CPoint (cheek.right, cheek.top));
	}

	// ---- the plate --------------------------------------------------------
	context->setFillColor (Palette::kPlate);
	context->drawRect (toCRect (Layout::kPlate), kDrawFilled);
	context->setFrameColor (CColor (5, 5, 5, 255));
	context->setLineWidth (2);
	context->drawRect (toCRect (Layout::kPlate), kDrawStroked);

	for (double x : { 90.0, 400.0, 710.0, 1020.0 })
		drawScrew (context, CPoint (x, Layout::kPlate.top + 10));
	drawScrew (context, CPoint (Layout::kPlate.left + 12, 160));
	drawScrew (context, CPoint (Layout::kPlate.right - 8, 170));
	drawScrew (context, CPoint (Layout::kPlate.right - 8, 420));
	drawScrew (context, CPoint (Layout::kPlate.left + 10, Layout::kPlate.bottom - 10));
	drawScrew (context, CPoint (Layout::kPlate.right - 10, Layout::kPlate.bottom - 10));

	// ---- module boxes and knob labels -----------------------------------
	for (const auto& b : Layout::kBoxes)
		drawBox (context, b.r, b.title, b.titleX, Text::kTitle, 2.0);

	for (const auto& k : Layout::kKnobs)
		if (k.label && *k.label)
			drawLettering (context, k.label, Text::kLabel, Palette::kInk, k.x + k.labelDx,
			               k.y - k.r - 14 + k.labelDy);

	// ---- the toggles' labels: the "on" word by the up throw ---------
	for (const auto& t : Layout::kToggles)
	{
		if (t.side)
		{
			// Beside the lever, level with each throw's tip.
			const double lx = t.x + 10.0;
			drawLettering (context, t.up, Text::kJack, Palette::kInk, lx, t.y - 11.0, Align::Left);
			if (t.mid)
				drawLettering (context, t.mid, Text::kJack, Palette::kInk, lx, t.y, Align::Left);
			drawLettering (context, t.down, Text::kJack, t.mid ? Palette::kInk : Palette::kInkSoft, lx, t.y + 11.0, Align::Left);
			continue;
		}
		drawLettering (context, t.up, Text::kJack, Palette::kInk, t.x, t.y - 20.0);
		drawLettering (context, t.down, Text::kJack, Palette::kInkSoft, t.x, t.y + 20.0);
	}

	// ---- ES.1 MANUAL's button labels (the buttons are controls) ---------
	drawLettering (context, "HOLD", Text::kLabel, Palette::kInk, Layout::kHoldX + Layout::kButtonLabelDx, Layout::kButtonY);
	drawLettering (context, "TRIG", Text::kLabel, Palette::kInk, Layout::kTrigX + Layout::kButtonLabelDx, Layout::kButtonY);

	// ---- the legend and the credit --------------------------------------
	const double legendY = Layout::kPatchPanel.bottom + 14;
	context->setFillColor (Palette::kChip);
	const double legendX = Layout::kPatchPanel.left + 10;
	context->drawRect (CRect (legendX, legendY - 4, legendX + 18, legendY + 4), kDrawFilled);
	drawLettering (context, "= OUTPUT", Text::kLegend, Palette::kInk, legendX + 24, legendY, Align::Left);
	drawLettering (context, "PLAIN = INPUT", Text::kLegend, Palette::kInk, legendX + 125, legendY, Align::Left);
	drawLettering (context, "NO INTERNAL ROUTING", Text::kLegend, Palette::kInkSoft, Layout::kPatchPanel.right - 6, legendY, Align::Right);

	drawLettering (context, "AFTER G.D. SHAW, PRACTICAL ELECTRONICS 1975", Text::kLegend, Palette::kInkSoft,
	               (Layout::kPlate.left + Layout::kPlate.right) / 2.0 + 300, all.bottom - 13);

	setDirty (false);
}

//------------------------------------------------------------------------
// Knob
//------------------------------------------------------------------------
namespace {

/** Drag 220 pixels for the whole travel; shift for a tenth of that. */
constexpr double kPixelsPerTravel = 220.0;
/** The OSC FREQ dials cover ten octaves: at 220 px that is over half a
    semitone a pixel, so they get three times the travel (about 18 cents a
    pixel, under 2 cents with Shift) - Andy, 4 Dec 2026. */
constexpr double kPixelsPerTravelOscFreq = 660.0;
/** Shift: ten times finer, for drag and wheel alike. */
constexpr double kFineScale = 0.1;

struct CapColours { CColor light, dark; };

CapColours capColours (Layout::Cap cap)
{
	switch (cap)
	{
		case Layout::Cap::Red:    return { CColor (255, 120, 120, 255), CColor (170, 20, 32, 255) };
		case Layout::Cap::Green:  return { CColor (120, 230, 150, 255), CColor (14, 120, 56, 255) };
		case Layout::Cap::Yellow: return { CColor (255, 240, 130, 255), CColor (200, 160, 10, 255) };
		case Layout::Cap::Blue:   return { CColor (120, 180, 255, 255), CColor (22, 80, 180, 255) };
		case Layout::Cap::Black:  return { CColor (100, 100, 104, 255), CColor (18, 18, 20, 255) };
		case Layout::Cap::Grey:   return { CColor (210, 210, 210, 255), CColor (90, 90, 92, 255) };
		case Layout::Cap::Silver: return { CColor (250, 250, 250, 255), CColor (130, 130, 134, 255) };
	}
	return { Palette::kInk, Palette::kInkSoft };
}

} // anonymous namespace

Knob::Knob (const Layout::Knob& spec, IControlListener* listener)
: CControl (CRect (spec.x - spec.r - 10, spec.y - spec.r - 10, spec.x + spec.r + 10, spec.y + spec.r + 10),
            listener, static_cast<int32_t> (spec.tag))
, mSpec (spec)
{
	setWantsFocus (false);
}

void Knob::draw (CDrawContext* context)
{
	context->setDrawMode (kAntiAliasing);
	const CRect v = getViewSize ();
	const CPoint c ((v.left + v.right) / 2.0, (v.top + v.bottom) / 2.0);
	const double r = mSpec.r;
	const double value = getValueNormalized ();

	// The scale: eleven dots round the travel.
	for (int i = 0; i <= 10; ++i)
		fillCircle (context, polar (c, r + 6.5, knobAngle (i / 10.0)), (i == 0 || i == 10 || i == 5) ? 1.6 : 1.2,
		            Palette::kInk);

	// A shadow under the knob.
	fillCircle (context, CPoint (c.x + 1.5, c.y + 2.5), r, CColor (0, 0, 0, 140));

	const CapColours col = capColours (mSpec.cap);
	if (mSpec.cap == Layout::Cap::Silver)
	{
		// THE VERNIER: a knurled skirt and a domed silver centre, like the
		// big FREQ dials on the original.
		shadedDisc (context, c, r, CColor (235, 235, 235, 255), CColor (110, 110, 114, 255));
		context->setLineWidth (1.0);
		context->setFrameColor (CColor (90, 90, 94, 255));
		const double turn = knobAngle (value);
		for (int i = 0; i < 48; ++i)
		{
			const double a = turn + i * 2.0 * kPi / 48.0;
			context->drawLine (polar (c, r * 0.72, a), polar (c, r - 0.5, a));
		}
		shadedDisc (context, c, r * 0.58, CColor (255, 255, 255, 255), CColor (150, 150, 155, 255));
		// The index mark on the skirt.
		context->setFrameColor (CColor (30, 30, 30, 255));
		context->setLineWidth (2.5);
		context->setLineStyle (roundLine ());
		context->drawLine (polar (c, r * 0.75, turn), polar (c, r + 2.0, turn));
	}
	else
	{
		if (mSpec.cap == Layout::Cap::Grey)
		{
			// The small pots with a knurled skirt (PORT, TUNE, SYNC LEV).
			fillCircle (context, c, r, CColor (40, 40, 42, 255));
			context->setLineWidth (1.0);
			context->setFrameColor (CColor (90, 90, 92, 255));
			for (int i = 0; i < 24; ++i)
			{
				const double a = i * 2.0 * kPi / 24.0;
				context->drawLine (polar (c, r * 0.7, a), polar (c, r - 0.5, a));
			}
			shadedDisc (context, c, r * 0.55, col.light, col.dark);
		}
		else
		{
			shadedDisc (context, c, r, mix (col.dark, CColor (0, 0, 0, 255), 0.35), CColor (8, 8, 8, 255));
			shadedDisc (context, c, r * 0.8, col.light, col.dark);
		}
		// The pointer.
		const double a = knobAngle (value);
		context->setLineStyle (roundLine ());
		context->setFrameColor (mSpec.cap == Layout::Cap::Grey ? CColor (30, 30, 30, 255) : Palette::kInk);
		context->setLineWidth (std::max (2.0, r * 0.14));
		context->drawLine (polar (c, r * 0.15, a), polar (c, r * 0.78, a));
	}

	setDirty (false);
}

void Knob::onMouseDownEvent (MouseDownEvent& event)
{
	if (!event.buttonState.isLeft ())
		return;
	if (event.clickCount == 2)
	{
		// Double-click: back to the parameter's default.
		beginEdit ();
		setValueNormalized (getDefaultValue ());
		valueChanged ();
		endEdit ();
		invalid ();
		event.consumed = true;
		return;
	}
	mDragging = true;
	mLast = event.mousePosition;
	beginEdit ();
	event.consumed = true;
}

void Knob::onMouseEnterEvent (MouseEnterEvent& event)
{
	if (mOnHover)
		mOnHover (getTag ());
	event.consumed = true;
}

void Knob::onMouseMoveEvent (MouseMoveEvent& event)
{
	if (!mDragging)
		return;
	const double dy = mLast.y - event.mousePosition.y;
	const double dx = event.mousePosition.x - mLast.x;
	mLast = event.mousePosition;
	const double scale = event.modifiers.has (ModifierKey::Shift) ? kFineScale : 1.0;
	const double travel = (mSpec.tag == kOsc1Freq || mSpec.tag == kOsc2Freq) ? kPixelsPerTravelOscFreq : kPixelsPerTravel;
	const double delta = (dy + dx * 0.5) / travel * scale;
	setValueNormalized (static_cast<float> (std::clamp (getValueNormalized () + delta, 0.0, 1.0)));
	valueChanged ();
	invalid ();
	event.consumed = true;
}

void Knob::onMouseUpEvent (MouseUpEvent& event)
{
	if (!mDragging)
		return;
	mDragging = false;
	endEdit ();
	event.consumed = true;
}

void Knob::onMouseCancelEvent (MouseCancelEvent& event)
{
	if (mDragging)
	{
		mDragging = false;
		endEdit ();
	}
	event.consumed = true;
}

void Knob::onMouseWheelEvent (MouseWheelEvent& event)
{
	const double coarse = (mSpec.tag == kOsc1Freq || mSpec.tag == kOsc2Freq) ? 0.01 * kPixelsPerTravel / kPixelsPerTravelOscFreq : 0.01;
	const double step = event.modifiers.has (ModifierKey::Shift) ? coarse * kFineScale : coarse;
	beginEdit ();
	setValueNormalized (static_cast<float> (std::clamp (getValueNormalized () + event.deltaY * step, 0.0, 1.0)));
	valueChanged ();
	endEdit ();
	invalid ();
	event.consumed = true;
}

//------------------------------------------------------------------------
// Button
//------------------------------------------------------------------------
Button::Button (const CRect& size, IControlListener* listener, int32_t tag, const CColor& colour, bool latching)
: CControl (size, listener, tag)
, mColour (colour)
, mLatching (latching)
{
}

//------------------------------------------------------------------------
// Toggle
//------------------------------------------------------------------------
Toggle::Toggle (const CRect& size, IControlListener* listener, int32_t tag, int positions)
: CControl (size, listener, tag)
, mPositions (positions)
{
	setWantsFocus (false);
}

void Toggle::draw (CDrawContext* context)
{
	context->setDrawMode (kAntiAliasing);
	const CRect v = getViewSize ();
	const CPoint c ((v.left + v.right) / 2.0, (v.top + v.bottom) / 2.0);
	// Two-way: up = 1. Three-way: 0 = centre, 0.5 = up, 1 = down.
	const float n = getValueNormalized ();
	const int throwDir = (mPositions == 3) ? (n < 0.25f ? 0 : (n < 0.75f ? -1 : 1)) : (n >= 0.5f ? -1 : 1);

	// The bush: a hex-nut grey ring and a dark collar.
	fillCircle (context, c, 6.5, CColor (150, 150, 152, 255));
	fillCircle (context, c, 4.5, CColor (60, 60, 62, 255));

	// The bat handle, thrown up or down, its tip a little wider.
	// Centred, the handle points at the viewer: only its tip shows.
	if (throwDir == 0)
	{
		fillCircle (context, c, 4.6, CColor (0, 0, 0, 160));
		shadedDisc (context, c, 3.8, CColor (250, 250, 250, 255), CColor (150, 150, 155, 255));
		setDirty (false);
		return;
	}
	const CPoint tip (c.x, c.y + 11.0 * throwDir);
	context->setLineStyle (CLineStyle (CLineStyle::kLineCapRound, CLineStyle::kLineJoinRound));
	context->setFrameColor (CColor (0, 0, 0, 160));
	context->setLineWidth (5.0);
	context->drawLine (c, tip);
	context->setFrameColor (CColor (215, 215, 218, 255));
	context->setLineWidth (3.4);
	context->drawLine (c, tip);
	shadedDisc (context, tip, 3.2, CColor (250, 250, 250, 255), CColor (150, 150, 155, 255));
	setDirty (false);
}

void Toggle::onMouseDownEvent (MouseDownEvent& event)
{
	if (!event.buttonState.isLeft ())
		return;
	beginEdit ();
	if (mPositions == 3)
	{
		// A click above the bush throws it one step up, below one down:
		// down (1) -> centre (0) -> up (0.5), and back.
		const CRect v = getViewSize ();
		const bool upward = event.mousePosition.y < (v.top + v.bottom) / 2.0;
		const float now = getValueNormalized ();
		const int pos = now < 0.25f ? 0 : (now < 0.75f ? 1 : -1);   // +1 up, 0 centre, -1 down
		const int next = std::max (-1, std::min (1, pos + (upward ? 1 : -1)));
		setValueNormalized (next == 1 ? 0.5f : (next == 0 ? 0.f : 1.f));
	}
	else
		setValueNormalized (getValueNormalized () >= 0.5f ? 0.f : 1.f);
	valueChanged ();
	endEdit ();
	invalid ();
	event.consumed = true;
}

//------------------------------------------------------------------------
void Button::draw (CDrawContext* context)
{
	context->setDrawMode (kAntiAliasing);
	const CRect v = getViewSize ();
	const CPoint c ((v.left + v.right) / 2.0, (v.top + v.bottom) / 2.0);
	const double r = std::min (v.getWidth (), v.getHeight ()) / 2.0 - 2.0;
	const bool on = getValueNormalized () >= 0.5;

	fillCircle (context, c, r + 1.5, CColor (60, 60, 62, 255));
	if (on)
		fillCircle (context, c, r + 1.5, withAlpha (mColour, 90));
	shadedDisc (context, c, r - 1.0, on ? mix (mColour, CColor (255, 255, 255, 255), 0.55) : mix (mColour, CColor (255, 255, 255, 255), 0.2),
	            on ? mColour : mix (mColour, CColor (0, 0, 0, 255), 0.45));
	strokeCircle (context, c, r + 1.5, CColor (10, 10, 10, 255), 1.2);
	setDirty (false);
}

void Button::onMouseDownEvent (MouseDownEvent& event)
{
	if (!event.buttonState.isLeft ())
		return;
	beginEdit ();
	if (mLatching)
	{
		setValueNormalized (getValueNormalized () >= 0.5f ? 0.f : 1.f);
		valueChanged ();
		endEdit ();
	}
	else
	{
		mHeld = true;
		setValueNormalized (1.f);
		valueChanged ();
	}
	invalid ();
	event.consumed = true;
}

void Button::onMouseUpEvent (MouseUpEvent& event)
{
	if (!mLatching && mHeld)
	{
		mHeld = false;
		setValueNormalized (0.f);
		valueChanged ();
		endEdit ();
		invalid ();
	}
	event.consumed = true;
}

void Button::onMouseCancelEvent (MouseCancelEvent& event)
{
	MouseUpEvent up;
	onMouseUpEvent (up);
	event.consumed = true;
}

//------------------------------------------------------------------------
// ActionButton
//------------------------------------------------------------------------
ActionButton::ActionButton (const CRect& size, const char* label, std::function<void ()> action)
: CView (size)
, mLabel (label)
, mAction (std::move (action))
{
}

void ActionButton::draw (CDrawContext* context)
{
	context->setDrawMode (kAntiAliasing);
	const CRect v = getViewSize ();
	// The button sits at the top of the view, the label under it.
	const CPoint c ((v.left + v.right) / 2.0, v.top + Layout::kCalRadius + 1.5);
	const double r = Layout::kCalRadius;
	fillCircle (context, c, r + 1.5, CColor (60, 60, 62, 255));
	shadedDisc (context, c, r - 0.5, mPressed ? CColor (150, 150, 150, 255) : CColor (230, 230, 230, 255),
	            mPressed ? CColor (60, 60, 62, 255) : CColor (120, 120, 124, 255));
	strokeCircle (context, c, r + 1.5, CColor (10, 10, 10, 255), 1.2);
	drawLettering (context, mLabel, Text::kJack, Palette::kInk, c.x, c.y + r + 8.0);
	setDirty (false);
}

void ActionButton::onMouseDownEvent (MouseDownEvent& event)
{
	if (!event.buttonState.isLeft ())
		return;
	mPressed = true;
	invalid ();
	event.consumed = true;
}

void ActionButton::onMouseUpEvent (MouseUpEvent& event)
{
	if (!mPressed)
		return;
	mPressed = false;
	invalid ();
	if (getViewSize ().pointInside (event.mousePosition) && mAction)
		mAction ();
	event.consumed = true;
}

void ActionButton::onMouseCancelEvent (MouseCancelEvent& event)
{
	mPressed = false;
	invalid ();
	event.consumed = true;
}

//------------------------------------------------------------------------
// Lamp
//------------------------------------------------------------------------
Lamp::Lamp (const CRect& size)
: CView (size)
{
	setMouseEnabled (false);
}

void Lamp::setLevel (double level)
{
	level = std::clamp (level, 0.0, 1.0);
	if (std::fabs (level - mLevel) > 0.004)
	{
		mLevel = level;
		invalid ();
	}
}

void Lamp::draw (CDrawContext* context)
{
	context->setDrawMode (kAntiAliasing);
	const CRect v = getViewSize ();
	const CPoint c ((v.left + v.right) / 2.0, (v.top + v.bottom) / 2.0);
	const double b = std::sqrt (mLevel);
	if (b > 0.01)
		fillCircle (context, c, 6.5, CColor (255, 40, 30, static_cast<uint8_t> (90 * b)));
	fillCircle (context, c, 3.6, mix (CColor (80, 10, 10, 255), CColor (255, 70, 50, 255), b));
	fillCircle (context, CPoint (c.x - 1.0, c.y - 1.2), 1.1, CColor (255, 220, 210, static_cast<uint8_t> (60 + 150 * b)));
	setDirty (false);
}

//------------------------------------------------------------------------
// VuMeter
//------------------------------------------------------------------------
namespace {

/** Where on the scale a reading in VU units sits, 0..1: a moving-coil
    meter deflects in proportion to the voltage, and +3 VU is full scale. */
double vuDeflection (double vuUnits) { return vuUnits / 1.4125375446227544; }

/** The needle's angle, radians clockwise from straight up. */
double vuAngle (double deflection) { return (-40.0 + 80.0 * deflection) * kPi / 180.0; }

double deflectionOfDb (double db) { return vuDeflection (std::pow (10.0, db / 20.0)); }

} // anonymous namespace

VuMeter::VuMeter (const CRect& size)
: CView (size)
{
	setMouseEnabled (false);
	mTimer = makeOwned<CVSTGUITimer> ([this] (CVSTGUITimer*) {
		const double next = mShown + (mTarget - mShown) * 0.5;
		if (std::fabs (next - mShown) > 1e-4)
		{
			mShown = next;
			invalid ();
		}
		else if (mShown != mTarget)
			mShown = mTarget;
	}, 16, true);
}

VuMeter::~VuMeter ()
{
	if (mTimer)
		mTimer->stop ();
}

void VuMeter::setLevel (double normalized)
{
	mTarget = 2.0 * std::clamp (normalized, 0.0, 1.0);
	if (mFirst)   // the editor opening: show where the needle is now
	{
		mFirst = false;
		mShown = mTarget;
		invalid ();
	}
}

void VuMeter::draw (CDrawContext* context)
{
	context->setDrawMode (kAntiAliasing);
	const CRect v = getViewSize ();

	// The bezel: a dark moulding with a soft edge.
	{
		auto path = owned (context->createGraphicsPath ());
		auto gradient = owned (CGradient::create (0.0, 1.0, CColor (70, 70, 72, 255), CColor (18, 18, 20, 255)));
		if (path && gradient)
		{
			path->addRoundRect (v, 5.0);
			context->fillLinearGradient (path, *gradient, CPoint (v.left, v.top), CPoint (v.left, v.bottom));
		}
	}

	// The face, lit from behind: warm cream, brightest low in the middle
	// where the lamps sit, falling off to amber at the corners.
	CRect face (v.left + 4.0, v.top + 4.0, v.right - 4.0, v.bottom - 4.0);
	{
		auto path = owned (context->createGraphicsPath ());
		auto gradient = owned (CGradient::create (0.0, 1.0, CColor (255, 244, 205, 255), CColor (196, 140, 62, 255)));
		if (path && gradient)
		{
			path->addRoundRect (face, 2.5);
			const CPoint glow ((face.left + face.right) / 2.0, face.bottom - face.getHeight () * 0.30);
			context->fillRadialGradient (path, *gradient, glow, face.getWidth () * 0.75);
		}
	}

	// Everything on the face is clipped to it.
	CRect oldClip;
	context->getClipRect (oldClip);
	CRect clip = face;
	clip.bound (oldClip);
	context->setClipRect (clip);

	const CPoint pivot ((face.left + face.right) / 2.0, face.top + face.getHeight () * 0.90);   // under the cover
	const double rScale = face.getHeight () * 0.63;   // the scale's arc
	const CColor ink (34, 28, 20, 255);
	const CColor red (196, 30, 22, 255);

	auto arc = [&] (double fromDeflection, double toDeflection, double radius, const CColor& colour, double width) {
		auto path = owned (context->createGraphicsPath ());
		if (!path)
			return;
		const int steps = 24;
		for (int k = 0; k <= steps; ++k)
		{
			const double d = fromDeflection + (toDeflection - fromDeflection) * k / steps;
			const CPoint p = polar (pivot, radius, vuAngle (d));
			if (k == 0)
				path->beginSubpath (p);
			else
				path->addLine (p);
		}
		context->setFrameColor (colour);
		context->setLineWidth (width);
		context->setLineStyle (CLineStyle (CLineStyle::kLineCapButt, CLineStyle::kLineJoinRound));
		context->drawGraphicsPath (path, CDrawContext::kPathStroked);
	};

	// The scale: a thin black arc to 0 VU, a thick red band past it.
	const double d20 = deflectionOfDb (-20.0), d0 = deflectionOfDb (0.0);
	arc (d20, d0, rScale, ink, 0.9);
	arc (d0, 1.0, rScale + 1.6, red, 3.2);
	arc (d0, 1.0, rScale, red, 0.9);

	// The marks, long where they are numbered.
	const Lettering::Style numbers { 4.2, Lettering::kRegular };
	struct Mark { double db; const char* text; };
	const Mark marks[] = { { -20, "20" }, { -10, "10" }, { -7, "7" }, { -5, "5" }, { -3, "3" }, { -2, "" }, { -1, "" },
	                       { 0, "0" }, { 1, "" }, { 2, "" }, { 3, "3" } };
	context->setLineStyle (CLineStyle (CLineStyle::kLineCapButt, CLineStyle::kLineJoinMiter));
	for (const auto& m : marks)
	{
		const double a = vuAngle (deflectionOfDb (m.db));
		const bool major = m.text[0] != 0;
		const CColor& c = (m.db > 0.0) ? red : ink;
		context->setFrameColor (c);
		context->setLineWidth (major ? 1.0 : 0.7);
		context->drawLine (polar (pivot, rScale, a), polar (pivot, rScale + (major ? 5.0 : 3.5), a));
		if (major)
		{
			const CPoint at = polar (pivot, rScale + 8.5, a);
			drawLettering (context, m.text, numbers, c, at.x, at.y);
		}
	}
	// The signs, as a real face has them: - under the left end, + under the right.
	{
		const CPoint minus = polar (pivot, rScale - 6.0, vuAngle (d20));
		const CPoint plus = polar (pivot, rScale - 6.0, vuAngle (1.0));
		drawLettering (context, "-", numbers, ink, minus.x + 2.0, minus.y);
		drawLettering (context, "+", numbers, red, plus.x - 2.0, plus.y);
	}
	drawLettering (context, "VU", Lettering::Style { 5.6, Lettering::kBold }, ink,
	               (face.left + face.right) / 2.0, face.bottom - face.getHeight () * 0.34);

	// The needle, from under the cover to just past the scale.
	{
		const double d = std::clamp (vuDeflection (mShown), -0.04, 1.06);
		const double a = vuAngle (d);
		const CPoint tip = polar (pivot, rScale + 5.0, a);
		const CPoint root = polar (pivot, face.getHeight () * 0.06, a);
		context->setLineStyle (roundLine ());
		context->setFrameColor (CColor (0, 0, 0, 50));
		context->setLineWidth (1.6);
		context->drawLine (CPoint (root.x + 1.2, root.y + 1.0), CPoint (tip.x + 1.2, tip.y + 1.0));   // its shadow on the face
		context->setFrameColor (CColor (20, 16, 14, 255));
		context->setLineWidth (1.1);
		context->drawLine (root, tip);
	}

	// The cover over the pivot: a dark strip along the bottom of the face.
	{
		const CRect cover (face.left, face.bottom - face.getHeight () * 0.17, face.right, face.bottom);
		auto path = owned (context->createGraphicsPath ());
		auto gradient = owned (CGradient::create (0.0, 1.0, CColor (58, 54, 50, 255), CColor (20, 19, 18, 255)));
		if (path && gradient)
		{
			path->addRect (cover);
			context->fillLinearGradient (path, *gradient, CPoint (cover.left, cover.top), CPoint (cover.left, cover.bottom));
		}
	}

	// The glass: a faint sheen across the top.
	{
		auto path = owned (context->createGraphicsPath ());
		auto gradient = owned (CGradient::create (0.0, 1.0, CColor (255, 255, 255, 70), CColor (255, 255, 255, 0)));
		if (path && gradient)
		{
			path->addRect (CRect (face.left, face.top, face.right, face.top + face.getHeight () * 0.45));
			context->fillLinearGradient (path, *gradient, CPoint (face.left, face.top), CPoint (face.left, face.top + face.getHeight () * 0.45));
		}
	}
	context->setClipRect (oldClip);

	// A thin inner edge where the bezel meets the glass.
	context->setFrameColor (CColor (0, 0, 0, 200));
	context->setLineWidth (1.0);
	context->setLineStyle (CLineStyle (CLineStyle::kLineCapSquare, CLineStyle::kLineJoinMiter));
	context->drawRect (face, kDrawStroked);
	setDirty (false);
}

//------------------------------------------------------------------------
// TextLine
//------------------------------------------------------------------------
TextLine::TextLine (const CRect& size, const Lettering::Style& style, const CColor& colour)
: CView (size)
, mStyle (style)
, mColour (colour)
{
	setMouseEnabled (false);
}

void TextLine::setText (const std::string& text)
{
	if (text != mText)
	{
		mText = text;
		invalid ();
	}
}

void TextLine::draw (CDrawContext* context)
{
	context->setDrawMode (kAntiAliasing);
	const CRect v = getViewSize ();
	drawLettering (context, mText, mStyle, mColour, v.left, (v.top + v.bottom) / 2.0, Align::Left);
	setDirty (false);
}

//------------------------------------------------------------------------
// PatchBay
//------------------------------------------------------------------------
PatchBay::PatchBay (const CRect& size, PatchFn onPatch)
: CView (size)
, mOnPatch (std::move (onPatch))
{
}

void PatchBay::setSource (int receivingJack, int sourceJack)
{
	if (receivingJack <= 0 || receivingJack >= kNumJacks)
		return;
	if (mSource[receivingJack] != sourceJack)
	{
		mSource[receivingJack] = sourceJack;
		invalid ();
	}
}

int PatchBay::sourceOf (int receivingJack) const
{
	return (receivingJack > 0 && receivingJack < kNumJacks) ? mSource[receivingJack] : kJackNone;
}

bool PatchBay::resolve (int a, int b, int& receiving, int& source)
{
	if (a == b || a == kJackNone || b == kJackNone)
		return false;
	auto tryPair = [&] (int x, int y) {
		// x receives from y.
		if (isInputJack (x) && isOutputJack (y)) { receiving = x; source = y; return true; }
		return false;
	};
	return tryPair (a, b) || tryPair (b, a);
}

CPoint PatchBay::centreOf (int jack) const
{
	for (const auto& g : Layout::kGroups)
		for (int n = 0; n < Layout::groupJackCount (g); ++n)
			if (g.jacks[n] == jack)
			{
				double x, y;
				Layout::jackCentre (g, n, x, y);
				return CPoint (x, y);
			}
	return CPoint (0, 0);
}

int PatchBay::jackAt (const CPoint& p) const
{
	for (int j = 1; j < kNumJacks; ++j)
	{
		const CPoint c = centreOf (j);
		const double dx = p.x - c.x, dy = p.y - c.y;
		if (dx * dx + dy * dy <= (Layout::kJackRadius + 4) * (Layout::kJackRadius + 4))
			return j;
	}
	return kJackNone;
}

int PatchBay::otherEnd (int jack, int* receiving) const
{
	if (isInputJack (jack) && mSource[jack] != kJackNone)
	{
		if (receiving) *receiving = jack;
		return mSource[jack];
	}
	for (int r = 1; r < kNumJacks; ++r)
		if (mSource[r] == jack)
		{
			if (receiving) *receiving = r;
			return r;
		}
	return kJackNone;
}

bool PatchBay::plugged (int jack) const
{
	return otherEnd (jack) != kJackNone;
}

CColor PatchBay::cableColour (int receivingJack) const
{
	static const CColor kColours[] = {
		CColor (226, 52, 52, 255),  CColor (240, 196, 40, 255), CColor (48, 128, 230, 255),
		CColor (40, 176, 96, 255),  CColor (240, 130, 40, 255), CColor (160, 90, 220, 255),
		CColor (230, 230, 226, 255),
	};
	return kColours[receivingJack % (sizeof (kColours) / sizeof (kColours[0]))];
}

void PatchBay::drawCable (CDrawContext* context, const CPoint& a, const CPoint& b, const CColor& colour, bool live)
{
	// A cable hangs: the sag grows with its length, as a real lead's does.
	const double dist = std::hypot (b.x - a.x, b.y - a.y);
	// It never hangs below the patch panel's floor: a cubic with both
	// handles `sag` down dips 0.75 * sag below its lower end.
	const double floorRoom = Layout::kPatchPanel.bottom - 8.0 - std::max (a.y, b.y);
	const double sag = std::max (10.0, std::min (14.0 + dist * 0.28, floorRoom / 0.75));
	auto path = owned (context->createGraphicsPath ());
	if (!path)
		return;
	path->beginSubpath (a);
	path->addBezierCurve (CPoint (a.x, a.y + sag), CPoint (b.x, b.y + sag), b);

	context->setLineStyle (roundLine ());
	context->setFrameColor (CColor (0, 0, 0, live ? 200 : 150));
	context->setLineWidth (6.0);
	context->drawGraphicsPath (path, CDrawContext::kPathStroked);
	context->setFrameColor (withAlpha (colour, live ? 255 : 225));
	context->setLineWidth (4.0);
	context->drawGraphicsPath (path, CDrawContext::kPathStroked);

	for (const CPoint& p : { a, b })
	{
		fillCircle (context, p, 6.5, CColor (0, 0, 0, 200));
		shadedDisc (context, p, 5.5, mix (colour, CColor (255, 255, 255, 255), 0.5), colour);
	}
}

void PatchBay::draw (CDrawContext* context)
{
	context->setDrawMode (kAntiAliasing);

	// ---- the outer box and the groups -------------------------------
	const Layout::Rect& p = Layout::kPatchPanel;
	drawBox (context, p, "PATCH", (p.left + p.right) / 2.0, Text::kTitle, 2.0);

	for (const auto& g : Layout::kGroups)
	{
		drawBox (context, g.r, g.title, (g.r.left + g.r.right) / 2.0, Text::kJack, 1.5);
		for (int n = 0; n < Layout::groupJackCount (g); ++n)
		{
			const int jack = g.jacks[n];
			double x, y;
			Layout::jackCentre (g, n, x, y);
			const CPoint c (x, y);

			// The jack: a hex nut's worth of grey, a black hole.
			const bool hover = mDragging && jack == mHover;
			fillCircle (context, c, Layout::kJackRadius, hover ? CColor (240, 220, 120, 255) : CColor (150, 150, 152, 255));
			fillCircle (context, c, Layout::kJackRadius - 2.0, CColor (60, 60, 62, 255));
			fillCircle (context, c, 3.6, CColor (0, 0, 0, 255));
		}
	}

	// ---- the cables ------------------------------------------------------
	for (int r = 1; r < kNumJacks; ++r)
	{
		const int s = mSource[r];
		if (s == kJackNone)
			continue;
		if (mDragging && mLiftedReceiving == r)
			continue;   // the one in the hand is drawn last
		drawCable (context, centreOf (s), centreOf (r), cableColour (r), false);
	}

	// ---- the labels, OVER the cables ------------------------------------
	// A hanging cable crosses the label under its own jack; on hardware you
	// lift it aside to read it, here the print simply stays legible.
	for (const auto& g : Layout::kGroups)
	{
		for (int n = 0; n < Layout::groupJackCount (g); ++n)
		{
			const int jack = g.jacks[n];
			double x, y;
			Layout::jackCentre (g, n, x, y);

			// OUTPUTS have their label on a white chip, inputs plain -
			// the legend says so.
			const char* label = Layout::jackLabel (jack);
			const double ly = y + 19.0;
			if (isOutputJack (jack))
			{
				const double w = Lettering::width (label, Text::kJack) + 8.0;
				auto chip = owned (context->createRoundRectGraphicsPath (CRect (x - w / 2.0, ly - 5.5, x + w / 2.0, ly + 5.5), 1.5));
				context->setFillColor (Palette::kChip);
				if (chip)
					context->drawGraphicsPath (chip, CDrawContext::kPathFilled);
				drawLettering (context, label, Text::kJack, Palette::kChipInk, x, ly);
			}
			else if (*label)
			{
				// A plate-coloured backing, so a cable behind it does not
				// show through the strokes.
				const double w = Lettering::width (label, Text::kJack) + 6.0;
				context->setFillColor (Palette::kPlate);
				context->drawRect (CRect (x - w / 2.0, ly - 5.0, x + w / 2.0, ly + 5.0), kDrawFilled);
				drawLettering (context, label, Text::kJack, Palette::kInk, x, ly);
			}
		}
	}
	// Group titles too, on a plate-coloured backing: with the panel under
	// the controls, cables run along the rows and cross them.
	for (const auto& g : Layout::kGroups)
	{
		const double tx = (g.r.left + g.r.right) / 2.0;
		const double w = Lettering::width (g.title, Text::kJack) + 10.0;
		context->setFillColor (Palette::kPlate);
		context->drawRect (CRect (tx - w / 2.0, g.r.top - 5.0, tx + w / 2.0, g.r.top + 5.0), kDrawFilled);
		drawLettering (context, g.title, Text::kJack, Palette::kInk, tx, g.r.top);
	}

	if (mDragging)
	{
		const int colourKey = (mLiftedReceiving != kJackNone) ? mLiftedReceiving : mAnchor;
		drawCable (context, centreOf (mAnchor), mPointer, cableColour (colourKey), true);
	}

	setDirty (false);
}

void PatchBay::onMouseDownEvent (MouseDownEvent& event)
{
	if (!event.buttonState.isLeft ())
		return;
	const int jack = jackAt (event.mousePosition);
	if (jack == kJackNone)
		return;

	int receiving = kJackNone;
	const int other = otherEnd (jack, &receiving);
	if (other != kJackNone)
	{
		// Pull this end's plug out; the far end stays where it is.
		mAnchor = other;
		mLifted = jack;
		mLiftedReceiving = receiving;
	}
	else
	{
		mAnchor = jack;
		mLifted = kJackNone;
		mLiftedReceiving = kJackNone;
	}
	mDragging = true;
	mPointer = event.mousePosition;
	mHover = kJackNone;
	invalid ();
	event.consumed = true;
}

void PatchBay::onMouseMoveEvent (MouseMoveEvent& event)
{
	if (!mDragging)
		return;
	mPointer = event.mousePosition;
	const int j = jackAt (mPointer);
	int r, s;
	// Only a jack the cable could go into lights up: free, and a legal pair.
	mHover = (j != kJackNone && (j == mLifted || !plugged (j)) && resolve (mAnchor, j, r, s)) ? j : kJackNone;
	invalid ();
	event.consumed = true;
}

void PatchBay::onMouseUpEvent (MouseUpEvent& event)
{
	if (!mDragging)
		return;
	mDragging = false;

	const int target = jackAt (event.mousePosition);
	int receiving = kJackNone, source = kJackNone;
	const bool legal = target != kJackNone && (target == mLifted || !plugged (target))
	                && resolve (mAnchor, target, receiving, source);

	if (target == mLifted && mLifted != kJackNone)
	{
		// Put back where it came from: nothing changes.
	}
	else
	{
		if (mLiftedReceiving != kJackNone)
			mOnPatch (mLiftedReceiving, kJackNone);   // the old cable goes
		if (legal)
			mOnPatch (receiving, source);
	}

	mAnchor = mLifted = mLiftedReceiving = mHover = kJackNone;
	invalid ();
	event.consumed = true;
}

void PatchBay::onMouseCancelEvent (MouseCancelEvent& event)
{
	mDragging = false;
	mAnchor = mLifted = mLiftedReceiving = mHover = kJackNone;
	invalid ();
	event.consumed = true;
}

//------------------------------------------------------------------------
// PresetDisplay
//------------------------------------------------------------------------
namespace {
const CColor kScreen      (6, 6, 7, 255);
const CColor kScreenEdge  (90, 88, 84, 255);
const CColor kAmber       (240, 196, 80, 255);
const CColor kAmberDim    (150, 118, 48, 255);

void roundRect (CDrawContext* context, const CRect& r, CCoord radius, const CColor* fill,
                const CColor* stroke = nullptr, CCoord strokeWidth = 1.)
{
	auto path = owned (context->createGraphicsPath ());
	if (!path)
		return;
	path->addRoundRect (r, radius);
	if (fill)
	{
		context->setFillColor (*fill);
		context->drawGraphicsPath (path, CDrawContext::kPathFilled);
	}
	if (stroke)
	{
		context->setFrameColor (*stroke);
		context->setLineWidth (strokeWidth);
		context->setLineStyle (kLineSolid);
		context->drawGraphicsPath (path, CDrawContext::kPathStroked);
	}
}

/** A chevron pointing right, or left. */
void chevron (CDrawContext* context, double x, double y, double h, bool right, const CColor& colour, CCoord width)
{
	auto path = owned (context->createGraphicsPath ());
	if (!path)
		return;
	const double d = right ? 1.0 : -1.0;
	path->beginSubpath (CPoint (x - d * h * 0.45, y - h));
	path->addLine (CPoint (x + d * h * 0.45, y));
	path->addLine (CPoint (x - d * h * 0.45, y + h));
	context->setFrameColor (colour);
	context->setLineWidth (width);
	context->setLineStyle (roundLine ());
	context->drawGraphicsPath (path, CDrawContext::kPathStroked);
}

std::string upper (std::string s)
{
	for (auto& c : s)
		c = static_cast<char> (std::toupper (static_cast<unsigned char> (c)));
	return s;
}
} // anonymous namespace

PresetDisplay::PresetDisplay (const CRect& size, IControlListener* listener, int32_t tag)
: CControl (size, listener, tag)
{
}

int PresetDisplay::currentIndex () const
{
	return presetIndexFromNormalized (getValueNormalized ());
}

void PresetDisplay::select (int index)
{
	const int n = static_cast<int> (mNames.size ());
	if (n < 1)
		return;
	index = (index % n + n) % n;
	beginEdit ();
	setValueNormalized (static_cast<float> (presetNormalizedFromIndex (index)));
	valueChanged ();
	endEdit ();
	mModified = false;
	invalid ();
}

void PresetDisplay::draw (CDrawContext* context)
{
	const CRect r = getViewSize ();
	context->setDrawMode (kAntiAliasing | kNonIntegralMode);
	roundRect (context, r, 3., &kScreen, &kScreenEdge, 1.);

	const double cy = (r.top + r.bottom) / 2.0;
	const double zone = Layout::kPresetArrowZone;
	chevron (context, r.left + zone / 2., cy, 6.0, false, kAmber, 1.8);
	chevron (context, r.right - zone / 2., cy, 6.0, true, kAmber, 1.8);
	context->setFillColor (CColor (60, 58, 55, 255));
	context->drawRect (CRect (r.left + zone, r.top + 5, r.left + zone + 1, r.bottom - 5), kDrawFilled);
	context->drawRect (CRect (r.right - zone - 1, r.top + 5, r.right - zone, r.bottom - 5), kDrawFilled);

	const int i = currentIndex ();
	std::string name = (i >= 0 && i < static_cast<int> (mNames.size ())) ? mNames[static_cast<size_t> (i)] : "";
	if (mModified)
		name += " *";
	char number[8];
	std::snprintf (number, sizeof number, "%02d", i + 1);
	drawLettering (context, number, Layout::kTextPresetNumber, kAmberDim, r.left + zone + 6., cy, Align::Left);
	drawLettering (context, upper (name), Layout::kTextPresetName, kAmber, (r.left + r.right) / 2. + 8., cy,
	               Align::Centre);
	setDirty (false);
}

void PresetDisplay::onMouseDownEvent (MouseDownEvent& event)
{
	if (!event.buttonState.isLeft ())
		return;
	const CRect r = getViewSize ();
	const double x = event.mousePosition.x;
	if (x < r.left + Layout::kPresetArrowZone)
		select (currentIndex () - 1);
	else if (x > r.right - Layout::kPresetArrowZone)
		select (currentIndex () + 1);
	else if (getFrame () != nullptr)
	{
		// The whole list, as a pop-up menu under the name.
		auto* menu = new COptionMenu (r, nullptr, -1);
		for (const auto& n : mNames)
			menu->addEntry (n.c_str ());
		menu->setValue (static_cast<float> (currentIndex ()));
		SharedPointer<PresetDisplay> self (this);
		menu->popup (getFrame (), CPoint (r.left, r.bottom), [self] (COptionMenu* m) {
			self->select (m->getLastResult ());
		});
		menu->forget ();
	}
	event.consumed = true;
}

//------------------------------------------------------------------------
// LogoButton
//------------------------------------------------------------------------
LogoButton::LogoButton (const CRect& size, std::function<void ()> onClick)
: CView (size)
, mOnClick (std::move (onClick))
{
	setMouseEnabled (true);
	setTransparency (true);
}

void LogoButton::draw (CDrawContext*)
{
	setDirty (false);   // the Backdrop paints the wordmark
}

void LogoButton::onMouseEnterEvent (MouseEnterEvent& event)
{
	if (auto* frame = getFrame ())
		frame->setCursor (kCursorHand);
	event.consumed = true;
}

void LogoButton::onMouseExitEvent (MouseExitEvent& event)
{
	if (auto* frame = getFrame ())
		frame->setCursor (kCursorDefault);
	event.consumed = true;
}

void LogoButton::onMouseDownEvent (MouseDownEvent& event)
{
	if (event.buttonState.isLeft ())
	{
		if (auto* frame = getFrame ())
			frame->setCursor (kCursorDefault);   // the box covers us now
		if (mOnClick)
			mOnClick ();
	}
	event.consumed = true;
}

void LogoButton::onMouseUpEvent (MouseUpEvent& event)
{
	event.consumed = true;
}

//------------------------------------------------------------------------
// AboutBox
//------------------------------------------------------------------------
AboutBox::AboutBox (const CRect& size, std::function<void ()> onClose)
: CView (size)
, mOnClose (std::move (onClose))
{
	setMouseEnabled (true);
	setTransparency (true);
}

void AboutBox::setRows (std::vector<About::Row> rows)
{
	mRows = std::move (rows);
	invalid ();
}

void AboutBox::draw (CDrawContext* context)
{
	using namespace Layout;
	context->setDrawMode (kAntiAliasing | kNonIntegralMode);

	// the panel, dimmed
	context->setFillColor (CColor (0, 0, 0, 178));
	context->drawRect (getViewSize (), kDrawFilled);

	// the box: the plate, with a ground-black header band carrying the
	// wordmark as the editor's own header does, and a white rule under it
	const CRect box (kAboutBox.left, kAboutBox.top, kAboutBox.right, kAboutBox.bottom);
	roundRect (context, box, 2., &Palette::kPlate, &Palette::kLine, 1.2);
	{
		CRect band (box.left + 1.2, box.top + 1.2, box.right - 1.2, box.top + 62.0);
		context->setFillColor (Palette::kGround);
		context->drawRect (band, kDrawFilled);
		context->setFillColor (Palette::kLine);
		context->drawRect (CRect (band.left, band.bottom, band.right, band.bottom + 1.5), kDrawFilled);
	}
	drawWordmark (context, (box.left + box.right) / 2.0, kAboutWordmarkY, Palette::kGround);
	drawLettering (context, kAboutTagline, kTextAboutValue, Palette::kInkSoft, (box.left + box.right) / 2.0,
	               kAboutTaglineY, Align::Centre);

	// the rows
	for (size_t i = 0; i < mRows.size (); ++i)
	{
		const double y = About::rowCentreY (mRows, i);
		drawLettering (context, mRows[i].label, kTextAboutLabel, Palette::kInkSoft, kAboutLabelX, y, Align::Left);
		for (size_t l = 0; l < mRows[i].lines.size (); ++l)
			drawLettering (context, mRows[i].lines[l], kTextAboutValue, Palette::kInk, kAboutValueX,
			               y + kAboutLineGap * static_cast<double> (l), Align::Left);
	}

	// the way out
	context->setFillColor (CColor (70, 70, 72, 255));
	context->drawRect (CRect (box.left + 24.0, kAboutFooterY - 16.0, box.right - 24.0, kAboutFooterY - 15.0),
	                   kDrawFilled);
	drawLettering (context, kAboutFooter, kTextAboutNote, Palette::kInkSoft, (box.left + box.right) / 2.0,
	               kAboutFooterY, Align::Centre);
	setDirty (false);
}

void AboutBox::onMouseDownEvent (MouseDownEvent& event)
{
	event.consumed = true;
	if (mOnClose)
		mOnClose ();
}

void AboutBox::onMouseUpEvent (MouseUpEvent& event)       { event.consumed = true; }
void AboutBox::onMouseMoveEvent (MouseMoveEvent& event)   { event.consumed = true; }
void AboutBox::onMouseWheelEvent (MouseWheelEvent& event) { event.consumed = true; }

} // namespace Panel
} // namespace Minisonic
