//------------------------------------------------------------------------
// Minisonic - the panel's views
//
// Everything is drawn with paths and fills - no bitmaps - so the panel is
// resolution-independent, and every word is Andy's 70s sci-fi lettering
// (SciFiLettering.h) stroked as a path.
//
//   Backdrop   the cheeks, plate, screws, module boxes and knob labels
//   Knob       a pot: vertical drag, shift for fine, double-click for
//              its default, scroll wheel
//   Button     ES.1 MANUAL's HOLD (latching) and TRIG (momentary)
//   Lamp       an ES's red LED, its brightness the envelope
//   PatchBay   the patch panel: jacks, cables, and dragging them
//   TextLine   one line of lettering that changes (the readout)
//------------------------------------------------------------------------

#pragma once

#include "MinisonicLayout.h"
#include "SciFiLettering.h"

#include "vstgui/vstgui.h"

#include <functional>
#include <string>

namespace Minisonic {
namespace Panel {

enum class Align { Left, Centre, Right };

/** Stroke a string in the lettering. centreY is the middle of the ink. */
void drawLettering (VSTGUI::CDrawContext* context, const std::string& text, const Lettering::Style& style,
                    const VSTGUI::CColor& colour, VSTGUI::CCoord x, VSTGUI::CCoord centreY,
                    Align align = Align::Centre);

//------------------------------------------------------------------------
class Backdrop : public VSTGUI::CView
{
public:
	explicit Backdrop (const VSTGUI::CRect& size);
	void draw (VSTGUI::CDrawContext* context) override;
};

//------------------------------------------------------------------------
class Knob : public VSTGUI::CControl
{
public:
	Knob (const Layout::Knob& spec, VSTGUI::IControlListener* listener);

	void draw (VSTGUI::CDrawContext* context) override;
	void onMouseDownEvent (VSTGUI::MouseDownEvent& event) override;
	void onMouseMoveEvent (VSTGUI::MouseMoveEvent& event) override;
	void onMouseUpEvent (VSTGUI::MouseUpEvent& event) override;
	void onMouseCancelEvent (VSTGUI::MouseCancelEvent& event) override;
	void onMouseWheelEvent (VSTGUI::MouseWheelEvent& event) override;
	void onMouseEnterEvent (VSTGUI::MouseEnterEvent& event) override;

	/** Called when the pointer comes over the knob, so the readout can show
	    its value before it is moved. */
	void setOnHover (std::function<void (int32_t)> fn) { mOnHover = std::move (fn); }

	CLASS_METHODS (Knob, CControl)

private:
	Layout::Knob mSpec;
	std::function<void (int32_t)> mOnHover;
	bool mDragging = false;
	VSTGUI::CPoint mLast;
};

//------------------------------------------------------------------------
class Button : public VSTGUI::CControl
{
public:
	Button (const VSTGUI::CRect& size, VSTGUI::IControlListener* listener, int32_t tag,
	        const VSTGUI::CColor& colour, bool latching);

	void draw (VSTGUI::CDrawContext* context) override;
	void onMouseDownEvent (VSTGUI::MouseDownEvent& event) override;
	void onMouseUpEvent (VSTGUI::MouseUpEvent& event) override;
	void onMouseCancelEvent (VSTGUI::MouseCancelEvent& event) override;

	CLASS_METHODS (Button, CControl)

private:
	VSTGUI::CColor mColour;
	bool mLatching;
	bool mHeld = false;
};

//------------------------------------------------------------------------
/** A 70s bat-handle toggle: lever up = on, down = off. Click flips it. */
class Toggle : public VSTGUI::CControl
{
public:
	Toggle (const VSTGUI::CRect& size, VSTGUI::IControlListener* listener, int32_t tag);

	void draw (VSTGUI::CDrawContext* context) override;
	void onMouseDownEvent (VSTGUI::MouseDownEvent& event) override;

