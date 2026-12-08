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
//   VuMeter    EXT IN's lit-needle VU meter
//   PatchBay   the patch panel: jacks, cables, and dragging them
//   TextLine   one line of lettering that changes (the readout)
//   PresetDisplay  the preset window in the header
//   LogoButton the wordmark, as a button that opens the About box
//   AboutBox   version, build, host and audio settings, over the panel
//------------------------------------------------------------------------

#pragma once

#include "AboutInfo.h"
#include "MinisonicLayout.h"
#include "SciFiLettering.h"

#include "vstgui/vstgui.h"

#include <functional>
#include <string>
#include <vector>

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
	/** positions: 2 (up = 1) or 3 (centre = 0, up = 0.5, down = 1). */
	Toggle (const VSTGUI::CRect& size, VSTGUI::IControlListener* listener, int32_t tag, int positions = 2);

	void draw (VSTGUI::CDrawContext* context) override;
	void onMouseDownEvent (VSTGUI::MouseDownEvent& event) override;

	CLASS_METHODS (Toggle, CControl)

private:
	int mPositions = 2;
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
/** An old-style VU meter: a backlit cream face, a scale from -20 to +3 VU
    spaced as a real movement spaces it (deflection in proportion to the
    voltage), a red zone past 0 and a black needle. The processor sends
    the needle 30 times a second with VU ballistics already applied; a
    60 Hz timer here glides between those so the needle moves smoothly. */
class VuMeter : public VSTGUI::CView
{
public:
	explicit VuMeter (const VSTGUI::CRect& size);
	~VuMeter () override;
	/** 0..1 = 0..2 VU units (1 = 0 VU), as kExtInMeter carries it. */
	void setLevel (double normalized);
	void draw (VSTGUI::CDrawContext* context) override;

private:
	double mTarget = 0.0;   // VU units
	double mShown = 0.0;
	bool mFirst = true;
	VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> mTimer;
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

/** The MINISONIC wordmark: heavy strokes, then a thin inline cut in
    `cutColour` (the ground it sits on). Centred on (cx, cy). */
void drawWordmark (VSTGUI::CDrawContext* context, VSTGUI::CCoord cx, VSTGUI::CCoord cy,
                   const VSTGUI::CColor& cutColour);

//------------------------------------------------------------------------
/** THE PRESET WINDOW (VocalProcessor's): "< 01 CLASSIC BASS * >" on a
    dark screen. The arrows step through the factory presets (wrapping),
    a click on the name pops up the whole list. Bound to kProgram, so a
    choice here is the same program change the host's own menu makes. A
    "*" follows the name once a knob or cable differs from the preset. */
class PresetDisplay : public VSTGUI::CControl
{
public:
	PresetDisplay (const VSTGUI::CRect& size, VSTGUI::IControlListener* listener, int32_t tag);

	void setNames (const std::vector<std::string>& names) { mNames = names; invalid (); }
	void setModified (bool modified) { if (modified != mModified) { mModified = modified; invalid (); } }

	void draw (VSTGUI::CDrawContext* context) override;
	void onMouseDownEvent (VSTGUI::MouseDownEvent& event) override;

	CLASS_METHODS (PresetDisplay, VSTGUI::CControl)

	int currentIndex () const;

private:
	void select (int index);

	std::vector<std::string> mNames;
	bool mModified = false;
};

//------------------------------------------------------------------------
/** The wordmark, as a button: draws nothing (the Backdrop paints the
    wordmark), shows a hand, and a click opens the About box. */
class LogoButton : public VSTGUI::CView
{
public:
	LogoButton (const VSTGUI::CRect& size, std::function<void ()> onClick);
	void draw (VSTGUI::CDrawContext* context) override;
	void onMouseEnterEvent (VSTGUI::MouseEnterEvent& event) override;
	void onMouseExitEvent (VSTGUI::MouseExitEvent& event) override;
	void onMouseDownEvent (VSTGUI::MouseDownEvent& event) override;
	void onMouseUpEvent (VSTGUI::MouseUpEvent& event) override;
	CLASS_METHODS (LogoButton, VSTGUI::CView)

private:
	std::function<void ()> mOnClick;
};

//------------------------------------------------------------------------
/** THE ABOUT BOX (WornVinyl's, by way of VocalProcessor). Covers the
    whole editor: dims the panel, draws a module-style box with the
    wordmark and the rows from AboutInfo.h, and swallows every mouse event
    so nothing underneath can be touched while it is up. Any click closes
    it (as does Escape - the editor's keyboard hook). Kept in the frame for
    the editor's life and shown / hidden, never removed: it closes from
    inside its own mouse handler. */
class AboutBox : public VSTGUI::CView
{
public:
	AboutBox (const VSTGUI::CRect& size, std::function<void ()> onClose);
	void setRows (std::vector<About::Row> rows);
	const std::vector<About::Row>& getRows () const { return mRows; }
	void draw (VSTGUI::CDrawContext* context) override;
	void onMouseDownEvent (VSTGUI::MouseDownEvent& event) override;
	void onMouseUpEvent (VSTGUI::MouseUpEvent& event) override;
	void onMouseMoveEvent (VSTGUI::MouseMoveEvent& event) override;
	void onMouseWheelEvent (VSTGUI::MouseWheelEvent& event) override;
	CLASS_METHODS (AboutBox, VSTGUI::CView)

private:
	std::function<void ()> mOnClose;
	std::vector<About::Row> mRows;
};

} // namespace Panel
} // namespace Minisonic