	CLASS_METHODS (Toggle, CControl)
};

//------------------------------------------------------------------------
/** A push button that is not a parameter: it runs an action when
    released over itself (the CAL buttons). Its label is printed under it. */
class ActionButton : public VSTGUI::CView
{
public:
	ActionButton (const VSTGUI::CRect& size, const char* label, std::function<void ()> action);

	void draw (VSTGUI::CDrawContext* context) override;
	void onMouseDownEvent (VSTGUI::MouseDownEvent& event) override;
	void onMouseUpEvent (VSTGUI::MouseUpEvent& event) override;
	void onMouseCancelEvent (VSTGUI::MouseCancelEvent& event) override;

private:
	std::string mLabel;
	std::function<void ()> mAction;
	bool mPressed = false;
};

//------------------------------------------------------------------------
class Lamp : public VSTGUI::CView
{
public:
	explicit Lamp (const VSTGUI::CRect& size);
	void setLevel (double level);
	void draw (VSTGUI::CDrawContext* context) override;

private:
	double mLevel = 0.0;
};

//------------------------------------------------------------------------
class TextLine : public VSTGUI::CView
{
public:
	TextLine (const VSTGUI::CRect& size, const Lettering::Style& style, const VSTGUI::CColor& colour);
	void setText (const std::string& text);
	void draw (VSTGUI::CDrawContext* context) override;

private:
	std::string mText;
	Lettering::Style mStyle;
	VSTGUI::CColor mColour;
};

//------------------------------------------------------------------------
/** THE PATCH PANEL. Owns no parameters: it shows the patch it is told
    (setSource) and reports a change through the callback, which the
    editor turns into parameter edits. So a cable plugged from the host
    side - a project load, undo - appears here the same way a knob moves.

    THE GESTURES, as on hardware:
      * drag from an empty jack to another: a new cable
      * drag from a plugged jack: pulls that end out; drop it on another
        jack to move it, or anywhere else to remove the cable
    An output connects to an input or a mult jack; a mult jack to an
    input; ONE PLUG PER JACK, so an output that should feed two inputs
    goes through the mult - exactly as on Andy's panel. */
class PatchBay : public VSTGUI::CView
{
public:
	/** receivingJack, sourceJack (0 = unplug). */
	using PatchFn = std::function<void (int, int)>;

	PatchBay (const VSTGUI::CRect& size, PatchFn onPatch);

	void setSource (int receivingJack, int sourceJack);
	int  sourceOf (int receivingJack) const;

	void draw (VSTGUI::CDrawContext* context) override;
	void onMouseDownEvent (VSTGUI::MouseDownEvent& event) override;
	void onMouseMoveEvent (VSTGUI::MouseMoveEvent& event) override;
	void onMouseUpEvent (VSTGUI::MouseUpEvent& event) override;
	void onMouseCancelEvent (VSTGUI::MouseCancelEvent& event) override;

	/** For a cable from a to b, in either order: the receiving jack and
	    the source, or false if those two jacks cannot be joined. */
	static bool resolve (int a, int b, int& receiving, int& source);

private:
	int  jackAt (const VSTGUI::CPoint& p) const;
	bool plugged (int jack) const;
	/** The jack at the other end of jack's cable, or kJackNone. */
	int  otherEnd (int jack, int* receiving = nullptr) const;
	VSTGUI::CPoint centreOf (int jack) const;
	void drawCable (VSTGUI::CDrawContext* context, const VSTGUI::CPoint& a, const VSTGUI::CPoint& b,
	                const VSTGUI::CColor& colour, bool live);
	VSTGUI::CColor cableColour (int receivingJack) const;

	PatchFn mOnPatch;
	int mSource[kNumJacks] = {};

	bool mDragging = false;
	int  mAnchor = kJackNone;       // the end that stays put
	int  mLifted = kJackNone;       // the jack a plug was pulled from, if any
	int  mLiftedReceiving = kJackNone;
	VSTGUI::CPoint mPointer;
	int  mHover = kJackNone;
};

} // namespace Panel
} // namespace Minisonic
